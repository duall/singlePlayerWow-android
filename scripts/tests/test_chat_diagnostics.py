"""Compile the production chat tracker and queue-processing loop against small stubs."""
import pathlib
import shutil
import subprocess
import tempfile
import unittest

ROOT = pathlib.Path(__file__).resolve().parents[2]
BOT = ROOT / "modules/mod-playerbots/src/Bot"


class ChatDiagnosticsTest(unittest.TestCase):
    def test_tracker_and_actual_queue_processing(self):
        compiler = shutil.which("g++")
        if not compiler:
            self.skipTest("C++17 compiler required; run under WSL")
        source = (BOT / "PlayerbotAI.cpp").read_text(encoding="utf-8")
        loop = source.split("    // chat replies\n", 1)[1].split(
            "    // logout if logout timer", 1)[0]
        queue = "void PlayerbotAI::QueueChatResponse" + source.split(
            "void PlayerbotAI::QueueChatResponse", 1)[1].split(
            "bool PlayerbotAI::EqualLowercaseName", 1)[0]
        classification = source.split(
            "                    bool const isFromRandomAccount =", 1)[1].split(
            "                    bool isMentioned", 1)[0]
        classification = "bool const isFromRandomAccount =" + classification
        cooldown = source.split("                    if (isFromFreeBot && isPaused)", 1)[1].split(
            "                    // BG:", 1)[0]
        cooldown = "if (isFromFreeBot && isPaused)" + cooldown
        with tempfile.TemporaryDirectory() as directory:
            path = pathlib.Path(directory)
            (path / "ChatDiagnostics.h").write_text((BOT / "ChatDiagnostics.h").read_text())
            (path / "SharedDefines.h").write_text("""
#pragma once
enum ChatMsg { CHAT_MSG_SYSTEM=0, CHAT_MSG_SAY=1, CHAT_MSG_PARTY=2, CHAT_MSG_GUILD=4,
    CHAT_MSG_YELL=6, CHAT_MSG_WHISPER=7, CHAT_MSG_CHANNEL=17 };
""")
            (path / "StallDiagnostics.h").write_text(r"""
#pragma once
#include <chrono>
#include <cstdint>
#include <mutex>
#include <string>
#include <vector>
using uint32 = uint32_t;
using uint64 = uint64_t;
inline bool enabled = false;
inline std::vector<std::string> reports, phases;
namespace BygdokDiagnostics {
inline bool Enabled() { return enabled; }
struct Scope {
    Scope(char const* name, std::string const& = {}) {
        if (enabled) phases.emplace_back(name);
    }
};
}
inline std::mutex logMutex;
#define LOG_INFO(channel, format, message) do { \
    std::lock_guard<std::mutex> lock(logMutex); reports.push_back(message); \
} while(false)
""")
            (path / "test.cpp").write_text(r"""
#include "ChatDiagnostics.h"
#include <cassert>
#include <list>
#include <memory>
#include <thread>
using BygdokChatDiagnostics::Tracker;
struct ChatQueuedReply {
    uint32 m_type, m_guid1;
    std::string m_msg, m_chanName, m_name;
    time_t m_time;
};
struct Player {
    std::string GetName() { return "Receiver"; }
};
inline int handled = 0;
struct ChatReplyAction {
    static void ChatReplyDo(Player*, uint32&, uint32&, std::string&, std::string&, std::string&) {
        ++handled;
    }
};
struct PlayerbotAI {
    Player player;
    Player* bot = &player;
    Tracker chatDiagnostics;
    std::list<ChatQueuedReply> chatReplies;
    std::list<int> chatCommands;
    int commands = 0;
    void HandleCommands() { ++commands; }
    void QueueChatResponse(const ChatQueuedReply, uint32 = 0, bool = false);
    void Process();
};
struct Config {
    bool randomAccount = false;
    bool IsInRandomAccountList(uint32) { return randomAccount; }
} sPlayerbotAIConfig;
struct Guid { uint32 value; uint32 GetCounter() const { return value; } };
bool classify(uint32 accountId, Guid guid1) {
    bool isFromFreeBot = false;
""" + classification + r"""
    return isFromFreeBot;
}
void applyCooldown(bool isFromFreeBot, bool isPaused, int& accepted) {
""" + cooldown + r"""
    ++accepted;
}
""" + queue + "\nvoid PlayerbotAI::Process() {\n" + loop + "\n}\n" + r"""
int main() {
    using namespace BygdokChatDiagnostics;
    auto start = std::chrono::steady_clock::now();
    Tracker tracker;
    tracker.Register(10);
    assert(classify(1, {10})); // Registered AI recognised even with diagnostics disabled.
    assert(!classify(1, {99})); // Ordinary human retains human classification.
    int accepted = 0;
    applyCooldown(classify(1, {10}), true, accepted);
    assert(accepted == 0); // Guild Mate message is ignored while the receiver is paused.
    applyCooldown(classify(1, {10}), false, accepted);
    assert(accepted == 1); // Guild Mate chatting remains possible after the pause.
    applyCooldown(classify(1, {99}), true, accepted);
    assert(accepted == 2); // Human messages retain their existing cooldown exemption.
    sPlayerbotAIConfig.randomAccount = true;
    assert(classify(1, {99})); // Existing random-account handling retained.
    sPlayerbotAIConfig.randomAccount = false;
    tracker.Received(CHAT_MSG_GUILD);
    tracker.Queued(CHAT_MSG_GUILD, 10, 1, false, "Ignored", "", "secret", time(nullptr));
    tracker.Report("Receiver", 0, start + std::chrono::seconds(61));
    assert(reports.empty());
    enabled = true;
    tracker.Report("Receiver", 0, start + std::chrono::seconds(61));
    assert(reports.empty()); // Disabled diagnostics collected nothing.
    for (unsigned type : {CHAT_MSG_SAY, CHAT_MSG_PARTY, CHAT_MSG_YELL, CHAT_MSG_WHISPER,
                         CHAT_MSG_GUILD, CHAT_MSG_CHANNEL, CHAT_MSG_SYSTEM})
        tracker.Received(type);
    {
        Tracker sender;
        sender.Register(20);
        Tracker secondIdentity;
        secondIdentity.Register(20);
        assert(Identities::Instance().Contains(20));
        tracker.Queued(CHAT_MSG_GUILD, 20, 2, false, "GuildBot", "", "private text", time(nullptr)+15);
    }
    assert(!Identities::Instance().Contains(20));
    assert(!classify(2, {20})); // Logged-out AI identity is removed.
    tracker.Queued(CHAT_MSG_WHISPER, 30, 3, true, "RandomBot", "", "private text", time(nullptr)+10);
    for (int i = 0; i < 10000; ++i)
        tracker.Queued(CHAT_MSG_CHANNEL, 40, 4, false, "Unregistered", "General\n[zone]",
            "private text", time(nullptr)+5);
    tracker.Processed(8, 5, 3);
    tracker.Report("Receiver", 9999, start + std::chrono::seconds(120));
    assert(reports.empty()); // Only 59 seconds since the preceding report check.
    tracker.Report("Receiver", 9999, start + std::chrono::seconds(121));
    assert(reports.size() == 1);
    auto const text = reports[0];
    assert(text.find("received=7 queued=10002 dispatched=3 scanned=8 deferred_visits=5") != std::string::npos);
    assert(text.find("random_account=1 other_registered_ai=1 unregistered_sender=10000") != std::string::npos);
    assert(text.find("guild_received_queued=1/1") != std::string::npos);
    assert(text.find("whisper_received_queued=1/1") != std::string::npos);
    assert(text.find("channel_received_queued=1/10000") != std::string::npos);
    assert(text.find("say_received_queued=1/0") != std::string::npos);
    assert(text.find("party_received_queued=1/0") != std::string::npos);
    assert(text.find("yell_received_queued=1/0") != std::string::npos);
    assert(text.find("other_received_queued=1/0") != std::string::npos);
    assert(text.find("name=GuildBot account=2 random_account=0 registered_ai=1") != std::string::npos);
    assert(text.find("General__zone_") != std::string::npos);
    assert(text.find("private text") == std::string::npos);
    assert(Label(std::string(1000, 'a')).size() == 64);
    assert(Fingerprint("same") == Fingerprint("same"));
    assert(Fingerprint("same") != Fingerprint("different"));
    std::size_t count = 0, offset = 0;
    while ((offset = text.find(" sample=[", offset)) != std::string::npos) { ++count; ++offset; }
    assert(count == 4 && text.size() < 2000);
    tracker.Report("Receiver", 0, start + std::chrono::seconds(181));
    assert(reports.size() == 1); // Empty window has no output.

    auto run = [&](bool tracing) {
        enabled = tracing;
        PlayerbotAI ai;
        ai.chatDiagnostics.Register(50);
        auto now = time(nullptr);
        ai.QueueChatResponse({CHAT_MSG_WHISPER, 30, "due", "", "Random", now-1}, 3, true);
        ai.QueueChatResponse({CHAT_MSG_GUILD, 40, "future", "", "Guild", now+3600}, 4, false);
        ai.Process();
        assert(ai.chatReplies.size() == 1 && ai.chatReplies.front().m_msg == "future");
        assert(ai.commands == 1);
        ai.chatDiagnostics.Report("Receiver", ai.chatReplies.size(),
            std::chrono::steady_clock::now() + std::chrono::seconds(61));
    };
    auto before = reports.size();
    run(false);
    assert(reports.size() == before && phases.empty());
    run(true);
    assert(handled == 2 && reports.size() == before+1);
    assert(reports.back().find("queued=2 dispatched=1 scanned=2 deferred_visits=1") != std::string::npos);
    assert(phases[1] == "bot-chat-reply-dispatch");

    // Packet delivery can update diagnostic counters concurrently; no live pointers are used.
    Tracker concurrent;
    concurrent.Register(60);
    std::vector<std::thread> threads;
    for (int i=0; i<4; ++i)
        threads.emplace_back([&] {
            for (int j=0; j<1000; ++j) {
                concurrent.Received(CHAT_MSG_SAY);
                concurrent.Queued(CHAT_MSG_SAY, 60, 6, false, "Bot", "", "hello", time(nullptr));
            }
        });
    for (auto& thread : threads) thread.join();
    concurrent.Report("Receiver", 4000, std::chrono::steady_clock::now()+std::chrono::seconds(61));
    assert(reports.back().find("received=4000 queued=4000") != std::string::npos);
    assert(reports.back().find("other_registered_ai=4000") != std::string::npos);
}
""")
            executable = path / "test"
            subprocess.run([compiler, "-std=c++17", "-pthread", "-Wall", "-Wextra", "-Werror",
                            "-I", str(path), str(path / "test.cpp"), "-o", str(executable)],
                           check=True)
            subprocess.run([str(executable)], check=True, timeout=20)


if __name__ == "__main__":
    unittest.main()
