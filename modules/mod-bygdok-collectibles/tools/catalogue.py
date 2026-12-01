#!/usr/bin/env python3
"""Offline, review-gated AzerothCore 3.3.5 collectible catalogue generator."""

import argparse
import csv
import hashlib
import io
import json
import math
import struct
import subprocess
import sys
from collections import Counter, defaultdict
from pathlib import Path


TABLES = {
    "creature_template": ["entry", "difficulty_entry_1", "difficulty_entry_2",
                          "difficulty_entry_3", "rank", "flags_extra", "lootid"],
    "item_template": (["entry", "class", "subclass", "Quality", "InventoryType"] +
                      [f"spellid_{i}" for i in range(1, 6)] +
                      [f"spelltrigger_{i}" for i in range(1, 6)]),
    "creature_loot_template": ["Entry", "Item", "Reference", "Chance", "QuestRequired",
                               "LootMode", "GroupId", "MinCount", "MaxCount"],
    "reference_loot_template": ["Entry", "Item", "Reference", "Chance", "QuestRequired",
                                "LootMode", "GroupId", "MinCount", "MaxCount"],
    "conditions": ["SourceTypeOrReferenceId", "SourceGroup", "SourceEntry", "SourceId"],
    "spell_dbc": (["ID"] + [f"{field}_{i}" for field in
                  ("Effect", "EffectApplyAuraName", "EffectMiscValueB", "EffectTriggerSpell")
                  for i in range(1, 4)]),
    "summonproperties_dbc": ["ID", "Title"],
}
NODE_FIELDS = ("Entry", "Item", "Reference", "Chance", "QuestRequired",
               "LootMode", "GroupId", "MinCount", "MaxCount")


def canonical(value):
    return json.dumps(value, sort_keys=True, separators=(",", ":"), ensure_ascii=True)


def read_dbc(path, fields):
    data = Path(path).read_bytes()
    if len(data) < 20:
        raise ValueError(f"{path}: truncated WDBC header")
    magic, count, actual_fields, size, strings = struct.unpack_from("<4s4I", data)
    if magic != b"WDBC" or actual_fields != fields or size != fields * 4:
        raise ValueError(f"{path}: expected WDBC with {fields} 32-bit fields")
    if len(data) != 20 + count * size + strings:
        raise ValueError(f"{path}: invalid WDBC length")
    return [struct.unpack_from(f"<{fields}I", data, 20 + i * size) for i in range(count)]


def load_metadata(spell_path, summon_path, world):
    spells = {}
    for row in read_dbc(spell_path, 234):
        spells[row[0]] = [(row[71 + i], row[95 + i], row[113 + i], row[116 + i])
                          for i in range(3)]
    for row in world["spell_dbc"]:
        spells[int(row["ID"])] = [
            tuple(int(row[f"{field}_{i}"]) for field in
                  ("Effect", "EffectApplyAuraName", "EffectMiscValueB", "EffectTriggerSpell"))
            for i in range(1, 4)]
    summons = {row[0]: row[3] for row in read_dbc(summon_path, 6)}
    summons.update({int(row["ID"]): int(row["Title"]) for row in world["summonproperties_dbc"]})
    return spells, summons


def export_world(client, defaults, database):
    # All selected columns are numeric. No credentials or server diagnostics are echoed.
    result = {}
    for table, columns in TABLES.items():
        query = "SELECT " + ",".join(f"`{c}`" for c in columns) + f" FROM `{table}`"
        args = [client, f"--defaults-extra-file={defaults}", "--batch", "--skip-column-names",
                "--raw", "--database", database, "--execute", query]
        try:
            proc = subprocess.run(args, stdout=subprocess.PIPE, stderr=subprocess.PIPE, check=False)
        except OSError as exc:
            raise ValueError("Unable to start database client") from exc
        if proc.returncode:
            raise ValueError(f"Database client failed exporting {table}; check connection and schema")
        rows = []
        for line in csv.reader(io.StringIO(proc.stdout.decode("utf-8")), delimiter="\t"):
            if len(line) != len(columns):
                raise ValueError(f"Unexpected database output for {table}")
            rows.append(dict(zip(columns, line)))
        result[table] = sorted(rows, key=canonical)
    return result


