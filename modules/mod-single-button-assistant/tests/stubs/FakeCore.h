#pragma once

#include <algorithm>
#include <array>
#include <cstdint>
#include <initializer_list>
#include <list>
#include <map>
#include <set>
#include <string>
#include <type_traits>
#include <vector>

using uint32 = std::uint32_t;
using uint64 = std::uint64_t;
using uint8 = std::uint8_t;
using int32 = std::int32_t;

constexpr uint32 CLASS_PALADIN = 2;
constexpr uint32 LANG_ADDON = 0xffffffff;
constexpr uint32 CHAT_MSG_WHISPER = 1;
constexpr int PLAYERHOOK_CAN_PLAYER_USE_PRIVATE_CHAT = 1;
constexpr int PLAYERHOOK_ON_LOGOUT = 2;
constexpr int PLAYERHOOK_ON_AFTER_UPDATE = 3;
constexpr int PLAYERHOOK_ON_SPELL_CAST = 4;
constexpr int PLAYERHOOK_ON_PLAYER_ENTER_COMBAT = 5;
constexpr int PLAYERHOOK_ON_PLAYER_LEAVE_COMBAT = 6;
constexpr int WORLDHOOK_ON_UPDATE = 1;
constexpr int WORLDHOOK_ON_STARTUP = 2;
constexpr uint32 CHEAT_POWER = 1;
constexpr uint32 MAX_POWERS = 7;
constexpr uint32 CURRENT_CHANNELED_SPELL = 2;
constexpr uint32 UNIT_STATE_CONFUSED = 1 << 0;
constexpr uint32 UNIT_STATE_FLEEING = 1 << 1;
constexpr uint32 UNIT_STATE_STUNNED = 1 << 2;
constexpr uint32 UNIT_STATE_DISTRACTED = 1 << 3;
constexpr uint8 EQUIPMENT_SLOT_START = 0;
constexpr uint8 EQUIPMENT_SLOT_END = 19;
constexpr uint8 INVENTORY_SLOT_BAG_0 = 255;
constexpr uint8 EQUIPMENT_SLOT_MAINHAND = 15;
constexpr uint32 ITEM_CLASS_WEAPON = 2;
enum Powers { POWER_MANA };
constexpr int PATHFIND_NORMAL = 1;
constexpr int PATHFIND_SHORTCUT = 2;
constexpr int PATHFIND_INCOMPLETE = 4;
constexpr int PATHFIND_NOPATH = 8;
constexpr int PATHFIND_NOT_USING_PATH = 16;
constexpr int PATHFIND_SHORT = 32;
constexpr int PATHFIND_FARFROMPOLY = 192;

enum SpellCastResult
{
    SPELL_CAST_OK,
    SPELL_FAILED_NO_POWER,
    SPELL_FAILED_NOT_READY,
    SPELL_FAILED_OUT_OF_RANGE,
    SPELL_FAILED_LINE_OF_SIGHT,
    SPELL_FAILED_MOVING,
    SPELL_FAILED_BAD_TARGETS,
    SPELL_FAILED_TARGETS_DEAD,
    SPELL_FAILED_NOT_INFRONT,
    SPELL_FAILED_NOT_BEHIND,
    SPELL_FAILED_SPELL_IN_PROGRESS,
    SPELL_FAILED
};
enum TriggerCastFlags { TRIGGERED_NONE = 0, TRIGGERED_FULL_MASK = 0x0007ffff, TRIGGERED_SILENT_NORMAL_CAST = 0x00800000 };
static_assert((TRIGGERED_SILENT_NORMAL_CAST & TRIGGERED_FULL_MASK) == 0);

struct Aura
{
    uint8 stacks = 1;
    uint8 charges = 0;
    int32 duration = 0;
    uint8 GetStackAmount() const { return stacks; }
    uint8 GetCharges() const { return charges; }
    int32 GetDuration() const { return duration; }
};

struct ItemTemplate
{
    ItemTemplate() = default;
    ItemTemplate(uint32 itemId, uint32 itemClass, uint32 itemSubClass)
        : ItemId(itemId), Class(itemClass), SubClass(itemSubClass) {}
    uint32 ItemId = 0;
    uint32 Class = 0;
    uint32 SubClass = 0;
    std::string Name1;
};

