import csv
import importlib.util
import json
import os
from pathlib import Path
import re
import shutil
import struct
import subprocess
import sys
import tempfile
import unittest
import uuid

ROOT = Path(__file__).resolve().parents[2]
MODULE = ROOT / "modules" / "mod-bygdok-glyphs"


class GlyphDatabaseIntegrationTest(unittest.TestCase):
    """Uses a disposable database on an explicitly configured test server."""

    @classmethod
    def setUpClass(cls):
        executable = os.environ.get("GLYPH_TEST_MYSQL")
        base = os.environ.get("GLYPH_TEST_WORLD_SCHEMA")
        if not executable or not base:
            raise unittest.SkipTest("set GLYPH_TEST_MYSQL and GLYPH_TEST_WORLD_SCHEMA for MariaDB integration tests")
        cls.command = [executable, "--no-defaults", "--batch", "--skip-column-names"]
        cls.command += json.loads(os.environ.get("GLYPH_TEST_MYSQL_ARGS", "[]"))
        cls.base = Path(base)
        cls.sql = (MODULE / "data" / "sql" / "db-world" / "base" / "glyph_of_wisdom.sql").read_text()

    def mysql(self, sql, database=True, check=True):
        command = self.command + ([self.database] if database else [])
        result = subprocess.run(command, input=sql, text=True, capture_output=True)
        if check and result.returncode:
            self.fail(f"MariaDB command failed: {result.stderr}")
        return result

    def setUp(self):
        self.database = "glyph_test_" + uuid.uuid4().hex
        self.mysql(f"CREATE DATABASE `{self.database}`", database=False)
        self.addCleanup(self.mysql, f"DROP DATABASE `{self.database}`", database=False)
        definitions = []
        for table in ("spell_dbc", "glyphproperties_dbc", "item_dbc", "item_template",
                      "spell_proc", "spell_script_names"):
            source = (self.base / f"{table}.sql").read_text(encoding="utf-8")
            match = re.search(rf"CREATE TABLE `{table}` \([\s\S]*?\n\) ENGINE=[^;]+;", source)
            self.assertIsNotNone(match, table)
            definitions.append(match.group())
        self.mysql("\n".join(definitions) +
                   "\nINSERT INTO item_template (entry, class, subclass, name) "
                   "VALUES (41109, 16, 2, 'stock glyph');")

    def test_bootstrap_then_updater_and_partial_recovery(self):
        self.mysql(self.sql)
        self.mysql(self.sql)
        result = self.mysql(
            "SELECT (SELECT COUNT(*) FROM spell_dbc WHERE ID IN (900001,900002)),"
            "(SELECT COUNT(*) FROM glyphproperties_dbc WHERE ID=60000),"
            "(SELECT COUNT(*) FROM item_dbc WHERE ID=900001),"
            "(SELECT COUNT(*) FROM item_template WHERE entry=900001),"
            "(SELECT COUNT(*) FROM spell_proc WHERE SpellId=900001),"
            "(SELECT COUNT(*) FROM spell_script_names WHERE spell_id IN (900001,20166));")
        self.assertEqual(result.stdout.strip(), "2\t1\t1\t1\t1\t2")
        self.mysql("DELETE FROM item_template WHERE entry=900001;"
                   "DELETE FROM spell_script_names WHERE spell_id=20166;")
        self.mysql(self.sql)
        self.assertEqual(self.mysql("SELECT COUNT(*) FROM item_template WHERE entry=900001;").stdout.strip(), "1")
        self.assertEqual(self.mysql("SELECT COUNT(*) FROM spell_script_names WHERE spell_id=20166;").stdout.strip(), "1")

    def test_visible_battle_healer_spell_replay_and_conflict(self):
        sql = (MODULE / "data" / "sql" / "db-world" / "base" / "glyph_battle_healer_heal.sql").read_text()
        self.mysql(sql)
        self.mysql(sql)
        result = self.mysql("SELECT ID,Attributes,Effect_1,ImplicitTargetA_1,SchoolMask FROM spell_dbc WHERE ID=900008;")
        self.assertEqual(result.stdout.strip(), "900008\t0\t10\t21\t2")
        self.mysql("UPDATE spell_dbc SET Name_Lang_enUS='reserved conflict' WHERE ID=900008;")
        result = self.mysql(sql, check=False)
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("battle_healer_heal_reserved_id_conflict", result.stderr)
        self.assertEqual(self.mysql("SELECT Name_Lang_enUS FROM spell_dbc WHERE ID=900008;").stdout.strip(),
                         "reserved conflict")

    def test_balance_heal_and_additive_bindings_replay_and_conflict(self):
        sql = (MODULE / "data" / "sql" / "db-world" / "base" / "glyph_balance.sql").read_text()
        self.mysql("INSERT INTO spell_script_names VALUES (53385,'spell_pal_divine_storm');")
        self.mysql(sql)
        self.mysql(sql)
        result = self.mysql("SELECT ID,Attributes,Effect_1,ImplicitTargetA_1,SchoolMask "
                            "FROM spell_dbc WHERE ID=900009;")
        self.assertEqual(result.stdout.strip(), "900009\t0\t10\t1\t2")
        result = self.mysql("SELECT COUNT(*) FROM spell_script_names WHERE ScriptName IN "
                            "('spell_battle_healer_crusader_strike',"
                            "'spell_battle_healer_art_of_war_talent',"
                            "'spell_divine_protector_divine_storm');")
        self.assertEqual(result.stdout.strip(), "6")
        self.assertEqual(self.mysql("SELECT COUNT(*) FROM spell_script_names WHERE "
                                    "ScriptName='spell_pal_divine_storm';").stdout.strip(), "1")
        self.mysql("UPDATE spell_dbc SET Name_Lang_enUS='reserved conflict' WHERE ID=900009;"
                   "DELETE FROM spell_script_names WHERE ScriptName LIKE 'spell_battle_healer%';")
        result = self.mysql(sql, check=False)
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("glyph_balance_reserved_heal_conflict", result.stderr)
        self.assertEqual(self.mysql("SELECT COUNT(*) FROM spell_script_names WHERE "
                                    "ScriptName LIKE 'spell_battle_healer%';").stdout.strip(), "0")

    def test_light_redesign_removes_only_custom_wisdom_bindings(self):
        sql = (MODULE / "data/sql/db-world/base/zzz_battle_healer_light_design.sql").read_text()
        self.mysql("INSERT INTO spell_script_names VALUES "
                   "(900001,'spell_glyph_of_wisdom'),(20166,'spell_seal_of_wisdom_glyph'),"
                   "(20166,'other_wisdom_script'),(900001,'spell_glyph_of_light');")
        self.mysql(sql)
        self.mysql(sql)
        result = self.mysql("SELECT ScriptName FROM spell_script_names ORDER BY ScriptName;")
        self.assertEqual(result.stdout.strip(), "other_wisdom_script\nspell_glyph_of_light")

    def test_conflicts_fail_without_overwriting_or_partial_import(self):
        conflicts = [
            ("spell_dbc", "INSERT INTO spell_dbc (ID, Name_Lang_enUS) VALUES (900001, 'other');"),
            ("application", "INSERT INTO spell_dbc (ID, Name_Lang_enUS) VALUES (900002, 'other');"),
            ("glyphproperties_dbc", "INSERT INTO glyphproperties_dbc (ID, SpellID) VALUES (60000, 42);"),
            ("item_dbc", "INSERT INTO item_dbc (ID, ClassID) VALUES (900001, 42);"),
            ("item_template", "INSERT INTO item_template (entry, name) VALUES (900001, 'other');"),
            ("spell_proc", "INSERT INTO spell_proc (SpellId, ProcFlags) VALUES (900001, 42);"),
            ("spell_script_names", "INSERT INTO spell_script_names VALUES (900001, 'other');"),
        ]
        for table, conflict in conflicts:
            with self.subTest(table=table):
                self.mysql(conflict)
                result = self.mysql(self.sql, check=False)
                self.assertNotEqual(result.returncode, 0)
                self.assertIn("glyph_of_wisdom_reserved_id_conflict", result.stderr)
                self.assertEqual(self.mysql("SELECT COUNT(*) FROM item_template WHERE entry=900001"
                                            + (" AND name='other'" if table == "item_template" else "") + ";")
                                 .stdout.strip(), "1" if table == "item_template" else "0")
                if table == "application":
                    self.mysql("DELETE FROM spell_dbc WHERE ID=900002;")
                else:
                    key = {"spell_dbc": "ID", "glyphproperties_dbc": "ID", "item_dbc": "ID",
                           "item_template": "entry", "spell_proc": "SpellId", "spell_script_names": "spell_id"}[table]
                    value = 60000 if table == "glyphproperties_dbc" else 900001
                    self.mysql(f"DELETE FROM `{table}` WHERE `{key}`={value};")
        self.mysql(self.sql)

    def test_missing_stock_item_fails_then_can_retry(self):
        self.mysql("DELETE FROM item_template WHERE entry=41109;")
        result = self.mysql(self.sql, check=False)
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("glyph_of_wisdom_missing_item_template", result.stderr)
        self.assertEqual(self.mysql("SELECT COUNT(*) FROM spell_dbc WHERE ID=900001;").stdout.strip(), "0")
        self.mysql("INSERT INTO item_template (entry, class, subclass, name) VALUES (41109,16,2,'stock glyph');")
        self.mysql(self.sql)

    def test_interrupted_import_rolls_back_and_can_retry(self):
        broken = self.sql.replace("COMMIT;", "INSERT INTO nonexistent_glyph_test_table VALUES (1);\nCOMMIT;")
        result = self.mysql(broken, check=False)
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("nonexistent_glyph_test_table", result.stderr)
        self.assertEqual(self.mysql("SELECT COUNT(*) FROM spell_dbc WHERE ID IN (900001,900002);")
                         .stdout.strip(), "0")
        self.assertEqual(self.mysql("SELECT COUNT(*) FROM item_template WHERE entry=900001;").stdout.strip(), "0")
        self.mysql(self.sql)

    def test_light_migration_replay_and_conflict(self):
        light = (MODULE / "data" / "sql" / "db-world" / "base" / "glyph_of_light.sql").read_text()
        self.mysql(self.sql)
        self.mysql(light)
        self.mysql(light)
        result = self.mysql(
            "SELECT (SELECT COUNT(*) FROM spell_dbc WHERE ID IN (900001,900002,900003,900004)),"
            "(SELECT COUNT(*) FROM glyphproperties_dbc WHERE ID IN (60000,60001)),"
            "(SELECT COUNT(*) FROM item_template WHERE entry IN (900001,900003)),"
            "(SELECT COUNT(*) FROM spell_script_names WHERE spell_id IN (900003,20165));")
        self.assertEqual(result.stdout.strip(), "4\t2\t2\t2")
        self.mysql("DELETE FROM item_template WHERE entry=900003;")
        self.mysql(light)
        self.mysql("UPDATE item_template SET name='other' WHERE entry=900003;")
        result = self.mysql(light, check=False)
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("glyph_of_light_reserved_id_conflict", result.stderr)
        self.assertEqual(self.mysql("SELECT name FROM item_template WHERE entry=900003;").stdout.strip(), "other")

    def test_seal_trainer_levels_replay_without_changing_other_spells(self):
        source = (self.base / "trainer_spell.sql").read_text(encoding="utf-8")
        match = re.search(r"CREATE TABLE `trainer_spell` \([\s\S]*?\n\) ENGINE=[^;]+;", source)
        self.assertIsNotNone(match)
        self.mysql(match.group() +
                   "\nINSERT INTO trainer_spell (TrainerId,SpellId,ReqLevel) VALUES "
                   "(3,20165,30),(4,20165,30),(3,20166,38),(4,20166,38),(3,20154,1);")
        migration = (MODULE / "data" / "sql" / "db-world" / "base" /
                     "paladin_seal_level_requirements.sql").read_text()
        self.mysql(migration)
        self.mysql(migration)
        result = self.mysql("SELECT TrainerId,SpellId,ReqLevel FROM trainer_spell ORDER BY TrainerId,SpellId;")
        self.assertEqual(result.stdout.strip().splitlines(),
                         ["3\t20154\t1", "3\t20165\t10", "3\t20166\t14",
                          "4\t20165\t10", "4\t20166\t14"])

    def test_divine_protector_migration_replay_and_collision(self):
        sql = (MODULE / "data" / "sql" / "db-world" / "base" / "glyph_of_divine_protector.sql").read_text()
        self.mysql("INSERT INTO spell_dbc (ID,Name_Lang_enUS) VALUES (900007,'other');")
        result = self.mysql(sql, check=False)
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("divine_protector_conflict", result.stderr)
        self.assertEqual(self.mysql("SELECT COUNT(*) FROM spell_dbc WHERE ID=900005").stdout.strip(), "0")
        self.mysql("DELETE FROM spell_dbc WHERE ID=900007")
        self.mysql(sql)
        self.mysql(sql)
        self.assertEqual(self.mysql("SELECT EffectDieSides_1 FROM spell_dbc WHERE ID=900007").stdout.strip(), "0")
        result = self.mysql(
            "SELECT (SELECT COUNT(*) FROM spell_dbc WHERE ID IN (900005,900006,900007)),"
            "(SELECT COUNT(*) FROM item_template WHERE entry=900005 AND RequiredLevel=10),"
            "(SELECT COUNT(*) FROM glyphproperties_dbc WHERE ID=60002 AND SpellID=900005),"
            "(SELECT COUNT(*) FROM spell_script_names WHERE spell_id=900005);")
        self.assertEqual(result.stdout.strip(), "3\t1\t1\t1")

    def test_battle_healer_world_upgrade_and_legacy_replay(self):
        light = (MODULE / "data" / "sql" / "db-world" / "base" / "glyph_of_light.sql").read_text()
        upgrade = (MODULE / "data" / "sql" / "db-world" / "base" / "zz_battle_healer_upgrade.sql").read_text()
        self.mysql(self.sql)
        self.mysql(light)
        self.mysql(upgrade)
        self.mysql(self.sql)
        self.mysql(light)
        self.mysql(upgrade)
        result = self.mysql(
            "SELECT (SELECT EffectMiscValue_1 FROM spell_dbc WHERE ID=900004),"
            "(SELECT SpellID FROM glyphproperties_dbc WHERE ID=60001),"
            "(SELECT COUNT(*) FROM item_template WHERE entry IN (900001,900003) AND RequiredLevel=10 "
            "AND name='Glyph of the Battle Healer'),"
            "(SELECT COUNT(*) FROM spell_script_names WHERE spell_id=900001 "
            "AND ScriptName IN ('spell_glyph_of_wisdom','spell_glyph_of_light'));")
        self.assertEqual(result.stdout.strip(), "60000\t900001\t2\t2")

    def test_battle_healer_upgrade_rejects_conflicting_existing_records(self):
        light = (MODULE / "data" / "sql" / "db-world" / "base" / "glyph_of_light.sql").read_text()
        upgrade = (MODULE / "data" / "sql" / "db-world" / "base" / "zz_battle_healer_upgrade.sql").read_text()
        self.mysql(self.sql)
        self.mysql(light)
        self.mysql("UPDATE item_template SET name='unrelated' WHERE entry=900003;")
        result = self.mysql(upgrade, check=False)
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("battle_healer_legacy_conflict", result.stderr)
        self.assertEqual(self.mysql("SELECT name FROM item_template WHERE entry=900001").stdout.strip(), "Glyph of Wisdom")

    def test_battle_healer_character_migration_keeps_one_per_spec(self):
        self.mysql("CREATE TABLE character_glyphs (guid INT, talentGroup INT, glyph1 INT, glyph2 INT,"
                   "glyph3 INT, glyph4 INT, glyph5 INT, glyph6 INT, PRIMARY KEY (guid,talentGroup));"
                   "INSERT INTO character_glyphs VALUES "
                   "(1,0,60001,42,0,60000,0,0),(1,1,7,0,0,60001,0,0),"
                   "(2,0,60000,0,0,60001,0,0),(3,0,9,10,11,12,13,14);")
        sql = (MODULE / "data" / "sql" / "db-characters" / "base" /
               "battle_healer_character_upgrade.sql").read_text()
        self.mysql(sql)
        self.mysql(sql)
        result = self.mysql("SELECT * FROM character_glyphs ORDER BY guid,talentGroup;")
        self.assertEqual(result.stdout.strip().splitlines(), [
            "1\t0\t60000\t42\t0\t0\t0\t0",
            "1\t1\t7\t0\t0\t60000\t0\t0",
            "2\t0\t60000\t0\t0\t0\t0\t0",
            "3\t0\t9\t10\t11\t12\t13\t14"])


