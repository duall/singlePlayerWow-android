#pragma once
#include <cstdint>
#include <set>
#include <map>
#include <array>
#include <string>
#include <initializer_list>
#include <algorithm>
#include <limits>

using uint32 = std::uint32_t;
using int32 = std::int32_t;
using uint64 = std::uint64_t;
constexpr int POWER_MANA = 0;
constexpr int EFFECT_0 = 0;
constexpr int SPELL_AURA_DUMMY = 4;
constexpr int SPELLVALUE_BASE_POINT0 = 0;
constexpr int UNIT_STATE_CONTROLLED = 1;
constexpr int SPELL_SCHOOL_MASK_NORMAL = 1;
constexpr int BASE_ATTACK = 0;
constexpr int CHAT_MSG_WHISPER = 7;
constexpr uint32 LANG_ADDON = 0xFFFFFFFF;
constexpr int PLAYERHOOK_CAN_PLAYER_USE_PRIVATE_CHAT = 1;

struct Player;
struct PlayerScript
{
    PlayerScript(char const*, std::initializer_list<int>) {}
    virtual ~PlayerScript() = default;
    virtual bool OnPlayerCanUseChat(Player*, uint32, uint32, std::string&, Player*) { return true; }
};
struct WorldPacket { std::string message; };
struct WorldSession
{
    std::string lastMessage;
    unsigned packets = 0;
    void SendPacket(WorldPacket* packet) { lastMessage = packet->message; ++packets; }
};
struct ChatHandler
{
    static void BuildChatPacket(WorldPacket& packet, int, uint32, Player*, Player*, std::string const& message)
        { packet.message = message; }
};
struct Group;
struct Unit;
struct SpellNonMeleeDamage;
struct CombatReference
{
    Unit* other;
    Unit* GetOther(Unit const*) const { return other; }
};
struct CombatManager
{
    std::map<unsigned, CombatReference*> refs;
    auto const& GetPvECombatRefs() const { return refs; }
};
struct Aura
{
    unsigned refreshes = 0;
    uint32 id = 0;
    uint32 charges = 1;
    unsigned recalculations = 0;
    uint32 GetId() const { return id; }
    uint32 GetCharges() const { return charges; }
    void SetCharges(uint32 value) { charges = value; }
    void RecalculateAmountOfEffects() { ++recalculations; }
    void RefreshDuration() { ++refreshes; }
};
struct AuraApplication
{
    Aura* aura;
    Aura* GetBase() const { return aura; }
};
using AuraRemoveMode = int;
struct UnitScript
{
    UnitScript(char const*) {}
    virtual ~UnitScript() = default;
    virtual void OnAuraApply(Unit*, Aura*) {}
    virtual void OnAuraRemove(Unit*, AuraApplication*, AuraRemoveMode) {}
};
struct AuraEffect
{
    int32 amount = 0;
    Aura aura;
    int32 GetAmount() const { return amount; }
    void ChangeAmount(int32 value) { amount = value; }
    Aura* GetBase() { return &aura; }
};
struct SpellInfo
{
    uint32 Id = 900005;
    bool area = false;
    struct Effect { unsigned ChainTarget = 0; };
    std::array<Effect, 3> Effects;
    bool IsTargetingArea() const { return area; }
    SpellInfo const* GetFirstRankSpell() const { return this; }
    int GetSchoolMask() const { return 1; }
};
struct HealInfo
{
    Player* target;
    uint32 amount;
    uint32 effective = 0;
    uint32 absorbed = 0;
    uint32 spellId = 0;
    uint32 GetHeal() const { return amount; }
    uint32 GetAbsorb() const { return absorbed; }
    uint32 GetEffectiveHeal() const { return effective; }
    HealInfo(Player*, Player* target_, uint32 amount_, SpellInfo const* info, int)
        : target(target_), amount(amount_), spellId(info->Id) {}
};

struct Unit
{
    bool player = true;
    bool alive = true;
    std::set<uint32> auras;
    uint32 mana = 0;
    uint32 spell = 0;
    CombatManager combat;
    bool hostile = true, nearbyCleave = true, los = true, controlled = false, cc = false, immune = false;
    float distance = 1;
    unsigned guid = 0;
    uint32 damageTaken = 0;
    bool IsPlayer() const { return player; }
    bool IsAlive() const { return alive; }
    bool HasAura(uint32 id) const { return auras.count(id) != 0; }
    bool HasBattleHealerArtOfWar() const
        { return IsPlayer() && HasAura(900001) && HasAura(20165); }
    std::map<uint32, Aura*> auraObjects;
    Aura* GetAura(uint32 id) { auto it = auraObjects.find(id); return it == auraObjects.end() ? nullptr : it->second; }
    unsigned procCasts = 0;
    uint32 lastProc = 0;
    void CastSpell(Unit*, uint32 id, bool) { ++procCasts; lastProc = id; }
    Player* ToPlayer();
    CombatManager& GetCombatManager() { return combat; }
    bool IsValidAttackTarget(Unit const* target) const { return target->hostile; }
    bool IsWithinDistInMap(Unit* other, float range, bool, bool, bool) const
        { return other->nearbyCleave && other->distance <= range; }
    bool IsWithinLOSInMap(Unit* other) const { return other->los; }
    bool HasUnitState(int) const { return controlled; }
    bool HasBreakableByDamageCrowdControlAura() const { return cc; }
    bool IsImmunedToDamage(int) const { return immune; }
    float GetExactDist(Unit* other) const { return other->distance; }
    unsigned GetGUID() const { return guid; }
    std::string GetName() const { return "TestPlayer"; }
    void CalculateSpellDamageTaken(SpellNonMeleeDamage*, int32, SpellInfo const*, int, bool);
    static void DealDamageMods(Unit const*, uint32&, uint32*) {}
    void SendSpellNonMeleeDamageLog(SpellNonMeleeDamage*) {}
    void DealSpellDamage(SpellNonMeleeDamage*, bool);
    void EnergizeBySpell(Unit* target, uint32 id, uint32 amount, int)
    {
        target->mana += amount;
        spell = id;
    }
};
struct SpellNonMeleeDamage
{
    Unit* target;
    uint32 damage = 0, absorb = 0;
    SpellNonMeleeDamage(Unit*, Unit* victim, SpellInfo const*, int) : target(victim) {}
};
inline void Unit::CalculateSpellDamageTaken(SpellNonMeleeDamage* hit, int32 damage, SpellInfo const*, int, bool)
    { hit->damage = uint32(damage); }
