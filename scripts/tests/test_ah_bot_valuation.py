import os
import re
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path


ROOT = Path(__file__).resolve().parents[2]
SOURCE = ROOT / "modules" / "mod-ah-bot-plus" / "src" / "AuctionHouseBot.cpp"
HEADER = ROOT / "modules" / "mod-ah-bot-plus" / "src" / "AuctionHouseBot.h"


class AuctionHouseValuationTest(unittest.TestCase):
    def test_configuration_is_loaded_when_bot_is_disabled(self):
        source = SOURCE.read_text()
        init = source.split("void AuctionHouseBot::InitializeConfiguration()", 1)[1]
        self.assertLess(init.index("loadValuationConfiguration();"), init.index("if (AHBSeller == false"))
        valuation_config = source.split("void AuctionHouseBot::loadValuationConfiguration()", 1)[1]
        valuation_config = valuation_config.split("void AuctionHouseBot::InitializeConfiguration()", 1)[0]
        self.assertIn("PriceMinimumCenterBaseOverridesByItemID.clear()", valuation_config)
        self.assertIn("AuctionHouseBot.PriceMultiplier.Category.TradeGood", valuation_config)
        self.assertIn("AuctionHouseBot.PriceMinimumCenterBase.OverrideItems", valuation_config)

    def test_actual_valuation_and_auction_variance(self):
        compiler = shutil.which(os.environ.get("CXX", "g++"))
        if not compiler:
            self.skipTest("C++17 compiler required")
        source = SOURCE.read_text()
        functions = source[source.index("void AuctionHouseBot::getItemValuationParameters"):
                           source.index("void AuctionHouseBot::populatetemClassSeedListForItemClass")]
        configuration = source[source.index("void AuctionHouseBot::loadValuationConfiguration"):
                               source.index("void AuctionHouseBot::InitializeConfiguration")]
        overrides = source[source.index("void AuctionHouseBot::AddPriceMinimumOverrides"):]
        fields = HEADER.read_text()
        fields = fields[fields.index("    float PriceMultiplierCategoryConsumable;"):
                        fields.index("    AHBConfig AllianceConfig;")]
        constants = sorted(set(re.findall(r"ITEM_(?:CLASS|QUALITY)_[A-Z_]+", functions)))
        declarations = "\n".join(f"constexpr int {name} = {i};" for i, name in enumerate(constants, 1))
        harness = r"""
#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <limits>
#include <mutex>
#include <optional>
#include <sstream>
#include <string>
#include <thread>
#include <type_traits>
#include <unordered_map>
using uint32 = uint32_t;
using uint64 = uint64_t;
""" + declarations + r"""
struct ItemTemplate { uint32 Class, Quality, ItemId, SellPrice, ItemLevel; };
int calls = 0;
int randomMode = 0;
uint32 urand(uint32 low, uint32 high) {
    ++calls;
    return randomMode < 0 ? low : randomMode > 0 ? high : low + (high - low) / 2;
}
struct Config {
    std::unordered_map<std::string, std::string> values;
    template <typename T> T GetOption(std::string const& key, T fallback) {
        auto it = values.find(key);
        if (it == values.end()) return fallback;
        if constexpr (std::is_same_v<T, std::string>) return it->second;
        else if constexpr (std::is_floating_point_v<T>) return T(std::stof(it->second));
        else return T(std::stoul(it->second));
    }
};
Config config;
Config* sConfigMgr = &config;
#define LOG_ERROR(...) ((void)0)
class AuctionHouseBot {
public:
    mutable std::mutex valuationMutex;
""" + fields + r"""
    void getItemValuationParameters(ItemTemplate const*, uint64&, float&, float&) const;
    uint64 applyItemValuation(ItemTemplate const*, uint64, float, float) const;
    std::optional<uint64> GetDeterministicItemValue(ItemTemplate const&) const;
    void calculateItemValue(ItemTemplate const*, uint64&, uint64&);
    void loadValuationConfiguration();
    void AddPriceMinimumOverrides(std::string);
};
""" + functions + configuration + overrides + r"""
int main() {
    AuctionHouseBot bot{};
    bot.PriceMinimumCenterBaseTradeGood = 1000;
    bot.PriceMultiplierCategoryTradeGood = 2;
    bot.PriceMultiplierQualityUncommon = 2;
    bot.ItemLevelPriceMultiplier = 0.1f;
    ItemTemplate item{ITEM_CLASS_TRADE_GOODS, ITEM_QUALITY_UNCOMMON, 123, 100, 20};
    assert(bot.GetDeterministicItemValue(item) == 8000);
    assert(bot.GetDeterministicItemValue(item) == 8000 && calls == 0);
    uint64 bid = 0, buyout = 0;
    bot.calculateItemValue(&item, bid, buyout);
    assert(buyout == 8000 && bid == 7000 && calls == 3);
    randomMode = -1;
    bot.calculateItemValue(&item, bid, buyout);
    assert(buyout == 4200 && bid == 3150 && calls == 6);
    randomMode = 1;
    bot.calculateItemValue(&item, bid, buyout);
    assert(buyout == 13000 && bid == 13000 && calls == 9);
    bot.PriceMinimumCenterBaseOverridesByItemID.emplace(123, 2000);
    assert(bot.GetDeterministicItemValue(item) == 16000);
    item.SellPrice = 5000;
    assert(bot.GetDeterministicItemValue(item) == 40000);
    bot.PriceMultiplierCategoryTradeGood = 0.1f;
    bot.PriceMultiplierQualityUncommon = 0.1f;
    assert(bot.GetDeterministicItemValue(item) == 5000);
    config.values["AuctionHouseBot.PriceMultiplier.Category.TradeGood"] = "3";
    config.values["AuctionHouseBot.PriceMinimumCenterBase.OverrideItems"] = "123:2000";
    bot.loadValuationConfiguration();
    item.SellPrice = 100;
    assert(bot.GetDeterministicItemValue(item) == 10800);
    config.values["AuctionHouseBot.PriceMinimumCenterBase.OverrideItems"] = "";
    bot.loadValuationConfiguration();
    assert(bot.GetDeterministicItemValue(item) == 5400);
    std::thread reload([&] { for (int i = 0; i < 1000; ++i) bot.loadValuationConfiguration(); });
    for (int i = 0; i < 1000; ++i)
        assert(bot.GetDeterministicItemValue(item) == 5400);
    reload.join();
    item.SellPrice = 0;
    bot.PriceMinimumCenterBaseTradeGood = 0;
    assert(bot.GetDeterministicItemValue(item).has_value());
    assert(*bot.GetDeterministicItemValue(item) == 0);
    bot.PriceMultiplierCategoryTradeGood = std::numeric_limits<float>::infinity();
    assert(!bot.GetDeterministicItemValue(item));
    bot.PriceMultiplierCategoryTradeGood = -1;
    assert(!bot.GetDeterministicItemValue(item));
    item.SellPrice = 100;
    bot.PriceMultiplierCategoryTradeGood = std::numeric_limits<float>::max();
    assert(!bot.GetDeterministicItemValue(item));
    bot.PriceMultiplierCategoryTradeGood = 1;
    bot.ItemLevelPriceMultiplier = -1;
    assert(bot.GetDeterministicItemValue(item) == 180);
    bot.ItemLevelPriceMultiplier = std::numeric_limits<float>::quiet_NaN();
    assert(!bot.GetDeterministicItemValue(item));
}
"""
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory)
            (path / "test.cpp").write_text(harness)
            executable = path / "test"
            subprocess.run([compiler, "-std=c++17", "-pthread", "-Wall", "-Wextra", "-Werror",
                            str(path / "test.cpp"), "-o", str(executable)], check=True)
            subprocess.run([str(executable)], check=True)


if __name__ == "__main__":
    unittest.main()
