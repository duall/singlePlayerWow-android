import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest


MODULE = Path(__file__).resolve().parents[2] / "modules" / "mod-lfg-expansion"


class LfgExpansionTest(unittest.TestCase):
    def test_actual_bot_level_filter(self):
        compiler = os.environ.get("CXX", "g++")
        if not shutil.which(compiler):
            self.skipTest("C++ compiler not available")

        source = (MODULE.parent / "mod-playerbots/src/Ai/Base/Actions/LfgActions.cpp").read_text()
        fragment = source.split("        uint32 minLevel = dungeon->MinLevel;", 1)[1]
        fragment = "uint32 minLevel = dungeon->MinLevel;" + fragment.split(
            "        // LFG level ranges run past the expansion cap:", 1
        )[0]
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory)
            (path / "test.cpp").write_text(r"""
#include <cassert>
#include <cstdint>
using uint32 = uint32_t;
constexpr int LFG_TYPE_RANDOM=6, LFG_TYPE_DUNGEON=1, LFG_TYPE_HEROIC=5;
#if __has_include("lfg_expansion_rules.h")
#include "lfg_expansion_rules.h"
LfgExpansion::Settings settings;
LfgExpansion::Settings const& LfgExpansion::GetSettings() { return settings; }
#endif
struct Dungeon { uint32 ID, TypeID, MinLevel, MaxLevel; };
bool Allowed(Dungeon const* dungeon, uint32 botLevel) {
    uint32 levelFiltered = 0;
    for (int once=0; once<1; ++once) {
""" + fragment + r"""
        return true;
    }
    assert(levelFiltered == 1);
    return false;
}
int main() {
    for (bool enabled : {false, true}) {
#if __has_include("lfg_expansion_rules.h")
        settings.enabled = enabled;
#else
        enabled = false;
#endif
        Dungeon classic{258, LFG_TYPE_RANDOM, 15, 58};
        Dungeon tbc{259, LFG_TYPE_RANDOM, 59, 68};
        Dungeon wrath{261, LFG_TYPE_RANDOM, 69, 80};
        Dungeon heroicTbc{260, LFG_TYPE_RANDOM, 70, 73};
        Dungeon heroicWrath{262, LFG_TYPE_RANDOM, 80, 83};
        Dungeon specific{258, LFG_TYPE_DUNGEON, 15, 58};
        Dungeon specificHeroic{259, LFG_TYPE_HEROIC, 70, 73};
        for (uint32 level=1; level<=85; ++level) {
            assert(Allowed(&classic, level) == (level>=15 && level<=(enabled ? 60u : 58u)));
            assert(Allowed(&tbc, level) == (level>=(enabled ? 61u : 59u) && level<=(enabled ? 70u : 68u)));
            assert(Allowed(&wrath, level) == (level>=(enabled ? 71u : 69u) && level<=80));
            assert(Allowed(&heroicTbc, level) == (level>=70 && level<=73));
            assert(Allowed(&heroicWrath, level) == (level>=80 && level<=83));
            assert(Allowed(&specific, level) == (level>=15 && level<=25));
            assert(Allowed(&specificHeroic, level) == (level>=70 && level<=73));
        }
    }
}
""")
            for with_module in (False, True):
                executable = path / ("filter_module" if with_module else "filter_standalone")
                includes = ["-I", str(MODULE / "src")] if with_module else []
                subprocess.run(
                    [compiler, "-std=c++17", "-Wall", "-Wextra", "-Werror",
                     "-include", "initializer_list", *includes,
                     str(path / "test.cpp"), "-o", str(executable)], check=True,
                )
                subprocess.run([str(executable)], check=True)

    def test_expansion_and_bot_queue_rules(self):
        compiler = os.environ.get("CXX", "g++")
        if not shutil.which(compiler):
            self.skipTest("C++ compiler not available")

        with tempfile.TemporaryDirectory() as directory:
            executable = Path(directory) / "lfg_expansion_test"
            subprocess.run(
                [
                    compiler, "-std=c++17", "-Wall", "-Wextra", "-Werror",
                    "-I", str(MODULE / "src"), str(MODULE / "test" / "test_rules.cpp"),
                    "-o", str(executable),
                ],
                check=True,
            )
            subprocess.run([str(executable)], check=True)


if __name__ == "__main__":
    unittest.main()
