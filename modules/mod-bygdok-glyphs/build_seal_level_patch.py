#!/usr/bin/env python3
"""Merge Paladin seal level requirements into an existing client patch."""

import argparse
from pathlib import Path

from build_client_patch import Dbc, build_mpq, read_existing_patch

SPELL_DBC = "DBFilesClient\\Spell.dbc"


def update_spell_levels(data):
    dbc = Dbc(data, 234)
    for spell_id, old, new in ((20165, 30, 10), (20166, 38, 14)):
        row = dbc.find(spell_id)
        if row[38:40] not in ([old, old], [new, new]):
            raise ValueError(f"Unexpected base or spell level for seal {spell_id}: {row[38:40]}")
        row[38:40] = [new, new]
    return dbc.serialize()


def update_files(files):
    matches = [index for index, (name, _) in enumerate(files) if name.upper() == SPELL_DBC.upper()]
    if len(matches) != 1:
        raise ValueError("Shared patch must contain exactly one Spell.dbc")
    index = matches[0]
    name, data = files[index]
    result = list(files)
    result[index] = (name, update_spell_levels(data))
    return result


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