def normalize_world(world):
    for table, columns in TABLES.items():
        if table not in world or not isinstance(world[table], list):
            raise ValueError(f"Snapshot missing table {table}")
        for row in world[table]:
            if not isinstance(row, dict) or any(c not in row for c in columns):
                raise ValueError(f"Snapshot has incomplete row in {table}")
            for col in columns:
                row[col] = float(row[col]) if col == "Chance" else int(row[col])
                if col == "Chance" and not math.isfinite(row[col]):
                    raise ValueError("Non-finite loot chance")
    return world


def spell_info(item, spells, summons):
    learned, kinds, issues = set(), set(), set()

    def visit(spell_id, stack, is_learned=False):
        if spell_id in stack:
            issues.add(f"spell cycle at {spell_id}")
            return
        if spell_id not in spells:
            issues.add(f"missing spell {spell_id}")
            return
        if is_learned:
            learned.add(spell_id)
        for effect, aura, misc_b, trigger in spells[spell_id]:
            if effect in (6, 35, 65, 119, 128, 143) and aura == 78:
                kinds.add(0)
            if effect == 28:
                if misc_b not in summons:
                    issues.add(f"missing summon properties {misc_b}")
                elif summons[misc_b] == 5:
                    kinds.add(1)
            if effect == 36:
                if trigger:
                    visit(trigger, stack | {spell_id}, True)
                else:
                    issues.add(f"learn effect without target in {spell_id}")
            elif effect in (64, 140, 141) and trigger:
                visit(trigger, stack | {spell_id})

    for i in range(1, 6):
        spell_id = item[f"spellid_{i}"]
        if spell_id > 0 and item[f"spelltrigger_{i}"] in (0, 6):
            visit(spell_id, set(), item[f"spelltrigger_{i}"] == 6)
    return sorted(learned), kinds, issues