struct Item
{
    explicit Item(uint32 itemId, uint32 itemClass = 0, uint32 subclass = 0)
        : itemTemplate{itemId, itemClass, subclass} {}
    ItemTemplate const* GetTemplate() const { return &itemTemplate; }
    ItemTemplate itemTemplate;
};

struct ObjectGuid
{
    uint64 value = 0;
    uint64 GetCounter() const { return value; }
    uint64 GetRawValue() const { return value; }
    static ObjectGuid const Empty;
};
inline ObjectGuid const ObjectGuid::Empty{};
using Guid = ObjectGuid;

struct WorldPacket
{
    std::string message;
};

struct WorldSession
{
    std::vector<std::string> packets;
    std::vector<std::string> notifications;
    void SendPacket(WorldPacket* packet) { packets.push_back(packet->message); }
    void SendNotification(char const* message) { notifications.emplace_back(message); }
};

struct Unit
{
    bool inWorld = true;
    bool alive = true;
    int map = 1;
    float health = 100.0f;
    float distance = 1.0f;
    bool hostile = true;
    bool facingTarget = true;
    bool behindTarget = false;
    bool attackable = true;
    uint32 unitState = 0;
    bool inCombat = false;
    bool inCombatWithAnyone = false;
    uint32 power = 0;
    uint32 maxPower = 100;
    uint32 maxHealth = 100;
    SpellCastResult castCheckResult = SPELL_CAST_OK;
    SpellCastResult strictCastCheckResult = SPELL_CAST_OK;
    bool globalCooldown = false;
    bool visible = true;
    bool los = true;
    int pathType = PATHFIND_NORMAL;
    ObjectGuid guid{2};
    std::string name = "enemy";
    std::set<uint32> auras;
    std::map<uint32, Aura> activeAuras;
    bool casting = false;
    bool channeling = false;
    bool moving = false;
    uint32 creatureType = 1;
    uint32 shapeshiftForm = 0;
    bool IsInWorld() const { return inWorld; }
    bool IsAlive() const { return alive; }
    uint32 GetHealth() const { return static_cast<uint32>(health); }
    uint32 GetMaxHealth() const { return maxHealth; }
    bool IsInCombat() const { return inCombat; }
    Powers getPowerType() const { return POWER_MANA; }
    virtual uint32 GetPower(Powers) const { return power; }
    virtual uint32 GetMaxPower(Powers) const { return maxPower; }
    int GetMap() const { return map; }
    float GetHealthPct() const { return health; }
    virtual bool HasAura(uint32 spellId) const { return auras.count(spellId) != 0; }
    Aura const* GetAura(uint32 spellId) const
    {
        auto it = activeAuras.find(spellId);
        return it == activeAuras.end() ? nullptr : &it->second;
    }
    bool IsNonMeleeSpellCast(bool) const { return casting; }
    void* GetCurrentSpell(uint32 spellType) const
    {
        return channeling && spellType == CURRENT_CHANNELED_SPELL ? const_cast<Unit*>(this) : nullptr;
    }
    bool isMoving() const { return moving; }
    uint32 GetCreatureType() const { return creatureType; }
    uint32 GetShapeshiftForm() const { return shapeshiftForm; }
    bool IsHostileTo(Unit const*) const { return hostile; }
    bool isInFront(Unit const*, float) const { return facingTarget; }
    bool isInBack(Unit const*, float) const { return behindTarget; }
    bool IsInCombatWith(Unit*) const { return inCombatWithAnyone; }
    bool HasUnitState(uint32 mask) const { return (unitState & mask) != 0; }
    ObjectGuid GetGUID() const { return guid; }
    std::string const& GetName() const { return name; }
    float GetPositionX() const { return distance; }
    float GetPositionY() const { return 0; }
    float GetPositionZ() const { return 0; }
};

struct SpellInfo
{
    uint32 Id = 0;
    uint32 SpellFamilyName = 0;
    uint32 SpellIconID = 0;
    uint32 SpellLevel = 0;
    uint32 PowerType = POWER_MANA;
    uint32 ManaCost = 0;
    uint32 RecoveryTime = 0;
    std::array<char const*, 16> SpellName{};
    std::array<char const*, 16> Rank{};
    int cost = 0;
    uint32 GetSchoolMask() const { return 0; }
    int CalcPowerCost(Unit*, uint32) const { return cost; }
    bool IsPassive() const { return false; }
    bool IsSpellValid() const { return true; }
    uint8 GetRank() const { return 1; }
    SpellInfo const* GetFirstRankSpell() const { return this; }
};

