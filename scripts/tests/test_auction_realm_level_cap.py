import os
from pathlib import Path
import re
import shutil
import subprocess
import tempfile
import unittest


ROOT = Path(__file__).resolve().parents[2]
SOURCE = ROOT / "modules" / "mod-ah-bot-plus" / "src" / "AuctionHouseBot.cpp"


class AuctionRealmLevelCapTest(unittest.TestCase):
    def test_candidate_filter_precedes_item_level_exceptions_and_refreshes(self):
        source = SOURCE.read_text()
        candidates = source.split("void AuctionHouseBot::populateItemCandidateList()", 1)[1]
        candidates = candidates.split("void AuctionHouseBot::addNewAuctions", 1)[0]
        self.assertIn("candidateRequiredLevelCap = GetRealmRequiredLevelCap();", candidates)
        self.assertLess(candidates.index("itr->second.RequiredLevel > *candidateRequiredLevelCap"),
                        candidates.index("includeItemIDExecptions.find"))
        self.assertLess(candidates.index("itr->second.RequiredLevel > *candidateRequiredLevelCap"),
                        candidates.index("ListedItemLevelExceptionItems.find"))
        update = source.split("void AuctionHouseBot::Update()", 1)[1].split(
            "void AuctionHouseBot::Initialize()", 1)[0]
        self.assertIn("candidateRequiredLevelCap != GetRealmRequiredLevelCap()", update)
        self.assertLess(update.index("populateItemCandidateList();"), update.index("addNewAuctions("))

    def test_realm_level_boundaries_and_other_modes(self):
        compiler = shutil.which(os.environ.get("CXX", "g++"))
        if not compiler:
            self.skipTest("C++17 compiler required")
        source = SOURCE.read_text()
        function = source.split("    std::optional<uint32> GetRealmRequiredLevelCap()", 1)[1]
        function = "std::optional<uint32> GetRealmRequiredLevelCap()" + function.split(
            "\n}\n\nAuctionHouseBot::AuctionHouseBot()", 1)[0]
        harness = r"""
#include <algorithm>
#include <cassert>
#include <cstdint>
#include <optional>
using uint32 = std::uint32_t;
enum { IP_LEVEL_VANILLA = 60, IP_LEVEL_TBC = 70, IP_LEVEL_WOTLK = 80 };
enum { PROGRESSION_PRE_TBC = 8, PROGRESSION_TBC_TIER_5 = 13 };
enum { CONFIG_MAX_PLAYER_LEVEL };
struct Progression { bool enabled = true, realmWideProgression = true; uint32 realmProgressionStage = 0; };
struct World { uint32 maxLevel = 80; uint32 getIntConfig(int) const { return maxLevel; } };
Progression progression;
World world;
Progression* sIndividualProgression = &progression;
World* sWorld = &world;
""" + function + r"""
int main() {
    for (uint32 stage = 0; stage <= 18; ++stage) {
        progression.realmProgressionStage = stage;
        uint32 expected = stage < 8 ? 60 : stage < 13 ? 70 : 80;
        assert(GetRealmRequiredLevelCap() == expected);
    }
    progression.realmProgressionStage = 13;
    world.maxLevel = 60;
    assert(GetRealmRequiredLevelCap() == 60);
    progression.realmProgressionStage = 0;
    world.maxLevel = 40;
    assert(GetRealmRequiredLevelCap() == 40);
    progression.realmWideProgression = false;
    assert(!GetRealmRequiredLevelCap());
    progression.realmWideProgression = true;
    progression.enabled = false;
    assert(!GetRealmRequiredLevelCap());
}
"""
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory)
            (path / "test.cpp").write_text(harness)
            executable = path / "test"
            subprocess.run([compiler, "-std=c++17", "-Wall", "-Wextra", "-Werror",
                            "-DAHB_WITH_INDIVIDUAL_PROGRESSION", str(path / "test.cpp"),
                            "-o", str(executable)], check=True)
            subprocess.run([str(executable)], check=True)
            without_progression = r"""
#include <cassert>
#include <cstdint>
#include <optional>
using uint32 = std::uint32_t;
""" + function + r"""
int main() { assert(!GetRealmRequiredLevelCap()); }
"""
            (path / "without_progression.cpp").write_text(without_progression)
            subprocess.run([compiler, "-std=c++17", "-Wall", "-Wextra", "-Werror",
                            str(path / "without_progression.cpp"), "-o", str(executable)], check=True)
            subprocess.run([str(executable)], check=True)

    def test_candidate_catalog_uses_level_requirement_not_item_level(self):
        compiler = shutil.which(os.environ.get("CXX", "g++"))
        if not compiler:
            self.skipTest("C++17 compiler required")
        source = SOURCE.read_text()
        function = source[source.index("void AuctionHouseBot::populateItemCandidateList()"):
                          source.index("void AuctionHouseBot::addNewAuctions")]
        constants = sorted(set(re.findall(r"ITEM_(?:CLASS|SUBCLASS|QUALITY)_[A-Z_]+", function)))
        declarations = "\n".join(
            f"constexpr int {name} = {1 if name == 'ITEM_QUALITY_NORMAL' else i};"
            for i, name in enumerate(constants, 1)
        )
        harness = r"""
#include <algorithm>
#include <cassert>
#include <cstdint>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <vector>
using namespace std;
using uint32 = std::uint32_t;
constexpr int BIND_WHEN_PICKED_UP = 1, BIND_QUEST_ITEM = 4;
template <typename... Args> void logInfo(Args const&...) {}
#define LOG_INFO(...) logInfo(__VA_ARGS__)
#define LOG_ERROR(...) ((void)0)
""" + declarations + r"""
struct ItemTemplate {
    uint32 ItemId = 0, Class = ITEM_CLASS_WEAPON, ItemLevel = 200, RequiredLevel = 0;
    uint32 Bonding = 0, Quality = ITEM_QUALITY_NORMAL + 1, MinMoneyLoot = 0, Duration = 0;
    uint32 ContainerSlots = 0, SubClass = 0, SellPrice = 1, BuyPrice = 1;
    string Name1 = "Valid item";
    bool IsConjuredConsumable() const { return false; }
};
using ItemTemplateContainer = map<uint32, ItemTemplate>;
struct ObjectMgr {
    ItemTemplateContainer items;
    ItemTemplateContainer const* GetItemTemplateStore() const { return &items; }
} objectMgr;
ObjectMgr* sObjectMgr = &objectMgr;
optional<uint32> cap = 60;
optional<uint32> GetRealmRequiredLevelCap() { return cap; }
struct AuctionHouseBot {
    optional<uint32> candidateRequiredLevelCap;
    map<uint32, vector<uint32>> itemCandidatesByItemClass;
    vector<uint32> itemCandidateClassWeightedProportionList{ITEM_CLASS_WEAPON};
    set<uint32> ListedItemLevelExceptionItems, DisabledItems;
    bool ListedItemLevelRestrictedEnabled = false, DisabledItemTextFilter = false;
    bool debug_Out = false, debug_Out_Filters = false;
    int32_t ListedItemLevelMin = 0, ListedItemLevelMax = 999;
    void populateItemCandidateList();
};
""" + function + r"""
int main() {
    ItemTemplate item;
    item.ItemId = 100; item.RequiredLevel = 60; objectMgr.items[item.ItemId] = item;
    item.ItemId = 101; item.RequiredLevel = 80; objectMgr.items[item.ItemId] = item;
    item.ItemId = 11732; item.RequiredLevel = 80; objectMgr.items[item.ItemId] = item;
    AuctionHouseBot bot;
    bot.ListedItemLevelExceptionItems.insert(101);
    bot.populateItemCandidateList();
    assert((bot.itemCandidatesByItemClass[ITEM_CLASS_WEAPON] == vector<uint32>{100}));
    bot.ListedItemLevelRestrictedEnabled = true;
    bot.ListedItemLevelMax = 100;
    bot.ListedItemLevelExceptionItems.insert(100);
    bot.populateItemCandidateList();
    assert((bot.itemCandidatesByItemClass[ITEM_CLASS_WEAPON] == vector<uint32>{100}));
    bot.ListedItemLevelRestrictedEnabled = false;
    cap = 80;
    bot.populateItemCandidateList();
    assert((bot.itemCandidatesByItemClass[ITEM_CLASS_WEAPON] == vector<uint32>{100, 101, 11732}));
    cap = nullopt;
    bot.populateItemCandidateList();
    assert((bot.itemCandidatesByItemClass[ITEM_CLASS_WEAPON] == vector<uint32>{100, 101, 11732}));
}
"""
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory)
            (path / "test.cpp").write_text(harness)
            executable = path / "test"
            subprocess.run([compiler, "-std=c++17", "-Wall", "-Wextra", "-Wno-sign-compare",
                            str(path / "test.cpp"), "-o", str(executable)], check=True)
            subprocess.run([str(executable)], check=True)


if __name__ == "__main__":
    unittest.main()
