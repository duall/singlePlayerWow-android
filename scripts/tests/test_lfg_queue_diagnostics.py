"""Compile diagnostic helpers and the actual bot eligibility function."""
import pathlib
import shutil
import subprocess
import tempfile
import unittest

ROOT = pathlib.Path(__file__).resolve().parents[2]
PATCH = ROOT / "patches/azerothcore-android/0025-lfg-queue-diagnostics.patch"


class LfgQueueDiagnosticsTest(unittest.TestCase):
    def test_actual_queue_snapshot(self):
        compiler = shutil.which("g++")
        if not compiler:
            self.skipTest("Run with a C++17 compiler under WSL")
        patch = PATCH.read_text()
        section = patch.split("+++ b/src/server/game/DungeonFinding/LfgDiagnostics.h\n")[1]
        header = "\n".join(line[1:] for line in section.splitlines() if line.startswith("+")) + "\n"
        section = patch.split("+++ b/src/server/game/DungeonFinding/LFGQueue.cpp\n")[1].split("--- a/", 1)[0]
        additions = "\n".join(line[1:] for line in section.splitlines() if line.startswith("+"))
        snapshot = "if (BygdokDiagnostics::Enabled() && currTime - diagnosticLastReport >= 60)" + additions.split(
            "if (BygdokDiagnostics::Enabled() && currTime - diagnosticLastReport >= 60)", 1)[1]
        with tempfile.TemporaryDirectory() as directory:
            path = pathlib.Path(directory)
            (path / "LfgDiagnostics.h").write_text(header)
            (path / "StallDiagnostics.h").write_text(r"""
#pragma once
#include <chrono>
#include <mutex>
#include <sstream>
#include <string>
#include <vector>
inline bool enabled=false;
namespace BygdokDiagnostics { inline bool Enabled() { return enabled; } }
inline std::vector<std::string> logs;
template<class... Args> void Log(char const*, char const* format, Args const&... args) {
    std::ostringstream out; out << format; ((out << "|" << args), ...); logs.push_back(out.str());
}
#define LOG_INFO(...) Log(__VA_ARGS__)
""")
            (path / "test.cpp").write_text(r"""
#include "LfgDiagnostics.h"
#include <array>
#include <cassert>
#include <set>
using uint32=unsigned;
using uint64=unsigned long long;
constexpr int PLAYER_ROLE_TANK=2, PLAYER_ROLE_HEALER=4, PLAYER_ROLE_DAMAGE=8, LFG_STATE_QUEUED=2;
struct Guid {
    int id;
    std::string ToString() const { return std::to_string(id); }
    bool operator<(Guid const& other) const { return id<other.id; }
};
struct Data {
    time_t joinTime=1;
    std::map<Guid, unsigned> roles;
    std::set<unsigned> dungeons;
};
struct Manager {
    int GetState(Guid guid) { return guid.id==99 ? 4 : LFG_STATE_QUEUED; }
} manager;
auto sLFGMgr=&manager;
struct Queue {
    time_t diagnosticLastReport=0;
    std::map<Guid,Data> QueueDataStore;
    std::vector<int> newToQueueStore, CompatibleList;
    std::map<std::string,uint64> diagnosticResults;
    std::map<std::string,std::string> diagnosticExamples;
    void Snapshot(time_t currTime) {
""" + snapshot + r"""
    }
};
int main() {
    Queue queue;
    queue.QueueDataStore[{1}]={1, {{{1},14}}, {10,20}};
    queue.QueueDataStore[{2}]={1, {{{2},2}}, {10}};
    queue.QueueDataStore[{3}]={1, {{{3},8}}, {10}};
    queue.QueueDataStore[{99}]={1, {{{99},4}}, {10}}; // Proposal state isn't in queued role pool.
    queue.diagnosticResults["no-common-dungeon"]=3;
    queue.diagnosticExamples["no-common-dungeon"]="1,2";
    auto before=queue.QueueDataStore;
    queue.Snapshot(60);
    assert(logs.empty());
    enabled=true;
    queue.Snapshot(60);
    bool found=false, result=false;
    for (auto const& log : logs) {
        if (log.find("BYGDOK_LFG_DUNGEON_POOL")==0 && log.find("|10|3|2|1|2")!=std::string::npos)
            found=true; // Three distinct members; multi-role person contributes to all three role counts.
        if (log.find("BYGDOK_LFG_MATCH_RESULT")==0 && log.find("|no-common-dungeon|3|1,2")!=std::string::npos)
            result=true;
    }
    assert(found && result);
    assert(queue.QueueDataStore.size()==before.size() && queue.diagnosticResults.empty());
    auto size=logs.size();
    queue.Snapshot(119); assert(logs.size()==size);
    queue.Snapshot(120); assert(logs.size()>size);
}
""")
            executable = path / "test"
            subprocess.run([compiler, "-std=c++17", "-pthread", "-Wall", "-Wextra", "-Werror",
                            "-I", str(path), str(path / "test.cpp"), "-o", str(executable)], check=True)
            subprocess.run([str(executable)], check=True)

    def test_helpers_and_actual_bot_eligibility(self):
        compiler = shutil.which("g++")
        if not compiler:
            self.skipTest("Run with a C++17 compiler under WSL")
        patch = PATCH.read_text()
        section = patch.split("+++ b/src/server/game/DungeonFinding/LfgDiagnostics.h\n")[1]
        header = "\n".join(line[1:] for line in section.splitlines() if line.startswith("+")) + "\n"
        source = (ROOT / "modules/mod-playerbots/src/Ai/Base/Actions/LfgActions.cpp").read_text()
        function = "bool LfgJoinAction::isUseful()" + source.split("bool LfgJoinAction::isUseful()", 1)[1]
        with tempfile.TemporaryDirectory() as directory:
            path = pathlib.Path(directory)
            (path / "LfgDiagnostics.h").write_text(header)
            (path / "StallDiagnostics.h").write_text("""
#pragma once
#include <chrono>
#include <mutex>
#include <sstream>
#include <string>
#include <vector>
inline bool enabled = false;
namespace BygdokDiagnostics { inline bool Enabled() { return enabled; } }
inline int logged = 0;
template<class... Args> void Log(Args const&...) { ++logged; }
#define LOG_INFO(...) Log(__VA_ARGS__)
""")
            (path / "test.cpp").write_text(r"""
#include "LfgDiagnostics.h"
#include <cassert>
#include <cstdint>
using uint32 = uint32_t;
struct Guid {
    int id=1;
    std::string ToString() const { return std::to_string(id); }
    bool operator!=(Guid other) const { return id != other.id; }
};
struct Group { Guid leader; Guid GetLeaderGUID() { return leader; } };
struct Map { bool instance=false; bool Instanceable() { return instance; } };
struct Player {
    int level=60;
    bool self=false, teleport=false, bg=false, bgQueue=false, dead=false;
    Group* group=nullptr;
    Map map;
    Guid guid;
    Guid GetGUID() { return guid; }
    int GetLevel() { return level; }
    std::string GetName() { return "TestBot"; }
    int getClass() { return 6; }
    Group* GetGroup() { return group; }
    bool IsBeingTeleported() { return teleport; }
    bool InBattleground() { return bg; }
    bool InBattlegroundQueue() { return bgQueue; }
    bool isDead() { return dead; }
    Map* GetMap() { return &map; }
};
bool IsSelfBot(Player* bot) { return bot->self; }
struct Config { bool RandomBotJoinLfg=true; } sPlayerbotAIConfig;
struct RandomPlayerbotMgr {
    bool random=true;
    static RandomPlayerbotMgr& instance() { static RandomPlayerbotMgr mgr; return mgr; }
    bool IsRandomBot(Player*) { return random; }
};
constexpr int LFG_STATE_NONE=0;
using LfgState = int;
struct Mgr { int state=0; int GetState(Guid) { return state; } } mgr;
auto sLFGMgr=&mgr;
struct LfgJoinAction { Player* bot; bool isUseful(); };
""" + function + r"""
int main() {
    using namespace BygdokLfgDiagnostics;
    assert(!Permit("disabled"));
    enabled=true;
    assert(Permit("disabled"));
    assert(!Permit("disabled"));
    assert(Permit("other"));
    assert(Ids(std::vector<int>{258,259}) == "258,259,");
    std::vector<int> longList(200, 1);
    assert(Ids(longList).size() == 259); // 128 IDs plus explicit truncation marker.
    Player bot;
    LfgJoinAction action{&bot};
    for (bool tracing : {false,true}) {
        enabled=tracing;
        bot=Player{};
        mgr.state=0;
        RandomPlayerbotMgr::instance().random=true;
        sPlayerbotAIConfig.RandomBotJoinLfg=true;
        assert(action.isUseful());
        sPlayerbotAIConfig.RandomBotJoinLfg=false; assert(!action.isUseful());
        sPlayerbotAIConfig.RandomBotJoinLfg=true;
        bot.level=14; assert(!action.isUseful()); bot.level=60;
        bot.self=true; assert(!action.isUseful()); bot.self=false;
        Group group; group.leader.id=2; bot.group=&group;
        assert(!action.isUseful()); bot.group=nullptr;
        bot.teleport=true; assert(!action.isUseful()); bot.teleport=false;
        bot.bg=true; assert(!action.isUseful()); bot.bg=false;
        bot.bgQueue=true; assert(!action.isUseful()); bot.bgQueue=false;
        bot.dead=true; assert(!action.isUseful()); bot.dead=false;
        RandomPlayerbotMgr::instance().random=false; assert(!action.isUseful());
        RandomPlayerbotMgr::instance().random=true;
        bot.map.instance=true; assert(!action.isUseful()); bot.map.instance=false;
        mgr.state=1; assert(!action.isUseful()); mgr.state=0;
        assert(action.isUseful());
    }
    assert(logged==1); // Per-bot evaluation logs at most once in the window.
}
""")
            executable = path / "test"
            subprocess.run([compiler, "-std=c++17", "-pthread", "-Wall", "-Wextra", "-Werror",
                            "-I", str(path), str(path / "test.cpp"), "-o", str(executable)], check=True)
            subprocess.run([str(executable)], check=True)

    def test_matching_returns_preserved(self):
        patch = PATCH.read_text()
        import re
        removed = re.findall(r"^-.*return (LFG_\w+);", patch, re.MULTILINE)
        added = re.findall(r'^\+.*return diagnosticResult\("[^"]+", (LFG_\w+)\);', patch, re.MULTILINE)
        self.assertEqual(removed, added)
        for marker in ["BYGDOK_LFG_JOIN", "BYGDOK_LFG_QUEUE_ADD", "BYGDOK_LFG_QUEUE_ENTRY",
                       "BYGDOK_LFG_DUNGEON_POOL", "BYGDOK_LFG_MATCH_RESULT"]:
            self.assertIn(marker, patch)
        self.assertIn("no-common-dungeon", patch)
        self.assertIn("roles-incompatible", patch)
        self.assertIn("proposal-script-veto", patch)


if __name__ == "__main__":
    unittest.main()
