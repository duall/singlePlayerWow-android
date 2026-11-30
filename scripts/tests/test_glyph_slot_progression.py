import os
import importlib.util
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import unittest


ROOT = Path(__file__).resolve().parents[2]
PATCH = ROOT / "patches" / "azerothcore-android" / "0019-glyph-slot-progression.patch"
BOT_FACTORY = ROOT / "modules" / "mod-playerbots" / "src" / "Bot" / "Factory" / "PlayerbotFactory.cpp"
BOT_EQUIP = ROOT / "modules" / "mod-playerbots" / "src" / "Ai" / "Base" / "Actions" / "EquipGlyphsAction.cpp"


class GlyphSlotProgressionTest(unittest.TestCase):
    def test_patched_core_and_bot_thresholds(self):
        core = os.environ.get("GLYPH_TEST_CORE")
        compiler = os.environ.get("CXX", "g++")
        if not core or not shutil.which(compiler):
            self.skipTest("set GLYPH_TEST_CORE and install a C++17 compiler")
        paths = ["src/server/game/Entities/Player/Player.cpp", "src/server/game/Spells/SpellEffects.cpp"]
        with tempfile.TemporaryDirectory() as directory:
            base = Path(directory)
            for path in paths:
                dst = base / path
                dst.parent.mkdir(parents=True, exist_ok=True)
                shutil.copyfile(Path(core) / path, dst)
            reverse = subprocess.run(["git", "apply", "--reverse", "--check", "--ignore-space-change",
                                      str(PATCH)], cwd=base, capture_output=True)
            if reverse.returncode == 0:
                subprocess.run(["git", "apply", "--reverse", "--ignore-space-change", str(PATCH)],
                               cwd=base, check=True)
            subprocess.run(["git", "apply", "--ignore-space-change", str(PATCH)], cwd=base, check=True)
            player = (base / paths[0]).read_text()
            effects = (base / paths[1]).read_text()
            mask = player.split("void Player::InitGlyphsForLevel()", 1)[1]
            mask = mask.split("uint8 level = GetLevel();", 1)[1].split(
                "SetUInt32Value(PLAYER_GLYPHS_ENABLED, value);", 1)[0]
            levels = effects.split("// glyph sockets level requirement", 1)[1]
            levels = levels.split("uint8 minLevel = 0;", 1)[1].split(
                "if (minLevel && unitCaster->GetLevel() < minLevel)", 1)[0]
            bot = BOT_FACTORY.read_text().split("void PlayerbotFactory::InitGlyphs(bool increment)", 1)[1]
            bot = bot.split("uint32 level = bot->GetLevel();", 1)[1].split("uint8 glyphOrder", 1)[0]
            harness = r"""
#include <cassert>
#include <cstdint>
using uint8 = std::uint8_t;
using uint32 = std::uint32_t;
uint32 maskFor(uint8 level) { MASK return value; }
uint8 minLevelFor(uint8 m_glyphIndex) { uint8 minLevel = 0; LEVELS return minLevel; }
uint32 botSlots(uint32 level) { BOT return maxSlot; }
int main() {
    uint8 order[] = {0, 1, 3, 2, 4, 5};
    uint8 minimum[] = {10, 15, 50, 15, 70, 80};
    for (uint8 i = 0; i < 6; ++i) assert(minLevelFor(i) == minimum[i]);
    for (int level = 1; level <= 80; ++level) {
        uint32 mask = maskFor(level);
        uint32 expected = 0;
        for (uint8 i = 0; i < 6; ++i) {
            if (level >= minimum[i]) expected |= (1u << i);
        }
        assert(mask == expected);
        uint32 count = botSlots(level);
        assert(count <= 6);
        uint32 botMask = 0;
        for (uint32 i = 0; i < count; ++i) botMask |= (1u << order[i]);
        assert(botMask == expected);
    }
}
""".replace("MASK", mask).replace("LEVELS", levels).replace("BOT", bot)
            source = base / "test.cpp"
            source.write_text(harness)
            exe = base / "test"
            subprocess.run([compiler, "-std=c++17", "-Wall", "-Wextra", "-Werror",
                            str(source), "-o", str(exe)], check=True)
            subprocess.run([str(exe)], check=True)

    def test_bot_manual_equip_uses_unlocked_mask(self):
        self.assertIn("bot->GetUInt32Value(PLAYER_GLYPHS_ENABLED) & (1u << i)",
                      BOT_EQUIP.read_text())

    def test_bot_selection_rejects_duplicate_glyph_properties(self):
        manual = BOT_EQUIP.read_text()
        factory = BOT_FACTORY.read_text().split("void PlayerbotFactory::InitGlyphs(bool increment)", 1)[1]
        self.assertIn("seenGlyphs.insert(info->prop->Id).second", manual)
        self.assertIn("chosen.insert(glyph);", factory)
        self.assertIn("if (!glyph || chosen.count(glyph))", factory)

    def test_talent_ui_override_is_removed_without_changing_other_files(self):
        module_dir = ROOT / "modules" / "mod-bygdok-glyphs"
        sys.path.insert(0, str(module_dir))
        try:
            spec = importlib.util.spec_from_file_location(
                "glyph_progression_patch", module_dir / "build_glyph_progression_patch.py")
            module = importlib.util.module_from_spec(spec)
            spec.loader.exec_module(module)
            source = b"before\n" + module.OLD + b"\nafter"
            modified = module.old_modified_ui(source)
            self.assertEqual(modified, b"before\n" + module.NEW + b"\nafter")
            files = [("other", b"unchanged"), (module.UI_FILE, modified)]
            self.assertEqual(module.remove_old_ui_override(files, source), [("other", b"unchanged")])
            self.assertEqual(module.remove_old_ui_override([("other", b"unchanged")], source),
                             [("other", b"unchanged")])
            with self.assertRaisesRegex(ValueError, "not the known obsolete version"):
                module.remove_old_ui_override([(module.UI_FILE, b"unrelated override")], source)
            with self.assertRaises(ValueError):
                module.old_modified_ui(b"unexpected source")
            with self.assertRaises(ValueError):
                module.old_modified_ui(module.OLD + module.OLD)
        finally:
            sys.path.remove(str(module_dir))

    def test_addon_sets_level_for_all_stock_glyph_entry_points(self):
        addon = ROOT / "client-addons" / "BygdokGlyphProgression"
        self.assertIn("## Interface: 30300", (addon / "BygdokGlyphProgression.toc").read_text())
        self.assertIn("BygdokGlyphProgression.lua", (addon / "BygdokGlyphProgression.toc").read_text())
        self.assertEqual((addon / "BygdokGlyphProgression.lua").read_text().strip(),
                         "SHOW_INSCRIPTION_LEVEL = 10")

    def test_installed_stock_client_uses_shared_glyph_threshold(self):
        client = os.environ.get("GLYPH_TEST_CLIENT")
        if not client:
            self.skipTest("set GLYPH_TEST_CLIENT to the stock enUS archive directory")
        import mpyq
        locale = Path(client)
        archives = ("patch-enUS-3.MPQ", "patch-enUS-2.MPQ", "patch-enUS.MPQ",
                    "lichking-locale-enUS.MPQ", "expansion-locale-enUS.MPQ", "locale-enUS.MPQ")

        def latest(name):
            for archive_name in archives:
                path = locale / archive_name
                if not path.is_file():
                    continue
                archive = mpyq.MPQArchive(str(path), listfile=False)
                try:
                    data = archive.read_file(name)
                    if data is not None:
                        return data.decode("utf-8")
                finally:
                    archive.file.close()
            self.fail(f"Missing stock client file: {name}")

        constants = latest("Interface\\FrameXML\\Constants.lua")
        parent = latest("Interface\\FrameXML\\UIParent.lua")
        talent = latest("Interface\\AddOns\\Blizzard_TalentUI\\Blizzard_TalentUI.lua")
        self.assertIn("SHOW_INSCRIPTION_LEVEL = 15;", constants)
        self.assertIn("local meetsGlyphLevel = playerLevel >= SHOW_INSCRIPTION_LEVEL;", talent)
        for name in ("ToggleGlyphFrame", "OpenGlyphFrame"):
            body = parent.split(f"function {name}()", 1)[1].split("\nend", 1)[0]
            self.assertIn('UnitLevel("player") < SHOW_INSCRIPTION_LEVEL', body)


if __name__ == "__main__":
    unittest.main()
