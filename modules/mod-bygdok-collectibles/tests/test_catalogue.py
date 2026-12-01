import importlib.util
import json
import struct
import unittest
from pathlib import Path
from unittest import mock


MODULE = Path(__file__).resolve().parents[1]
spec = importlib.util.spec_from_file_location("catalogue", MODULE / "tools" / "catalogue.py")
catalogue = importlib.util.module_from_spec(spec)
spec.loader.exec_module(catalogue)


def creature(entry=10, loot=100, **kw):
    row = dict(entry=entry, lootid=loot, rank=3, flags_extra=0,
               difficulty_entry_1=0, difficulty_entry_2=0, difficulty_entry_3=0)
    row.update(kw)
    return row


def item(entry=13335, cls=15, quality=1, inventory=0, spell=1000):
    row = dict(entry=entry, **{"class": cls}, subclass=0, Quality=quality, InventoryType=inventory)
    row.update({f"spellid_{i}": spell if i == 1 else 0 for i in range(1, 6)})
    row.update({f"spelltrigger_{i}": 0 for i in range(1, 6)})
    return row


def node(entry, item_id, reference=0, mode=3, group=0, quest=0, maximum=1):
    return dict(Entry=entry, Item=item_id, Reference=reference, Chance=10.0,
                QuestRequired=quest, LootMode=mode, GroupId=group, MinCount=1, MaxCount=maximum)


def world():
    result = {key: [] for key in catalogue.TABLES}
    result["creature_template"] = [creature()]
    result["item_template"] = [item()]
    result["creature_loot_template"] = [node(100, 1, 200)]
    result["reference_loot_template"] = [node(200, 13335, mode=1)]
    return result


SPELLS = {1000: [(36, 0, 0, 2000)], 2000: [(6, 78, 0, 0)]}


def dbc(fields, records):
    return (struct.pack("<4s4I", b"WDBC", len(records), fields, fields * 4, 1) +
            b"".join(struct.pack(f"<{fields}I", *r) for r in records) + b"\0")


