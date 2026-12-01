#include <algorithm>
#include <array>
#include <atomic>
#include <cassert>
#include <cmath>
#include <cstdint>
#include <deque>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <type_traits>
#include <vector>
#include "DataMap.h"

using uint8 = uint8_t;
using uint16 = uint16_t;
using uint32 = uint32_t;
using uint64 = uint64_t;
using int32 = int32_t;
struct ObjectGuid
{
    uint32 value = 0;
    uint32 GetCounter() const { return value; }
    bool operator<(ObjectGuid rhs) const { return value < rhs.value; }
};
using GuidSet = std::set<ObjectGuid>;
constexpr int ITEM_FLAG_MULTI_DROP = 1;
constexpr unsigned MAX_NR_LOOT_ITEMS = 18, MAX_NR_QUEST_ITEMS = 32;
constexpr int GLOBALHOOK_CAN_LOOT_ITEM = 1;
enum RollVote { PASS, NEED, GREED, DISENCHANT };
struct Roll {};
struct Field
{
    double value = 0;
    template<class T> T Get() const { return static_cast<T>(value); }
};
struct Result
{
    std::vector<std::vector<Field>> rows;
    std::size_t index = 0;
    Field* Fetch() { return rows.at(index).data(); }
    bool NextRow() { return ++index < rows.size(); }
    std::size_t GetRowCount() const { return rows.size(); }
};
using QueryResult = std::shared_ptr<Result>;
QueryResult Rows(std::initializer_list<std::initializer_list<double>> rows)
{
    auto result = std::make_shared<Result>();
    for (auto const& row : rows)
    {
        std::vector<Field> fields;
        for (double value : row)
            fields.push_back({value});
        result->rows.push_back(fields);
    }
    return result;
}
struct Database
{
    struct AccountSpell { bool learned = false; uint8 stage = 0; };
    bool fail = false, failWrite = false;
    std::map<uint32, std::set<uint32>> history, owned;
    std::map<std::pair<uint32, uint32>, AccountSpell> accounts;
    std::map<std::pair<uint32, uint32>, uint8> origins;
    std::deque<QueryResult> queued;
    template<class T> static uint32 Number(T value)
    {
        if constexpr (std::is_integral_v<T>)
            return uint32(value);
        else
            return 0;
    }
    template<class... Args> QueryResult Query(char const* sql, Args... args)
    {
        if (fail)
            return {};
        if (!queued.empty())
        {
            auto result = queued.front();
            queued.pop_front();
            return result;
        }
        std::string text(sql);
        std::vector<uint32> values{Number(args)...};
        if (text.find("SELECT 0 AS SpellId") == 0)
            return Rows({{0, 0, 0, 0, 0, 0, 0}});
        if (text.find("LIMIT 1") != std::string::npos)
            return Rows({{0}});
        if (text.find("SELECT learned, required_stage") == 0)
        {
            auto found = accounts.find({values.at(0), values.at(1)});
            return found == accounts.end() ? QueryResult{} :
                Rows({{double(found->second.learned), double(found->second.stage)}});
        }
        if (text.find("SELECT 0 AS spell_id,") == 0)
        {
            auto result = Rows({{0, 0, 0}});
            for (auto const& [key, ownedSpell] : accounts)
                if (key.first == values.at(0))
                    result->rows.push_back({{double(key.second)}, {double(ownedSpell.learned)}, {double(ownedSpell.stage)}});
            return result;
        }
        if (text.find("SELECT origin FROM") == 0)
        {
            auto found = origins.find({values.at(0), values.at(1)});
            return found == origins.end() ? QueryResult{} : Rows({{double(found->second)}});
        }
        if (text.find("SELECT 0 AS spell_id UNION ALL SELECT spell_id FROM mod_bygdok_collectibles_spell_origins") == 0)
        {
            auto result = Rows({{0}});
            for (auto const& [key, origin] : origins)
                if (key.first == values.at(0) && origin)
                    result->rows.push_back({{double(key.second)}});
            return result;
        }
        if (text.find("SELECT 0 AS item_entry UNION ALL SELECT item_entry") == 0)
        {
            auto result = Rows({{0}});
            for (uint32 item : history[values.at(0)])
                result->rows.push_back({Field{double(item)}});
            return result;
        }
        if (text.find("SELECT item_entry FROM mod_bygdok_collectibles_acquisitions") == 0)
            return history[values.at(0)].count(values.at(1)) ? Rows({{double(values[1])}}) : QueryResult{};
        if (text.find("SELECT 0 AS itemEntry") == 0)
        {
            auto result = Rows({{0}});
            for (uint32 item : owned[values.at(0)])
                result->rows.push_back({Field{double(item)}});
            return result;
        }
        return {};
    }
    template<class... Args> void DirectExecute(char const* sql, Args... args)
    {
        if (failWrite)
            return;
        std::string text(sql);
        std::vector<uint32> values{Number(args)...};
        uint32 guid = values.at(0), item = values.at(1);
        if (text.find("mod_bygdok_collectibles_spell_origins") != std::string::npos)
            origins[{guid, item}] = uint8(values.at(2));
        else if (text.find("mod_bygdok_collectibles_account ") != std::string::npos)
        {
            auto [it, inserted] = accounts.emplace(std::make_pair(guid, item),
                AccountSpell{values.at(2) != 0, uint8(values.at(3))});
            if (!inserted)
            {
                if (values[2] || !it->second.learned)
                    it->second.stage = std::min(it->second.stage, uint8(values[3]));
                it->second.learned |= values[2] != 0;
            }
        }
        else
            history[guid].insert(item);
    }
    void Execute(char const*, uint32 guid) { history.erase(guid); }
} CharacterDatabase, WorldDatabase;
struct Transaction
{
    void Append(char const* sql, uint32 guid)
    {
        if (std::string(sql).find("spell_origins") == std::string::npos)
            CharacterDatabase.history.erase(guid);
        else
            for (auto it = CharacterDatabase.origins.begin(); it != CharacterDatabase.origins.end();)
                if (it->first.first == guid)
                    it = CharacterDatabase.origins.erase(it);
                else
                    ++it;
    }
};
using CharacterDatabaseTransaction = std::shared_ptr<Transaction>;
int errors = 0;
#define LOG_ERROR(...) (++errors)
#define LOG_WARN(...) ((void)0)
#define LOG_INFO(...) ((void)0)
struct Condition { uint32 SourceGroup = 0; int32 SourceEntry = 0; };
using ConditionList = std::vector<Condition*>;
struct LootStoreItem
{
    uint32 itemid;
    bool needs_quest;
    LootStoreItem(uint32 item, int32, float, bool quest, uint16, uint8, int32, uint8)
        : itemid(item), needs_quest(quest) {}
};
struct Player;
struct LootItem
{
    uint32 itemid = 0, count = 0, itemIndex = 0;
    bool needs_quest = false, freeforall = false, follow_loot_rules = false;
    bool is_looted = false;
    std::shared_ptr<DataMap> customData;
    ConditionList conditions;
    explicit LootItem(LootStoreItem const& source) : itemid(source.itemid), needs_quest(source.needs_quest) {}
    bool AllowedForPlayer(Player const*, ObjectGuid) const;
};
struct Loot
{
    std::vector<LootItem> items, quest_items;
    ObjectGuid sourceWorldObjectGUID{100};
    uint8 unlootedCount = 0;
};
struct LootTemplate
{
    bool readable = true;
    ConditionList conditions;
    bool CopyConditions(LootItem* item, uint32) const
    {
        item->conditions = conditions;
        return readable;
    }
};
struct LootStore
{
    LootTemplate leaf;
    LootTemplate const* GetLootFor(uint32) const { return &leaf; }
} LootTemplates_Creature, LootTemplates_Reference;
struct ItemTemplate
{
    struct Source { int32 SpellId = 0; uint32 SpellTrigger = 0; };
    bool multi = false;
    uint32 RequiredReputationFaction = 0, RequiredReputationRank = 0;
    uint32 RequiredLevel = 0, RequiredSkill = 0, RequiredSkillRank = 0;
    uint32 faction = 0, classMask = 0xFFFFFFFF, raceMask = 0xFFFFFFFF;
    std::array<Source, 5> Spells{};
    bool HasFlag(int) const { return multi; }
};
struct Item
{
    uint32 entry = 0;
    uint32 GetEntry() const { return entry; }
};
struct CreatureTemplate { uint32 lootid = 10, Entry = 100; };
struct ObjectMgr
{
    CreatureTemplate creature;
    ItemTemplate item;
    std::map<uint32, ItemTemplate> items;
    CreatureTemplate const* GetCreatureTemplate(uint32) { return &creature; }
    ItemTemplate const* GetItemTemplate(uint32) { return &item; }
    auto GetItemTemplateStore() const { return &items; }
} objectMgr;
auto sObjectMgr = &objectMgr;
constexpr uint32 SKILL_MOUNTS = 777, SKILL_COMPANIONS = 778;
constexpr uint32 SPELL_AURA_MOUNTED = 1, SPELL_EFFECT_SUMMON = 2, SPELL_EFFECT_LEARN_SPELL = 3;
constexpr uint32 SUMMON_TYPE_MINIPET = 5, ITEM_SPELLTRIGGER_LEARN_SPELL_ID = 6, ITEM_SPELLTRIGGER_ON_USE = 0;
constexpr int EQUIP_ERR_OK = 0;
enum PlayerSpellState { PLAYERSPELL_UNCHANGED, PLAYERSPELL_REMOVED, PLAYERSPELL_TEMPORARY };
struct PlayerSpell { PlayerSpellState State = PLAYERSPELL_UNCHANGED; };
struct SpellEffectInfo { uint32 Effect = 0, TriggerSpell = 0; int32 MiscValueB = 0; };
struct SpellInfo
{
    uint32 skill = 0, BaseLevel = 0, SpellLevel = 0;
    bool mount = false;
    std::vector<SpellEffectInfo> effects;
    bool IsAbilityOfSkillType(uint32 id) const { return skill == id; }
    bool HasAura(uint32) const { return mount; }
    auto const& GetEffects() const { return effects; }
};
struct SummonPropertiesEntry { uint32 Type = 0; };
struct SummonStore
{
    std::map<int32, SummonPropertiesEntry> entries;
    SummonPropertiesEntry const* LookupEntry(int32 id) const
    {
        auto it = entries.find(id);
        return it == entries.end() ? nullptr : &it->second;
    }
} sSummonPropertiesStore;
struct SpellMgr
{
    std::map<uint32, SpellInfo> spells;
    std::map<uint32, std::vector<std::pair<uint32, uint32>>> required;
    SpellInfo const* GetSpellInfo(uint32 id) const
    {
        auto it = spells.find(id);
        return it == spells.end() ? nullptr : &it->second;
    }
    uint32 GetSpellInfoStoreSize() const { return spells.empty() ? 0 : spells.rbegin()->first + 1; }
    auto const& GetSpellsRequiredForSpellBounds(uint32 id) { return required[id]; }
} spellMgr;
auto sSpellMgr = &spellMgr;
struct Group;
struct Creature;
struct Map
{
    Creature* creature = nullptr;
    Creature* GetCreature(ObjectGuid) { return creature; }
};
struct Session
{
    uint32 account = 1;
    bool headless = false;
    uint32 GetAccountId() const { return account; }
    bool IsHeadless() const { return headless; }
};
void (*learnCallback)(Player*, uint32) = nullptr;
struct Player
{
    ObjectGuid guid;
    DataMap CustomData;
    bool human = true, selfbot = false, near = true, allowed = true, pending = false, phase = true;
    Map* map = nullptr;
    Group* group = nullptr;
    std::set<uint32> inventory, spells;
    Session session;
    uint32 level = 80, stage = 0, faction = 1, classMask = 1, raceMask = 1, learns = 0;
    bool fit = true, canLearn = true, useAllowed = true;
    std::map<uint32, uint32> skills, reputations;
    std::map<uint32, PlayerSpell*> spellMap;
    PlayerSpell permanent, temporary{PLAYERSPELL_TEMPORARY}, removed{PLAYERSPELL_REMOVED};
    ObjectGuid GetGUID() const { return guid; }
    Map* GetMap() const { return map; }
    Group* GetGroup() const { return group; }
    bool IsAtLootRewardDistance(Creature*) const { return near; }
    bool InSamePhase(Creature*) const { return phase; }
    bool HasPendingBind() const { return pending; }
    Session* GetSession() const { return const_cast<Session*>(&session); }
    bool HasItemCount(uint32 item, uint32, bool) { return inventory.count(item); }
    bool HasSpell(uint32 spell) { return spells.count(spell); }
    auto const& GetSpellMap() const { return spellMap; }
    void learnSpell(uint32 spell)
    {
        if (!canLearn || HasSpell(spell))
            return;
        ++learns;
        spells.insert(spell);
        spellMap[spell] = &permanent;
        if (learnCallback)
            learnCallback(this, spell);
    }
    bool IsSpellFitByClassAndRace(uint32) const { return fit; }
    uint32 GetLevel() const { return level; }
    uint32 GetSkillValue(uint32 skill) { return skills[skill]; }
    uint32 GetReputationRank(uint32 factionId) { return reputations[factionId]; }
    struct Setting { uint32 value; };
    Setting GetPlayerSetting(char const*, int) { return {stage}; }
    int CanUseItem(ItemTemplate const* item)
    {
        return useAllowed && level >= item->RequiredLevel && (!item->faction || faction == item->faction) &&
            (classMask & item->classMask) && (raceMask & item->raceMask) &&
            (!item->RequiredSkill || GetSkillValue(item->RequiredSkill) >= item->RequiredSkillRank) ? EQUIP_ERR_OK : 1;
    }
};
bool IsRealPlayer(Player* player) { return player && player->human; }
bool IsSelfBot(Player* player) { return player && player->selfbot; }
struct GroupReference
{
    Player* player = nullptr;
    GroupReference* nextMember = nullptr;
    Player* GetSource() { return player; }
    GroupReference* next() { return nextMember; }
};
struct Group
{
    GroupReference* first = nullptr;
    GroupReference* GetFirstMember() { return first; }
};
struct Creature
{
    uint32 entry = 100;
    Loot loot;
    Map* map = nullptr;
    Player* recipient = nullptr;
    Group* group = nullptr;
    uint32 GetEntry() const { return entry; }
    ObjectGuid GetGUID() const { return {100}; }
    Map* GetMap() const { return map; }
    Player* GetLootRecipient() { return recipient; }
    Group* GetLootRecipientGroup() { return group; }
    CreatureTemplate const* GetCreatureTemplate() { return &objectMgr.creature; }
};
struct ScriptMgr
{
    bool OnAllowedToLootContainerCheck(Player* player, ObjectGuid) { return player->allowed; }
} scriptMgr;
auto sScriptMgr = &scriptMgr;
struct Config
{
    template<class T> T GetOption(char const*, T fallback) { return fallback; }
} config;
auto sConfigMgr = &config;
constexpr int SETTING_PROGRESSION_STATE = 0;
enum ProgressionState : uint8 { PROGRESSION_START = 0 };
struct Progression
{
    bool enabled = false, excluded = false, realmWideProgression = false;
    uint8 realmProgressionStage = 0;
    bool isExcludedFromProgression(Player*) const { return excluded; }
    bool hasPassedProgression(Player* player, ProgressionState stage) const
    {
        return (realmWideProgression ? uint32(realmProgressionStage) : player->stage) >= stage;
    }
} progression;
auto sIndividualProgression = &progression;
struct BotConfig
{
    std::set<uint32> randomAccounts;
    bool IsInRandomAccountList(uint32 account) const { return randomAccounts.count(account); }
} sPlayerbotAIConfig;
struct WorldScript
{
    explicit WorldScript(char const*) {}
    virtual void OnAfterConfigLoad(bool) {}
    virtual void OnStartup() {}
};
struct MiscScript
{
    explicit MiscScript(char const*) {}
    virtual void OnAfterLootTemplateProcess(Loot*, LootTemplate const*, LootStore const&, Player*, bool, bool, uint16) {}
};
struct GlobalScript
{
    GlobalScript(char const*, std::initializer_list<int>) {}
    virtual bool CanLootItem(Player const*, LootItem const&, ObjectGuid) { return true; }
};
struct PlayerScript
{
    explicit PlayerScript(char const*) {}
    virtual void OnPlayerLogin(Player*) {}
    virtual void OnPlayerLogout(Player*) {}
    virtual void OnPlayerAfterUpdate(Player*, uint32) {}
    virtual void OnPlayerStoreNewItem(Player*, Item*, uint32) {}
    virtual void OnPlayerEquip(Player*, Item*, uint8, uint8, bool) {}
    virtual void OnPlayerAfterMoveItemToInventory(Player*, Item*, bool) {}
    virtual void OnPlayerAfterTakeItemFromMail(Player*, Item*, uint32) {}
    virtual void OnPlayerLootItem(Player*, Item*, uint32, ObjectGuid) {}
    virtual void OnPlayerGroupRollRewardItem(Player*, Item*, uint32, RollVote, Roll*) {}
    virtual void OnPlayerLearnSpell(Player*, uint32) {}
    virtual void OnPlayerDeleteFromDB(CharacterDatabaseTransaction, uint32) {}
};