def generate(world, spells, summons, review, reviewed_items_only=False):
    creatures = {r["entry"]: r for r in world["creature_template"]}
    items = {r["entry"]: r for r in world["item_template"]}
    if len(creatures) != len(world["creature_template"]) or len(items) != len(world["item_template"]):
        raise ValueError("Duplicate creature or item template ID")
    approved_sources = set(review.get("approved_sources", []))
    approved_paths = set(review.get("approved_paths", []))
    toys = set(review.get("toy_items", []))
    reviewed_items = review.get("reviewed_items", {})
    if not isinstance(reviewed_items, dict):
        raise ValueError("reviewed_items must be an object")
    roots = {c["entry"] for c in creatures.values()
             if c["rank"] == 3 or c["flags_extra"] & 1} | approved_sources
    sources = set(roots)
    diagnostics = set()
    for root in sorted(roots):
        if root not in creatures:
            diagnostics.add(f"missing approved creature {root}")
            continue
        for i in range(1, 4):
            child = creatures[root][f"difficulty_entry_{i}"]
            if child:
                sources.add(child)
                if child not in creatures:
                    diagnostics.add(f"missing difficulty creature {child} of {root}")
    loot = []
    for table in ("creature_loot_template", "reference_loot_template"):
        index = defaultdict(list)
        for row in world[table]:
            index[row["Entry"]].append({k: row[k] for k in NODE_FIELDS})
        for rows in index.values():
            rows.sort(key=canonical)
        loot.append(index)
    ambiguous_nodes = []
    for index in loot:
        counts = Counter((entry, row["Item"]) for entry, nodes in index.items() for row in nodes)
        ambiguous_nodes.append({key for key, count in counts.items() if count > 1})
    conditions = {(r["SourceTypeOrReferenceId"], r["SourceGroup"], r["SourceEntry"])
                  for r in world["conditions"]}
    rows, spell_rows = [], set()

    def walk(creature, entry, ref, path, mode, visited):
        if ref and entry in visited:
            diagnostics.add(f"reference cycle creature {creature} entry {entry}")
            return
        next_visited = visited | {entry} if ref else visited
        template = loot[1 if ref else 0]
        if entry not in template:
            diagnostics.add(f"missing {'reference' if ref else 'creature'} loot {entry} for {creature}")
            return
        for node in template[entry]:
            newpath = path + [node]
            newmode = mode & node["LootMode"]
            if node["Reference"] > 0:
                walk(creature, node["Reference"], True, newpath, newmode, next_visited)
                continue
            if node["Reference"] < 0:
                diagnostics.add(f"negative reference creature {creature} entry {entry} item {node['Item']}")
                continue
            item = items.get(node["Item"])
            if not item:
                diagnostics.add(f"missing item {node['Item']} in loot {entry}")
                continue
            if reviewed_items_only:
                approval = reviewed_items.get(str(item["entry"]))
                if approval is None:
                    continue
                if not isinstance(approval, dict):
                    raise ValueError("Invalid reviewed item")
                fingerprint = hashlib.sha256(canonical(item).encode("ascii")).hexdigest()
                if approval.get("item_hash") != fingerprint:
                    raise ValueError(f"Reviewed item {item['entry']} changed")
                category = approval.get("category")
                learned = approval.get("learned_spells")
                if type(category) is not int or category not in range(6) or not isinstance(learned, list):
                    raise ValueError(f"Invalid reviewed item {item['entry']}")
                direct_learns = {item[f"spellid_{i}"] for i in range(1, 6)
                                 if item[f"spelltrigger_{i}"] == 6 and item[f"spellid_{i}"] > 0}
                if any(type(s) is not int or s not in direct_learns for s in learned):
                    raise ValueError(f"Reviewed learned spells for {item['entry']} do not match item triggers")
                learned = sorted(set(learned))
                categories, issues = {category}, set()
            else:
                learned, categories, issues = spell_info(item, spells, summons)
                if item["class"] in (2, 4) and item["InventoryType"]:
                    if item["Quality"] == 5:
                        categories.add(2)
                    elif item["Quality"] in (3, 4):
                        categories.add(3)
                if item["class"] == 9:
                    categories.add(4)
                if item["entry"] in toys:
                    categories.add(5)
                # Miscellaneous usable items are deliberately only toy candidates.
                if not categories and item["class"] == 15 and any(
                        item[f"spellid_{i}"] > 0 and item[f"spelltrigger_{i}"] == 0
                        for i in range(1, 6)):
                    categories.add(5)
            if not categories:
                for issue in issues:
                    diagnostics.add(f"creature {creature} item {item['entry']}: {issue}")
                continue
            identity = {"creature_entry": creature, "path": newpath}
            digest = hashlib.sha256(canonical(identity).encode("ascii")).hexdigest()
            issues = set(issues)
            if len(categories) != 1:
                issues.add("ambiguous categories")
            if categories.intersection({0, 1, 4}) and not learned:
                issues.add("no learned spell resolved")
            if not newmode:
                issues.add("empty effective loot mode")
            if any((n["Entry"], n["Item"]) in ambiguous_nodes[int(index > 0)]
                   for index, n in enumerate(newpath)):
                issues.add("ambiguous entry and item lookup")
            if creature not in approved_sources:
                issues.add("source not approved")
            if digest not in approved_paths:
                issues.add("path not approved")
            if 5 in categories and item["entry"] not in toys:
                issues.add("toy classification not approved")
            for index, ancestor in enumerate(newpath[:-1]):
                typ = 1 if index == 0 else 10
                if (typ, ancestor["Entry"], ancestor["Item"]) in conditions:
                    issues.add("conditional ancestor unsupported")
                if ancestor["QuestRequired"]:
                    issues.add("quest reference unsupported")
            if any(n["Reference"] and n["MaxCount"] != 1 for n in newpath[:-1]):
                issues.add("repeated reference unsupported")
            if any(n["Chance"] < 0 or n["MinCount"] < 1 or n["MaxCount"] < n["MinCount"]
                   for n in newpath):
                issues.add("unsupported loot row values")
            if any(n["GroupId"] >= 128 or n["Chance"] > 100 or
                   (n["Chance"] == 0 and not n["GroupId"]) for n in newpath):
                issues.add("loot row rejected by core")
            category = min(categories)
            row = {"id": int(digest[:8], 16), "item_entry": item["entry"],
                   "creature_entry": creature, "loot_entry": creatures[creature]["lootid"],
                   "loot_mode": newmode, "category": category, "enabled": int(not issues),
                   "leaf_entry": entry, "leaf_reference": int(ref), "path_hash": digest,
                   "path": newpath, "categories": sorted(categories), "issues": sorted(issues),
                   "learned_spells": learned}
            rows.append(row)
            spell_rows.update((item["entry"], sid) for sid in learned)

    for creature in sorted(sources):
        if creature in creatures and creatures[creature]["lootid"]:
            walk(creature, creatures[creature]["lootid"], False, [], 65535, set())
    rows.sort(key=lambda r: (r["creature_entry"], r["path_hash"]))
    ids = set()
    for row in rows:
        if row["id"] in ids:
            raise ValueError("Catalogue ID collision or duplicate path; resolve input before generation")
        ids.add(row["id"])
    return rows, sorted(spell_rows), sorted(diagnostics)


