import subprocess
import tempfile
import unittest
from pathlib import Path


ROOT = Path(__file__).resolve().parents[2]
SOURCE = ROOT / "modules" / "mod-bygdok-enchanting" / "src" / "BygdokEnchanting.cpp"
HEADERS = (
    "DBCStores.h", "DBCStructure.h", "DatabaseEnv.h", "Item.h", "Log.h", "ObjectMgr.h",
    "QueryResult.h", "SpellInfo.h", "SpellMgr.h", "WorldScript.h",
)

STUBS = r"""
#include <array>
#include <cstdint>
#include <map>
#include <vector>
using uint8 = std::uint8_t;
using uint32 = std::uint32_t;
constexpr uint32 SKILL_ENCHANTING = 333;
constexpr uint32 SPELL_EFFECT_ENCHANT_ITEM = 53;
constexpr uint32 SPELL_EFFECT_LEARN_SPELL = 36;
constexpr uint32 ENCHANTMENT_CAN_SOULBOUND = 1;
constexpr uint32 ITEM_CLASS_RECIPE = 9, ITEM_SUBCLASS_ENCHANTING_FORMULA = 8;
constexpr uint32 ITEM_SPELLTRIGGER_ON_USE = 0, ITEM_SPELLTRIGGER_LEARN_SPELL_ID = 6;
struct SkillLineAbilityEntry { uint32 Spell; };
struct SpellEffectInfo { uint32 Effect = 0; int MiscValue = 0; uint32 TriggerSpell = 0; };
struct SpellInfo {
    uint32 Id = 0;
    std::array<SpellEffectInfo, 3> Effects{};
    std::array<int, 8> Reagent{};
    std::array<uint32, 8> ReagentCount{};
    auto const& GetEffects() const { return Effects; }
    bool IsAbilityOfSkillType(uint32) const { return true; }
};
struct SpellItemEnchantmentEntry { uint32 requiredSkill = 0; uint32 slot = 0; };
struct EnchantStore {
    std::map<int, SpellItemEnchantmentEntry> entries;
    SpellItemEnchantmentEntry const* LookupEntry(int id) const {
        auto it = entries.find(id); return it == entries.end() ? nullptr : &it->second;
    }
} sSpellItemEnchantmentStore;
struct SpellStore {
    std::map<uint32, SpellInfo> entries;
    SpellInfo const* GetSpellInfo(uint32 id) const {
        auto it = entries.find(id); return it == entries.end() ? nullptr : &it->second;
    }
} spellStore;
auto* sSpellMgr = &spellStore;
struct ObjectStore {
    struct Item {
        uint32 Class = 0, SubClass = 0;
        int32_t BuyPrice = 0;
        struct ItemSpell { int SpellId = 0; uint32 SpellTrigger = 0; };
        std::array<ItemSpell, 5> Spells{};
    };
    std::map<uint32, Item> items;
    Item const* GetItemTemplate(uint32 id) const {
        auto it = items.find(id); return it == items.end() ? nullptr : &it->second;
    }
    auto const* GetItemTemplateStore() const { return &items; }
} objectStore;
auto* sObjectMgr = &objectStore;
struct Field {
    uint32 value = 0;
    template <class T> T Get() const { return T(value); }
};
struct FakeQuery {
    std::vector<std::array<Field, 2>> rows;
    std::size_t index = 0;
    Field* Fetch() { return rows[index].data(); }
    bool NextRow() { return ++index < rows.size(); }
};
struct Database {
    FakeQuery result;
    FakeQuery* Query(char const*) { result.index = 0; return result.rows.empty() ? nullptr : &result; }
} WorldDatabase;
using QueryResult = FakeQuery*;
std::vector<SkillLineAbilityEntry const*> abilities;
auto const& GetSkillLineAbilitiesBySkillLine(uint32) { return abilities; }
struct WorldScript {
    explicit WorldScript(char const*) {}
    virtual ~WorldScript() = default;
    virtual void OnStartup() {}
};
#define LOG_INFO(...) ((void)0)
#define LOG_ERROR(...) ((void)0)
#define LOG_DEBUG(...) ((void)0)
"""

