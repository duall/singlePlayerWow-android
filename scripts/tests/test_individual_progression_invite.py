import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest


ROOT = Path(__file__).resolve().parents[2]
SOURCE = ROOT / "modules" / "mod-individual-progression" / "src" / "IndividualProgressionPlayer.cpp"


class IndividualProgressionInviteTest(unittest.TestCase):
    def test_invite_hook_notifies_on_rejection(self):
        compiler = shutil.which(os.environ.get("CXX", "g++"))
        if not compiler:
            self.skipTest("C++17 compiler required; run under WSL")

        source = SOURCE.read_text()
        invite = "bool OnPlayerCanGroupInvite" + source.split(
            "bool OnPlayerCanGroupInvite", 1
        )[1].split("bool OnPlayerCanGroupAccept", 1)[0]
        accept = "bool OnPlayerCanGroupAccept" + source.split(
            "bool OnPlayerCanGroupAccept", 1
        )[1].split("void OnPlayerCreatureKill", 1)[0]
        hook = (invite + accept).replace(" override", "")
        harness = r"""
#include <cassert>
#include <cstdint>
#include <string>
using uint8 = uint8_t;
constexpr int SETTING_PROGRESSION_STATE = 0;
struct Setting { uint8 value; };
struct Player {
    uint8 stage = 0;
    bool excluded = false;
    std::string message;
    Player* GetSession() { return this; }
    Setting GetPlayerSetting(char const*, int) { return {stage}; }
};
struct Progression { bool enabled = true, enforceGroupRules = true, realmWideProgression = false; } progression;
auto* sIndividualProgression = &progression;
Player* target = nullptr;
struct Guid { int GetCounter() { return 1; } };
struct Group { Guid GetLeaderGUID() { return {}; } };
struct ObjectAccessor {
    static Player* FindPlayerByName(std::string const&, bool) { return target; }
    static Player* FindPlayerByLowGUID(int) { return target; }
};
struct ChatHandler {
    Player* player;
    explicit ChatHandler(Player* p) : player(p) {}
    void SendSysMessage(char const* text) { player->message = text; }
    void PSendSysMessage(char const* text, std::string const& name) { player->message = std::string(text) + name; }
};
struct TestHook {
    bool isExcludedFromProgression(Player* player) { return player->excluded; }
""" + hook + r"""
};
int main() {
    TestHook hook;
    Player inviter, invitee;
    target = &invitee;
    std::string name = "Invitee";
    assert(hook.OnPlayerCanGroupInvite(&inviter, name));
    assert(inviter.message.empty());
    invitee.stage = 1;
    assert(!hook.OnPlayerCanGroupInvite(&inviter, name));
    assert(inviter.message.find("progression stages differ") != std::string::npos);
    assert(inviter.message.find(name) != std::string::npos);
    inviter.message.clear();
    progression.realmWideProgression = true;
    assert(hook.OnPlayerCanGroupInvite(&inviter, name) && inviter.message.empty());
    Group group;
    assert(hook.OnPlayerCanGroupAccept(&inviter, &group));
    progression.realmWideProgression = false;
    assert(!hook.OnPlayerCanGroupAccept(&inviter, &group));
    progression.enforceGroupRules = false;
    assert(hook.OnPlayerCanGroupInvite(&inviter, name) && inviter.message.empty());
    progression.enforceGroupRules = true;
    progression.enabled = false;
    assert(hook.OnPlayerCanGroupInvite(&inviter, name) && inviter.message.empty());
    progression.enabled = true;
    inviter.excluded = true;
    assert(hook.OnPlayerCanGroupInvite(&inviter, name) && inviter.message.empty());
    inviter.excluded = false;
    target = nullptr;
    assert(!hook.OnPlayerCanGroupInvite(&inviter, name));
    assert(inviter.message.find("Unable to check") != std::string::npos);
}
"""
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory)
            test_source = path / "test.cpp"
            executable = path / "test"
            test_source.write_text(harness)
            subprocess.run([compiler, "-std=c++17", str(test_source), "-o", str(executable)], check=True)
            subprocess.run([str(executable)], check=True)


if __name__ == "__main__":
    unittest.main()
