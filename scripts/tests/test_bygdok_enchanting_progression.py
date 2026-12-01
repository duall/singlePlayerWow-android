import subprocess
import tempfile
import unittest
from pathlib import Path


ROOT = Path(__file__).resolve().parents[2]
HEADER_DIR = ROOT / "modules" / "mod-bygdok-enchanting" / "src"


class EnchantingProgressionTest(unittest.TestCase):
    def test_explicit_mapping_fails_closed(self):
        source = """
            #include "EnchantingProgression.h"
            using BygdokEnchanting::ProgressionStage;
            static_assert(ProgressionStage(7420).has_value());
            static_assert(*ProgressionStage(7420) == 0);
            static_assert(*ProgressionStage(7418) == 0);
            static_assert(*ProgressionStage(7454) == 0);
            static_assert(*ProgressionStage(7457) == 0);
            static_assert(*ProgressionStage(7745) == 0);
            static_assert(*ProgressionStage(7748) == 0);
            static_assert(*ProgressionStage(7779) == 0);
            static_assert(*ProgressionStage(7861) == 0);
            static_assert(*ProgressionStage(7863) == 0);
            static_assert(*ProgressionStage(27975) == 8);
            static_assert(*ProgressionStage(27981) == 8);
            static_assert(*ProgressionStage(27982) == 8);
            static_assert(*ProgressionStage(27984) == 8);
            static_assert(*ProgressionStage(34010) == 8);
            static_assert(*ProgressionStage(42974) == 11);
            static_assert(*ProgressionStage(64441) == 14);
            static_assert(*ProgressionStage(64579) == 14);
            static_assert(!ProgressionStage(0).has_value());
            static_assert(!ProgressionStage(20008).has_value());
            static_assert(!ProgressionStage(4294967295u).has_value());
            int main() {}
        """
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp)
            (path / "test.cpp").write_text(source, encoding="utf-8")
            subprocess.run(
                ["g++", "-std=c++17", "-Wall", "-Wextra", "-Werror",
                 "-I", str(HEADER_DIR), str(path / "test.cpp"), "-o", str(path / "test")],
                check=True,
            )
            subprocess.run([str(path / "test")], check=True)


if __name__ == "__main__":
    unittest.main()
