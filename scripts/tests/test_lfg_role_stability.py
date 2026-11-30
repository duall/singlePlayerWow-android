import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest


BOT = Path(__file__).resolve().parents[2] / "modules" / "mod-playerbots" / "src" / "Bot"


class LfgRoleStabilityTest(unittest.TestCase):
    def test_actual_refresh_and_maintenance(self):
        compiler = shutil.which(os.environ.get("CXX", "g++"))
        if not compiler:
            self.skipTest("C++17 compiler required; run under WSL")

        factory = (BOT / "Factory" / "PlayerbotFactory.cpp").read_text()
        factory = "void PlayerbotFactory::Refresh" + factory.split(
            "void PlayerbotFactory::Refresh", 1
        )[1].split("void PlayerbotFactory::InitConsumables", 1)[0]
        manager = (BOT / "RandomPlayerbotMgr.cpp").read_text()
        refresh = "void RandomPlayerbotMgr::Refresh" + manager.split(
            "void RandomPlayerbotMgr::Refresh", 1
        )[1].split("bool RandomPlayerbotMgr::IsRandomBot", 1)[0]
        maintenance = "bool RandomPlayerbotMgr::ProcessBot(Player*" + manager.split(
            "bool RandomPlayerbotMgr::ProcessBot(Player*", 1
        )[1].split("void RandomPlayerbotMgr::Revive", 1)[0]
        factory_decl = next(
            line.strip() for line in (BOT / "Factory" / "PlayerbotFactory.h").read_text().splitlines()
            if "void Refresh(" in line
        )
        manager_decl = next(
            line.strip() for line in (BOT / "RandomPlayerbotMgr.h").read_text().splitlines()
            if "void Refresh(" in line
        )
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory)
            (path / "test.cpp").write_text(r"""
#include <cassert>
#include <cmath>
#include <cstdint>
#include <string>
using uint32 = uint32_t;
constexpr int POWER_MANA = 0, POWER_ENERGY = 1, PERF_MON_RNDBOT = 0, DAY = 86400;
#define LOG_DEBUG(...)
#define LOG_INFO(...)
struct Config {
    bool EquipAndSpecPersistence = false;
    uint32 EquipAndSpecPersistenceLevel = 80, MinEnchantingBotLevel = 20;
    uint32 MinRandomBotReviveTime = 1, MaxRandomBotReviveTime = 1;
    uint32 MinRandomBotRandomizeTime = 1, MaxRandomBotRandomizeTime = 1;
    uint32 MinRandomBotTeleportInterval = 1, MaxRandomBotTeleportInterval = 1;
} sPlayerbotAIConfig;
uint32 urand(uint32 min, uint32) { return min; }
struct Guid {
    std::string ToString() { return "1"; }
    uint32 GetCounter() { return 1; }
};
struct Player;
struct Group {
    bool isLFGGroup() { return false; }
    Player* GetLeader() { return nullptr; }
};
enum class TravelState { TRAVEL_STATE_IDLE };
struct TravelTarget {
    TravelState getTravelState() { return TravelState::TRAVEL_STATE_IDLE; }
};
struct Context {
    struct Value { TravelTarget* Get() { return nullptr; } } value;
    template<class T> Value* GetValue(char const*) { return &value; }
};
struct PlayerbotAI {
    Context context;
    int resets = 0, strategyResets = 0, leaves = 0;
    Context* GetAiObjectContext() { return &context; }
    void Reset() { ++resets; }
    void ResetStrategies(bool) { ++strategyResets; }
    void LeaveOrDisbandGroup() { ++leaves; }
};
struct Player {
    PlayerbotAI ai;
    uint32 level = 20, money = 0;
    bool dead = false, battleground = false, battlegroundQueue = false, hasAI = true;
    bool tank = true;
    int talentRefreshes = 0, supplies = 0, repairs = 0, restored = 0, enchants = 0;
    int powers[2] = {0, 0};
    Guid GetGUID() { return {}; }
    std::string GetName() { return "TankBot"; }
    uint32 GetLevel() { return level; }
    bool isDead() { return dead; }
    bool InBattleground() { return battleground; }
    bool InBattlegroundQueue() { return battlegroundQueue; }
    int GetTeamId() { return 0; }
    void DurabilityRepairAll(bool, float, bool) { ++repairs; }
    void ResurrectPlayer(float, bool = false) { dead = false; }
    void SpawnCorpseBones() {}
    void SetFullHealth() { ++restored; }
    void SetPvP(bool) {}
    int GetMaxPower(int) { return 100; }
    void SetPower(int type, int power) { powers[type] = power; }
    uint32 GetMoney() { return money; }
    void SetMoney(uint32 value) { money = value; }
    Group* GetGroup() { return nullptr; }
};
#define GET_PLAYERBOT_AI(bot) ((bot)->hasAI ? &(bot)->ai : nullptr)
namespace lfg {
enum LfgState { LFG_STATE_NONE, LFG_STATE_ROLECHECK, LFG_STATE_QUEUED,
    LFG_STATE_PROPOSAL, LFG_STATE_BOOT, LFG_STATE_DUNGEON,
    LFG_STATE_FINISHED_DUNGEON, LFG_STATE_RAIDBROWSER };
}
struct LfgMgr {
    lfg::LfgState state = lfg::LFG_STATE_NONE;
    lfg::LfgState GetState(Guid) { return state; }
} lfgMgr;
auto* sLFGMgr = &lfgMgr;
struct World { bool IsPvPRealm() { return false; } } world;
auto* sWorld = &world;
struct PerfMonitorOperation { void finish() {} };
struct Monitor {
    PerfMonitorOperation operation;
    PerfMonitorOperation* start(int, char const*) { return &operation; }
} sPerfMonitor;
struct PlayerbotFactory {
    Player* bot;
    uint32 level;
    PlayerbotFactory(Player* player, uint32 botLevel) : bot(player), level(botLevel) {}
""" + factory_decl + r"""
    void InitTalentsTree(bool, bool, bool) {
        ++bot->talentRefreshes;
        bot->tank = false; // Model a bear-to-cat talent rebuild.
    }
    void InitFood() { ++bot->supplies; }
    void InitReagents() { ++bot->supplies; }
    void InitAttunementQuests() {}
    void ClearInventory() {}
    void InitAmmo() {}
    void InitConsumables() {}
    void InitPotions() {}
    void InitPet() {}
    void InitPetTalents() {}
    void InitSkills() {}
    void InitClassSpells() {}
    void InitAvailableSpells() {}
    void InitReputation() {}
    void InitSpecialSpells() {}
    void InitMounts() {}
    void InitKeyring() {}
    void ApplyEnchantAndGemsNew() { ++bot->enchants; }
};
struct RandomPlayerbotMgr {
    int randomizations = 0, revives = 0, teleports = 0;
    uint32 randomizeTimer = 0, teleportTimer = 0;
""" + manager_decl + r"""
    bool ProcessBot(Player* bot);
    bool IsRandomBot(Player*) { return true; }
    uint32 GetEventValue(uint32, char const* event) {
        return std::string(event) == "randomize" ? randomizeTimer : teleportTimer;
    }
    void SetEventValue(uint32, char const*, uint32, uint32) {}
    void ScheduleRandomize(uint32, uint32) {}
    void ScheduleTeleport(uint32, uint32) {}
    void Randomize(Player*) { ++randomizations; }
    void Revive(Player*) { ++revives; }
    void RandomTeleportForLevel(Player*) { ++teleports; }
};
""" + factory + refresh + maintenance + r"""
int main() {
    // LFG preparation preserves talents regardless of persistence or level.
    for (bool persistence : {false, true}) {
        for (uint32 level : {15u, 20u, 60u, 80u}) {
            sPlayerbotAIConfig.EquipAndSpecPersistence = persistence;
            Player bot;
            bot.level = level;
            RandomPlayerbotMgr manager;
            manager.Refresh(&bot, false);
            assert(bot.tank && bot.talentRefreshes == 0);
            assert(bot.supplies == 2 && bot.repairs == 2 && bot.restored == 1);
            assert(bot.powers[POWER_MANA] == 100 && bot.powers[POWER_ENERGY] == 100);
            assert(bot.ai.resets == 1 && bot.money > 0);
            assert(bot.enchants == (level >= 20 ? 1 : 0));

            // Existing callers retain the default talent-refresh policy.
            manager.Refresh(&bot);
            bool rebuild = !persistence || level < 80;
            assert(bot.talentRefreshes == (rebuild ? 1 : 0));
            assert(bot.tank == !rebuild && bot.supplies == 4);
            Player direct;
            direct.level = level;
            PlayerbotFactory factory(&direct, level);
            factory.Refresh();
            assert(direct.talentRefreshes == (rebuild ? 1 : 0));
        }
    }
    // Expired maintenance timers cannot respec, refresh or teleport active LFG bots.
    for (auto state : {lfg::LFG_STATE_ROLECHECK, lfg::LFG_STATE_QUEUED,
            lfg::LFG_STATE_PROPOSAL, lfg::LFG_STATE_BOOT, lfg::LFG_STATE_DUNGEON,
            lfg::LFG_STATE_FINISHED_DUNGEON, lfg::LFG_STATE_RAIDBROWSER}) {
        lfgMgr.state = state;
        for (uint32 randomizeTimer : {0u, 1u}) {
            Player bot;
            RandomPlayerbotMgr manager;
            manager.randomizeTimer = randomizeTimer;
            assert(!manager.ProcessBot(&bot));
            assert(manager.randomizations == 0 && manager.teleports == 0);
            assert(bot.tank && bot.talentRefreshes == 0 && bot.supplies == 0);
        }
    }
    lfgMgr.state = lfg::LFG_STATE_NONE;
    Player bot;
    RandomPlayerbotMgr manager;
    assert(manager.ProcessBot(&bot) && manager.randomizations == 1);
    manager.randomizeTimer = 1;
    assert(manager.ProcessBot(&bot) && manager.teleports == 1 && bot.supplies == 2);
    manager.teleportTimer = 1;
    assert(!manager.ProcessBot(&bot));
    bot.battleground = true;
    manager.randomizeTimer = 0;
    assert(!manager.ProcessBot(&bot) && manager.randomizations == 1);
    bot.battleground = false;
    bot.battlegroundQueue = true;
    assert(!manager.ProcessBot(&bot));
    bot.battlegroundQueue = false;
    bot.hasAI = false;
    assert(!manager.ProcessBot(&bot));
}
""")
            executable = path / "test"
            subprocess.run(
                [compiler, "-std=c++17", "-Wall", "-Wextra", "-Werror",
                 str(path / "test.cpp"), "-o", str(executable)], check=True,
            )
            subprocess.run([str(executable)], check=True)


if __name__ == "__main__":
    unittest.main()
