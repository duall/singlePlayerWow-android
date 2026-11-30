#!/usr/bin/env python3
"""Build an SBA icon pack from a user's extracted, PNG-converted client icons."""

import argparse
import struct
import zipfile
from pathlib import Path

MAX_DBC_SIZE = 16 * 1024 * 1024
MAX_ICON_SIZE = 512 * 1024
PNG_SIGNATURE = b"\x89PNG\r\n\x1a\n"


def icon_paths(dbc: Path) -> dict[int, str]:
    if not 20 <= dbc.stat().st_size <= MAX_DBC_SIZE:
        raise ValueError("SpellIcon.dbc has an invalid size")
    data = dbc.read_bytes()
    magic, count, fields, row_size, strings_size = struct.unpack_from("<4s4I", data)
    if magic != b"WDBC" or fields < 2 or row_size < fields * 4 or count > 500_000:
        raise ValueError("SpellIcon.dbc has an invalid header")
    strings_start = 20 + count * row_size
    if strings_start + strings_size != len(data):
        raise ValueError("SpellIcon.dbc is truncated")
    result = {}
    for index in range(count):
        icon_id, offset = struct.unpack_from("<II", data, 20 + index * row_size)
        if not icon_id or offset >= strings_size:
            continue
        start = strings_start + offset
        end = data.find(b"\0", start)
        if end < 0:
            raise ValueError("SpellIcon.dbc contains an unterminated path")
        name = data[start:end].decode("utf-8").replace("\\", "/").rsplit("/", 1)[-1]
        if name:
            if icon_id in result:
                raise ValueError(f"Duplicate SpellIcon ID {icon_id}")
            result[icon_id] = Path(name).stem.casefold()
    return result


def build(dbc: Path, images: Path, output: Path) -> tuple[int, int]:
    if not images.is_dir():
        raise ValueError("Icon image directory does not exist")
    paths = icon_paths(dbc)
    files = {}
    for file in images.rglob("*"):
        if file.is_file() and file.suffix.casefold() == ".png":
            name = file.stem.casefold()
            if name in files:
                raise ValueError(f"Ambiguous PNG name: {file.name}")
            files[name] = file
    matches = [(icon_id, files[name]) for icon_id, name in paths.items() if name in files]
    if not matches:
        raise ValueError("No matching PNG icons found")
    if len(matches) > 10_000:
        raise ValueError("More than 10,000 icons matched")
    if output.exists():
        raise ValueError("Output already exists; choose a different output path")
    total = 0
    target = output.open("xb")
    try:
        with target, zipfile.ZipFile(target, "w", zipfile.ZIP_DEFLATED) as archive:
            for icon_id, file in matches:
                if file.stat().st_size > MAX_ICON_SIZE:
                    raise ValueError(f"Invalid or oversized PNG: {file}")
                data = file.read_bytes()
                if len(data) > MAX_ICON_SIZE or not data.startswith(PNG_SIGNATURE):
                    raise ValueError(f"Invalid or oversized PNG: {file}")
                total += len(data)
                if total > 128 * 1024 * 1024:
                    raise ValueError("Uncompressed icon pack exceeds 128 MiB")
                archive.writestr(f"{icon_id}.png", data)
        if output.stat().st_size > 64 * 1024 * 1024:
            raise ValueError("Icon pack exceeds 64 MiB")
    except Exception:
        output.unlink(missing_ok=True)
        raise
    return len(matches), len(paths) - len(matches)


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("dbc", type=Path, help="Client SpellIcon.dbc")
    parser.add_argument("images", type=Path, help="Directory containing extracted, PNG-converted client icons")
    parser.add_argument("output", type=Path, help="New ZIP file to import into the app")
    args = parser.parse_args()
    try:
        matched, missing = build(args.dbc, args.images, args.output)
    except (OSError, UnicodeError, ValueError, zipfile.BadZipFile) as error:
        parser.exit(1, f"Could not create icon pack: {error}\n")
    print(f"Created {args.output}: {matched} icons; {missing} client icon IDs had no matching PNG.")


if __name__ == "__main__":
    main()
