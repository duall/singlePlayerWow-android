import subprocess
import tempfile
import unittest
from pathlib import Path


ROOT = Path(__file__).resolve().parents[2]
SOURCE = ROOT / "modules" / "mod-bygdok-enchanting" / "src" / "EnchantingService.cpp"

HARNESS = r"""
#include <cassert>
#include <cstdint>
#include <map>
#include <vector>
using uint32 = std::uint32_t;
constexpr uint32 SKILL_ENCHANTING = 333, UNIT_NPC_FLAG_TRAINER = 16;
struct SpellEffectInfo { uint32 TriggerSpell = 0; };
struct SpellInfo {
    bool enchanting = false;
    std::vector<SpellEffectInfo> effects;
    bool IsAbilityOfSkillType(uint32 skill) const { return skill == SKILL_ENCHANTING && enchanting; }
    auto const& GetEffects() const { return effects; }
};
namespace Trainer {
enum class Type { Class, Tradeskill };
struct Spell { uint32 ReqSkillLine = 0, SpellId = 0; };
struct Trainer {
    Type type = Type::Tradeskill;
    uint32 requirement = 0;
    std::vector<Spell> spells;
    Type GetTrainerType() const { return type; }
    uint32 GetTrainerRequirement() const { return requirement; }
    auto const& GetSpells() const { return spells; }
};
}
struct Creature {
    uint32 flags = UNIT_NPC_FLAG_TRAINER, entry = 1;
    bool HasNpcFlag(uint32 flag) const { return flags & flag; }
    uint32 GetEntry() const { return entry; }
};
struct Objects {
    std::map<uint32, Trainer::Trainer> trainers;
    Trainer::Trainer const* GetTrainer(uint32 id) const {
        auto it = trainers.find(id); return it == trainers.end() ? nullptr : &it->second;
    }
} objects;
auto* sObjectMgr = &objects;
struct SpellManager {
    std::map<uint32, SpellInfo> spells;
    SpellInfo const* GetSpellInfo(uint32 id) const {
        auto it = spells.find(id); return it == spells.end() ? nullptr : &it->second;
    }
} spellManager;
auto* sSpellMgr = &spellManager;
"""

TEST = r"""
int main() {
    Creature c;
    assert(!IsEnchantingTrainer(nullptr));
    assert(!IsEnchantingTrainer(&c));
    auto& trainer = objects.trainers[1];
    assert(!IsEnchantingTrainer(&c));
    trainer.requirement = SKILL_ENCHANTING;
    assert(IsEnchantingTrainer(&c));
    c.flags = 0; assert(!IsEnchantingTrainer(&c)); c.flags = UNIT_NPC_FLAG_TRAINER;
    trainer.type = Trainer::Type::Class; assert(!IsEnchantingTrainer(&c));
    trainer.type = Trainer::Type::Tradeskill; trainer.requirement = 0;
    trainer.spells = {{SKILL_ENCHANTING, 1}};
    assert(IsEnchantingTrainer(&c));
    trainer.spells = {{0, 1}};
    assert(!IsEnchantingTrainer(&c));
    spellManager.spells[1] = {true, {}};
    assert(IsEnchantingTrainer(&c));
    spellManager.spells[1] = {false, {{2}}};
    assert(!IsEnchantingTrainer(&c));
    spellManager.spells[2] = {true, {}};
    assert(IsEnchantingTrainer(&c));
    spellManager.spells[2].enchanting = false;
    assert(!IsEnchantingTrainer(&c));
}
"""


class EnchantingTrainerTest(unittest.TestCase):
    def test_effective_trainer_detection(self):
        source = SOURCE.read_text(encoding="utf-8")
        detection = source[source.index("bool IsEnchantingTrainer("):source.index("bool Available(")]
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp)
            (path / "test.cpp").write_text(HARNESS + detection + TEST, encoding="utf-8")
            subprocess.run(
                ["g++", "-std=c++17", "-Wall", "-Wextra", "-Werror",
                 str(path / "test.cpp"), "-o", str(path / "test")],
                check=True,
            )
            subprocess.run([str(path / "test")], check=True)


if __name__ == "__main__":
    unittest.main()
