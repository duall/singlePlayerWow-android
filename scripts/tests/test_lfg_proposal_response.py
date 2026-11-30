import pathlib
import shutil
import subprocess
import tempfile
import unittest


ROOT = pathlib.Path(__file__).resolve().parents[2]
BOT = ROOT / "modules" / "mod-playerbots" / "src" / "Bot"


class LfgProposalResponseTest(unittest.TestCase):
    def test_actual_response_and_guard(self):
        compiler = shutil.which("g++")
        if not compiler:
            self.skipTest("C++17 compiler required; run under WSL")
        action = (BOT.parent / "Ai" / "Base" / "Actions" / "LfgActions.cpp").read_text()
        action = "bool LfgAcceptAction::Execute" + action.split(
            "bool LfgAcceptAction::Execute", 1)[1].split("bool LfgLeaveAction::Execute", 1)[0]
        ai = (BOT / "PlayerbotAI.cpp").read_text()
        guard = "bool PlayerbotAI::TryRespondToLfgProposal" + ai.split(
            "bool PlayerbotAI::TryRespondToLfgProposal", 1)[1].split(
                "void PlayerbotAI::ReInitCurrentEngine", 1)[0]
        with tempfile.TemporaryDirectory() as directory:
            path = pathlib.Path(directory)
            (path / "test.cpp").write_text(r"""
#include <cassert>
#include <cstdint>
#include <memory>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <vector>
using uint32 = uint32_t;
using uint8 = uint8_t;
constexpr int LFG_PROPOSAL_INITIATING = 0, CMSG_LFG_PROPOSAL_RESULT = 1, UNIT_STATE_ALL_STATE = 1;
inline int errors = 0;
#define LOG_ERROR(...) ++errors
inline int responses = 0;
#define LOG_INFO(...) ++responses
namespace BygdokDiagnostics {
inline bool enabled = true;
inline std::vector<std::string> phases;
inline bool Enabled() { return enabled; }
struct Scope {
    Scope(char const* name, std::string const& = {}) {
        if (enabled) phases.emplace_back(name);
    }
};
}
struct WorldPacket {
    std::vector<uint8> bytes;
    size_t offset = 0;
    WorldPacket(int = 0) {}
    bool empty() const { return bytes.empty(); }
    template<class T> WorldPacket& operator<<(T value) {
        using U = std::conditional_t<std::is_same_v<T, bool>, uint8, T>;
        for (size_t i = 0; i < sizeof(U); ++i)
            bytes.push_back(uint8(uint64_t(value) >> (8 * i)));
        return *this;
    }
    template<class T> WorldPacket& operator>>(T& value) {
        if (offset + sizeof(T) > bytes.size()) throw std::out_of_range("packet");
        value = 0;
        for (size_t i = 0; i < sizeof(T); ++i) value |= T(bytes[offset++]) << (8 * i);
        return *this;
    }
};
struct Event {
    WorldPacket packet;
    WorldPacket const& getPacket() const { return packet; }
};
struct Value {
    uint32 id = 0;
    void Set(uint32 value) { id = value; }
};
struct Context {
    Value proposal;
    template<class T> Value* GetValue(char const*) { return &proposal; }
};
struct Session {
    std::vector<std::unique_ptr<WorldPacket>> packets;
    void QueuePacket(WorldPacket* packet) { packets.emplace_back(packet); }
};
struct Player {
    Session session;
    bool combat = false, dead = false, grouped = false;
    int cleared = 0;
    bool IsInCombat() { return combat; }
    bool isDead() { return dead; }
    bool GetGroup() { return grouped; }
    std::string GetName() { return "TestBot"; }
    Session* GetSession() { return &session; }
    void ClearUnitState(int) { ++cleared; }
};
struct PlayerbotAI {
    uint32 lastLfgProposalId = 0;
    bool lastLfgProposalAnswered = false;
    Context context;
    int resets = 0, strategyResets = 0;
    Context* GetAiObjectContext() { return &context; }
    void Reset() { ++resets; context.proposal.Set(0); }
    void ResetStrategies() { ++strategyResets; }
    bool TryRespondToLfgProposal(uint32 id, bool pending);
};
struct RandomPlayerbotMgr {
    bool random = true;
    int refreshes = 0, talentRefreshes = 0;
    static RandomPlayerbotMgr& instance() { static RandomPlayerbotMgr mgr; return mgr; }
    bool IsRandomBot(Player*) { return random; }
    void Refresh(Player*, bool refreshTalents = true) {
        ++refreshes;
        if (refreshTalents) ++talentRefreshes;
    }
};
struct LfgAcceptAction {
    Player* bot;
    PlayerbotAI* botAI;
    bool Execute(Event event);
};
#define AI_VALUE(type, name) botAI->context.proposal.id
""" + guard + action + r"""
Event proposal(uint32 id, uint8 state = 0, bool answered = false, bool self = true) {
    Event e;
    e.packet << uint32(258) << state << id << uint32(0) << uint8(0) << uint8(2);
    e.packet << uint32(2) << uint8(0) << uint8(0) << uint8(0) << uint8(1) << uint8(1);
    e.packet << uint32(8) << uint8(self) << uint8(0) << uint8(0) << uint8(answered) << uint8(answered);
    return e;
}
void answer(Player& bot, size_t index, uint32 id, bool accepted) {
    auto packet = *bot.session.packets.at(index);
    uint32 actualId;
    uint8 actualAccepted;
    packet >> actualId >> actualAccepted;
    assert(actualId == id && bool(actualAccepted) == accepted);
}
int main() {
    Player bot;
    PlayerbotAI ai;
    LfgAcceptAction action{&bot, &ai};
    auto& mgr = RandomPlayerbotMgr::instance();
    assert(!action.Execute({}));
    assert(action.Execute(proposal(10)));
    answer(bot, 0, 10, true);
    assert(mgr.refreshes == 1 && ai.resets == 1 && ai.strategyResets == 1);
    assert(responses == 1);
    assert((BygdokDiagnostics::phases == std::vector<std::string>{
        "bot-lfg-response", "bot-lfg-refresh", "bot-lfg-reset-strategies", "bot-lfg-reset"}));
    ai.Reset(); ai.ResetStrategies();
    assert(!action.Execute(proposal(10))); // Pending duplicate before core processes the answer.
    assert(!action.Execute(proposal(10, 0, true)));
    assert(!action.Execute(proposal(10, 1))); // Failed.
    assert(!action.Execute(proposal(10, 2))); // Succeeded.
    assert(mgr.refreshes == 1 && bot.session.packets.size() == 1);
    assert(responses == 1 && BygdokDiagnostics::phases.size() == 4);
    assert(!action.Execute(proposal(11, 1)));
    assert(!action.Execute(proposal(11))); // Old pending update after failure.
    assert(!action.Execute(proposal(9)));
    bot.combat = true;
    assert(action.Execute(proposal(12)));
    answer(bot, 1, 12, false);
    bot.combat = false;
    assert(!action.Execute(proposal(12)));
    bot.dead = true;
    assert(action.Execute(proposal(13)));
    answer(bot, 2, 13, false);
    bot.dead = false;
    assert(!action.Execute(proposal(13)));
    assert(mgr.refreshes == 1 && bot.cleared == 1);
    assert(!action.Execute(proposal(14, 0, true)));
    assert(!action.Execute(proposal(14)));
    assert(!action.Execute(proposal(15, 0, false, false)));
    assert(errors == 1);
    bot.grouped = true;
    assert(action.Execute(proposal(16)));
    assert(mgr.refreshes == 1);
    bot.grouped = false; mgr.random = false;
    assert(action.Execute(proposal(17)));
    assert(mgr.refreshes == 1);
    mgr.random = true;
    ai.context.proposal.id = 18;
    assert(action.Execute({}));
    answer(bot, 5, 18, true);
    assert(ai.context.proposal.id == 0 && mgr.refreshes == 2);
    ai.context.proposal.id = 18;
    assert(!action.Execute({}));
    ai.context.proposal.id = 19; bot.dead = true;
    assert(action.Execute({}));
    assert(ai.context.proposal.id == 0);
    answer(bot, 6, 19, false);
    bot.dead = false;
    ai.context.proposal.id = 20;
    assert(!action.Execute(proposal(20, 2))); // Packet state takes precedence over stored ID.
    assert(ai.context.proposal.id == 0);
    assert(bot.session.packets.size() == 7 && mgr.refreshes == 2);
    auto malformed = proposal(21);
    malformed.packet.bytes.resize(10);
    bool threw = false;
    try { action.Execute(malformed); } catch (std::out_of_range const&) { threw = true; }
    assert(threw && bot.session.packets.size() == 7);
    assert(responses == 7);
    BygdokDiagnostics::enabled = false;
    auto phases = BygdokDiagnostics::phases.size();
    assert(action.Execute(proposal(22)));
    answer(bot, 7, 22, true);
    assert(responses == 7 && BygdokDiagnostics::phases.size() == phases);
    assert(mgr.refreshes == 3);
    assert(mgr.talentRefreshes == 0);
}
""")
            executable = path / "test"
            subprocess.run([compiler, "-std=c++17", "-Wall", "-Wextra", "-Werror",
                            str(path / "test.cpp"), "-o", str(executable)], check=True)
            subprocess.run([str(executable)], check=True, timeout=10)


if __name__ == "__main__":
    unittest.main()
