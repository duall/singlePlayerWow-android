import subprocess
import tempfile
import unittest
from pathlib import Path


ROOT = Path(__file__).resolve().parents[2]
IP_SOURCE = ROOT / "modules" / "mod-individual-progression" / "src" / "IndividualProgression.cpp"
SERVICE_SOURCE = ROOT / "modules" / "mod-bygdok-enchanting" / "src" / "EnchantingService.cpp"

HARNESS = r"""
#include <cassert>
#include <cstdint>
#include "EnchantingProgression.h"
using uint8 = std::uint8_t;
enum ProgressionState : uint8 { START = 0, KARA = 8, ZA = 11, ULDUAR = 14 };
constexpr int SETTING_PROGRESSION_STATE = 0;
struct Player {
    uint8 stage = 0;
    struct Setting { uint8 value; };
    Setting GetPlayerSetting(char const*, int) const { return {stage}; }
};
struct IndividualProgression {
    bool enabled = true, realmWideProgression = false, excluded = false;
    uint8 realmProgressionStage = 0, progressionLimit = 0;
    bool hasPassedProgression(Player*, ProgressionState) const;
    bool isExcludedFromProgression(Player*) const { return excluded && !realmWideProgression; }
};
IndividualProgression progression;
auto* sIndividualProgression = &progression;
struct Recipe { uint8 stage; };
"""

TEST = r"""
int main() {
    Player p;
    Recipe kara{KARA}, za{ZA}, ulduar{ULDUAR};
    p.stage = 7; assert(!Available(&p, kara));
    p.stage = 8; assert(Available(&p, kara) && !Available(&p, za));
    p.stage = 11; assert(Available(&p, za) && !Available(&p, ulduar));
    p.stage = 14; assert(Available(&p, ulduar));
    progression.progressionLimit = 11;
    assert(Available(&p, kara) && !Available(&p, za));
    progression.realmWideProgression = true;
    progression.realmProgressionStage = 8; p.stage = 18;
    assert(Available(&p, kara) && !Available(&p, za));
    progression.realmProgressionStage = 14; p.stage = 0;
    assert(Available(&p, kara) && Available(&p, za) && Available(&p, ulduar));
    progression.realmWideProgression = false;
    progression.excluded = true;
    assert(Available(&p, ulduar));
    progression.excluded = false;
    progression.enabled = false;
    assert(Available(&p, ulduar));
    progression.enabled = true;
    progression.progressionLimit = 0;
    for (auto const& mapping : BygdokEnchanting::Mappings) {
        Recipe recipe{*BygdokEnchanting::ProgressionStage(mapping.spell)};
        for (bool realm : {false, true}) {
            progression.realmWideProgression = realm;
            p.stage = mapping.stage;
            progression.realmProgressionStage = mapping.stage;
            assert(Available(&p, recipe));
            if (mapping.stage) {
                p.stage = mapping.stage - 1;
                progression.realmProgressionStage = mapping.stage - 1;
                assert(!Available(&p, recipe));
            }
        }
    }
}
"""


class EnchantingProgressionModesTest(unittest.TestCase):
    def test_real_progression_authority_and_service_integration(self):
        ip = IP_SOURCE.read_text(encoding="utf-8")
        authority = ip[ip.index("bool IndividualProgression::hasPassedProgression("):
                       ip.index("bool IndividualProgression::isExcludedFromProgression(")]
        service = SERVICE_SOURCE.read_text(encoding="utf-8")
        availability = service[service.index("bool Available("):service.index("bool Eligible(")]
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp)
            (path / "test.cpp").write_text(HARNESS + authority + availability + TEST, encoding="utf-8")
            subprocess.run(
                ["g++", "-std=c++17", "-Wall", "-Wextra", "-Werror", "-I", str(SERVICE_SOURCE.parent),
                 str(path / "test.cpp"), "-o", str(path / "test")],
                check=True,
            )
            subprocess.run([str(path / "test")], check=True)


if __name__ == "__main__":
    unittest.main()
