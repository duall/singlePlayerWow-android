#!/usr/bin/env python3
"""Add Divine Protector records to an existing shared client patch."""

import argparse
from pathlib import Path

from build_client_patch import Dbc, build_mpq, read_existing_patch
from build_battle_healer_patch import add_visible_heal, string_offset

DESCRIPTION = (
    "While Seal of Righteousness is active, armor and threat generated are increased by 100%, "
    "damage taken is reduced by 20%, "
    "you cannot be critically hit by non-player enemies, and direct melee damage "
    "adds 50% of damage dealt to a 10-second absorption shield, up to 20% of your "
    "maximum health. Auto-attacks and single-target direct melee abilities also deal "
    "30% of their damage as physical damage to up to 2 other enemies within 8 yards "
    "of the target already fighting your party, excluding crowd-controlled enemies. "
    "This damage cannot cleave again. Seal of Righteousness costs no mana. "
    "Divine Storm additionally heals you for 25% of your maximum health once per cast."
)
SHIELD_DESCRIPTION = (
    "Absorbs damage. Direct melee damage while Glyph of the Divine Protector and "
    "Seal of Righteousness are active replenishes the shield, up to 20% of your "
    "maximum health, and refreshes its 10-second duration."
)
SHIELD_TOOLTIP = "Absorbs damage. Maximum capacity: 20% of your maximum health."


def update_shield_text(spells):
    shield = spells.find(900007)
    description = string_offset(spells, SHIELD_DESCRIPTION)
    tooltip = string_offset(spells, SHIELD_TOOLTIP)
    for offset in range(16):
        shield[170 + offset] = description
        shield[187 + offset] = tooltip


def update_files(files, description_only=False):
    names = ("DBFilesClient\\Spell.dbc", "DBFilesClient\\GlyphProperties.dbc", "DBFilesClient\\Item.dbc")
    values = {name.upper(): data for name, data in files}
    try:
        spells, glyphs, items = (Dbc(values[name.upper()], count)
                                  for name, count in zip(names, (234, 4, 8)))
    except KeyError as error:
        raise ValueError(f"Existing patch lacks required DBC: {error}") from error
    add_visible_heal(spells, 900009, "Divine Protector", target=1)
    if description_only:
        if (glyphs.find(60002)[1] != 900005 or spells.find(900006)[110] != 60002 or
                spells.find(900005)[95] != 4 or spells.find(900007)[95] != 69):
            raise ValueError("Unexpected Divine Protector records; cannot update description")
        description = string_offset(spells, DESCRIPTION)
        for spell_id in (900005, 900006):
            row = spells.find(spell_id)
            for offset in range(16):
                row[170 + offset] = description
                row[187 + offset] = description
        update_shield_text(spells)
        return [(name, spells.serialize() if name.upper() == names[0].upper() else data)
                for name, data in files]
    aura = spells.append(900001, 900005)
    application = spells.append(900002, 900006)
    application[110] = 60002
    name = spells.string("Glyph of the Divine Protector")
    description = spells.string(DESCRIPTION)
    for row in (aura, application):
        for offset in range(16):
            row[136 + offset] = name
            row[170 + offset] = description
            row[187 + offset] = description
    shield = spells.append(47753, 900007)
    shield[38:40] = [0, 0]
    shield[40] = 1
    shield[80] = 0
    shield_name = spells.string("Divine Protector Shield")
    for offset in range(16):
        shield[136 + offset] = shield_name
    update_shield_text(spells)
    glyph = glyphs.append(199, 60002)
    glyph[1] = 900005
    items.append(41109, 900005)
    replacements = dict(zip((name.upper() for name in names),
                            (spells.serialize(), glyphs.serialize(), items.serialize())))
    return [(name, replacements.get(name.upper(), data)) for name, data in files]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("existing_patch", type=Path)
    parser.add_argument("output", type=Path, help="New MPQ path; existing files are not overwritten")
    parser.add_argument("--update-description", action="store_true",
                        help="Update an existing Divine Protector glyph without changing other records")
    args = parser.parse_args()
    if args.output.exists():
        parser.error(f"Output already exists: {args.output}")
    files = update_files(read_existing_patch(args.existing_patch), args.update_description)
    files.append(("(listfile)", b"".join(name.encode("ascii") + b"\r\n" for name, _ in files)))
    args.output.parent.mkdir(parents=True, exist_ok=True)
    with args.output.open("xb") as output:
        output.write(build_mpq(files))
    print(f"Created {args.output}")


if __name__ == "__main__":
    main()
