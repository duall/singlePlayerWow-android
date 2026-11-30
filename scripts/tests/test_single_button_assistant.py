import os
import json
from pathlib import Path
import re
import shutil
import subprocess
import tempfile
import unittest
import xml.etree.ElementTree as ET


ROOT = Path(__file__).resolve().parents[2]
TESTS = ROOT / "modules" / "mod-single-button-assistant" / "tests"
DEFAULT_ROTATION = (
    ROOT / "modules" / "mod-single-button-assistant" / "data" /
    "rotation-defaults" / "class-2" / "spec-2.json"
)


class SingleButtonAssistantTest(unittest.TestCase):
    def test_condition_catalogs_match_engine_and_schema(self):
        engine_path = ROOT / "modules" / "mod-single-button-assistant" / "src" / "RotationEngine.h"
        store_path = (
            ROOT / "android" / "app" / "src" / "main" / "java" / "com" /
            "denartes" / "bygdoketernal" / "realm" / "RealmSbaRotationStore.kt"
        )
        schema_path = ROOT / "modules" / "mod-single-button-assistant" / "data" / "rotation.schema.json"
        engine = engine_path.read_text(encoding="utf-8").split("GetConditionMetadata()", 1)[1]
        engine = engine.split("return metadata", 1)[0]
        engine_ids = set(re.findall(r'\{\s*"([A-Za-z][A-Za-z0-9]+)"\s*,\s*"[^"]+"\s*,\s*"[^"]+"\s*,', engine))
        store = store_path.read_text(encoding="utf-8")
        store_ids = set(re.findall(r'SbaConditionMetadata\("([A-Za-z][A-Za-z0-9]+)"', store))
        with schema_path.open(encoding="utf-8") as source:
            schema = json.load(source)
        schema_ids = set(schema["$defs"]["condition"]["oneOf"][1]["properties"]["type"]["enum"])

        self.assertEqual(engine_ids, store_ids)
        self.assertEqual(engine_ids, schema_ids)

    def test_default_rotations_cover_wotlk_classes_and_specialisations(self):
        rotation_files = sorted(DEFAULT_ROTATION.parents[1].glob("class-*/spec-*.json"))
        self.assertEqual(len(rotation_files), 30)
        for path in rotation_files:
            with self.subTest(path=path):
                with path.open(encoding="utf-8") as source:
                    document = json.load(source)
                self.assertEqual(document["schemaVersion"], 1)
                self.assertGreater(document["classId"], 0)
                self.assertIn(document["specialisationIndex"], (0, 1, 2))
                self.assertEqual(path.parent.name, f"class-{document['classId']}")
                self.assertEqual(path.stem, f"spec-{document['specialisationIndex']}")
                self.assertEqual(sum(bool(profile.get("fallback")) for profile in document["profiles"]), 1)
                fallback = next(profile for profile in document["profiles"] if profile.get("fallback"))
                all_ability_ids = []
                for scenario in ("singleTarget", "cleave", "aoe"):
                    self.assertTrue(
                        fallback["rotations"][scenario],
                        f"Fallback has no abilities for {scenario}",
                    )
                    ability_ids = [entry["id"] for entry in fallback["rotations"][scenario]]
                    self.assertEqual(len(ability_ids), len(set(ability_ids)))
                    all_ability_ids.extend(ability_ids)
                    for entry in fallback["rotations"][scenario]:
                        self.assertTrue(entry["id"])
                        self.assertGreater(entry["spellId"], 0)
                        self.assertIsInstance(entry["enabled"], bool)
                        self.assertEqual(entry["rankSelection"], "highestLearned")
                        self.assertIn(entry["target"], ("currentTarget", "self", "pet"))
                self.assertEqual(len(all_ability_ids), len(set(all_ability_ids)))

    def test_sba_is_not_integrated_with_playerbots(self):
        paladin_root = ROOT / "modules" / "mod-playerbots" / "src" / "Ai" / "Class" / "Paladin"
        integration_files = [
            paladin_root / "Actions" / "PaladinActions.cpp",
            paladin_root / "Actions" / "PaladinActions.h",
            paladin_root / "PaladinAiObjectContext.cpp",
            paladin_root / "Strategy" / "DpsPaladinStrategy.cpp",
            paladin_root / "Strategy" / "OffhealRetPaladinStrategy.cpp",
        ]
        forbidden = ("BygdokSBA", "CastSbaRotationAction", "sba rotation", "mod-single-button-assistant/src/RotationEngine.h")
        for path in integration_files:
            with self.subTest(path=path):
                source = path.read_text(encoding="utf-8")
                self.assertFalse(any(token in source for token in forbidden))

    def test_addon_declares_macro_and_keybinding_actions(self):
        addon = ROOT / "client-addons" / "BygdokAssistant"
        toc = (addon / "BygdokAssistant.toc").read_text(encoding="utf-8")
        self.assertIn("BygdokAssistant.lua", toc)
        self.assertNotIn("Bindings.xml", toc)
        bindings = ET.parse(addon / "Bindings.xml").getroot()
        binding = bindings.find("Binding")
        self.assertIsNotNone(binding)
        self.assertEqual(binding.attrib["name"], "CLICK BygdokAssistantAction:LeftButton")
        lua = (addon / "BygdokAssistant.lua").read_text(encoding="utf-8")
        self.assertIn("BINDING_HEADER_BYGDOKASSISTANT", lua)
        self.assertIn('BINDING_NAME_CLICK BygdokAssistantAction:LeftButton', lua)
        self.assertIn('CreateFrame("Button", "BygdokAssistantAction"', lua)
        self.assertIn('action:SetScript("OnClick", SendPress)', lua)

    def test_request_and_spell_selection(self):
        compiler = os.environ.get("CXX", "g++")
        if not shutil.which(compiler):
            self.skipTest("C++ compiler not available")

        with tempfile.TemporaryDirectory() as directory:
            executable = Path(directory) / "assistant_test"
            rotation_directory = Path(directory) / "rotations"
            shutil.copytree(DEFAULT_ROTATION.parents[1], rotation_directory / "defaults")
            with DEFAULT_ROTATION.open(encoding="utf-8") as source:
                document = json.load(source)
            self.assertEqual(document["schemaVersion"], 1)
            self.assertEqual(document["profiles"][-1]["fallback"], True)
            subprocess.run(
                [
                    compiler, "-std=c++17", "-Wall", "-Wextra", "-Werror",
                    "-I", str(TESTS / "stubs"), str(TESTS / "assistant_test.cpp"),
                    "-o", str(executable),
                ],
                check=True,
            )
            subprocess.run([str(executable), str(rotation_directory)], check=True)
            with (rotation_directory / "catalog" / "references.json").open(encoding="utf-8") as source:
                reference_catalog = json.load(source)
            self.assertEqual(reference_catalog["schemaVersion"], 1)
            self.assertIn(
                {"id": 81001, "name": 'SBA "Catalog"\nTest Item'},
                reference_catalog["items"],
            )
            with (rotation_directory / "catalog" / "conditions.json").open(encoding="utf-8") as source:
                condition_catalog = json.load(source)
            self.assertEqual(condition_catalog["schemaVersion"], 1)
            self.assertEqual(len(condition_catalog["conditions"]), 43)
            self.assertTrue(all(entry["operators"] for entry in condition_catalog["conditions"]))
            self.assertTrue(all("parameters" in entry for entry in condition_catalog["conditions"]))
            condition_by_id = {entry["id"]: entry for entry in condition_catalog["conditions"]}
            self.assertEqual(
                condition_by_id["auraPresent"]["parameters"],
                [{"name": "spellId", "type": "reference", "required": True, "catalog": "spells",
                  "minimum": 1, "maximum": 4294967295}],
            )
            self.assertEqual(
                condition_by_id["healthPercent"]["parameters"],
                [{"name": "value", "type": "number", "required": True, "minimum": 0, "maximum": 100}],
            )
            self.assertEqual(
                {entry["id"] for entry in condition_catalog["conditions"]},
                set(json.loads((ROOT / "modules" / "mod-single-button-assistant" / "data" /
                                "rotation.schema.json").read_text(encoding="utf-8"))
                    ["$defs"]["condition"]["oneOf"][1]["properties"]["type"]["enum"]),
            )


if __name__ == "__main__":
    unittest.main()