def emit_sql(rows, spell_rows):
    lines = ["-- Generated deterministically by catalogue.py; apply schema first.",
             "START TRANSACTION;", "DELETE FROM `mod_bygdok_collectibles_path`;",
             "DELETE FROM `mod_bygdok_collectibles_spells`;",
             "DELETE FROM `mod_bygdok_collectibles_catalogue`;"]
    cols = ("id", "item_entry", "creature_entry", "loot_entry", "loot_mode", "category",
            "enabled", "leaf_entry", "leaf_reference", "path_hash")
    for row in rows:
        values = [str(row[c]) if c != "path_hash" else "'" + row[c] + "'" for c in cols]
        lines.append("INSERT INTO `mod_bygdok_collectibles_catalogue` VALUES (" + ",".join(values) + ");")
        for index, node in enumerate(row["path"]):
            values = [str(row["id"]), str(index)] + [str(node[k]) for k in NODE_FIELDS]
            lines.append("INSERT INTO `mod_bygdok_collectibles_path` VALUES (" + ",".join(values) + ");")
    for item, spell in spell_rows:
        lines.append(f"INSERT INTO `mod_bygdok_collectibles_spells` VALUES ({item},{spell});")
    return "\n".join(lines + ["COMMIT;", ""])


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    source = parser.add_mutually_exclusive_group(required=True)
    source.add_argument("--snapshot", help="deterministic world JSON snapshot")
    source.add_argument("--database", help="world database name for mysql client")
    parser.add_argument("--client", default="mysql", help="mysql or mariadb executable")
    parser.add_argument("--defaults-extra-file", help="client credentials file (required with --database)")
    parser.add_argument("--export-snapshot", help="write exported world JSON for reproducibility")
    parser.add_argument("--spell-dbc")
    parser.add_argument("--summon-properties-dbc")
    parser.add_argument("--reviewed-items-only", action="store_true",
                        help="use explicit reviewed item metadata without DBC discovery")
    parser.add_argument("--review", help="review JSON; omitted means nothing is approved")
    parser.add_argument("--report", required=True)
    parser.add_argument("--sql", required=True)
    args = parser.parse_args(argv)
    if args.database and not args.defaults_extra_file:
        parser.error("--database requires --defaults-extra-file")
    if args.reviewed_items_only:
        if not args.review or args.spell_dbc or args.summon_properties_dbc:
            parser.error("--reviewed-items-only requires --review and excludes DBC options")
    elif not args.spell_dbc or not args.summon_properties_dbc:
        parser.error("normal discovery requires both DBC files")
    try:
        world = (json.loads(Path(args.snapshot).read_text(encoding="utf-8")) if args.snapshot else
                 export_world(args.client, args.defaults_extra_file, args.database))
        world = normalize_world(world)
        if args.export_snapshot:
            stable = {k: sorted(v, key=canonical) for k, v in world.items()}
            Path(args.export_snapshot).write_text(json.dumps(stable, indent=2, sort_keys=True) + "\n", encoding="utf-8")
        review = json.loads(Path(args.review).read_text(encoding="utf-8")) if args.review else {}
        if not isinstance(review, dict) or any(not isinstance(review.get(k, []), list)
                                               for k in ("approved_sources", "approved_paths", "toy_items")):
            raise ValueError("Invalid review JSON")
        spells, summons = ({}, {}) if args.reviewed_items_only else load_metadata(
            args.spell_dbc, args.summon_properties_dbc, world)
        rows, spell_rows, diagnostics = generate(world, spells, summons, review, args.reviewed_items_only)
        report = {"version": 1, "candidates": rows, "diagnostics": diagnostics}
        Path(args.report).write_text(json.dumps(report, indent=2, sort_keys=True) + "\n", encoding="utf-8")
        Path(args.sql).write_text(emit_sql(rows, spell_rows), encoding="utf-8")
    except (OSError, ValueError, KeyError, TypeError, json.JSONDecodeError) as exc:
        print(f"catalogue: {exc}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
