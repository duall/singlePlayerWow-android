#!/usr/bin/env python3
"""Build a client-only MPQ using data extracted from the user's 3.3.5a client."""

import argparse
import struct
import zlib
from pathlib import Path

import mpyq

GLYPH_ID = 60000
AURA_ID = 900001
APPLY_ID = 900002
DESCRIPTION = (
    "This legacy glyph is upgraded to Glyph of the Battle Healer by the shared-patch "
    "upgrade. Seal of Wisdom is no longer modified."
)


class Dbc:
    def __init__(self, data, fields):
        if len(data) < 20:
            raise ValueError("Truncated DBC header")
        magic, count, field_count, record_size, strings_size = struct.unpack_from("<4s4I", data)
        if (magic != b"WDBC" or field_count != fields or record_size != fields * 4 or
                len(data) != 20 + count * record_size + strings_size):
            raise ValueError("Unexpected DBC format or size")
        self.fields = fields
        self.records = [list(struct.unpack_from(f"<{fields}I", data, 20 + i * record_size))
                        for i in range(count)]
        self.strings = bytearray(data[20 + count * record_size:])

    def find(self, record_id):
        records = [row for row in self.records if row[0] == record_id]
        if len(records) != 1:
            raise ValueError(f"Expected one DBC record for {record_id}, found {len(records)}")
        return records[0]

    def append(self, source_id, new_id):
        if any(row[0] == new_id for row in self.records):
            raise ValueError(f"DBC ID {new_id} is already in use")
        row = self.find(source_id).copy()
        row[0] = new_id
        self.records.append(row)
        return row

    def string(self, value):
        offset = len(self.strings)
        self.strings.extend(value.encode("utf-8") + b"\0")
        return offset

    def serialize(self):
        return (struct.pack("<4s4I", b"WDBC", len(self.records), self.fields,
                            self.fields * 4, len(self.strings)) +
                b"".join(struct.pack(f"<{self.fields}I", *row) for row in self.records) +
                self.strings)


def build_records(spell_data, glyph_data, item_data, existing_wisdom=False):
    spells = Dbc(spell_data, 234)
    glyphs = Dbc(glyph_data, 4)
    items = Dbc(item_data, 8)
    original = glyphs.find(199)
    if original[1:3] != [54940, 0]:
        raise ValueError("Unexpected stock Paladin glyph template")
    if items.find(41109) != [41109, 16, 2, 0, 4, 58832, 0, 0]:
        raise ValueError("Unexpected stock Paladin glyph item template")
    if (spells.find(55124)[71] != 74 or spells.find(55124)[110] != 199 or
            spells.find(54940)[71] != 6 or spells.find(54940)[95] != 107):
        raise ValueError("Unexpected stock Paladin glyph spell templates")

    definitions = [
        (GLYPH_ID, AURA_ID, APPLY_ID, "Glyph of Wisdom", DESCRIPTION),
        (60001, 900003, 900004, "Glyph of Light",
         "While Seal of Light is active, direct melee damage heals the lowest-health "
         "other party or raid member within 40 yards for 50% of the damage dealt."),
    ]
    if existing_wisdom:
        if (glyphs.find(GLYPH_ID)[1:3] != [AURA_ID, 0] or
                spells.find(APPLY_ID)[110] != GLYPH_ID or
                spells.find(AURA_ID)[95] != 4 or
                items.find(AURA_ID) != [AURA_ID, 16, 2, 0, 4, 58832, 0, 0]):
            raise ValueError("Existing Glyph of Wisdom records do not match")
        definitions = definitions[1:]
    for glyph_id, aura_id, apply_id, name_text, description_text in definitions:
        aura = spells.append(54940, aura_id)
        aura[34], aura[35] = 20, 100
        aura[80], aura[81], aura[95], aura[110] = 0, 0, 4, 0
        aura[122:131] = [0] * 9
        application = spells.append(55124, apply_id)
        application[110] = glyph_id
        name = spells.string(name_text)
        description = spells.string(description_text)
        for row in (aura, application):
            for offset in range(16):
                row[136 + offset] = name
                row[170 + offset] = description
                row[187 + offset] = description
        glyph = glyphs.append(199, glyph_id)
        glyph[1] = aura_id
        items.append(41109, aura_id)
    return spells.serialize(), glyphs.serialize(), items.serialize()


def read_client_file(locale_dir, name):
    archives = ("patch-enUS-3.MPQ", "patch-enUS-2.MPQ", "patch-enUS.MPQ",
                "lichking-locale-enUS.MPQ", "expansion-locale-enUS.MPQ", "locale-enUS.MPQ")
    for filename in archives:
        path = locale_dir / filename
        if not path.is_file():
            continue
        archive = mpyq.MPQArchive(str(path), listfile=False)
        try:
            data = archive.read_file("DBFilesClient\\" + name)
            if data is not None:
                return data
        finally:
            archive.file.close()
    raise FileNotFoundError(f"{name} not found in the stock enUS archives in {locale_dir}")


