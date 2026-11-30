import collections
import csv
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest


ROOT = Path(__file__).resolve().parents[2]
MODULE = ROOT / "modules" / "mod-bygdok-glyphs"
BASE_ITEMS = ROOT / "runtime" / "build" / "bygdok-runtime-arm64" / "sql" / "data" / "sql" / "base" / "db_world" / "item_template.sql"


class GlyphVendorCatalogTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        compiler = os.environ.get("CXX", "g++")
        if not shutil.which(compiler):
            raise unittest.SkipTest("C++17 compiler is required for glyph vendor tests")
        cls.temp = tempfile.TemporaryDirectory()
        cls.addClassCleanup(cls.temp.cleanup)
        cls.binary = Path(cls.temp.name) / "glyph_vendor_test"
        subprocess.run(
            [compiler, "-std=c++17", "-Wall", "-Wextra", "-Werror",
             str(MODULE / "tests" / "glyph_vendor_catalog_test.cpp"), "-o", str(cls.binary)],
            check=True,
        )

    def test_catalogue_rules_and_prices(self):
        subprocess.run([str(self.binary)], input="", text=True, check=True)

    def test_trainer_inventory_pricing_and_validation(self):
        executable = Path(self.temp.name) / "glyph_vendor_integration"
        subprocess.run(
            [os.environ.get("CXX", "g++"), "-std=c++17", "-Wall", "-Wextra", "-Werror",
             "-I", str(MODULE / "tests" / "vendor-stubs"),
             str(MODULE / "src" / "GlyphVendor.cpp"),
             str(MODULE / "tests" / "glyph_vendor_test.cpp"), "-o", str(executable)],
            check=True,
        )
        subprocess.run([str(executable)], check=True)

    def test_shipped_world_catalogue(self):
        if not BASE_ITEMS.exists():
            self.skipTest("packaged world item templates are not available")
        rows = []
        with BASE_ITEMS.open(encoding="utf-8") as source:
            for line in source:
                if not line.startswith("("):
                    continue
                fields = next(csv.reader(
                    [line[1:].rstrip(",;\n\r)")], quotechar="'", escapechar="\\",
                    skipinitialspace=True,
                ))
                if len(fields) > 7 and fields[1] == "16":
                    rows.append(" ".join((fields[0], fields[1], fields[2], fields[5], fields[7])))
        result = subprocess.run(
            [str(self.binary)], input="\n".join(rows), text=True, capture_output=True, check=True,
        )
        inventory = collections.defaultdict(dict)
        for line in result.stdout.splitlines():
            player_class, item, price, major, minor = map(int, line.split())
            self.assertNotIn(item, inventory[player_class])
            self.assertEqual(major + minor, 1)
            self.assertEqual(price, 2500 if major else 1000)
            inventory[player_class][item] = price
        self.assertEqual(
            {player_class: len(items) for player_class, items in inventory.items()},
            {1: 34, 2: 34, 3: 33, 4: 34, 5: 33, 6: 33, 7: 35, 8: 36, 9: 35, 11: 38},
        )
        self.assertEqual(inventory[2][41109], 2500)
        self.assertEqual(inventory[2][43368], 1000)
        self.assertEqual(inventory[11][45601], 2500)
        self.assertNotIn(45908, inventory[4])


if __name__ == "__main__":
    unittest.main()
