"""Executable checks for the opt-in native stall monitor."""
import pathlib
import os
import shutil
import subprocess
import tempfile
import unittest

ROOT = pathlib.Path(__file__).resolve().parents[2]


class StallDiagnosticsTest(unittest.TestCase):
    def test_patched_core_invite_handler_preserves_all_outcomes(self):
        core = os.environ.get("BYGDOK_CORE_DIR")
        compiler = shutil.which("g++")
        if not core or not compiler:
            self.skipTest("Set BYGDOK_CORE_DIR to the patched core and use a C++17 compiler")
        source = (pathlib.Path(core) / "src/server/game/Handlers/GroupHandler.cpp").read_text()
        function = source.split("void WorldSession::HandleGroupInviteOpcode", 1)[1]
        function = "void WorldSession::HandleGroupInviteOpcode" + function.split(
            "void WorldSession::HandleGroupAcceptOpcode", 1)[0]
        with tempfile.TemporaryDirectory() as directory:
            path = pathlib.Path(directory)
            (path / "Test.h").write_text(r"""
#pragma once
#include <cassert>
#include <cstdint>
#include <string>
#include <vector>
using uint32 = uint32_t;
using uint8 = uint8_t;
inline bool diagnostics = false;
inline std::vector<std::string> traces;
namespace BygdokDiagnostics {
inline bool Enabled() { return diagnostics; }
struct Scope { Scope(char const*, std::string const&) {} };
}
template<class... Args> void Log(char const*, char const* stage, uint32, Args const&...) {
    traces.emplace_back(stage);
}
template<class... Args> void Log(char const*, uint32, Args const&...) {
    traces.emplace_back("target-lookup");
}
#define LOG_INFO(channel, format, ...) Log(format, __VA_ARGS__)
enum ConfigKey {
    CONFIG_TRIAL_RESTRICTION_PARTY, CONFIG_ALLOW_GM_GROUP,
    CONFIG_ALLOW_TWO_SIDE_INTERACTION_GROUP, CONFIG_PARTY_LEVEL_REQ
};
struct World {
    bool values[4]{};
    int level = 0;
    bool getBoolConfig(ConfigKey key) { return values[key]; }
    int getIntConfig(ConfigKey) { return level; }
};
inline World world;
inline World* sWorld = &world;
struct Guid {
    uint32 value;
    bool operator==(Guid other) const { return value == other.value; }
};
struct WorldPacket {
    std::string target = "Bygdok";
    WorldPacket(int = 0, int = 0) {}
    WorldPacket& operator>>(std::string& name) { name = target; return *this; }
    template<class T> void read_skip() {}
    template<class T> WorldPacket& operator<<(T const&) { return *this; }
};
inline bool validName = true;
inline bool normalizePlayerName(std::string&) { return validName; }
struct Player;
struct Group {
    inline static bool addLeader = true, addInvite = true;
    inline static int leaderCalls = 0, inviteCalls = 0;
    bool bf = false, bg = false, full = false, leader = true, assistant = false;
    bool isBFGroup() { return bf; }
    bool isBGGroup() { return bg; }
    bool IsLeader(Guid) { return leader; }
    bool IsAssistant(Guid) { return assistant; }
    bool IsFull() { return full; }
    Guid GetLeaderGUID() { return {1}; }
    bool AddLeaderInvite(Player*) { ++leaderCalls; return addLeader; }
    bool AddInvite(Player*) { ++inviteCalls; return addInvite; }
};
struct Social {
    bool ignore = false, friend_ = true;
    bool HasIgnore(Guid) { return ignore; }
    bool HasFriend(Guid) { return friend_; }
};
struct Player {
    Group* group = nullptr;
    Group* original = nullptr;
    Group* invite = nullptr;
    Social social;
    bool spectator = false, gm = false, accepts = true;
    uint32 team = 0, instance = 0, map = 0;
    int level = 26, deliveries = 0;
    Guid guid{1};
    std::string GetName() { return "Bygdok"; }
    Guid GetGUID() { return guid; }
    bool IsSpectator() { return spectator; }
    bool IsGameMaster() { return gm; }
    bool IsAcceptGroupInvites() { return accepts; }
    uint32 GetTeamId() { return team; }
    uint32 GetInstanceId() { return instance; }
    uint32 GetMapId() { return map; }
    Social* GetSocial() { return &social; }
    int GetLevel() { return level; }
    Group* GetGroup() { return group; }
    Group* GetOriginalGroup() { return original; }
    Group* GetGroupInvite() { return invite; }
    void SendDirectMessage(WorldPacket*) { ++deliveries; }
};
namespace ObjectAccessor {
inline Player* target = nullptr;
inline Player* FindPlayerByName(std::string const&, bool) { return target; }
}
struct ScriptMgr {
    bool allow = true;
    bool OnPlayerCanGroupInvite(Player*, std::string&) { return allow; }
};
inline ScriptMgr scripts;
inline ScriptMgr* sScriptMgr = &scripts;
enum PartyResult {
    ERR_PARTY_RESULT_OK, ERR_BAD_PLAYER_NAME_S, ERR_INVITE_RESTRICTED,
    ERR_PLAYER_WRONG_FACTION, ERR_TARGET_NOT_IN_INSTANCE_S, ERR_IGNORING_YOU_S,
    ERR_NOT_LEADER, ERR_ALREADY_IN_GROUP_S, ERR_GROUP_FULL
};
constexpr int PARTY_OP_INVITE = 1, SMSG_GROUP_INVITE = 2;
struct WorldSession {
    Player* player;
    bool trial = false;
    std::vector<int> results;
    Player* GetPlayer() { return player; }
    uint32 GetAccountId() { return 7; }
    bool IsTrialAccount() { return trial; }
    void SendPartyResult(int, std::string const&, PartyResult result) { results.push_back(result); }
    void HandleGroupInviteOpcode(WorldPacket&);
};
""")
            (path / "handler.cpp").write_text('#include "Test.h"\n' + function)
            (path / "test.cpp").write_text(r"""
#include "Test.h"
struct Outcome {
    std::vector<int> results;
    int deliveries, leaderCalls, inviteCalls;
    bool operator==(Outcome const& other) const {
        return results == other.results && deliveries == other.deliveries &&
            leaderCalls == other.leaderCalls && inviteCalls == other.inviteCalls;
    }
};
Outcome run(int scenario, bool enabled) {
    diagnostics = enabled;
    traces.clear();
    world = World{};
    scripts = ScriptMgr{};
    validName = true;
    Group::addLeader = Group::addInvite = true;
    Group::leaderCalls = Group::inviteCalls = 0;
    Player inviter, target;
    target.guid.value = 2;
    Group group;
    // Use an existing group for ordinary success; avoid retaining a test-created group.
    inviter.group = &group;
    WorldSession session{&inviter, false, {}};
    ObjectAccessor::target = &target;
    std::string expected = "request-complete";
    switch (scenario) {
    case 1: validName = false; expected = "invalid-name"; break;
    case 2: ObjectAccessor::target = nullptr; expected = "target-not-found"; break;
    case 3: ObjectAccessor::target = &inviter; expected = "self-invite"; break;
    case 4: scripts.allow = false; expected = "group-invite-script-veto"; break;
    case 5: world.values[CONFIG_TRIAL_RESTRICTION_PARTY] = session.trial = true;
        expected = "trial-restricted"; break;
    case 6: target.spectator = true; expected = "spectator-restricted"; break;
    case 7: target.gm = true; expected = "gm-group-restricted"; break;
    case 8: target.accepts = false; expected = "target-invites-disabled"; break;
    case 9: target.team = 1; expected = "wrong-faction"; break;
    case 10: inviter.instance = 1; target.instance = 2; expected = "different-instance"; break;
    case 11: target.social.ignore = true; expected = "target-ignores-inviter"; break;
    case 12: target.social.friend_ = false; world.level = 30; expected = "inviter-level-restricted"; break;
    case 13: group.bf = true; expected = "battlefield-group-restricted"; break;
    case 14: target.group = &group; expected = "target-already-grouped"; break;
    case 15: target.invite = &group; expected = "target-pending-invite"; break;
    case 16: group.leader = false; expected = "inviter-not-leader"; break;
    case 17: group.full = true; expected = "group-full"; break;
    case 18: inviter.group = nullptr; Group::addLeader = false; expected = "add-leader-invite-failed"; break;
    case 19: inviter.group = nullptr; Group::addInvite = false; expected = "new-group-add-invite-failed"; break;
    case 20: Group::addInvite = false; expected = "existing-group-add-invite-failed"; break;
    case 21: group.leader = false; group.assistant = true; break;
    }
    WorldPacket packet;
    session.HandleGroupInviteOpcode(packet);
    if (enabled) {
        assert(traces.front() == "handler-start");
        assert(traces.back() == expected);
    } else assert(traces.empty());
    if (scenario == 0 || scenario == 21) {
        assert(session.results == std::vector<int>{ERR_PARTY_RESULT_OK});
        assert(target.deliveries == 1 && Group::inviteCalls == 1);
    } else if (scenario == 14) {
        assert(session.results == std::vector<int>{ERR_ALREADY_IN_GROUP_S});
        assert(target.deliveries == 1);
    } else {
        assert(target.deliveries == 0);
    }
    return {session.results, target.deliveries, Group::leaderCalls, Group::inviteCalls};
}
int main() {
    for (int scenario = 0; scenario < 22; ++scenario)
        assert(run(scenario, false) == run(scenario, true));
}
""")
            executable = path / "test"
            subprocess.run([compiler, "-std=c++17", "-Wall", "-Wextra", "-Werror",
                            "-I", str(path), str(path / "handler.cpp"), str(path / "test.cpp"),
                            "-o", str(executable)], check=True)
            subprocess.run([str(executable)], check=True, timeout=10)

    def test_incoming_invite_patch_only_adds_opt_in_tracing(self):
        patch = (ROOT / "patches" / "azerothcore-android" /
                 "0024-incoming-group-invite-diagnostics.patch").read_text()
        self.assertFalse(any(line.startswith("-") and not line.startswith("---")
                             for line in patch.splitlines()),
                         "Incoming tracing must not remove existing invitation behavior")
        stages = (
            "handler-start", "request", "target-lookup", "invalid-name",
            "self-invite", "target-not-found", "group-invite-script-veto",
            "trial-restricted", "spectator-restricted", "gm-group-restricted",
            "target-invites-disabled", "wrong-faction", "different-instance",
            "target-ignores-inviter", "inviter-level-restricted",
            "battlefield-group-restricted", "target-already-grouped",
            "target-pending-invite", "inviter-not-leader", "group-full",
            "add-leader-invite-failed", "new-group-add-invite-failed",
            "existing-group-add-invite-failed", "send-start", "send-complete",
            "request-complete",
        )
        for stage in stages:
            self.assertIn(stage, patch)
        self.assertIn("stage=received account={} bytes={}", patch)
        self.assertIn("stage=session-processing account={} policy={} status={}", patch)
        self.assertIn("stage=packet-script-veto account={}", patch)
        self.assertIn("if (BygdokDiagnostics::Enabled())", patch)
        queue = patch.split("void WorldSession::QueuePacket", 1)[1].split("@@", 1)[0]
        self.assertNotIn("GetPlayer()", queue,
                         "Socket-thread tracing must not read mutable player state")
        self.assertIn("CMSG_GROUP_INVITE && BygdokDiagnostics::Enabled()", queue)

    def test_monitor_reports_in_progress_nested_work_and_stops(self):
        compiler = shutil.which("g++")
        if not compiler:
            self.skipTest("C++17 compiler required; run under WSL")
        patch = (ROOT / "patches" / "azerothcore-android" /
                 "0022-opt-in-stall-diagnostics.patch").read_text()
        section = patch.split("+++ b/src/server/game/Maps/StallDiagnostics.h\n", 1)[1]
        section = section.split("--- a/", 1)[0]
        header = "\n".join(line[1:] for line in section.splitlines()
                           if line.startswith("+")) + "\n"
        with tempfile.TemporaryDirectory() as directory:
            path = pathlib.Path(directory)
            (path / "StallDiagnostics.h").write_text(header)
            (path / "Config.h").write_text("""
#pragma once
struct Config { bool enabled = false;
    template<class T> T GetOption(char const*, T) { return T(enabled); }
};
inline Config config;
inline Config* sConfigMgr = &config;
""")
            (path / "Log.h").write_text("""
#pragma once
#include <mutex>
#include <vector>
#include <string>
inline std::mutex logMutex;
inline std::vector<std::string> reports;
#define LOG_INFO(...) do {} while(false)
#define LOG_ERROR(channel, format, message) do { \\
    std::lock_guard<std::mutex> lock(::logMutex); ::reports.push_back(message); \\
} while(false)
""")
            (path / "test.cpp").write_text("""
#include "StallDiagnostics.h"
#include <cassert>
#include <stdexcept>
#include <iostream>
#include <functional>
int main() {
    using namespace BygdokDiagnostics;
    auto& monitor = Monitor::Instance();
    monitor.Start();
    assert(!Enabled());
    { Scope ignored("disabled"); }
    config.enabled = true;
    monitor.Start();
    monitor.Start();
    assert(Enabled());
    std::function<void(int)> nested = [&](int depth) {
        Scope frame("nested");
        if (depth) nested(depth - 1);
        else {
            auto worker = monitor.Current();
            std::lock_guard<std::mutex> lock(worker->mutex);
            assert(worker->frames.size() == 12);
        }
    };
    nested(15);
    try { Scope shortWork("short-operation"); throw std::runtime_error("test"); }
    catch (std::runtime_error const&) {}
    {
        auto began = std::chrono::steady_clock::now();
        Scope map("map-update", "map=1 instance=0");
        std::this_thread::sleep_for(std::chrono::milliseconds(150));
        Scope phase("map-players");
        Scope player("map-player", "name=TestBot");
        Scope update("player-update");
        Scope ai("bot-ai-update", "bot=TestBot");
        Scope internal("bot-ai-internal");
        Scope bot("bot-engine", "bot=TestBot");
        Scope action("bot-action-execution", "action=find corpse");
        Scope path("pathfinding", "guid=123");
        for (int attempt = 0; attempt < 120; ++attempt) {
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
            std::lock_guard<std::mutex> lock(logMutex);
            if (!reports.empty()) break;
        }
        std::lock_guard<std::mutex> lock(logMutex);
        if (reports.size() != 1) std::cerr << "Report count: " << reports.size() << "\\n";
        assert(reports.size() == 1);
        assert(reports[0].find("map=1 instance=0") != std::string::npos);
        assert(reports[0].find("bot=TestBot") != std::string::npos);
        assert(reports[0].find("map-players") != std::string::npos);
        assert(reports[0].find("name=TestBot") != std::string::npos);
        assert(reports[0].find("player-update") != std::string::npos);
        assert(reports[0].find("bot-ai-update") != std::string::npos);
        assert(reports[0].find("action=find corpse") != std::string::npos);
        assert(reports[0].find("guid=123") != std::string::npos);
        assert(reports[0].find("short-operation") == std::string::npos);
        assert(reports[0].find("tid=") != std::string::npos);
        auto firstPhase = reports[0].find("phase_ms=");
        assert(firstPhase != std::string::npos);
        assert(reports[0].find("phase_ms=", firstPhase + 1) != std::string::npos);
        auto outerMs = std::stoll(reports[0].substr(firstPhase + 9));
        auto deepestMs = std::stoll(reports[0].substr(reports[0].rfind("phase_ms=") + 9));
        assert(outerMs >= 5000 && outerMs - deepestMs >= 140);
        assert(std::chrono::steady_clock::now() - began >= std::chrono::seconds(5));
    }
    auto worker = monitor.Current();
    {
        std::lock_guard<std::mutex> lock(worker->mutex);
        assert(worker->botCount == 1 && worker->slowCount == 1);
        assert(worker->maxUs >= 4500000);
        assert(worker->slowestBot.find("TestBot") != std::string::npos);
        assert(worker->slowestPhase.find("bot-ai-internal") == std::string::npos);
        worker->summaryStarted -= std::chrono::seconds(60);
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(1200));
    {
        std::lock_guard<std::mutex> lock(logMutex);
        assert(reports.size() == 2);
        assert(reports[1].find("completed_updates=1 slow_updates=1") != std::string::npos);
        assert(reports[1].find("max_completed_phase_ms=") != std::string::npos);
    }
    {
        Scope ai("bot-ai-update", "bot=Boundary");
        std::lock_guard<std::mutex> lock(worker->mutex);
        worker->frames.back().started -= std::chrono::milliseconds(100);
    }
    { Scope ai("bot-ai-update", "bot=Fast"); }
    {
        std::lock_guard<std::mutex> lock(worker->mutex);
        assert(worker->botCount == 2 && worker->slowCount == 1);
        assert(worker->botDepth == 0 && worker->frames.empty());
        worker->botCount = worker->slowCount = 0;
        worker->totalUs = worker->maxUs = worker->phaseMaxUs = 0;
    }
    { Scope ai("bot-ai-update", "bot=AllFast"); }
    {
        std::lock_guard<std::mutex> lock(worker->mutex);
        assert(worker->botCount == 1 && worker->slowCount == 0);
        worker->summaryStarted -= std::chrono::seconds(60);
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(1200));
    {
        std::lock_guard<std::mutex> lock(logMutex);
        assert(reports.size() == 2); // An all-fast completed window emits nothing.
    }
    monitor.Stop();
    assert(!Enabled());
    monitor.Stop();
    monitor.Start();
    { Scope normal("normal-work"); }
    std::this_thread::sleep_for(std::chrono::milliseconds(1100));
    monitor.Stop();
    std::lock_guard<std::mutex> lock(logMutex);
    assert(reports.size() == 2);
}
""")
            executable = path / "test"
            subprocess.run([compiler, "-std=c++17", "-pthread", "-Wall", "-Wextra",
                            "-Werror", "-I", str(path), str(path / "test.cpp"),
                            "-o", str(executable)], check=True)
            subprocess.run([str(executable)], check=True, timeout=20)

    def test_invitation_trace_reports_outcomes_without_changing_acceptance(self):
        compiler = shutil.which("g++")
        if not compiler:
            self.skipTest("C++17 compiler required; run under WSL")
        source = ROOT / "modules" / "mod-playerbots" / "src" / "Ai" / "Base" / "Actions" / "AcceptInvitationAction.cpp"
        with tempfile.TemporaryDirectory() as directory:
            path = pathlib.Path(directory)
            stub = r"""
#pragma once
#include <cassert>
#include <cstdint>
#include <string>
#include <vector>
using uint32 = uint32_t;
inline bool diagnostics = false;
inline std::vector<std::string> traces;
namespace BygdokDiagnostics {
inline bool Enabled() { return diagnostics; }
struct Scope { Scope(char const*, std::string const&) {} };
}
#define LOG_INFO(channel, format, stage, ...) traces.emplace_back(stage)
struct Guid {
    uint32 value;
    std::string ToString() const { return std::to_string(value); }
};
struct Group {
    Guid leader{2};
    bool containsInviter = true;
    Guid GetLeaderGUID() const { return leader; }
    bool IsMember(Guid) const { return containsInviter; }
};
struct WorldPacket {
    WorldPacket(int = 0, int = 0) {}
    template<class T> WorldPacket& operator<<(T const&) { return *this; }
};
struct Session;
struct Player {
    Group* invite = nullptr;
    Group* group = nullptr;
    Session* session = nullptr;
    bool afk = false;
    bool uninvited = false;
    int declines = 0;
    Group* GetGroupInvite() { return invite; }
    Group* GetGroup() { return group; }
    Guid GetGUID() { return {1}; }
    std::string GetName() { return "TestBot"; }
    void SendDirectMessage(WorldPacket*) { ++declines; }
    void UninviteFromGroup() { invite = nullptr; uninvited = true; }
    bool isAFK() { return afk; }
    void ToggleAFK() { afk = !afk; }
    Session* GetSession() { return session; }
    float GetDistance(Player*) { return 100.0f; }
};
struct Session {
    Player* bot;
    bool accept = true;
    int accepts = 0;
    void HandleGroupAcceptOpcode(WorldPacket&) {
        ++accepts;
        if (accept) bot->group = bot->invite;
    }
};
namespace ObjectAccessor {
inline Player* inviter = nullptr;
inline Player* FindPlayer(Guid) { return inviter; }
}
struct Security {
    bool allow = true;
    bool CheckLevelFor(int, bool, Player*) { return allow; }
};
struct AI {
    Security security;
    Player* master = nullptr;
    int resets = 0, strategyResets = 0, follow = 0, greetings = 0;
    Security* GetSecurity() { return &security; }
    void SetMaster(Player* p) { master = p; }
    void ResetStrategies() { ++strategyResets; }
    void ChangeStrategy(char const*, int) { ++follow; }
    void Reset() { ++resets; }
    void TellMaster(std::string const&) { ++greetings; }
};
struct RandomMgr {
    bool random = true;
    bool IsRandomBot(Player*) { return random; }
};
inline RandomMgr sRandomPlayerbotMgr;
struct Config {
    bool SummonWhenGroup = true;
    float SightDistance = 50.0f;
};
inline Config sPlayerbotAIConfig;
struct PlayerbotTextMgr {
    static PlayerbotTextMgr& instance() { static PlayerbotTextMgr mgr; return mgr; }
    std::string GetBotTextOrDefault(char const*, char const*, std::string const&) { return "hello"; }
};
constexpr int SMSG_GROUP_DECLINE = 1, PLAYERBOT_SECURITY_INVITE = 1, BOT_STATE_NON_COMBAT = 1;
inline bool IsSelfBot(Player*) { return false; }
inline int teleports = 0;
inline void Teleport(Player*, Player*, bool) { ++teleports; }
struct Event {};
struct AcceptInvitationAction {
    Player* bot;
    AI* botAI;
    bool Execute(Event);
};
"""
            (path / "Test.h").write_text(stub)
            text = source.read_text()
            for line in text.splitlines():
                if line.startswith('#include "'):
                    (path / line.split('"')[1]).write_text('#include "Test.h"\n')
            (path / "action.cpp").write_text(text)
            (path / "test.cpp").write_text(r"""
#include "Test.h"
int main() {
    Player bot, inviter;
    Session session{&bot};
    bot.session = &session;
    AI ai;
    AcceptInvitationAction action{&bot, &ai};
    Group group;
    assert(!action.Execute({}));
    assert(traces.empty());
    diagnostics = true;
    assert(!action.Execute({}));
    assert(traces.back() == "no-pending-invite");
    bot.invite = &group;
    assert(!action.Execute({}));
    assert(traces.back() == "inviter-not-found");
    ObjectAccessor::inviter = &inviter;
    ai.security.allow = false;
    assert(!action.Execute({}));
    assert(traces.back() == "security-denied");
    assert(bot.uninvited && inviter.declines == 1 && session.accepts == 0);
    bot.invite = &group;
    ai.security.allow = true;
    session.accept = false;
    assert(!action.Execute({}));
    assert(traces.back() == "core-accept-failed");
    session.accept = true;
    group.containsInviter = false;
    assert(!action.Execute({}));
    assert(traces.back() == "core-accept-failed");
    group.containsInviter = true;
    bot.afk = true;
    assert(action.Execute({}));
    assert(traces.back() == "action-complete");
    assert(!bot.afk && ai.master == &inviter);
    assert(ai.strategyResets == 1 && ai.resets == 1 && ai.follow == 1 && ai.greetings == 1);
    assert(teleports == 1);
    sRandomPlayerbotMgr.random = false;
    ai.master = nullptr;
    diagnostics = false;
    auto count = traces.size();
    assert(action.Execute({}));
    assert(traces.size() == count && ai.master == nullptr);
    assert(ai.strategyResets == 2 && ai.resets == 2 && teleports == 2);
}
""")
            executable = path / "test"
            subprocess.run([compiler, "-std=c++17", "-Wall", "-Wextra", "-Werror",
                            "-I", str(path), str(path / "action.cpp"), str(path / "test.cpp"),
                            "-o", str(executable)], check=True)
            subprocess.run([str(executable)], check=True, timeout=10)


if __name__ == "__main__":
    unittest.main()