struct ItemSetEffect
{
    uint32 setid = 0;
    uint32 item_count = 0;
    SpellInfo const* spells[8]{};
};

struct ItemSetEntry
{
    uint32 ID = 0;
    std::array<char const*, 16> name{};
};

struct TalentEntry
{
    uint32 TalentID = 0;
    std::array<uint32, 5> RankID{};
};

struct TalentStore
{
    std::map<uint32, TalentEntry> entries;
    TalentEntry const* LookupEntry(uint32 id) const
    {
        auto it = entries.find(id);
        return it == entries.end() ? nullptr : &it->second;
    }
    uint32 GetNumRows() const { return entries.empty() ? 0 : entries.rbegin()->first + 1; }
};
inline TalentStore sTalentStore;

struct ItemSetStore
{
    std::map<uint32, ItemSetEntry> entries;
    ItemSetEntry const* LookupEntry(uint32 id) const
    {
        auto it = entries.find(id);
        return it == entries.end() ? nullptr : &it->second;
    }
    uint32 GetNumRows() const { return entries.empty() ? 0 : entries.rbegin()->first + 1; }
};
inline ItemSetStore sItemSetStore;

struct GlyphPropertiesEntry
{
    uint32 Id = 0;
    uint32 SpellId = 0;
};

struct GlyphPropertiesStore
{
    std::map<uint32, GlyphPropertiesEntry> entries;
    GlyphPropertiesEntry const* LookupEntry(uint32 id) const
    {
        auto it = entries.find(id);
        return it == entries.end() ? nullptr : &it->second;
    }
    uint32 GetNumRows() const { return entries.empty() ? 0 : entries.rbegin()->first + 1; }
};
inline GlyphPropertiesStore sGlyphPropertiesStore;

struct SpellCastTargets
{
    Unit* target = nullptr;
    void SetUnitTarget(Unit* value) { target = value; }
};

struct Spell
{
    explicit Spell(Unit* caster, SpellInfo const* info, TriggerCastFlags) : caster(caster), info(info) {}
    SpellCastTargets m_targets;
    SpellCastResult CheckCast(bool strict, uint32* = nullptr, uint32* = nullptr,
        bool ignoreGlobalCooldown = false, bool = false) const
    {
        if (strict && caster->globalCooldown && !ignoreGlobalCooldown)
            return SPELL_FAILED_NOT_READY;
        return caster->castCheckResult == SPELL_CAST_OK && strict ?
            caster->strictCastCheckResult : caster->castCheckResult;
    }
    SpellInfo const* GetSpellInfo() const { return info; }
    Unit* caster;
    SpellInfo const* info;
};

struct SpellMgr
{
    std::map<uint32, SpellInfo> spells;
    std::map<uint32, uint32> nextRanks;
    SpellInfo const* GetSpellInfo(uint32 id) { return &spells[id]; }
    uint32 GetSpellInfoStoreSize() const
    {
        return spells.empty() ? 0 : spells.rbegin()->first + 1;
    }
    uint32 GetNextSpellInChain(uint32 id)
    {
        auto it = nextRanks.find(id);
        return it == nextRanks.end() ? 0 : it->second;
    }
    uint32 GetFirstSpellInChain(uint32 id)
    {
        std::set<uint32> visited;
        while (visited.insert(id).second)
        {
            auto previous = std::find_if(nextRanks.begin(), nextRanks.end(),
                [&](auto const& rank) { return rank.second == id; });
            if (previous == nextRanks.end())
                break;
            id = previous->first;
        }
        return id;
    }
};
inline SpellMgr spellMgr;
inline SpellMgr* sSpellMgr = &spellMgr;
class WorldScript
{
public:
    WorldScript(char const*, std::initializer_list<int> hooks) : registeredHooks(hooks) {}
    virtual ~WorldScript() = default;
    virtual void OnStartup() {}
    virtual void OnUpdate(uint32) {}
    std::vector<int> registeredHooks;
};
struct ObjectMgr
{
    std::map<uint32, ItemTemplate> itemTemplates;
    ItemTemplate const* GetItemTemplate(uint32 id)
    {
        auto it = itemTemplates.find(id);
        return it == itemTemplates.end() ? nullptr : &it->second;
    }
    std::map<uint32, ItemTemplate> const* GetItemTemplateStore() const { return &itemTemplates; }
};
inline ObjectMgr objectMgr;
inline ObjectMgr* sObjectMgr = &objectMgr;

