import importlib.util
import os
from pathlib import Path
import shutil
import struct
import subprocess
import sys
import tempfile
import unittest


ROOT = Path(__file__).resolve().parents[2]
MODULE = ROOT / "modules" / "mod-bygdok-glyphs"
PATCH = ROOT / "patches" / "azerothcore-android" / "0020-paladin-seal-levels.patch"


class SealLevelTest(unittest.TestCase):
    def test_client_dbc_changes_only_the_two_seal_levels(self):
        sys.path.insert(0, str(MODULE))
        try:
            spec = importlib.util.spec_from_file_location("seal_patch", MODULE / "build_seal_level_patch.py")
            module = importlib.util.module_from_spec(spec)
            spec.loader.exec_module(module)
            rows = []
            for spell, level in ((20165, 30), (20166, 38), (20154, 1)):
                row = [0] * 234
                row[0], row[38], row[39] = spell, level, level
                rows.append(row)
            data = (struct.pack("<4s4I", b"WDBC", len(rows), 234, 936, 1) +
                    b"".join(struct.pack("<234I", *row) for row in rows) + b"\0")
            changed = module.update_spell_levels(data)
            decoded = module.Dbc(changed, 234)
            for source, level in zip(rows, (10, 14, 1)):
                expected = source.copy()
                expected[38:40] = [level, level]
                self.assertEqual(decoded.find(source[0]), expected)
            self.assertEqual(module.update_spell_levels(changed), changed)
            rows[0][38] = 9
            bad = (struct.pack("<4s4I", b"WDBC", len(rows), 234, 936, 1) +
                   b"".join(struct.pack("<234I", *row) for row in rows) + b"\0")
            with self.assertRaisesRegex(ValueError, "Unexpected"):
                module.update_spell_levels(bad)
        finally:
            sys.path.remove(str(MODULE))

    def test_pinned_server_patch(self):
        core = os.environ.get("GLYPH_TEST_CORE")
        compiler = os.environ.get("CXX", "g++")
        if not core or not shutil.which(compiler):
            self.skipTest("set GLYPH_TEST_CORE and install a C++17 compiler")
        relative = "src/server/game/Spells/SpellInfo.cpp"
        with tempfile.TemporaryDirectory() as directory:
            base = Path(directory)
            dest = base / relative
            dest.parent.mkdir(parents=True)
            shutil.copyfile(Path(core) / relative, dest)
            reverse = subprocess.run(["git", "apply", "--reverse", "--check", "--ignore-space-change",
                                      str(PATCH)], cwd=base, capture_output=True)
            if reverse.returncode == 0:
                subprocess.run(["git", "apply", "--reverse", "--ignore-space-change", str(PATCH)],
                               cwd=base, check=True)
            subprocess.run(["git", "apply", "--ignore-space-change", str(PATCH)], cwd=base, check=True)
            code = dest.read_text()
            changes = code.split("SpellLevel = spellEntry->SpellLevel;", 1)[1].split(
                "DurationEntry = spellEntry->DurationIndex", 1)[0]
            harness = r"""
#include <cassert>
struct Entry { unsigned BaseLevel, SpellLevel; };
struct Spell {
    unsigned Id, BaseLevel, SpellLevel;
    Spell(unsigned id, Entry const* spellEntry) : Id(id) {
        BaseLevel = spellEntry->BaseLevel;
        SpellLevel = spellEntry->SpellLevel;
        CHANGES
    }
};
int main() {
    Entry original{30, 30};
    for (unsigned id = 1; id <= 22000; ++id) {
        Spell spell(id, &original);
        unsigned expected = id == 20165 ? 10 : id == 20166 ? 14 : 30;
        assert(spell.BaseLevel == expected && spell.SpellLevel == expected);
    }
}
""".replace("CHANGES", changes)
            source = base / "test.cpp"
            source.write_text(harness)
            exe = base / "test"
            subprocess.run([compiler, "-std=c++17", "-Wall", "-Wextra", "-Werror",
                            str(source), "-o", str(exe)], check=True)
            subprocess.run([str(exe)], check=True)


if __name__ == "__main__":
    unittest.main()
