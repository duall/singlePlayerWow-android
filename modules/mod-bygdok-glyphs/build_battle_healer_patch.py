#!/usr/bin/env python3
"""Merge the Battle Healer glyph upgrade into an existing shared patch."""

import argparse
from pathlib import Path

from build_client_patch import Dbc, build_mpq, read_existing_patch

DESCRIPTION = (
    "While Seal of Light is active, all damage dealt is reduced by 50% and all "
    "healing done is increased by 50%. Direct melee damage additionally heals "
    "the lowest-health other party or raid member within 40 yards for 50% of "
    "damage dealt, also benefiting from the healing increase. This replaces "
    "the Seal's normal healing proc. Offensive Paladin spells cost no mana. "
    "Seal of Light costs no mana to activate. Art of War "
    "holds up to 3 charges. Successful Crusader Strikes grant one charge; generating "
    "a charge refreshes the duration. One charge expires every 15 seconds. "
    "Existing Art of War proc conditions otherwise remain unchanged. "
    "Flash of Light or Exorcism consumes one charge. Seal of Wisdom is not modified."
)

def string_offset(spells, text):
    existing = spells.strings.find(b"\0" + text.encode("utf-8") + b"\0")
    return existing + 1 if existing >= 0 else spells.string(text)


def add_visible_heal(spells, spell_id, name, target=21):
    heal = [0] * 234
    heal[0], heal[28], heal[46], heal[68] = spell_id, 1, 1, 0xFFFFFFFF
    heal[71], heal[86], heal[133], heal[225] = 10, target, 1, 2
    heal[216:219] = [1, 1, 1]
    heal_name = string_offset(spells, name)
    for offset in range(16):
        heal[136 + offset] = heal_name
    existing = [row for row in spells.records if row[0] == spell_id]
    if existing:
        if len(existing) != 1 or existing[0] != heal:
            raise ValueError(f"Reserved heal spell {spell_id} conflicts with {name}")
    else:
        spells.records.append(heal)


def update_files(files):
    names = ("DBFilesClient\\Spell.dbc", "DBFilesClient\\GlyphProperties.dbc")
    values = {name.upper(): data for name, data in files}
    try:
        spells = Dbc(values[names[0].upper()], 234)
        glyphs = Dbc(values[names[1].upper()], 4)
    except KeyError as error:
        raise ValueError(f"Existing patch lacks required DBC: {error}") from error
    wisdom, light = glyphs.find(60000), glyphs.find(60001)
    old_application = spells.find(900004)
    if (wisdom[1:3] != [900001, 0] or light[1:3] not in ([900003, 0], [900001, 0])
            or old_application[110] not in (60000, 60001)):
        raise ValueError("Unexpected legacy glyph records; cannot safely merge")
    name = string_offset(spells, "Glyph of the Battle Healer")
    description = string_offset(spells, DESCRIPTION)
    add_visible_heal(spells, 900008, "Battle Healer")
    for spell_id in (900001, 900002, 900004):
        row = spells.find(spell_id)
        for offset in range(16):
            row[136 + offset] = name
            row[170 + offset] = description
            row[187 + offset] = description
    old_application[110] = 60000
    light[1] = 900001
    replacements = {names[0].upper(): spells.serialize(), names[1].upper(): glyphs.serialize()}
    return [(name, replacements.get(name.upper(), data)) for name, data in files]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("existing_patch", type=Path)
    parser.add_argument("output", type=Path, help="New MPQ path; existing files are not overwritten")
    args = parser.parse_args()
    if args.output.exists():
        parser.error(f"Output already exists: {args.output}")
    files = update_files(read_existing_patch(args.existing_patch))
    files.append(("(listfile)", b"".join(name.encode("ascii") + b"\r\n" for name, _ in files)))
    args.output.parent.mkdir(parents=True, exist_ok=True)
    with args.output.open("xb") as output:
        output.write(build_mpq(files))
    print(f"Created {args.output}")


if __name__ == "__main__":
    main()
