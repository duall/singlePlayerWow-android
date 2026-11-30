import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest


ROOT = Path(__file__).resolve().parents[2]
SOURCE = ROOT / "modules" / "mod-individual-progression" / "src" / "IndividualProgression.cpp"


class RealmProgressionTest(unittest.TestCase):
    def test_progression_authority_and_hidden_flags(self):
        compiler = shutil.which(os.environ.get("CXX", "g++"))
        if not compiler:
            self.skipTest("C++17 compiler required")
        source = SOURCE.read_text()
        functions = source[source.index("bool IndividualProgression::hasPassedProgression"):
                           source.index("void IndividualProgression::CheckAdjustments")]
        harness = r"""
#include <cassert>
#include <cstdint>
#include <regex>
#include <set>
#include <string>
using uint8 = uint8_t;
using uint16 = uint16_t;
using uint32 = uint32_t;
enum ProgressionState : uint8 { PROGRESSION_START = 0, PROGRESSION_WOTLK_TIER_5 = 18 };
enum QuestStatus { QUEST_STATUS_NONE, QUEST_STATUS_REWARDED, QUEST_STATUS_INCOMPLETE };
constexpr uint32 PROGRESSION_FLAG_MC = 66001;
constexpr int SETTING_PROGRESSION_STATE = 0;
constexpr uint16 MAX_QUEST_LOG_SIZE = 25;
struct Setting { uint32 value; };
struct Session { uint32 GetAccountId() { return 1; } };
struct Player {
    uint32 stage = 0;
    std::set<uint32> quests;
    std::set<uint32> active;
    std::set<uint32> updates;
    Setting GetPlayerSetting(char const*, int) { return {stage}; }
    void UpdatePlayerSetting(char const*, int, uint32 value) { stage = value; }
    bool IsQuestRewarded(uint32 id) { return quests.count(id); }
    void SetRewardedQuest(uint32 id) { quests.insert(id); }
    void SendQuestUpdate(uint32 id) { updates.insert(id); }
    void RemoveRewardedQuest(uint32 id) { quests.erase(id); }
    QuestStatus GetQuestStatus(uint32 id) {
        return active.count(id) ? QUEST_STATUS_INCOMPLETE :
            (quests.count(id) ? QUEST_STATUS_REWARDED : QUEST_STATUS_NONE);
    }
    uint16 FindQuestSlot(uint32 id) { return active.count(id) ? 0 : MAX_QUEST_LOG_SIZE; }
    void SetQuestSlot(uint16, uint32) {}
    void RemoveActiveQuest(uint32 id) { active.erase(id); }
    Session* GetSession() { static Session s; return &s; }
};
struct AccountMgr {
    static bool GetName(uint32, std::string& name) { name = "RNDBOT1"; return true; }
};
struct IndividualProgression {
    bool realmWideProgression = false, excludeAccounts = false;
    uint8 realmProgressionStage = 0;
    int progressionLimit = 0;
    std::string excludedAccountsRegex = "^RNDBOT.*";
    bool hasPassedProgression(Player*, ProgressionState) const;
    bool isExcludedFromProgression(Player*) const;
    bool isBeforeProgression(Player*, ProgressionState) const;
    void UpdateProgressionState(Player*, ProgressionState) const;
    void ForceUpdateProgressionState(Player*, ProgressionState) const;
    void SynchronizeRealmProgression(Player*) const;
};
""" + functions + r"""
int main() {
    IndividualProgression p;
    Player character;
    p.excludeAccounts = true;
    assert(p.isExcludedFromProgression(&character));
    p.UpdateProgressionState(&character, static_cast<ProgressionState>(3));
    p.UpdateProgressionState(&character, static_cast<ProgressionState>(1));
    assert(character.stage == 3);
    p.ForceUpdateProgressionState(&character, static_cast<ProgressionState>(2));
    assert(character.stage == 2);
    assert(p.hasPassedProgression(&character, static_cast<ProgressionState>(2)));
    p.realmWideProgression = true;
    p.realmProgressionStage = 8;
    p.progressionLimit = 2;
    character.quests.insert(12345);
    character.quests.insert(66018);
    character.active.insert(66001);
    character.active.insert(66018);
    character.active.insert(12345);
    assert(!p.isExcludedFromProgression(&character));
    assert(p.hasPassedProgression(&character, static_cast<ProgressionState>(8)));
    assert(p.isBeforeProgression(&character, static_cast<ProgressionState>(9)));
    p.SynchronizeRealmProgression(&character);
    assert(character.stage == 8);
    for (uint32 stage = 1; stage <= 18; ++stage)
        assert(character.IsQuestRewarded(66000 + stage) == (stage <= 8));
    assert(character.IsQuestRewarded(12345));
    assert(character.active.size() == 1 && character.active.count(12345));
    assert(character.updates.size() == 8);
    p.UpdateProgressionState(&character, static_cast<ProgressionState>(18));
    p.ForceUpdateProgressionState(&character, static_cast<ProgressionState>(18));
    assert(character.stage == 8);
    p.realmProgressionStage = 0;
    p.SynchronizeRealmProgression(&character);
    assert(character.stage == 0 && character.quests.size() == 1 && character.quests.count(12345));
    p.realmProgressionStage = 18;
    p.SynchronizeRealmProgression(&character);
    assert(character.stage == 18 && character.quests.size() == 19);
    p.realmWideProgression = false;
    p.progressionLimit = 0;
    p.ForceUpdateProgressionState(&character, static_cast<ProgressionState>(4));
    assert(character.stage == 4);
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