HARNESS = r"""
#include <cassert>
#include "BygdokEnchanting.cpp"
int main() {
    SkillLineAbilityEntry known{7420}, unknown{20008}, missing{9};
    abilities = {&known, &known, &unknown, &missing};
    objectStore.items[10940] = {};
    WorldDatabase.result.rows = {std::array<Field, 2>{Field{7420}, Field{50}}};
    sSpellItemEnchantmentStore.entries[41] = {};
    SpellInfo spell;
    spell.Id = 7420;
    spell.Effects[0] = {SPELL_EFFECT_ENCHANT_ITEM, 41};
    spell.Reagent[0] = 10940;
    spell.ReagentCount[0] = 1;
    spellStore.entries[7420] = spell;
    spell.Id = 20008;
    spellStore.entries[20008] = spell;
    BuildCatalogue();
    assert(recipes.size() == 1 && recipes[0].spell->Id == 7420);
    assert(recipes[0].acquisitionCost == 50);
    assert(recipes[0].stage == 0 && recipes[0].reagents.at(10940) == 1);
    spellStore.entries[7420].Reagent[1] = 10940;
    spellStore.entries[7420].ReagentCount[1] = 2;
    BuildCatalogue();
    assert(recipes.size() == 1 && recipes[0].reagents.at(10940) == 3);
    spellStore.entries[7420].ReagentCount[1] = UINT32_MAX;
    BuildCatalogue();
    assert(recipes.empty());
    spellStore.entries[7420].ReagentCount[1] = 0;
    BuildCatalogue();
    assert(recipes.empty());
    spellStore.entries[7420].Reagent[1] = 0;
    sSpellItemEnchantmentStore.entries[41].requiredSkill = 333;
    BuildCatalogue();
    assert(recipes.empty());
    sSpellItemEnchantmentStore.entries[41].requiredSkill = 0;
    sSpellItemEnchantmentStore.entries[41].slot = ENCHANTMENT_CAN_SOULBOUND;
    BuildCatalogue();
    assert(recipes.empty());
    sSpellItemEnchantmentStore.entries[41].slot = 0;
    spellStore.entries[7420].Effects[1] = {17, 0};
    BuildCatalogue();
    assert(recipes.empty());
    spellStore.entries[7420].Effects[1] = {};
    auto& formula = objectStore.items[500];
    formula.Class = ITEM_CLASS_RECIPE;
    formula.SubClass = ITEM_SUBCLASS_ENCHANTING_FORMULA;
    formula.BuyPrice = 200;
    formula.Spells[1] = {7420, ITEM_SPELLTRIGGER_LEARN_SPELL_ID};
    BuildCatalogue(); assert(recipes.size() == 1 && recipes[0].acquisitionCost == 50);
    WorldDatabase.result.rows = {std::array<Field, 2>{Field{20008}, Field{100}}};
    BuildCatalogue(); assert(recipes.size() == 1 && recipes[0].acquisitionCost == 200);
    formula.BuyPrice = 0;
    BuildCatalogue(); assert(recipes.empty());
    formula.BuyPrice = -1;
    BuildCatalogue(); assert(recipes.empty());
    formula.BuyPrice = 200;
    WorldDatabase.result.rows = {std::array<Field, 2>{Field{7420}, Field{0}}};
    BuildCatalogue(); assert(recipes.empty());
    objectStore.items.clear();
    BuildCatalogue();
    assert(recipes.empty());
}
"""


class EnchantingCatalogueTest(unittest.TestCase):
    def test_discovery_and_fail_closed_filters(self):
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp)
            for name in HEADERS:
                (path / name).write_text("", encoding="utf-8")
            (path / "stubs.h").write_text(STUBS, encoding="utf-8")
            (path / "test.cpp").write_text(HARNESS, encoding="utf-8")
            subprocess.run(
                ["g++", "-std=c++17", "-Wall", "-Wextra", "-Werror",
                 "-I", str(path), "-I", str(SOURCE.parent), "-include", str(path / "stubs.h"),
                 str(path / "test.cpp"), "-o", str(path / "test")],
                check=True,
            )
            subprocess.run([str(path / "test")], check=True)


if __name__ == "__main__":
    unittest.main()
