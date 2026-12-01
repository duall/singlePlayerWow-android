import subprocess
import tempfile
import unittest
from pathlib import Path


ROOT = Path(__file__).resolve().parents[2]
SOURCE = ROOT / "modules" / "mod-bygdok-enchanting" / "src" / "EnchantingService.cpp"

HARNESS = r"""
#include <array>
#include <atomic>
#include <cassert>
#include <cmath>
#include <cstdint>
#include <limits>
#include <map>
#include <optional>
#include <string>
#include <vector>
using uint8 = uint8_t;
using uint32 = uint32_t;
using int32 = int32_t;
using uint64 = uint64_t;
struct Guid {
    uint32 value = 0;
    bool operator==(Guid rhs) const { return value == rhs.value; }
    bool operator!=(Guid rhs) const { return value != rhs.value; }
};
constexpr int EQUIP_ERR_OK = 0, ITEM_CLASS_ARMOR = 1, ITEM_CLASS_WEAPON = 2;
constexpr int PERM_ENCHANTMENT_SLOT = 0, SPELL_ATTR2_ALLOW_LOW_LEVEL_BUFF = 1;
constexpr int ITEM_ENCHANTMENT_TYPE_PRISMATIC_SOCKET = 2, ITEM_ENCHANTMENT_TYPE_USE_SPELL = 3;
constexpr int ITEM_SPELLTRIGGER_ON_USE = 1, ITEM_SPELLTRIGGER_ON_NO_DELAY_USE = 2;
constexpr int INVENTORY_SLOT_ITEM_START = 0, INVENTORY_SLOT_ITEM_END = 4;
constexpr int KEYRING_SLOT_START = 4, CURRENCYTOKEN_SLOT_END = 6;
constexpr int INVENTORY_SLOT_BAG_START = 6, INVENTORY_SLOT_BAG_END = 8, INVENTORY_SLOT_BAG_0 = 0;
enum ProgressionState { START = 0, LATER = 1 };
struct SpellInfo {
    uint32 Id = 0, BaseLevel = 0;
    bool low = false;
    bool HasAttribute(int) const { return low; }
};
struct SpellItemEnchantmentEntry {
    uint32 ID = 0, requiredLevel = 0;
    std::array<uint32, 3> type{};
};
struct ItemTemplate {
    uint32 Class = ITEM_CLASS_ARMOR, RequiredLevel = 0, ItemLevel = 1, SellPrice = 0;
    std::string Name1;
    struct Spell { uint32 SpellId = 0, SpellTrigger = 0; };
    std::array<Spell, 5> Spells{};
};
struct Item {
    Guid owner{1};
    uint32 entry = 0, count = 1, enchant = 0, pos = 0;
    bool trade = false, fit = true, vellum = false, m_lootGenerated = false;
    ItemTemplate proto;
    Guid GetOwnerGUID() const { return owner; }
    bool IsInTrade() const { return trade; }
    uint32 GetPos() const { return pos; }
    bool IsWeaponVellum() const { return vellum; }
    bool IsArmorVellum() const { return vellum; }
    bool IsFitToSpellRequirements(SpellInfo const*) const { return fit; }
    uint32 GetEnchantmentId(int) const { return enchant; }
    ItemTemplate const* GetTemplate() const { return &proto; }
    uint32 GetEntry() const { return entry; }
    uint32 GetCount() const { return count; }
    void SetEnchantment(int, uint32 id, int, int, Guid) { enchant = id; }
    void ClearSoulboundTradeable(void*) {}
};
struct Bag {
    std::vector<Item*> items;
    uint32 GetBagSize() const { return items.size(); }
    Item* GetItemByPos(uint32 i) const { return items.at(i); }
};
struct Player {
    Guid guid{1};
    uint32 level = 80, money = 0;
    bool canUse = true, bank = false, rejectPayment = false;
    std::array<Item*, 8> items{};
    std::array<Bag*, 8> bags{};
    Item* target = nullptr;
    Guid GetGUID() const { return guid; }
    uint32 GetLevel() const { return level; }
    bool IsBankPos(uint32) const { return bank; }
    int CanUseItem(Item*) const { return canUse ? EQUIP_ERR_OK : 1; }
    Item* GetItemByPos(int, uint8 slot) { return items[slot]; }
    Bag* GetBagByPos(uint8 slot) { return bags[slot]; }
    Item* GetItemByGuid(Guid id) { return id.value == 5 ? target : nullptr; }
    bool HasEnoughMoney(uint32 n) const { return money >= n; }
    bool ModifyMoney(int32 n) { if (rejectPayment) return false; money += n; return true; }
    void DestroyItemCount(uint32 id, uint32 count, bool) {
        auto consume = [&](Item* item) {
            if (item && item->entry == id && !item->trade) {
                uint32 n = item->count < count ? item->count : count;
                item->count -= n; count -= n;
            }
        };
        for (int i = INVENTORY_SLOT_ITEM_START; i < CURRENCYTOKEN_SLOT_END; ++i) consume(items[i]);
        for (int i = INVENTORY_SLOT_BAG_START; i < INVENTORY_SLOT_BAG_END; ++i)
            if (bags[i]) for (auto* item : bags[i]->items) consume(item);
        assert(count == 0);
    }
    void ApplyEnchantment(Item*, int, bool) {}
    void RemoveTradeableItem(Item*) {}
    Player* GetSession() { return this; }
};
struct Creature { Guid GetGUID() const { return {2}; } };
struct Progression {
    bool enabled = true, excluded = false;
    uint32 stage = 0;
    bool isExcludedFromProgression(Player*) const { return excluded; }
    bool hasPassedProgression(Player*, ProgressionState s) const { return stage >= uint32(s); }
} progression;
auto* sIndividualProgression = &progression;
namespace BygdokEnchanting {
struct Recipe {
    SpellInfo const* spell;
    SpellItemEnchantmentEntry const* enchantment;
    std::map<uint32, uint32> reagents;
    uint8 stage;
    uint32 acquisitionCost;
};
std::vector<Recipe> recipes;
std::vector<Recipe> const& Catalogue() { return recipes; }
}
using BygdokEnchanting::Recipe;
struct Objects {
    std::map<uint32, ItemTemplate> items;
    ItemTemplate const* GetItemTemplate(uint32 id) const {
        auto it = items.find(id); return it == items.end() ? nullptr : &it->second;
    }
} objects;
auto* sObjectMgr = &objects;
struct State {
    Guid item;
    uint32 spell = 0, oldEnchant = 0, quotedFee = 0, quotedTotal = 0;
    bool trainerPriceAvailable = true;
};
constexpr uint64 MarkupScale = 1000000;
std::atomic<uint64> serviceMarkup{MarkupScale}, materialMarkup{MarkupScale};
std::atomic<uint32> reagentFallbackPrice{1};
#define LOG_ERROR(...) ((void)0)
bool failed = false, closed = false, success = false;
void Error(Player*, char const*) { failed = true; }
void ClearGossipMenuFor(Player*) {}
void CloseGossipMenuFor(Player*) { closed = true; }
struct ChatHandler {
    explicit ChatHandler(Player*) {}
    void SendSysMessage(char const*) { success = true; }
};
"""