struct FakeGlobalCooldownMgr
{
    bool const* active;
    bool HasGlobalCooldown(SpellInfo const*) const { return *active; }
};

struct Player : Unit
{
    uint32 playerClass = CLASS_PALADIN;
    uint8 activeSpec = 0;
    bool validTarget = true;
    Unit* pet = nullptr;
    bool inMelee = false;
    bool inStormRange = false;
    bool artOfWar = false;
    bool inCombatWithTarget = false;
    bool cheatPower = false;
    uint32 mana = 100;
    uint32 maxMana = 100;
    Unit* selected = nullptr;
    std::vector<Unit*> nearby;
    std::set<uint32> known;
    std::set<std::pair<uint8, uint32>> knownTalents;
    std::set<uint32> cooldown;
    std::map<uint32, uint32> cooldownDelay;
    std::map<uint8, Item> equipment;
    std::vector<ItemSetEffect*> ItemSetEff;
    WorldSession session;
    uint32 castSpell = 0;
    uint32 attemptedSpell = 0;
    Unit* castTarget = nullptr;
    SpellCastResult castResult = SPELL_CAST_OK;
    bool cooldownOnCast = false;
    std::array<uint8_t, 3> talentTreePoints{0, 0, 0};
    std::array<uint32, 6> glyphs{0, 0, 0, 0, 0, 0};
    uint8 comboPoints = 0;

    uint32 getClass() const { return playerClass; }
    uint8 GetActiveSpec() const { return activeSpec; }
    uint8 GetComboPoints() const { return comboPoints; }
    FakeGlobalCooldownMgr GetGlobalCooldownMgr() const { return {&globalCooldown}; }
    bool HasTalent(uint32 spellId, uint8 spec) const { return knownTalents.count({spec, spellId}) != 0; }
    uint8 GetLevel() const { return 80; }
    void GetTalentTreePoints(uint8 (&points)[3]) const
    {
        for (std::size_t index = 0; index < talentTreePoints.size(); ++index)
            points[index] = talentTreePoints[index];
    }
    uint32 GetGlyph(uint8 slot) const { return slot < glyphs.size() ? glyphs[slot] : 0; }
    Unit* GetPet() const { return pet; }
    bool IsValidAttackTarget(Unit* target) const { return validTarget && target->attackable; }
    bool IsHostileTo(Unit const* target) const { return target->hostile; }
    bool IsInCombatWith(Unit*) const { return inCombatWithTarget; }
    bool CanSeeOrDetect(Unit* target) const { return target->visible; }
    bool IsWithinLOSInMap(Unit* target) const { return target->los; }
    float GetDistance(Unit* target) const { return target->distance; }
    bool IsWithinMeleeRange(Unit*) const { return inMelee; }
    bool IsWithinCombatRange(Unit*, float range) const { return range == 8.0f && inStormRange; }
    bool HasSpell(uint32 id) const { return known.count(id) != 0; }
    bool HasSpellCooldown(uint32 id) const { return cooldown.count(id) != 0; }
    uint32 GetSpellCooldownDelay(uint32 id) const
    {
        auto it = cooldownDelay.find(id);
        return it == cooldownDelay.end() ? 0 : it->second;
    }
    bool HasAura(uint32 id) const override { return id == 59578 ? artOfWar : Unit::HasAura(id); }
    Unit* GetSelectedUnit() { return selected; }
    void SetSelection(ObjectGuid target)
    {
        selected = nullptr;
        for (Unit* unit : nearby)
            if (unit->GetGUID().value == target.value)
                selected = unit;
    }
    bool GetCommandStatus(uint32) const { return cheatPower; }
    uint32 GetPower(Powers) const override { return mana; }
    uint32 GetMaxPower(Powers) const override { return maxMana; }
    Item* GetItemByPos(uint8, uint8 slot)
    {
        auto it = equipment.find(slot);
        return it == equipment.end() ? nullptr : &it->second;
    }
    WorldSession* GetSession() { return &session; }
    SpellCastResult CastSpell(Unit* target, uint32 spell, TriggerCastFlags flags)
    {
        if (flags != TRIGGERED_SILENT_NORMAL_CAST)
            return SPELL_FAILED;
        attemptedSpell = spell;
        if (globalCooldown || castCheckResult != SPELL_CAST_OK || strictCastCheckResult != SPELL_CAST_OK)
            return globalCooldown ? SPELL_FAILED_NOT_READY :
                (castCheckResult != SPELL_CAST_OK ? castCheckResult : strictCastCheckResult);
        castTarget = target;
        castSpell = spell;
        if (castResult == SPELL_CAST_OK && cooldownOnCast)
            cooldown.insert(spell);
        return castResult;
    }
};