class CatalogueTests(unittest.TestCase):
    def test_review_and_reference_identity_and_conditions(self):
        data = world()
        rows, spells, errors = catalogue.generate(data, SPELLS, {}, {})
        self.assertEqual(errors, [])
        row = rows[0]
        self.assertEqual((row["category"], row["loot_entry"], row["loot_mode"],
                          row["leaf_entry"], row["leaf_reference"]), (0, 100, 1, 200, 1))
        self.assertEqual(row["enabled"], 0)
        self.assertEqual(spells, [(13335, 2000)])
        review = {"approved_sources": [10], "approved_paths": [row["path_hash"]]}
        approved = catalogue.generate(data, SPELLS, {}, review)[0][0]
        self.assertEqual(approved["enabled"], 1)
        data["conditions"] = [dict(SourceTypeOrReferenceId=1, SourceGroup=100,
                                   SourceEntry=1, SourceId=0)]
        conditional = catalogue.generate(data, SPELLS, {}, review)[0][0]
        self.assertEqual(conditional["enabled"], 0)
        self.assertIn("conditional ancestor unsupported", conditional["issues"])
        data["conditions"][0].update(SourceTypeOrReferenceId=10, SourceGroup=200, SourceEntry=13335)
        self.assertEqual(catalogue.generate(data, SPELLS, {}, review)[0][0]["enabled"], 1)

    def test_difficulty_shared_loot_and_boss_overrides(self):
        data = world()
        data["creature_template"] = [
            creature(difficulty_entry_1=11), creature(11, rank=0),
            creature(12, rank=0, flags_extra=1), creature(13, rank=0)]
        rows = catalogue.generate(data, SPELLS, {}, {"approved_sources": [13]})[0]
        self.assertEqual({r["creature_entry"] for r in rows}, {10, 11, 12, 13})
        self.assertEqual(len({r["path_hash"] for r in rows}), 4)

    def test_cycles_masks_groups_and_ambiguous_lookup(self):
        data = world()
        data["reference_loot_template"].append(node(200, 2, 200))
        rows, _, errors = catalogue.generate(data, SPELLS, {}, {})
        self.assertTrue(any("reference cycle" in e for e in errors))
        self.assertEqual(len(rows), 1)
        data["creature_loot_template"][0].update(LootMode=2, GroupId=1, QuestRequired=1)
        data["creature_loot_template"].append(node(100, 1, 200, mode=2, group=2))
        rows = catalogue.generate(data, SPELLS, {}, {})[0]
        self.assertEqual(len(rows), 2)
        for row in rows:
            self.assertIn("empty effective loot mode", row["issues"])
            self.assertIn("ambiguous entry and item lookup", row["issues"])
        self.assertIn("quest reference unsupported", rows[0]["issues"] + rows[1]["issues"])

    def test_grouped_reference_processes_all_child_groups(self):
        data = world()
        data["creature_loot_template"][0]["GroupId"] = 1
        data["reference_loot_template"] = [
            node(200, 13335, group=2),
            node(200, 13336, group=1),
            node(200, 13337, group=0),
        ]
        data["item_template"] = [item(n) for n in (13335, 13336, 13337)]
        initial = catalogue.generate(data, SPELLS, {}, {})[0]
        self.assertEqual({row["item_entry"] for row in initial}, {13335, 13336, 13337})
        review = {"approved_sources": [10], "approved_paths": [r["path_hash"] for r in initial]}
        rows = catalogue.generate(data, SPELLS, {}, review)[0]
        self.assertTrue(all(r["enabled"] for r in rows))
        self.assertEqual({r["path"][1]["GroupId"] for r in rows}, {0, 1, 2})

    def test_pet_summon_toy_recipe_and_equip(self):
        pets = {1000: [(36, 0, 0, 2000)], 2000: [(28, 0, 42, 0)]}
        data = world()
        row = catalogue.generate(data, pets, {42: 5}, {})[0][0]
        self.assertEqual(row["category"], 1)
        self.assertIn("missing summon properties 42",
                      catalogue.generate(data, pets, {}, {})[0][0]["issues"])
        data["item_template"] = [item(cls=9)]
        row = catalogue.generate(data, SPELLS, {}, {})[0][0]
        self.assertIn("ambiguous categories", row["issues"])
        data["item_template"] = [item(cls=2, quality=5, inventory=13, spell=0)]
        self.assertEqual(catalogue.generate(data, {}, {}, {})[0][0]["category"], 2)
        data["item_template"] = [item(cls=4, quality=4, inventory=1, spell=0)]
        self.assertEqual(catalogue.generate(data, {}, {}, {})[0][0]["category"], 3)
        data["item_template"] = [item()]
        toy_spells = {1000: [(0, 0, 0, 0)]}
        row = catalogue.generate(data, toy_spells, {}, {})[0][0]
        self.assertEqual(row["category"], 5)
        review = {"approved_sources": [10], "approved_paths": [row["path_hash"]],
                  "toy_items": [13335]}
        self.assertEqual(catalogue.generate(data, toy_spells, {}, review)[0][0]["enabled"], 1)

    def test_dbc_offsets_overrides_and_validation(self):
        spell = [0] * 234
        spell[0], spell[71], spell[95], spell[113], spell[116] = 1000, 36, 0, 42, 2000
        summon = [42, 0, 0, 5, 0, 0]
        data = world()
        override = {"ID": 1000}
        for field in ("Effect", "EffectApplyAuraName", "EffectMiscValueB", "EffectTriggerSpell"):
            for i in range(1, 4):
                override[f"{field}_{i}"] = 0
        override["Effect_1"] = 28
        override["EffectMiscValueB_1"] = 42
        data["spell_dbc"] = [override]
        with mock.patch.object(Path, "read_bytes", side_effect=[dbc(234, [spell]), dbc(6, [summon])]):
            spells, summons = catalogue.load_metadata("Spell.dbc", "SummonProperties.dbc", data)
        self.assertEqual(spells[1000][0], (28, 0, 42, 0))
        self.assertEqual(summons[42], 5)
        with mock.patch.object(Path, "read_bytes", return_value=dbc(6, [summon])[:-1]):
            with self.assertRaises(ValueError):
                catalogue.read_dbc("broken", 6)

    def test_deterministic_sql_and_secret_safe_client(self):
        data = world()
        rows, spells, _ = catalogue.generate(data, SPELLS, {}, {})
        sql = catalogue.emit_sql(rows, spells)
        data["reference_loot_template"].reverse()
        self.assertEqual(sql, catalogue.emit_sql(*catalogue.generate(data, SPELLS, {}, {})[:2]))
        self.assertIn("INSERT INTO `mod_bygdok_collectibles_path`", sql)
        self.assertIn("INSERT INTO `mod_bygdok_collectibles_spells` VALUES (13335,2000)", sql)
        completed = mock.Mock(returncode=1, stderr=b"secret", stdout=b"")
        with mock.patch.object(catalogue.subprocess, "run", return_value=completed) as run:
            with self.assertRaises(ValueError) as error:
                catalogue.export_world("mysql", "credentials.cnf", "world")
        self.assertNotIn("secret", str(error.exception))
        self.assertEqual(run.call_args.args[0][1], "--defaults-extra-file=credentials.cnf")

    def test_snapshot_normalization_and_missing_learned_spell(self):
        data = json.loads(json.dumps(world()))
        data["creature_loot_template"][0]["LootMode"] = "3"
        catalogue.normalize_world(data)
        self.assertEqual(data["creature_loot_template"][0]["LootMode"], 3)
        incomplete = {1000: [(36, 0, 0, 9999)]}
        rows, _, diagnostics = catalogue.generate(data, incomplete, {}, {})
        self.assertEqual(rows[0]["category"], 5)
        self.assertIn("missing spell 9999", rows[0]["issues"])
        self.assertEqual(diagnostics, [])

    def test_snapshot_cli_writes_reviewed_sql(self):
        data = world()
        spell1, spell2 = [0] * 234, [0] * 234
        spell1[0], spell1[71], spell1[116] = 1000, 36, 2000
        spell2[0], spell2[71], spell2[95] = 2000, 6, 78
        buffers = {"world.json": json.dumps(data)}
        binaries = {"Spell.dbc": dbc(234, [spell1, spell2]),
                    "SummonProperties.dbc": dbc(6, [[42, 0, 0, 5, 0, 0]])}

        def read_text(path, **kwargs):
            return buffers[str(path)]

        def write_text(path, content, **kwargs):
            buffers[str(path)] = content

        args = ["--snapshot", "world.json", "--spell-dbc", "Spell.dbc",
                "--summon-properties-dbc", "SummonProperties.dbc",
                "--report", "report.json", "--sql", "out.sql"]
        with mock.patch.object(Path, "read_text", read_text), \
             mock.patch.object(Path, "write_text", write_text), \
             mock.patch.object(Path, "read_bytes", lambda p: binaries[str(p)]):
            self.assertEqual(catalogue.main(args), 0)
            candidate = json.loads(buffers["report.json"])["candidates"][0]
            self.assertEqual(candidate["enabled"], 0)
            buffers["review.json"] = json.dumps({"approved_sources": [10],
                                                "approved_paths": [candidate["path_hash"]]})
            self.assertEqual(catalogue.main(args + ["--review", "review.json"]), 0)
            self.assertEqual(json.loads(buffers["report.json"])["candidates"][0]["enabled"], 1)
            self.assertIn(f"{candidate['id']},13335,10,100,1,0,1,200,1", buffers["out.sql"])

    def test_direct_item_learn_trigger(self):
        data = world()
        data["item_template"][0]["spelltrigger_1"] = 6
        rows, spells, _ = catalogue.generate(data, {1000: [(6, 78, 0, 0)]}, {}, {})
        self.assertEqual(rows[0]["category"], 0)
        self.assertEqual(spells, [(13335, 1000)])

    def test_reviewed_seed_is_reproducible_and_gated(self):
        data = json.loads((MODULE / "tools" / "seed_snapshot.json").read_text(encoding="utf-8"))
        review = json.loads((MODULE / "tools" / "seed_review.json").read_text(encoding="utf-8"))
        rows, spells, diagnostics = catalogue.generate(data, {}, {}, review, True)
        self.assertEqual(diagnostics, [])
        self.assertEqual([(r["item_entry"], r["creature_entry"], r["enabled"]) for r in rows],
                         [(13335, 10440, 1), (44151, 30807, 1)])
        self.assertEqual(spells, [(13335, 17481), (44151, 59996)])
        self.assertEqual(catalogue.emit_sql(rows, spells),
                         (MODULE / "data" / "sql" / "db-world" / "base" /
                          "z_bygdok_collectibles_catalogue.sql").read_text(encoding="utf-8"))
        data["creature_loot_template"][0]["Chance"] = 2.0
        self.assertEqual(catalogue.generate(data, {}, {}, review, True)[0][0]["enabled"], 0)
        data["item_template"][0]["spellid_2"] = 123
        with self.assertRaisesRegex(ValueError, "Reviewed item 13335 changed"):
            catalogue.generate(data, {}, {}, review, True)

    def test_reviewed_override_cannot_invent_learned_spell(self):
        data = world()
        fingerprint = catalogue.hashlib.sha256(catalogue.canonical(data["item_template"][0]).encode("ascii")).hexdigest()
        review = {"reviewed_items": {"13335": {"category": 0, "item_hash": fingerprint,
                                               "learned_spells": [999]}}}
        with self.assertRaisesRegex(ValueError, "do not match item triggers"):
            catalogue.generate(data, {}, {}, review, True)


if __name__ == "__main__":
    unittest.main()