inline void Unit::DealSpellDamage(SpellNonMeleeDamage* hit, bool)
    { hit->target->damageTaken += hit->damage; }

struct GroupReference
{
    Player* player = nullptr;
    GroupReference* nextRef = nullptr;
    Player* GetSource() const { return player; }
    GroupReference* next() const { return nextRef; }
};
struct Group
{
    GroupReference* first = nullptr;
    GroupReference* GetFirstMember() const { return first; }
};
struct Player : Unit
{
    WorldSession session;
    WorldSession* GetSession() { return &session; }
    struct ThreatManager
    {
        void ForwardThreatForAssistingMe(Player*, float, SpellInfo const*) {}
    } threatManager;
    Group* group = nullptr;
    bool inWorld = true;
    bool nearby = true;
    float healthPct = 100;
    uint32 received = 0;
    uint32 healLogSpell = 0;
    uint32 healAbsorb = 0;
    uint32 effectiveLimit = std::numeric_limits<uint32>::max();
    uint32 maxHealth = 1000;
    int map = 1;
    bool phase = true;
    int GetMap() const { return map; }
    bool InSamePhase(Player const* other) const { return other->phase; }
    AuraEffect* shield = nullptr;
    int32 castAmount = 0;
    uint32 castSpell = 0;
    Group* GetGroup() const { return group; }
    bool IsInWorld() const { return inWorld; }
    bool IsWithinDistInMap(Player* other, float, bool, bool, bool) const
        { return other->nearby && other->map == map && InSamePhase(other); }
    float GetHealthPct() const { return healthPct; }
    int32 HealBySpell(HealInfo& heal)
    {
        if (HasBattleHealerArtOfWar())
            heal.amount = uint32(std::min<uint64>(uint64(heal.amount) * 3 / 2,
                std::numeric_limits<int32>::max()));
        heal.absorbed = std::min(heal.amount, heal.target->healAbsorb);
        heal.amount -= heal.absorbed;
        heal.effective = std::min(heal.amount, heal.target->effectiveLimit);
        heal.target->received += heal.effective;
        healLogSpell = heal.spellId;
        return int32(heal.effective);
    }
    ThreatManager& GetThreatMgr() { return threatManager; }
    uint32 GetMaxHealth() const { return maxHealth; }
    AuraEffect* GetAuraEffect(uint32, int) { return shield; }
    void CastCustomSpell(uint32 id, int, int32 value, Player*, bool) { castSpell = id; castAmount = value; }
};
inline Player* Unit::ToPlayer() { return static_cast<Player*>(this); }

struct DamageInfo
{
    uint32 damage;
    SpellInfo const* info = nullptr;
    SpellInfo const* GetSpellInfo() const { return info; }
    uint32 GetDamage() const { return damage; }
};

struct ProcEventInfo
{
    Unit* actor;
    Unit* target;
    DamageInfo* damage;
    Unit* GetActor() const { return actor; }
    Unit* GetActionTarget() const { return target; }
    DamageInfo* GetDamageInfo() const { return damage; }
    SpellInfo const* GetSpellInfo() const { return damage ? damage->info : nullptr; }
};

struct Hook
{
    template <typename T> void operator+=(T) {}
};
struct AuraScript
{
    Hook DoCheckProc;
    Hook OnEffectProc;
    virtual ~AuraScript() = default;
    virtual void Register() {}
    virtual bool Validate(SpellInfo const*) { return true; }
    bool ValidateSpellInfo(std::initializer_list<uint32> ids) const;
    void PreventDefaultAction() {}
    SpellInfo const* GetSpellInfo() const { static SpellInfo info; return &info; }
};
struct SpellScript : AuraScript
{
    Unit* caster = nullptr;
    Unit* target = nullptr;
    Hook AfterHit;
    Hook AfterCast;
    Unit* GetCaster() const { return caster; }
    Unit* GetHitUnit() const { return target; }
};

#define PrepareAuraScript(name) public:
#define PrepareSpellScript(name) public:
#define SpellHitFn(name) &name
#define SpellCastFn(name) &name
#define AuraCheckProcFn(name) &name
#define AuraEffectProcFn(name, index, aura) &name
#define RegisterSpellScript(name) do {} while (false)