class GlyphLogicTest(unittest.TestCase):
    def test_balance_spell_logic(self):
        self.assertIn('/src/GlyphBalance.cpp"', (MODULE / "CMakeLists.txt").read_text())
        compiler = os.environ.get("CXX", "g++")
        if not shutil.which(compiler):
            self.skipTest("C++ compiler not available")
        with tempfile.TemporaryDirectory() as directory:
            exe = Path(directory) / "balance_test"
            subprocess.run([compiler, "-std=c++17", "-Wall", "-Wextra", "-Werror",
                            "-I", str(MODULE / "tests" / "stubs"),
                            str(MODULE / "tests" / "balance_test.cpp"), "-o", str(exe)], check=True)
            subprocess.run([str(exe)], check=True)

    def test_divine_protector_shield_amount(self):
        compiler = os.environ.get("CXX", "g++")
        if not shutil.which(compiler):
            self.skipTest("C++ compiler not available")
        with tempfile.TemporaryDirectory() as directory:
            exe = Path(directory) / "divine_protector_shield_test"
            subprocess.run([compiler, "-std=c++17", "-Wall", "-Wextra", "-Werror",
                            str(MODULE / "tests" / "divine_protector_shield_test.cpp"),
                            "-o", str(exe)], check=True)
            subprocess.run([str(exe)], check=True)

    def test_divine_protector_shield_proc(self):
        compiler = os.environ.get("CXX", "g++")
        if not shutil.which(compiler):
            self.skipTest("C++ compiler not available")
        with tempfile.TemporaryDirectory() as directory:
            exe = Path(directory) / "divine_protector_proc_test"
            subprocess.run([compiler, "-std=c++17", "-Wall", "-Wextra", "-Werror",
                            "-I", str(MODULE / "tests" / "stubs"),
                            str(MODULE / "tests" / "divine_protector_proc_test.cpp"),
                            "-o", str(exe)], check=True)
            subprocess.run([str(exe)], check=True)

    def test_module_loader_registers_glyph(self):
        compiler = os.environ.get("CXX", "g++")
        if not shutil.which(compiler):
            self.skipTest("C++ compiler not available")
        with tempfile.TemporaryDirectory() as directory:
            harness = Path(directory) / "loader_test.cpp"
            exe = Path(directory) / "loader_test"
            harness.write_text(
                "int calls = 0;\n"
                "void AddSC_GlyphOfWisdom() { ++calls; }\n"
                "void AddSC_GlyphOfLight() { ++calls; }\n"
                "void AddSC_GlyphOfDivineProtector() { ++calls; }\n"
                "void AddSC_GlyphVendor() { ++calls; }\n"
                "void AddSC_GlyphBalance() { ++calls; }\n"
                "void Addmod_bygdok_glyphsScripts();\n"
                "int main() { Addmod_bygdok_glyphsScripts(); return calls == 5 ? 0 : 1; }\n",
                encoding="utf-8",
            )
            subprocess.run([compiler, "-std=c++17", "-Wall", "-Wextra", "-Werror",
                            str(MODULE / "src" / "bygdok_glyphs_loader.cpp"),
                            str(harness), "-o", str(exe)], check=True)
            subprocess.run([str(exe)], check=True)

    def test_proc_logic(self):
        compiler = os.environ.get("CXX", "g++")
        if not shutil.which(compiler):
            self.skipTest("C++ compiler not available")
        with tempfile.TemporaryDirectory() as directory:
            exe = Path(directory) / "glyph_test"
            subprocess.run([compiler, "-std=c++17", "-Wall", "-Wextra", "-Werror",
                            "-I", str(MODULE / "tests" / "stubs"),
                            str(MODULE / "tests" / "glyph_test.cpp"), "-o", str(exe)], check=True)
            subprocess.run([str(exe)], check=True)

    def test_light_proc_logic(self):
        compiler = os.environ.get("CXX", "g++")
        if not shutil.which(compiler):
            self.skipTest("C++ compiler not available")
        with tempfile.TemporaryDirectory() as directory:
            exe = Path(directory) / "glyph_light_test"
            subprocess.run([compiler, "-std=c++17", "-Wall", "-Wextra", "-Werror",
                            "-I", str(MODULE / "tests" / "stubs"),
                            str(MODULE / "tests" / "light_test.cpp"), "-o", str(exe)], check=True)
            subprocess.run([str(exe)], check=True)


class ClientPatchTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        try:
            import mpyq
        except ImportError:
            raise unittest.SkipTest("mpyq is not installed")
        cls.mpyq = mpyq
        spec = importlib.util.spec_from_file_location("glyph_patch", MODULE / "build_client_patch.py")
        cls.patch = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(cls.patch)

    @staticmethod
    def dbc(fields, records):
        return (struct.pack("<4s4I", b"WDBC", len(records), fields, fields * 4, 1) +
                b"".join(struct.pack(f"<{fields}I", *r) for r in records) + b"\0")

    def test_records_and_mpq_round_trip(self):
        aura = [0] * 234
        aura[0] = 54940
        aura[71], aura[95] = 6, 107
        application = [0] * 234
        application[0] = 55124
        application[71], application[110] = 74, 199
        original_spell = self.dbc(234, [aura, application])
        original_glyph = self.dbc(4, [[199, 54940, 0, 3124]])
        original_item = self.dbc(8, [[41109, 16, 2, 0, 4, 58832, 0, 0]])
        spell, glyph, item = self.patch.build_records(original_spell, original_glyph, original_item)
        decoded_spells = self.patch.Dbc(spell, 234)
        decoded_glyphs = self.patch.Dbc(glyph, 4)
        self.assertEqual(decoded_spells.find(55124), application)
        self.assertEqual(decoded_glyphs.find(199), [199, 54940, 0, 3124])
        self.assertEqual(decoded_glyphs.find(60000), [60000, 900001, 0, 3124])
        self.assertEqual(decoded_glyphs.find(60001), [60001, 900003, 0, 3124])
        self.assertEqual(decoded_spells.find(900002)[110], 60000)
        self.assertEqual(decoded_spells.find(900004)[110], 60001)
        self.assertEqual(decoded_spells.find(900001)[95], 4)
        self.assertEqual(decoded_spells.find(900003)[95], 4)
        self.assertEqual(self.patch.Dbc(item, 8).find(900001), [900001, 16, 2, 0, 4, 58832, 0, 0])
        self.assertEqual(self.patch.Dbc(item, 8).find(900003), [900003, 16, 2, 0, 4, 58832, 0, 0])
        files = [("DBFilesClient\\Spell.dbc", spell), ("DBFilesClient\\GlyphProperties.dbc", glyph),
                 ("DBFilesClient\\Item.dbc", item)]
        with tempfile.TemporaryDirectory() as directory:
            archive = Path(directory) / "test.mpq"
            archive.write_bytes(self.patch.build_mpq(files))
            reader = self.mpyq.MPQArchive(str(archive), listfile=False)
            try:
                for name, data in files:
                    self.assertEqual(reader.read_file(name), data)
            finally:
                reader.file.close()

    def test_id_collision_and_corrupt_dbc_fail(self):
        row = [0] * 234
        row[0] = 54940
        row[71], row[95] = 6, 107
        app = [0] * 234
        app[0] = 55124
        app[71], app[110] = 74, 199
        duplicate = [0] * 234
        duplicate[0] = 900001
        with self.assertRaisesRegex(ValueError, "already in use"):
            self.patch.build_records(self.dbc(234, [row, app, duplicate]),
                                     self.dbc(4, [[199, 54940, 0, 3124]]),
                                     self.dbc(8, [[41109, 16, 2, 0, 4, 58832, 0, 0]]))
        with self.assertRaises(ValueError):
            self.patch.Dbc(b"bad", 234)
        with self.assertRaisesRegex(ValueError, "duplicate"):
            self.patch.build_mpq([("File", b"x"), ("file", b"y")])

    def test_merge_preserves_wisdom_and_other_files(self):
        aura = [0] * 234
        aura[0], aura[71], aura[95] = 54940, 6, 107
        app = [0] * 234
        app[0], app[71], app[110] = 55124, 74, 199
        built = self.patch.build_records(self.dbc(234, [aura, app]),
                                         self.dbc(4, [[199, 54940, 0, 3124]]),
                                         self.dbc(8, [[41109, 16, 2, 0, 4, 58832, 0, 0]]))
        names = ["DBFilesClient\\Spell.dbc", "DBFilesClient\\GlyphProperties.dbc", "DBFilesClient\\Item.dbc"]
        rows = [self.patch.Dbc(data, count) for data, count in zip(built, (234, 4, 8))]
        for dbc, ids in zip(rows, ({900003, 900004}, {60001}, {900003})):
            dbc.records = [record for record in dbc.records if record[0] not in ids]
        files = list(zip(names, (dbc.serialize() for dbc in rows)))
        files.extend((f"Other\\file{i}.txt", bytes([i])) for i in range(8))
        files.append(("(listfile)", b"".join(name.encode("ascii") + b"\r\n" for name, _ in files)))
        with tempfile.TemporaryDirectory() as directory:
            source = Path(directory) / "old.mpq"
            target = Path(directory) / "new.mpq"
            source.write_bytes(self.patch.build_mpq(files))
            subprocess.run([sys.executable, str(MODULE / "build_client_patch.py"),
                            str(source), str(target)], check=True)
            output = dict(self.patch.read_existing_patch(target))
            for name, data in files[3:-1]:
                self.assertEqual(output[name], data)
            for name, old, count in zip(names, rows, (234, 4, 8)):
                new = self.patch.Dbc(output[name], count)
                self.assertEqual(new.records[:len(old.records)], old.records)
                self.assertTrue(new.strings.startswith(old.strings))
            self.assertEqual(self.patch.Dbc(output[names[1]], 4).find(60001)[1], 900003)
            with self.assertRaisesRegex(ValueError, "already in use"):
                self.patch.build_records(*(output[name] for name in names), existing_wisdom=True)
            hidden = Path(directory) / "hidden.mpq"
            hidden.write_bytes(self.patch.build_mpq([("secret", b"x"), ("(listfile)", b"\r\n")]))
            with self.assertRaisesRegex(ValueError, "unlisted"):
                self.patch.read_existing_patch(hidden)

    def test_divine_protector_client_records_preserve_existing(self):
        sys.path.insert(0, str(MODULE))
        try:
            spec = importlib.util.spec_from_file_location("protector_patch",
                                                         MODULE / "build_divine_protector_patch.py")
            protector = importlib.util.module_from_spec(spec)
            spec.loader.exec_module(protector)
            aura = [0] * 234
            aura[0], aura[71], aura[95] = 54940, 6, 107
            application = [0] * 234
            application[0], application[71], application[110] = 55124, 74, 199
            shield = [0] * 234
            shield[0], shield[71], shield[95], shield[110] = 47753, 6, 69, 127
            built = self.patch.build_records(self.dbc(234, [aura, application, shield]),
                                             self.dbc(4, [[199, 54940, 0, 3124]]),
                                             self.dbc(8, [[41109, 16, 2, 0, 4, 58832, 0, 0]]))
            names = ["DBFilesClient\\Spell.dbc", "DBFilesClient\\GlyphProperties.dbc", "DBFilesClient\\Item.dbc"]
            original = list(zip(names, built)) + [("other.txt", b"unrelated")]
            merged = dict(protector.update_files(original))
            self.assertEqual(merged["other.txt"], b"unrelated")
            for name, old, fields in zip(names, built, (234, 4, 8)):
                before, after = self.patch.Dbc(old, fields), self.patch.Dbc(merged[name], fields)
                self.assertEqual(after.records[:len(before.records)], before.records)
                self.assertTrue(after.strings.startswith(before.strings))
            spells = self.patch.Dbc(merged[names[0]], 234)
            self.assertEqual(spells.find(900006)[110], 60002)
            self.assertEqual(spells.find(900007)[40], 1)
            self.assertEqual(spells.find(900007)[80], 0)
            self.assertEqual(spells.find(900007)[95], 69)
            heal = spells.find(900009)
            self.assertEqual(heal[4], 0)
            self.assertEqual(heal[71:74], [10, 0, 0])
            self.assertEqual(heal[86], 1)
            self.assertEqual(heal[225], 2)
            sql = (MODULE / "data" / "sql" / "db-world" / "base" / "glyph_balance.sql").read_text()
            insert = re.search(r"INSERT INTO `spell_dbc`\s*\((.*?)\)\s*SELECT (.*?)\s*WHERE", sql, re.S)
            columns = re.findall(r"`([^`]+)`", insert.group(1))
            values = next(csv.reader([insert.group(2)], quotechar="'", skipinitialspace=True))
            self.assertEqual(len(columns), len(values))
            fields = {"ID": 0, "CastingTimeIndex": 28, "RangeIndex": 46, "EquippedItemClass": 68,
                      "Effect_1": 71, "EffectDieSides_1": 74, "ImplicitTargetA_1": 86,
                      "SpellIconID": 133, "EffectChainAmplitude_1": 216,
                      "EffectChainAmplitude_2": 217, "EffectChainAmplitude_3": 218, "SchoolMask": 225}
            for column, value in zip(columns, values):
                if column == "Name_Lang_enUS":
                    self.assertEqual(bytes(spells.strings[heal[136]:]).split(b"\0", 1)[0].decode(), value)
                else:
                    self.assertEqual(heal[fields[column]], int(value) & 0xFFFFFFFF)
            self.assertEqual(self.patch.Dbc(merged[names[1]], 4).find(60002)[1], 900005)
            described = dict(protector.update_files(list(merged.items()), description_only=True))
            changed = self.patch.Dbc(described[names[0]], 234)
            for original in spells.records:
                updated = changed.find(original[0])
                if original[0] in (900005, 900006, 900007):
                    for index, value in enumerate(original):
                        if index not in range(170, 186) and index not in range(187, 203):
                            self.assertEqual(updated[index], value)
                    offset = updated[170]
                    text = bytes(changed.strings[offset:]).split(b"\0", 1)[0].decode()
                    if original[0] == 900007:
                        self.assertEqual(text, protector.SHIELD_DESCRIPTION)
                        offset = updated[187]
                        tooltip = bytes(changed.strings[offset:]).split(b"\0", 1)[0].decode()
                        self.assertEqual(tooltip, protector.SHIELD_TOOLTIP)
                        self.assertNotIn("Critical heals", text)
                    else:
                        self.assertIn("up to 2 other enemies within 8 yards", text)
                        self.assertIn("damage taken is reduced by 20%", text)
                        self.assertIn("25% of your maximum health once per cast", text)
                else:
                    self.assertEqual(updated, original)
            for name in names[1:] + ["other.txt"]:
                self.assertEqual(described[name], merged[name])
            self.assertEqual(dict(protector.update_files(list(described.items()), description_only=True)), described)
            changed.find(900009)[4] = 0x80
            conflicting = dict(described)
            conflicting[names[0]] = changed.serialize()
            with self.assertRaisesRegex(ValueError, "Reserved heal spell 900009 conflicts"):
                protector.update_files(list(conflicting.items()), description_only=True)
            with self.assertRaisesRegex(ValueError, "already in use"):
                protector.update_files(list(merged.items()))
        finally:
            sys.path.remove(str(MODULE))

    def test_battle_healer_client_merges_old_glyphs(self):
        sys.path.insert(0, str(MODULE))
        try:
            spec = importlib.util.spec_from_file_location("battle_patch", MODULE / "build_battle_healer_patch.py")
            battle = importlib.util.module_from_spec(spec)
            spec.loader.exec_module(battle)
            aura = [0] * 234
            aura[0], aura[71], aura[95] = 54940, 6, 107
            application = [0] * 234
            application[0], application[71], application[110] = 55124, 74, 199
            built = self.patch.build_records(self.dbc(234, [aura, application]),
                                             self.dbc(4, [[199, 54940, 0, 3124]]),
                                             self.dbc(8, [[41109, 16, 2, 0, 4, 58832, 0, 0]]))
            names = ["DBFilesClient\\Spell.dbc", "DBFilesClient\\GlyphProperties.dbc", "DBFilesClient\\Item.dbc"]
            original = list(zip(names, built)) + [("other.txt", b"unrelated")]
            merged = dict(battle.update_files(original))
            self.assertEqual(merged["other.txt"], b"unrelated")
            self.assertEqual(merged[names[2]], built[2])
            before = self.patch.Dbc(built[0], 234)
            after = self.patch.Dbc(merged[names[0]], 234)
            for record in before.records:
                updated = after.find(record[0])
                if record[0] not in (900001, 900002, 900004):
                    self.assertEqual(updated, record)
            self.assertEqual(after.find(900004)[110], 60000)
            heal = after.find(900008)
            self.assertEqual(heal[4] & 0xC0, 0)
            self.assertEqual(heal[71:74], [10, 0, 0])
            self.assertEqual(heal[86], 21)
            self.assertEqual(heal[225], 2)
            self.assertEqual(heal[34], 0)
            sql = (MODULE / "data" / "sql" / "db-world" / "base" /
                   "glyph_battle_healer_heal.sql").read_text()
            insert = re.search(r"INSERT INTO `spell_dbc`\s*\((.*?)\)\s*SELECT (.*?)\s*WHERE", sql, re.S)
            columns = re.findall(r"`([^`]+)`", insert.group(1))
            values = next(csv.reader([insert.group(2)], quotechar="'", skipinitialspace=True))
            fields = {"ID": 0, "CastingTimeIndex": 28, "RangeIndex": 46, "EquippedItemClass": 68,
                      "Effect_1": 71, "EffectDieSides_1": 74, "ImplicitTargetA_1": 86,
                      "SpellIconID": 133, "EffectChainAmplitude_1": 216,
                      "EffectChainAmplitude_2": 217, "EffectChainAmplitude_3": 218, "SchoolMask": 225}
            for column, value in zip(columns, values):
                if column == "Name_Lang_enUS":
                    name = bytes(after.strings[heal[136]:]).split(b"\0", 1)[0].decode()
                    self.assertEqual(name, value)
                else:
                    self.assertEqual(heal[fields[column]], int(value) & 0xFFFFFFFF)
            self.assertEqual(self.patch.Dbc(merged[names[1]], 4).find(60001)[1], 900001)
            replay = dict(battle.update_files(list(merged.items())))
            self.assertEqual(replay, merged)
            after.find(900008)[4] = 0x80
            conflicting = dict(merged)
            conflicting[names[0]] = after.serialize()
            with self.assertRaisesRegex(ValueError, "Reserved heal spell 900008 conflicts"):
                battle.update_files(list(conflicting.items()))
            self.assertIn("Offensive Paladin spells", battle.DESCRIPTION)
            self.assertIn("damage dealt is reduced by 50%", battle.DESCRIPTION)
            self.assertIn("healing done is increased by 50%", battle.DESCRIPTION)
            self.assertIn("Seal of Wisdom is not modified", battle.DESCRIPTION)
            self.assertIn("3 charges", battle.DESCRIPTION)
            self.assertIn("15 seconds", battle.DESCRIPTION)
        finally:
            sys.path.remove(str(MODULE))