TEST = r"""
int main() {
    SpellInfo spell{7420, 0, true};
    SpellItemEnchantmentEntry enchant{41, 0, {}};
    objects.items[100].SellPrice = 10;
    BygdokEnchanting::recipes.push_back({&spell, &enchant, {{100, 2}}, 1, 5});
    Recipe const& recipe = BygdokEnchanting::recipes[0];
    Player p; p.money = 100;
    Item target; p.target = &target;
    Item materials; materials.entry = 100; materials.count = 2; p.items[0] = &materials;
    State state{{5}, 7420, 0, 5, 25};
    Creature c;
    assert(!Eligible(&p, &target, recipe));
    progression.stage = 1;
    assert(Eligible(&p, &target, recipe));
    target.trade = true; assert(!Eligible(&p, &target, recipe)); target.trade = false;
    target.m_lootGenerated = true; assert(!Eligible(&p, &target, recipe)); target.m_lootGenerated = false;
    p.bank = true; assert(!Eligible(&p, &target, recipe)); p.bank = false;
    target.fit = false; assert(!Eligible(&p, &target, recipe)); target.fit = true;
    enchant.requiredLevel = 81; assert(!Eligible(&p, &target, recipe)); enchant.requiredLevel = 0;
    progression.stage = 0; progression.excluded = true; assert(Eligible(&p, &target, recipe));
    progression.excluded = false; progression.enabled = false; assert(Eligible(&p, &target, recipe));
    progression.enabled = true; progression.stage = 1;
    uint32 total = 0;
    uint64 markup = 0;
    assert(ParseMarkup("1.30", markup) && markup == 1300000);
    assert(ParseMarkup("300.0", markup) && markup == 300000000);
    assert(ParseMarkup("0.000001", markup) && markup == 1);
    assert(!ParseMarkup("0", markup) && !ParseMarkup("1e2", markup));
    assert(!ParseMarkup("0.0000001", markup) && !ParseMarkup("2147483648", markup));
    uint32 fallback = 0;
    assert(ParseFallbackPrice("1", fallback) && fallback == 1);
    assert(ParseFallbackPrice("2147483647", fallback) && fallback == 2147483647);
    assert(!ParseFallbackPrice("0", fallback) && !ParseFallbackPrice("-1", fallback));
    assert(!ParseFallbackPrice("1.5", fallback) && !ParseFallbackPrice("2147483648", fallback));
    serviceMarkup = 1300000; uint32 fee = 0;
    assert(ServicePrice(recipe, fee) && fee == 7);
    uint32 rounded = 0;
    assert(RoundedPrice(10, serviceMarkup, rounded) && rounded == 13);
    assert(RoundedPrice(100, serviceMarkup, rounded) && rounded == 130);
    assert(RoundedPrice(1, 1, rounded) && rounded == 1);
    assert(RoundedPrice(2147483647, MarkupScale, rounded) && rounded == 2147483647);
    assert(!RoundedPrice(2147483648ULL, MarkupScale, rounded));
    materialMarkup = 300000000;
    assert(Price(recipe, fee, total) && total == 6007);
    // Pinned base data: enchantment reagents in all three eras have zero sell prices.
    SpellInfo classic{7420, 0, true}, tbc{27982, 0, true}, wrath{64441, 0, true};
    objects.items[10940].SellPrice = 0;
    objects.items[22450].SellPrice = 0;
    objects.items[34057].SellPrice = 0;
    Recipe classicRecipe{&classic, &enchant, {{10940, 1}}, 0, 50};
    Recipe tbcRecipe{&tbc, &enchant, {{22450, 12}}, 8, 60000};
    Recipe wrathRecipe{&wrath, &enchant, {{34057, 4}}, 14, 60000};
    assert(ServicePrice(classicRecipe, fee) && fee == 65 && Price(classicRecipe, fee, total) && total == 365);
    assert(ServicePrice(tbcRecipe, fee) && fee == 78000 && Price(tbcRecipe, fee, total) && total == 81600);
    assert(ServicePrice(wrathRecipe, fee) && fee == 78000 && Price(wrathRecipe, fee, total) && total == 79200);
    reagentFallbackPrice = 5;
    assert(Price(classicRecipe, 65, total) && total == 1565);
    objects.items[101].SellPrice = 4;
    Recipe mixedRecipe{&classic, &enchant, {{10940, 2}, {101, 3}}, 0, 50};
    assert(Price(mixedRecipe, 65, total) && total == 6665);
    reagentFallbackPrice = 0;
    assert(!Price(classicRecipe, 65, total));
    reagentFallbackPrice = 1;
    Recipe missingRecipe{&classic, &enchant, {{999, 1}}, 0, 50};
    assert(!Price(missingRecipe, 65, total));
    serviceMarkup = MarkupScale; materialMarkup = MarkupScale;
    assert(Price(recipe, 5, total) && total == 25);
    assert(!Price(recipe, std::numeric_limits<uint32>::max(), total));
    objects.items[100].SellPrice = std::numeric_limits<uint32>::max(); assert(!Price(recipe, 5, total));
    objects.items[100].SellPrice = 0; assert(Price(recipe, 5, total) && total == 7);
    reagentFallbackPrice = std::numeric_limits<uint32>::max(); assert(!Price(recipe, 5, total));
    reagentFallbackPrice = 1;
    objects.items[100].SellPrice = 10;
    assert(FormatMoney(50) == "50c" && FormatMoney(650) == "6s 50c");
    assert(FormatMoney(1850) == "18s 50c" && FormatMoney(10000) == "1g");
    assert(FormatMoney(12000) == "1g 20s" && FormatMoney(65000) == "6g 50s");
    assert(FormatMoney(245000) == "24g 50s" && FormatMoney(245075) == "24g 50s 75c");
    materials.trade = true; assert(CarriedReagentCount(&p, 100) == 0); materials.trade = false;
    p.money = 4; Purchase(&p, &c, state, true);
    assert(failed && p.money == 4 && materials.count == 2 && target.enchant == 0);
    failed = false; p.money = 100; materials.count = 1; Purchase(&p, &c, state, true);
    assert(failed && p.money == 100 && materials.count == 1 && target.enchant == 0);
    failed = false; materials.count = 2; serviceMarkup = 2 * MarkupScale; Purchase(&p, &c, state, true);
    assert(failed && p.money == 100 && target.enchant == 0);
    failed = false; serviceMarkup = MarkupScale; target.entry = 100; Purchase(&p, &c, state, true);
    assert(failed && p.money == 100 && target.enchant == 0 && materials.count == 2);
    target.entry = 0;
    failed = false; target.enchant = 42; Purchase(&p, &c, state, true);
    assert(failed && p.money == 100 && materials.count == 2 && target.enchant == 42);
    target.enchant = 0; failed = false; p.rejectPayment = true; Purchase(&p, &c, state, true);
    assert(failed && p.money == 100 && materials.count == 2 && target.enchant == 0);
    p.rejectPayment = false; state.spell = 7420;
    failed = false; Purchase(&p, &c, state, true);
    assert(!failed && closed && success && p.money == 95 && materials.count == 0 && target.enchant == 41);
    failed = false; Purchase(&p, &c, state, true); assert(failed && p.money == 95);
    failed = false; target.enchant = 0; state.spell = 7420;
    Purchase(&p, &c, state, false);
    assert(!failed && p.money == 70 && target.enchant == 41);
    failed = false; target.enchant = 0; state.spell = 7420; objects.items[100].SellPrice = 11;
    Purchase(&p, &c, state, false); assert(failed && p.money == 70 && target.enchant == 0);
    failed = false; target.enchant = 0; state.spell = 7420; objects.items[100].SellPrice = 0;
    Purchase(&p, &c, state, false);
    assert(failed && p.money == 70 && target.enchant == 0);
    failed = false; state.spell = 7420; state.quotedTotal = 7; reagentFallbackPrice = 2;
    Purchase(&p, &c, state, false);
    assert(failed && p.money == 70 && target.enchant == 0);
    failed = false; state.spell = 7420; reagentFallbackPrice = 1; materials.count = 2;
    Purchase(&p, &c, state, false);
    assert(!failed && p.money == 63 && materials.count == 2 && target.enchant == 41);
    p.money = 70; target.enchant = 0;
    failed = false; state.spell = 7420; materials.count = 2; state.trainerPriceAvailable = false;
    Purchase(&p, &c, state, true);
    assert(!failed && p.money == 65 && materials.count == 0 && target.enchant == 41);
    failed = false; target.enchant = 0; state.spell = 7420;
    Item keyring; keyring.entry = 100; keyring.count = 1; p.items[4] = &keyring;
    Item bagItem; bagItem.entry = 100; bagItem.count = 1;
    Item traded; traded.entry = 100; traded.count = 100; traded.trade = true;
    Bag bag; bag.items = {&traded, &bagItem}; p.bags[6] = &bag;
    assert(CarriedReagentCount(&p, 100) == 2);
    Purchase(&p, &c, state, true);
    assert(!failed && p.money == 60 && keyring.count == 0 && bagItem.count == 0 &&
        traded.count == 100 && target.enchant == 41);
}
"""


class EnchantingServiceTest(unittest.TestCase):
    def test_actual_validation_pricing_and_purchase_functions(self):
        source = SOURCE.read_text(encoding="utf-8")
        validation = source[source.index("bool Available("):source.index("void Error(")]
        purchase = source[source.index("void Purchase("):source.index("class EnchantingWorld")]
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp)
            (path / "test.cpp").write_text(HARNESS + validation + purchase + TEST, encoding="utf-8")
            subprocess.run(
                ["g++", "-std=c++17", "-Wall", "-Wextra", "-Werror",
                 str(path / "test.cpp"), "-o", str(path / "test")],
                check=True,
            )
            subprocess.run([str(path / "test")], check=True)


if __name__ == "__main__":
    unittest.main()