struct ConfigMgr
{
    bool enabled = true;
    float range = 30;
    float enemyDetectionRange = 10;
    std::string rotationDirectory = "data/single-button-assistant";
    template <typename T> T GetOption(char const* name, T) const
    {
        if constexpr (std::is_same_v<T, bool>)
            return enabled;
        else if constexpr (std::is_same_v<T, std::string>)
            return rotationDirectory;
        else if (std::string(name) == "SingleButtonAssistant.EnemyDetectionRange")
            return enemyDetectionRange;
        else
            return range;
    }
};

inline ConfigMgr configMgr;
inline ConfigMgr* sConfigMgr = &configMgr;
inline uint32 fakeTime = 0;
inline uint32 getMSTime() { return fakeTime; }
#define LOG_ERROR(...) ((void)0)
#define LOG_DEBUG(...) ((void)0)

namespace Acore
{
    struct AnyUnfriendlyUnitInObjectRangeCheck
    {
        AnyUnfriendlyUnitInObjectRangeCheck(Player*, Player*, float range) : range(range) {}
        bool operator()(Unit* unit) const { return unit->alive && unit->distance <= range; }
        float range;
    };
    template <typename Check> struct UnitListSearcher
    {
        UnitListSearcher(Player*, std::list<Unit*>& result, Check& check) : result(result), check(check) {}
        std::list<Unit*>& result;
        Check& check;
    };
}
namespace Cell
{
    template <typename Searcher> void VisitObjects(Player* player, Searcher& searcher, float)
    {
        for (Unit* unit : player->nearby)
            if (searcher.check(unit))
                searcher.result.push_back(unit);
    }
}
struct PathGenerator
{
    explicit PathGenerator(Player* player) : player(player) {}
    bool CalculatePath(float x, float, float)
    {
        for (Unit* unit : player->nearby)
            if (unit->distance == x)
            {
                type = unit->pathType;
                return true;
            }
        return false;
    }
    int GetPathType() const { return type; }
    Player* player;
    int type = PATHFIND_NOPATH;
};

struct ChatHandler
{
    explicit ChatHandler(WorldSession* session) : session(session) {}
    void SendNotification(char const* message) { session->SendNotification(message); }
    template <typename... Args> void PSendSysMessage(char const*, Args const&...) {}
    static void BuildChatPacket(WorldPacket& packet, uint32, uint32, Player*, Player*, std::string const& message)
    {
        packet.message = message;
    }
    WorldSession* session;
};

constexpr int SEC_ADMINISTRATOR = 3;
namespace Acore::ChatCommands
{
    enum class Console { No, Yes };
    using Handler = bool (*)(ChatHandler*, char const*);
    struct ChatCommandEntry;
    using ChatCommandTable = std::vector<ChatCommandEntry>;
    struct ChatCommandEntry
    {
        ChatCommandEntry(char const*, Handler, int, Console) {}
        ChatCommandEntry(char const*, ChatCommandTable const&) {}
    };
    class CommandScript
    {
    public:
        explicit CommandScript(char const*) {}
        virtual ~CommandScript() = default;
        virtual ChatCommandTable GetCommands() const = 0;
    };
}

class PlayerScript
{
public:
    PlayerScript(char const*, std::initializer_list<int>) {}
    virtual ~PlayerScript() = default;
    virtual bool OnPlayerCanUseChat(Player*, uint32, uint32, std::string&, Player*) { return true; }
    virtual void OnPlayerLogout(Player*) {}
    virtual void OnPlayerAfterUpdate(Player*, uint32) {}
    virtual void OnPlayerSpellCast(Player*, Spell*, bool) {}
    virtual void OnPlayerEnterCombat(Player*, Unit*) {}
    virtual void OnPlayerLeaveCombat(Player*) {}
};
