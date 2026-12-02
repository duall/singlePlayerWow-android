import os
import json
import shlex
import sqlite3
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path


ROOT = Path(__file__).resolve().parents[2]
MODULE = ROOT / "modules" / "mod-bygdok-collectibles"
PATCH = ROOT / "patches" / "azerothcore-android" / "0034-item-loot-eligibility.patch"


def core_source():
    explicit = os.environ.get("AC_CORE_SRC")
    if explicit:
        return Path(explicit)
    caches = list((Path.home() / ".cache" / "bygdok-eternal").glob("*/*/azerothcore"))
    return caches[0] if caches else None


class CollectiblesTest(unittest.TestCase):
    def test_account_schema_is_additive_idempotent_and_independent_of_characters(self):
        sql = (MODULE / "data" / "sql" / "db-characters" / "base"
               / "bygdok_collectibles_account.sql").read_text()
        sql = sql.replace("ENGINE=InnoDB DEFAULT CHARSET=utf8mb4", "")
        database = sqlite3.connect(":memory:")
        self.addCleanup(database.close)
        database.executescript(sql)
        database.execute("INSERT INTO mod_bygdok_collectibles_account (account_id, spell_id, learned) VALUES (1, 100, 1)")
        database.execute("INSERT INTO mod_bygdok_collectibles_spell_origins VALUES (9, 100, 2)")
        database.executescript(sql)
        with self.assertRaises(sqlite3.IntegrityError):
            database.execute("INSERT INTO mod_bygdok_collectibles_account (account_id, spell_id) VALUES (1, 100)")
        database.execute("DELETE FROM mod_bygdok_collectibles_spell_origins WHERE guid = 9")
        self.assertEqual(database.execute(
            "SELECT account_id, spell_id, learned FROM mod_bygdok_collectibles_account"
        ).fetchall(), [(1, 100, 1)])
        self.assertIsNotNone(database.execute(
            "SELECT acquired_at FROM mod_bygdok_collectibles_account").fetchone()[0])

    def test_acquisition_schema_is_idempotent_and_preserves_history(self):
        sql = (MODULE / "data" / "sql" / "db-characters" / "base"
               / "bygdok_collectibles_acquisitions.sql").read_text()
        sql = sql.replace("ENGINE=InnoDB DEFAULT CHARSET=utf8mb4", "")
        database = sqlite3.connect(":memory:")
        self.addCleanup(database.close)
        database.executescript(sql)
        database.execute("INSERT INTO mod_bygdok_collectibles_acquisitions (guid, item_entry) VALUES (1, 13335)")
        database.executescript(sql)
        self.assertEqual(database.execute(
            "SELECT guid, item_entry FROM mod_bygdok_collectibles_acquisitions"
        ).fetchall(), [(1, 13335)])
        self.assertIsNotNone(database.execute(
            "SELECT acquired_at FROM mod_bygdok_collectibles_acquisitions"
        ).fetchone()[0])
        with self.assertRaises(sqlite3.IntegrityError):
            database.execute("INSERT INTO mod_bygdok_collectibles_acquisitions (guid, item_entry) VALUES (1, 13335)")

    def test_android_translation_units_compile(self):
        core = core_source()
        build = core.parent / "server-build" if core else None
        if not build or not (build / "compile_commands.json").is_file():
            self.skipTest("An existing configured Android native build is required")
        commands = json.loads((build / "compile_commands.json").read_text())
        selections = [
            ("BygdokCollectibles.cpp", MODULE / "src" / "BygdokCollectibles.cpp"),
            ("AccountCollections.cpp", MODULE / "src" / "AccountCollections.cpp"),
            ("bygdok_collectibles_loader.cpp", MODULE / "src" / "bygdok_collectibles_loader.cpp"),
            ("LootMgr.cpp", None),
            ("ScriptDefines/GlobalScript.cpp", None),
            ("Groups/Group.cpp", None),
            ("aoe_loot.cpp", ROOT / "modules" / "mod-aoe-loot" / "src" / "aoe_loot.cpp"),
        ]
        with tempfile.TemporaryDirectory() as directory:
            for index, (suffix, replacement) in enumerate(selections):
                command = next((item for item in commands if item["file"].endswith(suffix)), None)
                self.assertIsNotNone(command, f"Reconfigure the native build with the module enabled: missing {suffix}")
                args = shlex.split(command["command"])
                output = args.index("-o") + 1
                args[output] = str(Path(directory) / f"unit-{index}.o")
                if replacement:
                    args[args.index(command["file"])] = str(replacement)
                clean = []
                position = 0
                while position < len(args):
                    if args[position:position + 2] in (
                        ["-Xclang", "-include-pch"], ["-Xclang", "-include"]
                    ):
                        position += 4
                    elif args[position] in ("-include", "-include-pch"):
                        position += 2
                    else:
                        clean.append(args[position])
                        position += 1
                if replacement and replacement.parent == MODULE / "src":
                    clean.append("-Werror")
                subprocess.run(clean, cwd=command["directory"], check=True)
                self.assertGreater((Path(directory) / f"unit-{index}.o").stat().st_size, 0)

    def test_patch_applies_cleanly_to_pinned_core(self):
        core = core_source()
        if not core:
            self.skipTest("Set AC_CORE_SRC to the pinned core checkout")
        paths = [line.split(" b/", 1)[1] for line in PATCH.read_text().splitlines()
                 if line.startswith("diff --git ")]
        with tempfile.TemporaryDirectory() as directory:
            for path in paths:
                target = Path(directory) / path
                target.parent.mkdir(parents=True, exist_ok=True)
                data = subprocess.run(
                    ["git", "-C", str(core), "show",
                     f"32fd3472aa74961c91cb9bc942ee3e0a44b36779:{path}"],
                    capture_output=True, check=True
                ).stdout
                target.write_bytes(data)
            subprocess.run(["git", "apply", "--check", "--ignore-space-change", str(PATCH)],
                           cwd=directory, check=True)
            subprocess.run(["git", "apply", "--ignore-space-change", str(PATCH)],
                           cwd=directory, check=True)
            subprocess.run(["git", "apply", "--reverse", "--check", "--ignore-space-change", str(PATCH)],
                           cwd=directory, check=True)

    def test_empty_hook_registry_and_multiple_vetoes(self):
        compiler = shutil.which("g++")
        core = core_source()
        if not compiler or not core:
            self.skipTest("C++17 compiler and pinned core required")
        code = (core / "src" / "server" / "game" / "Scripting" / "ScriptDefines" / "GlobalScript.cpp").read_text()
        method = "bool ScriptMgr::CanLootItem(" + code.split("bool ScriptMgr::CanLootItem(", 1)[1].split("\n}", 1)[0] + "\n}"
        harness = r"""
#include <cassert>
#include <vector>
struct Player {};
struct LootItem {};
struct ObjectGuid {};
enum { GLOBALHOOK_CAN_LOOT_ITEM = 0 };
struct GlobalScript {
    bool allow = true;
    bool CanLootItem(Player const*, LootItem const&, ObjectGuid) { return allow; }
};
template<class T> struct ScriptRegistry {
    inline static std::vector<T*> EnabledHooks[1];
};
struct ScriptMgr { bool CanLootItem(Player const*, LootItem const&, ObjectGuid); };
""" + method + r"""
int main() {
    ScriptMgr mgr;
    Player player;
    LootItem item;
    assert(mgr.CanLootItem(&player, item, {}));
    GlobalScript allow, veto;
    veto.allow = false;
    ScriptRegistry<GlobalScript>::EnabledHooks[0] = {&allow};
    assert(mgr.CanLootItem(&player, item, {}));
    ScriptRegistry<GlobalScript>::EnabledHooks[0] = {&allow, &veto};
    assert(!mgr.CanLootItem(&player, item, {}));
    ScriptRegistry<GlobalScript>::EnabledHooks[0] = {&veto, &allow};
    assert(!mgr.CanLootItem(&player, item, {}));
}
"""
        with tempfile.TemporaryDirectory() as directory:
            file = Path(directory) / "hook.cpp"
            file.write_text(harness)
            exe = Path(directory) / "hook"
            subprocess.run([compiler, "-std=c++17", "-Wall", "-Wextra", "-Werror",
                            str(file), "-o", str(exe)], check=True)
            subprocess.run([str(exe)], check=True)

    def test_runtime_policy_and_persistence(self):
        self.run_runtime_harness("runtime_test.cpp")

    def test_account_collections(self):
        self.run_runtime_harness("account_test.cpp", [
            "classification", "migration", "eligibility", "toggles", "bots",
            "progression", "guarantees", "synchronization", "failures",
        ])

    def run_runtime_harness(self, harness, cases=None):
        compiler = shutil.which("g++")
        if not compiler:
            self.skipTest("C++17 compiler required")
        core = core_source()
        if not core:
            self.skipTest("Set AC_CORE_SRC to the pinned core checkout for DataMap.h")
        source = ((MODULE / "src" / "AccountCollections.cpp").read_text() + "\n"
                  + (MODULE / "src" / "BygdokCollectibles.cpp").read_text())
        source = "\n".join(line for line in source.splitlines() if not line.startswith('#include "'))
        with tempfile.TemporaryDirectory() as directory:
            file = Path(directory) / "runtime.cpp"
            file.write_text(
                (MODULE / "tests" / "runtime_stubs.h").read_text() + "\n" + source + "\n"
                + (MODULE / "tests" / harness).read_text()
            )
            exe = Path(directory) / "runtime"
            subprocess.run([compiler, "-std=c++17", "-Wall", "-Wextra", "-Werror",
                            "-Wno-unused-parameter", "-I", str(core / "src" / "common" / "Utilities"),
                            str(file), "-o", str(exe)], check=True)
            for case in cases or [None]:
                with self.subTest(case=case):
                    subprocess.run([str(exe)] + ([case] if case else []), check=True)

    def test_generic_default_preserving_hook_and_all_distribution_paths(self):
        core = core_source()
        if not core:
            self.skipTest("Set AC_CORE_SRC to the patched pinned core checkout")
        game = core / "src" / "server" / "game"
        patch = PATCH.read_text()
        self.assertNotIn("Bygdok", patch)
        self.assertNotIn("13335", patch)
        global_source = (game / "Scripting" / "ScriptDefines" / "GlobalScript.cpp").read_text()
        hook = global_source.split("bool ScriptMgr::CanLootItem(", 1)[1].split("\n}", 1)[0]
        self.assertIn("return true;", hook)
        self.assertIn("if (!script->CanLootItem", hook)
        loot = (game / "Loot" / "LootMgr.cpp").read_text()
        allowed = loot.split("bool LootItem::AllowedForPlayer(", 1)[1].split("\n}", 1)[0]
        self.assertIn("sScriptMgr->CanLootItem(player, *this, source)", allowed)
        group = (game / "Groups" / "Group.cpp").read_text()
        for name, end in (("CanRollOnItem", "void Group::GroupLoot"),
                          ("Group::GroupLoot", "void Group::NeedBeforeGreed"),
                          ("Group::NeedBeforeGreed", "void Group::MasterLoot")):
            body = group.split(name + "(", 1)[1].split(end, 1)[0]
            self.assertIn("AllowedForPlayer" if name == "CanRollOnItem" else "CanRollOnItem", body)
        resolution = group.split("void Group::CountTheRoll(", 1)[1].split("void Group::SetTargetIcon", 1)[0]
        self.assertIn("sScriptMgr->CanLootItem", resolution)
        self.assertEqual(group.count("SendRollWonItemViaMail(player, item, roll->itemid,"), 2)
        player = (game / "Entities" / "Player" / "Player.cpp").read_text()
        direct = player.split("LootItem* Player::StoreLootItem(", 1)[1].split("\n}", 1)[0]
        self.assertIn("item->AllowedForPlayer", direct)
        master = (game / "Handlers" / "LootHandler.cpp").read_text().split(
            "void WorldSession::HandleLootMasterGiveOpcode(", 1)[1]
        self.assertIn("item.AllowedForPlayer(target", master)
        aoe = (ROOT / "modules" / "mod-aoe-loot" / "src" / "aoe_loot.cpp").read_text()
        self.assertIn("!existingItem.customData", aoe)
        self.assertIn("!incomingItem.customData", aoe)
        self.assertIn("!item->AllowedForPlayer(player, loot->sourceWorldObjectGUID)", aoe)
        self.assertIn("sScriptMgr->OnPlayerLootItem(player, item, item->GetCount()", aoe)


if __name__ == "__main__":
    unittest.main()