def encrypt_table(data, key):
    seed = 0xEEEEEEEE
    result = bytearray()
    for (value,) in struct.iter_unpack("<I", data):
        seed = (seed + mpyq.MPQArchive.encryption_table[0x400 + (key & 0xFF)]) & 0xFFFFFFFF
        result.extend(struct.pack("<I", value ^ ((key + seed) & 0xFFFFFFFF)))
        key = (((~key << 21) + 0x11111111) | (key >> 11)) & 0xFFFFFFFF
        seed = (value + seed + (seed << 5) + 3) & 0xFFFFFFFF
    return bytes(result)


def build_mpq(files):
    # MPQ version 1, single-unit zlib blocks and an encrypted hash/block table.
    hasher = object.__new__(mpyq.MPQArchive)
    hash_count = 8
    while hash_count < len(files) * 2:
        hash_count *= 2
    names = [name.upper() for name, _ in files]
    if len(files) > hash_count or len(set(names)) != len(names):
        raise ValueError("Too many MPQ files or duplicate filenames")
    hash_entries = [b"\xff" * 16 for _ in range(hash_count)]
    blocks = []
    contents = bytearray()
    for filename, data in files:
        compressed = b"\x02" + zlib.compress(data, 9)
        flags = mpyq.MPQ_FILE_EXISTS | mpyq.MPQ_FILE_SINGLE_UNIT
        if len(compressed) < len(data):
            stored = compressed
            flags |= mpyq.MPQ_FILE_COMPRESS
        else:
            stored = data
        blocks.append(struct.pack("<4I", 32 + len(contents), len(stored), len(data), flags))
        contents.extend(stored)
        slot = hasher._hash(filename, "TABLE_OFFSET") % hash_count
        while hash_entries[slot] != b"\xff" * 16:
            slot = (slot + 1) % hash_count
        hash_entries[slot] = struct.pack("<IIHHI", hasher._hash(filename, "HASH_A"),
                                         hasher._hash(filename, "HASH_B"), 0, 0,
                                         len(blocks) - 1)
    hash_table = encrypt_table(b"".join(hash_entries), hasher._hash("(hash table)", "TABLE"))
    block_table = encrypt_table(b"".join(blocks), hasher._hash("(block table)", "TABLE"))
    hash_offset = 32 + len(contents)
    block_offset = hash_offset + len(hash_table)
    size = block_offset + len(block_table)
    header = struct.pack("<4sIIHHIIII", b"MPQ\x1a", 32, size, 0, 3,
                         hash_offset, block_offset, hash_count, len(blocks))
    return header + contents + hash_table + block_table


def read_existing_patch(path):
    archive = mpyq.MPQArchive(str(path), listfile=False)
    try:
        listfile = archive.read_file("(listfile)")
        if not listfile:
            raise ValueError("Patch has no readable listfile; cannot safely merge")
        names = [name.decode("ascii") for name in listfile.splitlines()]
        names.append("(listfile)")
        expected = {(archive._hash(name, "HASH_A"), archive._hash(name, "HASH_B"))
                    for name in names}
        entries = [entry for entry in archive.hash_table if entry.block_table_index < 0xFFFFFFFE]
        if (len(expected) != len(names) or len(entries) != len(names) or
                {(entry.hash_a, entry.hash_b) for entry in entries} != expected or
                len({entry.block_table_index for entry in entries}) != len(entries) or
                any(entry.locale or entry.platform or
                    (entry.hash_a, entry.hash_b) not in expected for entry in entries)):
            raise ValueError("Patch has unlisted, duplicate, or locale-specific entries; cannot safely merge")
        files = [(name, archive.read_file(name)) for name in names if name != "(listfile)"]
        if any(data is None for _, data in files):
            raise ValueError("Could not read every existing patch entry")
        return files
    finally:
        archive.file.close()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("locale_dir", type=Path,
                        help="3.3.5a client Data\\enUS directory, or existing shared MPQ to merge")
    parser.add_argument("output", type=Path, help="New MPQ path; existing files are not overwritten")
    args = parser.parse_args()
    if args.output.exists():
        parser.error(f"Output already exists: {args.output}")
    names = ["DBFilesClient\\Spell.dbc", "DBFilesClient\\GlyphProperties.dbc", "DBFilesClient\\Item.dbc"]
    if args.locale_dir.is_file():
        files = read_existing_patch(args.locale_dir)
        by_name = {name.upper(): data for name, data in files}
        try:
            spell, glyph, item = build_records(*(by_name[name.upper()] for name in names), existing_wisdom=True)
        except KeyError as error:
            raise ValueError(f"Existing patch lacks required DBC: {error}") from error
        replacements = dict(zip((name.upper() for name in names), (spell, glyph, item)))
        files = [(name, replacements.get(name.upper(), data)) for name, data in files]
    else:
        spell, glyph, item = build_records(*(read_client_file(args.locale_dir, name.split("\\")[-1])
                                            for name in names))
        files = list(zip(names, (spell, glyph, item)))
    files.append(("(listfile)", b"".join(name.encode("ascii") + b"\r\n" for name, _ in files)))
    data = build_mpq(files)
    args.output.parent.mkdir(parents=True, exist_ok=True)
    with args.output.open("xb") as output:
        output.write(data)
    print(f"Created {args.output}")


if __name__ == "__main__":
    main()
