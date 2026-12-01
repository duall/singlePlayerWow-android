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
#include <sstream>
#include <string>
using uint32 = std::uint32_t;
constexpr uint32 MAX_ITEM_QUALITY = 3;
constexpr uint32 ItemQualityColors[] = {0xff9d9d9d, 0xffffffff, 0xff1eff00};
struct ItemTemplate { uint32 ItemId = 0, Quality = 0; std::string Name1; };
struct SpellInfo { uint32 Id = 0; const char* SpellName[1]{}; };
struct SpellItemEnchantmentEntry { const char* description[1]{}; };
struct Recipe {
    SpellInfo const* spell;
    SpellItemEnchantmentEntry const* enchantment;
    std::map<uint32, uint32> reagents;
};
struct Objects {
    std::map<uint32, ItemTemplate> items;
    ItemTemplate const* GetItemTemplate(uint32 id) const {
        auto it = items.find(id); return it == items.end() ? nullptr : &it->second;
    }
} objects;
auto* sObjectMgr = &objects;
struct EnchantStore {
    std::map<uint32, SpellItemEnchantmentEntry> entries;
    SpellItemEnchantmentEntry const* LookupEntry(uint32 id) const {
        auto it = entries.find(id); return it == entries.end() ? nullptr : &it->second;
    }
} sSpellItemEnchantmentStore;
#define LOG_ERROR(...) ((void)0)
"""

TEST = r"""
int main() {
    ItemTemplate item{1, 2, "Burnished Tunic"};
    assert(ColoredItemName(item) == "|cff1eff00Burnished Tunic|r");
    item.Quality = 1;
    assert(ColoredItemName(item) == "|cffffffffBurnished Tunic|r");
    item.Quality = MAX_ITEM_QUALITY;
    assert(ColoredItemName(item) == "Burnished Tunic");
    SpellInfo spell{7420, {"Enchant Chest - Minor Health"}};
    SpellItemEnchantmentEntry enchant{{"+5 Health"}};
    Recipe recipe{&spell, &enchant, {{10940, 2}, {10938, 1}}};
    assert(RecipeName(recipe) == "Enchant Chest - Minor Health (+5 Health)");
    assert(CurrentEnchantment(0) == "Not enchanted");
    assert(CurrentEnchantment(2) == "Currently enchanted");
    sSpellItemEnchantmentStore.entries[2] = enchant;
    assert(CurrentEnchantment(2) == "Current enchantment: +5 Health");
    objects.items[10940] = {10940, 1, "Strange Dust"};
    objects.items[10938] = {10938, 1, "Lesser Magic Essence"};
    assert(ReagentList(recipe, ", ") == "1 x Lesser Magic Essence, 2 x Strange Dust");
    objects.items.erase(10938);
    assert(ReagentList(recipe, ", ").empty());
    enchant.description[0] = "";
    assert(RecipeName(recipe) == "Enchant Chest - Minor Health");
    enchant.description[0] = "Minor Health";
    assert(RecipeName(recipe) == "Enchant Chest - Minor Health");
}
"""

MENU_HARNESS = r"""
#include <vector>
using uint8 = std::uint8_t;
constexpr uint32 PERM_ENCHANTMENT_SLOT = 0, EQUIPMENT_SLOT_START = 0, INVENTORY_SLOT_ITEM_END = 2;
constexpr uint32 INVENTORY_SLOT_BAG_0 = 0, INVENTORY_SLOT_BAG_START = 2, INVENTORY_SLOT_BAG_END = 2;
constexpr uint32 PageSize = 25, SelectItem = 2, SelectRecipe = 3, Page = 4;
constexpr uint32 PayWithMaterials = 5, PayWithGold = 6, Back = 7;
struct Guid {
    uint32 value = 0;
    void Clear() { value = 0; }
};
struct Item {
    ItemTemplate proto;
    uint32 enchant = 0;
    Guid GetGUID() const { return {1}; }
    ItemTemplate const* GetTemplate() const { return &proto; }
    uint32 GetEnchantmentId(uint32) const { return enchant; }
};
struct Bag {
    uint32 GetBagSize() const { return 0; }
    Item* GetItemByPos(uint32) { return nullptr; }
};
struct Player {
    Item* item = nullptr;
    Item* GetItemByPos(uint32, uint32 slot) { return slot == 0 ? item : nullptr; }
    Item* GetItemByGuid(Guid id) { return id.value == 1 ? item : nullptr; }
    Bag* GetBagByPos(uint8) { return nullptr; }
    Player* GetSession() { return this; }
};
struct Creature {};
struct State {
    Guid item;
    uint32 spell = 0, oldEnchant = 0, page = 0, quotedFee = 0, quotedTotal = 0;
    bool trainerPriceAvailable = false;
    std::vector<Guid> items;
    std::vector<uint32> spells;
};
namespace BygdokEnchanting {
std::vector<Recipe> recipes;
std::vector<Recipe> const& Catalogue() { return recipes; }
}
struct Option { std::string text, confirmation; uint32 action; };
std::vector<Option> options;
std::string error;
void Error(Player*, char const* message) { error = message; }
void ClearGossipMenuFor(Player*) { options.clear(); }
void SendMenu(Player*, Creature*) {}
void AddOption(Player*, State&, std::string const& text, uint32 action, std::string const& confirm = "") {
    options.push_back({text, confirm, action});
}
bool Eligible(Player*, Item* item, Recipe const&) { return item != nullptr; }
Recipe const* FindRecipe(uint32 id) {
    for (auto const& recipe : BygdokEnchanting::recipes) if (recipe.spell->Id == id) return &recipe;
    return nullptr;
}
bool ServicePrice(Recipe const&, uint32& value) { value = 65; return true; }
bool Price(Recipe const&, uint32 fee, uint32& total) { total = fee + 600; return true; }
std::string FormatMoney(uint32 value) { return std::to_string(value) + "c"; }
struct ChatHandler {
    explicit ChatHandler(Player*) {}
    void SendSysMessage(char const*) {}
};
"""

MENU_TEST = r"""
int main() {
    Item item{{1, 2, "Burnished Tunic"}, 2};
    sSpellItemEnchantmentStore.entries[2] = {{"+3 Stamina"}};
    SpellInfo spell{7420, {"Enchant Chest - Minor Health"}};
    SpellItemEnchantmentEntry enchant{{"+5 Health"}};
    objects.items[10940] = {10940, 1, "Strange Dust"};
    BygdokEnchanting::recipes.push_back({&spell, &enchant, {{10940, 2}}});
    Player player{&item}; Creature creature; State state;
    Items(&player, &creature, state, 0);
    assert(options.size() == 1);
    assert(options[0].text == "|cff1eff00Burnished Tunic|r (Current enchantment: +3 Stamina)");
    state.item = {1}; state.oldEnchant = 2;
    Spells(&player, &creature, state, 0);
    assert(options[0].text == "Enchant Chest - Minor Health (+5 Health)");
    Quote(&player, &creature, state, BygdokEnchanting::recipes[0]);
    assert(options.size() == 3 && options[0].action == PayWithMaterials);
    assert(options[0].text == "I supply materials (65c): 2 x Strange Dust");
    assert(options[1].text == "Trainer supplies materials (665c)");
    assert(options[0].confirmation.find("Current enchantment: +3 Stamina. This enchantment will be replaced.") != std::string::npos);
    assert(options[1].confirmation.find("Materials: 2 x Strange Dust") != std::string::npos);
    item.enchant = 0; state.oldEnchant = 0;
    Quote(&player, &creature, state, BygdokEnchanting::recipes[0]);
    assert(options[0].confirmation.find("Not enchanted.") != std::string::npos);
    assert(options[0].confirmation.find("will be replaced") == std::string::npos);
    objects.items.clear();
    Quote(&player, &creature, state, BygdokEnchanting::recipes[0]);
    assert(error == "Required material information is unavailable.");
}
"""


class EnchantingLabelTest(unittest.TestCase):
    def test_labels_use_native_quality_enchantment_and_reagent_data(self):
        source = SOURCE.read_text(encoding="utf-8")
        helpers = source[source.index("std::string ColoredItemName("):source.index("void Items(")]
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp)
            (path / "test.cpp").write_text(HARNESS + helpers + TEST, encoding="utf-8")
            subprocess.run(
                ["g++", "-std=c++17", "-Wall", "-Wextra", "-Werror",
                 str(path / "test.cpp"), "-o", str(path / "test")],
                check=True,
            )
            subprocess.run([str(path / "test")], check=True)

    def test_item_spell_and_payment_menus(self):
        source = SOURCE.read_text(encoding="utf-8")
        helpers = source[source.index("std::string ColoredItemName("):source.index("void Items(")]
        menus = source[source.index("void Items("):source.index("void Purchase(")]
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp)
            (path / "test.cpp").write_text(HARNESS + MENU_HARNESS + helpers + menus + MENU_TEST, encoding="utf-8")
            subprocess.run(
                ["g++", "-std=c++17", "-Wall", "-Wextra", "-Werror",
                 str(path / "test.cpp"), "-o", str(path / "test")],
                check=True,
            )
            subprocess.run([str(path / "test")], check=True)


if __name__ == "__main__":
    unittest.main()
