from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest


ROOT = Path(__file__).resolve().parents[2]
SOURCE = ROOT / "modules" / "mod-transmog-plus" / "src"


class TransmogTipsProtocolTest(unittest.TestCase):
    def test_server_query_and_update(self):
        compiler = shutil.which("g++")
        if not compiler:
            self.skipTest("g++ is required for the server protocol test")
        protocol = (SOURCE / "TransmogAddonProtocol.cpp").read_text()
        protocol = "\n".join(line for line in protocol.splitlines()
                             if not line.startswith('#include "'))
        rules = (SOURCE / "TransmogRules.cpp").read_text()
        rules = rules[rules.index("bool TransmogRules_CanNeverTransmog("):
                      rules.index("// Apply source-item quality")]
        collection = (SOURCE / "TransmogPlayerScript.cpp").read_text()
        collection = collection[collection.index("void CollectAppearance("):
                                collection.index("void CollectQuestAppearances(")]
        source = STUBS + rules + protocol + collection + MAIN
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / "protocol.cpp"
            binary = Path(directory) / "protocol"
            path.write_text(source)
            subprocess.run([compiler, "-std=c++20", "-Wall", "-Wextra", "-Werror",
                            str(path), "-o", str(binary)], check=True)
            subprocess.run([str(binary)], check=True)


STUBS = r'''
#include <algorithm>
#include <cassert>
#include <charconv>
#include <cstdint>
#include <shared_mutex>
#include <sstream>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <vector>
using uint8 = uint8_t;
using uint32 = uint32_t;
constexpr int ITEM_CLASS_ARMOR = 4, ITEM_CLASS_WEAPON = 2;
constexpr int INVTYPE_BAG = 18, INVTYPE_RELIC = 28, INVTYPE_FINGER = 11;
constexpr int INVTYPE_TRINKET = 12, INVTYPE_AMMO = 24, INVTYPE_QUIVER = 27, INVTYPE_NECK = 2;
constexpr int CHAT_MSG_WHISPER = 1, LANG_ADDON = 2, PLAYERHOOK_CAN_PLAYER_USE_PRIVATE_CHAT = 3;
constexpr int EQUIPMENT_SLOT_START = 0, EQUIPMENT_SLOT_END = 19, INVENTORY_SLOT_BAG_0 = 0;
struct ItemTemplate { uint32 Class, InventoryType, ItemId, SubClass; };
struct WorldPacket { std::string message; };
struct Session {
    uint32 account = 10;
    std::string last;
    unsigned packets = 0;
    unsigned notifications = 0;
    uint32 GetAccountId() const { return account; }
    void SendPacket(WorldPacket* packet) { last = packet->message; ++packets; }
};
struct Item { ItemTemplate const* GetTemplate() const { return nullptr; } };
struct Player {
    Session session;
    Session* GetSession() { return &session; }
    int GetGUID() { return 1; }
    Item* GetItemByPos(int, int) { return nullptr; }
    uint32 GetMoney() { return 0; }
};
struct ChatHandler {
    Session* session;
    explicit ChatHandler(Session* value) : session(value) {}
    template <typename... Args>
    void PSendSysMessage(char const*, Args const&...) { ++session->notifications; }
    static void BuildChatPacket(WorldPacket& packet, int, int, Player*, Player*,
                                std::string const& message) { packet.message = message; }
};
struct Database {
    unsigned writes = 0;
    template <typename... Args>
    void Execute(char const*, Args const&...) { ++writes; }
};
Database CharacterDatabase;
constexpr int LANG_TRANSMOG_APPEARANCE_ADDED = 15;
char const* Tstr(Session*, int) { return "added"; }
struct ObjectMgr {
    std::unordered_map<uint32, ItemTemplate> items;
    ItemTemplate const* GetItemTemplate(uint32 id) {
        auto it = items.find(id);
        return it == items.end() ? nullptr : &it->second;
    }
};
ObjectMgr objectMgr;
ObjectMgr* sObjectMgr = &objectMgr;
enum class TransmogApplyResult { Success, AlreadyApplied, Invalid };
struct Transmog {
    bool Enable = true;
    std::shared_mutex collectionMutex;
    std::unordered_map<uint32, std::unordered_set<uint32>> collectionCache;
    void LoadCollectionForAccount(uint32 account) { collectionCache.try_emplace(account); }
    bool AddCollectedAppearance(uint32 account, uint32 item) {
        return collectionCache[account].insert(item).second;
    }
    static std::string GetItemLink(uint32, Session*) { return "[Item]"; }
    uint32 GetSlotAppearance(int, uint8) { return 0; }
    static std::string GetSlotName(uint8) { return {}; }
    static std::vector<ItemTemplate const*> GetValidAppearances(Player*, ItemTemplate const*) { return {}; }
    TransmogApplyResult ApplyAppearance(Player*, uint8, uint32) { return TransmogApplyResult::Invalid; }
    void SetSlotAppearance(Player*, uint8, uint32) {}
    void RefreshSlot(Player*, uint8) {}
    void ClearAllSlots(Player*) {}
    void RefreshAllSlots(Player*) {}
    uint32 GetAppearanceCost(uint32) { return 0; }
};
Transmog transmog;
Transmog* sTransmog = &transmog;
struct PlayerScript {
    PlayerScript(char const*, std::initializer_list<int>) {}
    virtual ~PlayerScript() = default;
    virtual bool OnPlayerCanUseChat(Player*, uint32, uint32, std::string&, Player*) { return true; }
};
namespace Acore {
std::vector<std::string_view> Tokenize(std::string const& text, char delimiter, bool) {
    std::vector<std::string_view> result;
    std::string_view view(text);
    size_t start = 0;
    while (true) {
        size_t end = view.find(delimiter, start);
        result.push_back(view.substr(start, end - start));
        if (end == std::string_view::npos) break;
        start = end + 1;
    }
    return result;
}
}
namespace TransmogAddon { constexpr char const* PREFIX = "transmog"; }
'''

