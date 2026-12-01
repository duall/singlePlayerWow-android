import subprocess
import tempfile
import unittest
from pathlib import Path


ROOT = Path(__file__).resolve().parents[2]
SOURCE = ROOT / "modules" / "mod-bygdok-enchanting" / "src" / "EnchantingService.cpp"

HARNESS = r"""
#include <cassert>
#include <cstdint>
#include <limits>
#include <map>
#include <string>
#include <vector>
using uint32 = uint32_t;
using int32 = int32_t;
constexpr uint32 Sender = 9000200, GOSSIP_ICON_CHAT = 0;
constexpr char StateKey[] = "state";
struct Guid {
    uint32 value = 0;
    void Clear() { value = 0; }
    std::string ToString() const { return std::to_string(value); }
};
struct State {
    Guid trainer{1}, item{2};
    uint32 spell = 3, nextId = 1000;
    std::vector<Guid> items{{2}};
    std::vector<uint32> spells{7420};
};
struct Menu {
    std::map<int32, uint32> actions;
    void AddMenuItem(int32 id, int, std::string const&, uint32, uint32 action,
        std::string const&, int) { actions[id] = action; }
};
struct Talk {
    Menu menu;
    Menu& GetGossipMenu() { return menu; }
};
struct Data {
    State* state = nullptr;
    template <class T> T* Get(char const*) { return state; }
};
struct Player {
    Talk talk;
    Talk* PlayerTalkClass = &talk;
    Data CustomData;
    Guid GetGUID() const { return {1}; }
    Player* GetSession() { return this; }
};
void ClearGossipMenuFor(Player* p) { p->talk.menu.actions.clear(); }
void CloseGossipMenuFor(Player*) {}
struct ChatHandler {
    explicit ChatHandler(Player*) {}
    void SendSysMessage(char const*) {}
};
#define LOG_ERROR(...) ((void)0)
"""

TEST = r"""
int main() {
    Player p;
    State state;
    p.CustomData.state = &state;
    assert(AddOption(&p, state, "first", 1));
    assert(p.talk.menu.actions.count(1000) == 1);
    Error(&p, "retry");
    assert(p.talk.menu.actions.empty());
    assert(state.nextId == 1001 && state.spell == 0 && state.item.value == 0);
    assert(AddOption(&p, state, "second", 2));
    assert(p.talk.menu.actions.count(1000) == 0);
    assert(p.talk.menu.actions.count(1001) == 1);
    state.nextId = uint32(std::numeric_limits<int32>::max());
    assert(!AddOption(&p, state, "exhausted", 3));
    assert(p.talk.menu.actions.size() == 1);
}
"""


class EnchantingGossipTest(unittest.TestCase):
    def test_actual_option_ids_are_not_reused_after_error(self):
        source = SOURCE.read_text(encoding="utf-8")
        functions = source[source.index("void Error("):source.index("void SendMenu(")]
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp)
            (path / "test.cpp").write_text(HARNESS + functions + TEST, encoding="utf-8")
            subprocess.run(
                ["g++", "-std=c++17", "-Wall", "-Wextra", "-Werror",
                 str(path / "test.cpp"), "-o", str(path / "test")],
                check=True,
            )
            subprocess.run([str(path / "test")], check=True)


if __name__ == "__main__":
    unittest.main()
