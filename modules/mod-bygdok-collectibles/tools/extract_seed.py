#!/usr/bin/env python3
"""Extract the two reviewed seed paths from pinned AzerothCore base SQL dumps."""

import argparse
import csv
import json
import re
from pathlib import Path

import catalogue


def extract(directory):
    result = {table: [] for table in catalogue.TABLES}
    selections = {
        "creature_template": lambda r: r["entry"] in (10440, 26693, 30807),
        "item_template": lambda r: r["entry"] in (13335, 44151),
        "creature_loot_template": lambda r: (r["Entry"], r["Item"]) in
            ((10440, 13335), (30807, 44151)),
        "conditions": lambda r: r["SourceTypeOrReferenceId"] in (1, 10) and
            r["SourceGroup"] in (10440, 30807),
    }
    for table, select in selections.items():
        columns = []
        with (directory / (table + ".sql")).open(encoding="utf-8") as file:
            for line in file:
                match = re.match(r"\s*`([^`]+)`\s+", line)
                if match:
                    columns.append(match.group(1))
                if not line.startswith("("):
                    continue
                values = next(csv.reader([line[1:].rstrip("\r\n,;")[:-1]],
                                         quotechar="'", escapechar="\\"))
                if len(values) != len(columns):
                    raise ValueError(f"{table}: SQL dump row has unexpected column count")
                source = dict(zip(columns, values))
                row = {key: float(source[key]) if key == "Chance" else int(source[key])
                       for key in catalogue.TABLES[table]}
                if select(row):
                    result[table].append(row)
    if len(result["creature_template"]) != 3 or len(result["item_template"]) != 2 or \
            len(result["creature_loot_template"]) != 2:
        raise ValueError("Pinned seed rows missing or duplicated")
    return {key: sorted(rows, key=catalogue.canonical) for key, rows in result.items()}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--world-sql", required=True, help="directory containing db_world SQL dumps")
    parser.add_argument("--snapshot", required=True)
    args = parser.parse_args()
    snapshot = extract(Path(args.world_sql))
    Path(args.snapshot).write_text(json.dumps(snapshot, sort_keys=True, indent=2) + "\n", encoding="utf-8")


if __name__ == "__main__":
    main()
