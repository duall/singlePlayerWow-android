import re
import shutil
import sqlite3
import subprocess
import tempfile
import unittest
from pathlib import Path


ROOT = Path(__file__).resolve().parents[2]
MODULE = ROOT / "modules" / "mod-individual-progression"
SOURCE = MODULE / "src" / "IndividualProgressionAwarenessScripts.cpp"
SQL = MODULE / "data" / "sql" / "db-world" / "base" / "bygdok_ipp_varian_visibility.sql"
PATCH = ROOT / "patches" / "azerothcore-android" / "0033-scripted-object-visibility-conditions.patch"


class VarianVisibilityTest(unittest.TestCase):
    def test_visibility_uses_realm_progression_and_preserves_gm_bypass(self):
        compiler = shutil.which("g++")
        if not compiler:
            self.skipTest("C++17 compiler required")
        code = SOURCE.read_text()
        script = code[code.index("class condition_ipp_wotlk_visibility"):
                      code.index("class gobject_ipp_preaq")]
        helper = (MODULE / "src" / "IndividualProgression.cpp").read_text()
        helper = helper[helper.index("bool IndividualProgression::hasPassedProgression"):
                        helper.index("bool IndividualProgression::isExcludedFromProgression")]
        harness = r"""
#include <cassert>
enum ProgressionState { PROGRESSION_TBC_TIER_5 = 13 };
struct Player;
struct WorldObject { virtual Player* ToPlayer() { return nullptr; } };
struct Player : WorldObject {
    bool gm = false;
    int stage = 0;
    struct Setting { int value; };
    bool IsGameMaster() { return gm; }
    Player* ToPlayer() override { return this; }
    Setting GetPlayerSetting(char const*, int) { return {stage}; }
};
constexpr int SETTING_PROGRESSION_STATE = 0;
struct IndividualProgression {
    bool enabled = true, realmWideProgression = true;
    int realmProgressionStage = 0, progressionLimit = 0;
    bool hasPassedProgression(Player*, ProgressionState) const;
} progression;
IndividualProgression* sIndividualProgression = &progression;
struct Condition {};
struct ConditionSourceInfo { WorldObject* mConditionTargets[3]{}; };
struct ConditionScript {
    explicit ConditionScript(char const*) {}
    virtual bool OnConditionCheck(Condition*, ConditionSourceInfo&) = 0;
};
""" + helper + script + r"""
int main() {
    Player player;
    ConditionSourceInfo source;
    source.mConditionTargets[0] = &player;
    condition_ipp_wotlk_visibility script;
    for (int stage : {0, 12, 13, 18}) {
        progression.realmProgressionStage = stage;
        player.stage = 18 - stage;
        assert(script.OnConditionCheck(nullptr, source) == (stage >= 13));
    }
    progression.realmProgressionStage = 0;
    player.gm = true;
    assert(script.OnConditionCheck(nullptr, source));
    player.gm = false;
    progression.enabled = false;
    assert(script.OnConditionCheck(nullptr, source));
    progression.enabled = true;
    progression.realmWideProgression = false;
    player.stage = 12;
    assert(!script.OnConditionCheck(nullptr, source));
    player.stage = 13;
    assert(script.OnConditionCheck(nullptr, source));
    source.mConditionTargets[0] = nullptr;
    assert(!script.OnConditionCheck(nullptr, source));
}
"""
        harness = "#include <initializer_list>\n" + harness
        with tempfile.TemporaryDirectory() as directory:
            source = Path(directory) / "test.cpp"
            executable = Path(directory) / "test"
            source.write_text(harness)
            subprocess.run([compiler, "-std=c++17", str(source), "-o", str(executable)], check=True)
            subprocess.run([str(executable)], check=True)

    def test_migration_preserves_alternatives_and_is_idempotent(self):
        db = sqlite3.connect(":memory:")
        db.executescript("""
            CREATE TABLE creature_template (entry INTEGER PRIMARY KEY, ScriptName TEXT NOT NULL);
            CREATE TABLE DUAL (dummy INTEGER);
            INSERT INTO DUAL VALUES (1);
            CREATE TABLE conditions (
                SourceTypeOrReferenceId INTEGER, SourceGroup INTEGER, SourceEntry INTEGER,
                SourceId INTEGER, ElseGroup INTEGER, ConditionTypeOrReference INTEGER,
                ConditionTarget INTEGER, ConditionValue1 INTEGER, ConditionValue2 INTEGER,
                ConditionValue3 INTEGER, NegativeCondition INTEGER, ErrorType INTEGER,
                ErrorTextId INTEGER, ScriptName TEXT, Comment TEXT,
                PRIMARY KEY (SourceTypeOrReferenceId, SourceGroup, SourceEntry, SourceId,
                    ElseGroup, ConditionTypeOrReference, ConditionTarget, ConditionValue1,
                    ConditionValue2, ConditionValue3)
            );
            INSERT INTO creature_template VALUES (29611, 'npc_ipp_wotlk');
            INSERT INTO conditions VALUES (30, 0, 29611, 0, 2, 36, 0, 0, 0, 0, 0, 0, 0, '', 'original');
            INSERT INTO conditions VALUES (30, 0, 29611, 0, 3, 36, 0, 0, 0, 0, 0, 0, 0, '', 'alternative');
            INSERT INTO conditions VALUES (30, 0, 29611, 10495, 4, 36, 0, 0, 0, 0, 0, 0, 0, '', 'guid');
        """)
        sql = SQL.read_text()
        db.executescript(sql)
        db.executescript(sql)
        self.assertEqual(db.execute("SELECT ScriptName FROM creature_template").fetchone()[0],
                         "npc_king_varian_wrynn")
        self.assertEqual(db.execute("SELECT SourceId, ElseGroup FROM conditions WHERE ScriptName = ? "
                                    "ORDER BY SourceId", ("condition_ipp_wotlk_visibility",)).fetchall(),
                         [(0, 2), (0, 3), (10495, 4)])
        self.assertEqual(db.execute("SELECT COUNT(*) FROM conditions WHERE ScriptName = ''").fetchone()[0], 3)

    def test_migration_adds_entry_condition_and_does_not_replace_other_scripts(self):
        db = sqlite3.connect(":memory:")
        db.executescript("""
            CREATE TABLE creature_template (entry INTEGER PRIMARY KEY, ScriptName TEXT NOT NULL);
            CREATE TABLE DUAL (dummy INTEGER);
            INSERT INTO DUAL VALUES (1);
            CREATE TABLE conditions (
                SourceTypeOrReferenceId INTEGER, SourceGroup INTEGER, SourceEntry INTEGER,
                SourceId INTEGER, ElseGroup INTEGER, ConditionTypeOrReference INTEGER,
                ConditionTarget INTEGER, ConditionValue1 INTEGER, ConditionValue2 INTEGER,
                ConditionValue3 INTEGER, NegativeCondition INTEGER, ErrorType INTEGER,
                ErrorTextId INTEGER, ScriptName TEXT, Comment TEXT,
                PRIMARY KEY (SourceTypeOrReferenceId, SourceGroup, SourceEntry, SourceId,
                    ElseGroup, ConditionTypeOrReference, ConditionTarget, ConditionValue1,
                    ConditionValue2, ConditionValue3)
            );
            INSERT INTO creature_template VALUES (29611, 'npc_king_varian_wrynn');
        """)
        db.executescript(SQL.read_text())
        db.executescript(SQL.read_text())
        self.assertEqual(db.execute("SELECT ScriptName FROM creature_template").fetchone()[0],
                         "npc_king_varian_wrynn")
        self.assertEqual(db.execute("SELECT SourceId, ElseGroup, ConditionTypeOrReference, "
                                    "ConditionTarget, ConditionValue1, ConditionValue2 "
                                    "FROM conditions").fetchall(), [(0, 0, 31, 1, 3, 29611)])
        db.execute("UPDATE creature_template SET ScriptName = 'another_script'")
        db.executescript(SQL.read_text())
        self.assertEqual(db.execute("SELECT ScriptName FROM creature_template").fetchone()[0],
                         "another_script")

    def test_existing_condition_key_collision_fails_instead_of_overwriting(self):
        db = sqlite3.connect(":memory:")
        db.executescript("""
            CREATE TABLE creature_template (entry INTEGER PRIMARY KEY, ScriptName TEXT NOT NULL);
            CREATE TABLE DUAL (dummy INTEGER);
            INSERT INTO DUAL VALUES (1);
            CREATE TABLE conditions (
                SourceTypeOrReferenceId INTEGER, SourceGroup INTEGER, SourceEntry INTEGER,
                SourceId INTEGER, ElseGroup INTEGER, ConditionTypeOrReference INTEGER,
                ConditionTarget INTEGER, ConditionValue1 INTEGER, ConditionValue2 INTEGER,
                ConditionValue3 INTEGER, NegativeCondition INTEGER, ErrorType INTEGER,
                ErrorTextId INTEGER, ScriptName TEXT, Comment TEXT,
                PRIMARY KEY (SourceTypeOrReferenceId, SourceGroup, SourceEntry, SourceId,
                    ElseGroup, ConditionTypeOrReference, ConditionTarget, ConditionValue1,
                    ConditionValue2, ConditionValue3)
            );
            INSERT INTO creature_template VALUES (29611, 'npc_king_varian_wrynn');
            INSERT INTO conditions VALUES (30, 0, 29611, 0, 0, 31, 1, 3, 29611, 0, 0, 0, 0,
                                          'other_condition', 'existing');
        """)
        with self.assertRaises(sqlite3.IntegrityError):
            db.executescript(SQL.read_text())
        self.assertEqual(db.execute("SELECT ScriptName FROM conditions").fetchone()[0], "other_condition")

    def test_scoped_hook_and_registration(self):
        patch = PATCH.read_text()
        self.assertIn("condMeets && SourceType == CONDITION_SOURCE_TYPE_OBJECT_VISIBILITY && ScriptId", patch)
        self.assertIn("condMeets = sScriptMgr->OnConditionCheck(this, sourceInfo)", patch)
        source = SOURCE.read_text()
        self.assertIn("new condition_ipp_wotlk_visibility();", source)
        base = (MODULE / "sql" / "world" / "base" / "ipp_aware_npcs.sql").read_text()
        assignments = re.findall(r"UPDATE `creature_template` SET `ScriptName` = 'npc_ipp_wotlk'[^;]*;",
                                 base, re.S)
        self.assertFalse(any(re.search(r"\b29611\b", statement) for statement in assignments))


if __name__ == "__main__":
    unittest.main()
