#!/usr/bin/env python3
"""Remove the obsolete signed talent UI override from a shared client patch."""

import argparse
from pathlib import Path

import mpyq

from build_client_patch import build_mpq, read_existing_patch

UI_FILE = "Interface\\AddOns\\Blizzard_TalentUI\\Blizzard_TalentUI.lua"
OLD = b"local meetsGlyphLevel = playerLevel >= SHOW_INSCRIPTION_LEVEL;"
NEW = b"local meetsGlyphLevel = playerLevel >= 10;"


def read_latest_ui(locale_dir):
    for filename in ("patch-enUS-3.MPQ", "patch-enUS-2.MPQ", "patch-enUS.MPQ",
                     "lichking-locale-enUS.MPQ", "expansion-locale-enUS.MPQ", "locale-enUS.MPQ"):
        path = locale_dir / filename
        if not path.is_file():
            continue
        archive = mpyq.MPQArchive(str(path), listfile=False)
        try:
            data = archive.read_file(UI_FILE)
            if data is not None:
                return data
        finally:
            archive.file.close()
    raise FileNotFoundError(f"{UI_FILE} not found in stock enUS archives in {locale_dir}")


def old_modified_ui(data):
    if data.count(OLD) != 1:
        raise ValueError("Unexpected talent UI glyph-level check; refusing to alter it")
    return data.replace(OLD, NEW, 1)


def remove_old_ui_override(files, stock_ui):
    expected = old_modified_ui(stock_ui)
    result = []
    for name, data in files:
        if name.upper() != UI_FILE.upper():
            result.append((name, data))
        elif data != expected:
            raise ValueError("Talent UI override is not the known obsolete version; merge manually")
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("locale_dir", type=Path, help="Stock 3.3.5a client Data\\enUS directory")
    parser.add_argument("existing_patch", type=Path, help="Existing shared client MPQ")
    parser.add_argument("output", type=Path, help="New MPQ path; existing files are not overwritten")
    args = parser.parse_args()
    if args.output.exists():
        parser.error(f"Output already exists: {args.output}")
    files = remove_old_ui_override(read_existing_patch(args.existing_patch),
                                   read_latest_ui(args.locale_dir))
    files.append(("(listfile)", b"".join(name.encode("ascii") + b"\r\n" for name, _ in files)))
    args.output.parent.mkdir(parents=True, exist_ok=True)
    with args.output.open("xb") as output:
        output.write(build_mpq(files))
    print(f"Created {args.output}")


if __name__ == "__main__":
    main()