MAIN = r'''
int main() {
    Player player, other;
    TransmogAddonProtocolScript script;
    objectMgr.items.emplace(100, ItemTemplate{ITEM_CLASS_WEAPON, 1, 100, 0});
    objectMgr.items.emplace(200, ItemTemplate{ITEM_CLASS_ARMOR, INVTYPE_FINGER, 200, 0});
    objectMgr.items.emplace(300, ItemTemplate{0, 1, 300, 0});
    transmog.collectionCache[10].insert(100);
    auto query = [&](std::string message) {
        return script.OnPlayerCanUseChat(&player, CHAT_MSG_WHISPER, LANG_ADDON, message, &player);
    };
    assert(!query("BYGDOK_MOGTIP\tQ:100:7"));
    assert(player.session.last == "BYGDOK_MOGTIP\tS:100:7:2");
    transmog.collectionCache[10].clear();
    assert(!query("BYGDOK_MOGTIP\tQ:100:8"));
    assert(player.session.last == "BYGDOK_MOGTIP\tS:100:8:1");
    for (auto id : {200, 300, 999}) {
        assert(!query("BYGDOK_MOGTIP\tQ:" + std::to_string(id) + ":9"));
        assert(player.session.last == "BYGDOK_MOGTIP\tS:" + std::to_string(id) + ":9:0");
    }
    player.session.account = 20;
    assert(!query("BYGDOK_MOGTIP\tQ:100:10"));
    assert(player.session.last == "BYGDOK_MOGTIP\tE:100:10");
    unsigned count = player.session.packets;
    for (auto message : {"BYGDOK_MOGTIP\tQ:0:1", "BYGDOK_MOGTIP\tQ:100:0",
                         "BYGDOK_MOGTIP\tQ:100:1:2", "BYGDOK_MOGTIP\tQ:100x:1",
                         "BYGDOK_MOGTIP\tQ:4294967296:1"}) {
        assert(!query(message));
    }
    assert(player.session.packets == count);
    std::string message = "BYGDOK_MOGTIP\tQ:100:11";
    assert(script.OnPlayerCanUseChat(&player, CHAT_MSG_WHISPER, LANG_ADDON, message, &other));
    assert(script.OnPlayerCanUseChat(&player, 0, LANG_ADDON, message, &player));
    assert(script.OnPlayerCanUseChat(&player, CHAT_MSG_WHISPER, 0, message, &player));
    transmog.Enable = false;
    assert(script.OnPlayerCanUseChat(&player, CHAT_MSG_WHISPER, LANG_ADDON, message, &player));
    assert(player.session.packets == count);
    TransmogAddon::SendCollectedTipUpdate(&player, 100);
    assert(player.session.last == "BYGDOK_MOGTIP\tU:100");
    // Exercise the production acquisition function, including duplicate collection.
    transmog.Enable = true;
    player.session.account = 10;
    transmog.collectionCache[10].clear();
    count = player.session.packets;
    CollectAppearance(&player, 100, true);
    assert(transmog.collectionCache[10].contains(100));
    assert(player.session.packets == count + 1);
    assert(player.session.last == "BYGDOK_MOGTIP\tU:100");
    assert(CharacterDatabase.writes == 1 && player.session.notifications == 1);
    CollectAppearance(&player, 100, true);
    assert(player.session.packets == count + 1);
    assert(CharacterDatabase.writes == 1 && player.session.notifications == 1);
    CollectAppearance(&player, 200, true);
    assert(CharacterDatabase.writes == 1);
    transmog.collectionCache[10].clear();
    CollectAppearance(&player, 100, false);
    assert(CharacterDatabase.writes == 2 && player.session.packets == count + 1);
}
'''
