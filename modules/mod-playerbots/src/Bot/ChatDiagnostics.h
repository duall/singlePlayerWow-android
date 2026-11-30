#ifndef PLAYERBOTS_CHAT_DIAGNOSTICS_H
#define PLAYERBOTS_CHAT_DIAGNOSTICS_H

#include "StallDiagnostics.h"
#include "SharedDefines.h"
#include <algorithm>
#include <array>
#include <cstdint>
#include <ctime>
#include <utility>
#include <sstream>
#include <unordered_map>

namespace BygdokChatDiagnostics
{
inline std::string Label(std::string const& value)
{
    std::string result = value.substr(0, 64);
    for (char& c : result)
        if (static_cast<unsigned char>(c) < 32 || c == '[' || c == ']' || c == '"')
            c = '_';
    return result;
}

inline std::uint64_t Fingerprint(std::string const& text)
{
    std::uint64_t hash = 14695981039346656037ULL;
    for (unsigned char c : text)
        hash = (hash ^ c) * 1099511628211ULL;
    return hash;
}

// Copy identities only: packet delivery must not inspect a sender on another map thread.
class Identities
{
public:
    static Identities& Instance()
    {
        static Identities identities;
        return identities;
    }

    void Add(std::uint32_t guid)
    {
        std::lock_guard<std::mutex> lock(mutex);
        ++guids[guid];
    }

    void Remove(std::uint32_t guid)
    {
        std::lock_guard<std::mutex> lock(mutex);
        auto it = guids.find(guid);
        if (it != guids.end() && !--it->second)
            guids.erase(it);
    }

    bool Contains(std::uint32_t guid)
    {
        std::lock_guard<std::mutex> lock(mutex);
        return guids.find(guid) != guids.end();
    }

private:
    std::mutex mutex;
    std::unordered_map<std::uint32_t, unsigned> guids;
};

class Tracker
{
public:
    void Register(std::uint32_t guid)
    {
        identity = guid;
        Identities::Instance().Add(guid);
    }

    ~Tracker()
    {
        if (identity)
            Identities::Instance().Remove(identity);
    }

    void Received(unsigned type)
    {
        if (!BygdokDiagnostics::Enabled())
            return;
        std::lock_guard<std::mutex> lock(mutex);
        ++received;
        ++channels[Bucket(type)].received;
    }

    void Queued(unsigned type, std::uint32_t sender, std::uint32_t account, bool randomAccount,
        std::string const& name, std::string const& channel, std::string const& text, std::time_t due)
    {
        if (!BygdokDiagnostics::Enabled())
            return;
        bool ai = Identities::Instance().Contains(sender);
        std::lock_guard<std::mutex> lock(mutex);
        ++queued;
        ++channels[Bucket(type)].queued;
        if (randomAccount)
            ++fromRandomAccount;
        else if (ai)
            ++fromOtherAI;
        else
            ++fromUnregistered;
        if (due > latestDue)
            latestDue = due;
        Sample sample{sender, account, type, randomAccount, ai, Label(name), Label(channel),
            text.size(), Fingerprint(text), due};
        // Keep the first two and rolling latest two accepted messages in each window.
        std::size_t slot = sampleCount < 4 ? sampleCount : 2 + ((sampleCount - 4) % 2);
        samples[slot] = std::move(sample);
        ++sampleCount;
    }

    void Processed(std::uint64_t visited, std::uint64_t future, std::uint64_t removed)
    {
        if (!BygdokDiagnostics::Enabled())
            return;
        std::lock_guard<std::mutex> lock(mutex);
        scanned += visited;
        deferred += future;
        dispatched += removed;
    }

    void Report(std::string const& bot, std::size_t pending,
        std::chrono::steady_clock::time_point now = std::chrono::steady_clock::now())
    {
        if (!BygdokDiagnostics::Enabled())
            return;
        std::string report;
        {
            std::lock_guard<std::mutex> lock(mutex);
            if (now - windowStarted < std::chrono::seconds(60))
                return;
            if (received || queued || scanned || pending)
            {
                std::time_t wallNow = std::time(nullptr);
                std::ostringstream out;
                out << "bot=" << Label(bot) << " guid=" << identity
                    << " window_ms=" << std::chrono::duration_cast<std::chrono::milliseconds>(
                        now - windowStarted).count()
                    << " pending=" << pending << " received=" << received << " queued=" << queued
                    << " dispatched=" << dispatched << " scanned=" << scanned << " deferred_visits=" << deferred
                    << " random_account=" << fromRandomAccount << " other_registered_ai=" << fromOtherAI
                    << " unregistered_sender=" << fromUnregistered
                    << " latest_due_in_s=" << (latestDue ? latestDue - wallNow : 0);
                static char const* const names[] = {"say", "party", "yell", "whisper", "guild", "channel", "other"};
                for (std::size_t i = 0; i < channels.size(); ++i)
                    out << " " << names[i] << "_received_queued=" << channels[i].received << "/" << channels[i].queued;
                for (std::size_t i = 0; i < std::min(sampleCount, samples.size()); ++i)
                {
                    auto const& sample = samples[i];
                    out << " sample=[sender=" << sample.sender << " name=" << sample.name
                        << " account=" << sample.account << " random_account=" << sample.randomAccount
                        << " registered_ai=" << sample.ai << " type=" << sample.type
                        << " channel=" << sample.channel << " bytes=" << sample.bytes
                        << " text_hash=" << sample.hash << " due_in_s=" << sample.due - wallNow << "]";
                }
                report = out.str();
            }
            received = queued = scanned = deferred = dispatched = 0;
            fromRandomAccount = fromOtherAI = fromUnregistered = 0;
            latestDue = 0;
            sampleCount = 0;
            channels = {};
            samples = {};
            windowStarted = now;
        }
        if (!report.empty())
            LOG_INFO("server", "BYGDOK_CHAT_QUEUE {}", report);
    }

private:
    static std::size_t Bucket(unsigned type)
    {
        switch (type)
        {
            case CHAT_MSG_SAY: return 0;
            case CHAT_MSG_PARTY: return 1;
            case CHAT_MSG_YELL: return 2;
            case CHAT_MSG_WHISPER: return 3;
            case CHAT_MSG_GUILD: return 4;
            case CHAT_MSG_CHANNEL: return 5;
            default: return 6;
        }
    }

    struct ChannelCounts { std::uint64_t received = 0, queued = 0; };
    struct Sample
    {
        std::uint32_t sender = 0, account = 0;
        unsigned type = 0;
        bool randomAccount = false, ai = false;
        std::string name, channel;
        std::size_t bytes = 0;
        std::uint64_t hash = 0;
        std::time_t due = 0;
    };

    std::mutex mutex;
    std::uint32_t identity = 0;
    std::uint64_t received = 0, queued = 0, scanned = 0, deferred = 0, dispatched = 0;
    std::uint64_t fromRandomAccount = 0, fromOtherAI = 0, fromUnregistered = 0;
    std::time_t latestDue = 0;
    std::size_t sampleCount = 0;
    std::array<ChannelCounts, 7> channels{};
    std::array<Sample, 4> samples{};
    std::chrono::steady_clock::time_point windowStarted = std::chrono::steady_clock::now();
};
}

#endif
