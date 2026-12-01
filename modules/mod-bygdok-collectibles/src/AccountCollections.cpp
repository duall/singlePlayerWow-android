#include "AccountCollections.h"

#include "Config.h"
#include "DatabaseEnv.h"
#include "DBCStores.h"
#include "IndividualProgression.h"
#include "ItemTemplate.h"
#include "Log.h"
#include "ObjectMgr.h"
#include "Player.h"
#include "PlayerbotAIConfig.h"
#include "SpellInfo.h"
#include "SpellMgr.h"
#include "WorldSession.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <map>
#include <set>
#include <vector>

// PlayerbotAI.h and IndividualProgression.h declare conflicting global GENERAL enumerators.
bool IsRealPlayer(Player* player);
bool IsSelfBot(Player* player);

namespace BygdokCollections
{
bool IsHumanPlayer(Player const* player)
{
    return player && player->GetSession() && !player->GetSession()->IsHeadless() &&
        !sPlayerbotAIConfig.IsInRandomAccountList(player->GetSession()->GetAccountId()) &&
        (IsRealPlayer(const_cast<Player*>(player)) || IsSelfBot(const_cast<Player*>(player)));
}

namespace
{
constexpr char StateKey[] = "mod-bygdok-collectibles.account";
constexpr uint32 SyncInterval = 10000;
enum class Kind { Mount, Companion };
struct CollectionSpell
{
    struct Training
    {
        uint32 skill, rank, level;
        std::array<uint32, 3> abilities;
    };
    Kind kind;
    std::vector<ItemTemplate const*> items;
    std::vector<Training> trainers;
};
struct State : DataMap::Base
{
    bool synchronizing = false;
    bool initialized = false;
    uint32 timer = SyncInterval;
    std::set<uint32> observed;
};
struct OwnedSpell
{
    uint32 spell;
    bool learned;
    uint8 stage;
};
std::map<uint32, CollectionSpell> collectionSpells;
std::map<uint32, std::set<uint32>> itemSpells;
std::atomic<bool> ready{false};
std::atomic<bool> mounts{true}, companions{true};

void Failure(char const* operation)
{
    ready = false;
    LOG_ERROR("module", "Bygdok account collections: {} failed; account synchronization and new guarantees "
        "disabled until restart. Check database logs.", operation);
}

bool Sharing(CollectionSpell const& spell)
{
    return spell.kind == Kind::Mount ? mounts.load() : companions.load();
}

uint8 Stage(Player* player)
{
    if (!sIndividualProgression->enabled || sIndividualProgression->isExcludedFromProgression(player))
        return 0;
    return sIndividualProgression->realmWideProgression ? sIndividualProgression->realmProgressionStage :
        player->GetPlayerSetting("mod-individual-progression", SETTING_PROGRESSION_STATE).value;
}

bool Save(Player* player, uint32 spell, bool learned)
{
    uint32 account = player->GetSession()->GetAccountId();
    uint8 stage = Stage(player);
    CharacterDatabase.DirectExecute(
        "INSERT INTO mod_bygdok_collectibles_account (account_id, spell_id, learned, required_stage) "
        "VALUES ({}, {}, {}, {}) ON DUPLICATE KEY UPDATE "
        "required_stage = IF(VALUES(learned) = 1 OR learned = 0, LEAST(required_stage, VALUES(required_stage)), required_stage), "
        "learned = GREATEST(learned, VALUES(learned))", account, spell, learned ? 1 : 0, stage);
    QueryResult saved = CharacterDatabase.Query(
        "SELECT learned, required_stage FROM mod_bygdok_collectibles_account WHERE account_id = {} AND spell_id = {}",
        account, spell);
    if (!saved || (learned && (!saved->Fetch()[0].Get<bool>() || saved->Fetch()[1].Get<uint8>() > stage)))
    {
        Failure("account collection save");
        return false;
    }
    return true;
}

bool MarkOrigin(Player* player, uint32 spell, uint8 origin)
{
    CharacterDatabase.DirectExecute(
        "INSERT INTO mod_bygdok_collectibles_spell_origins (guid, spell_id, origin) VALUES ({}, {}, {}) "
        "ON DUPLICATE KEY UPDATE origin = VALUES(origin)", player->GetGUID().GetCounter(), spell, origin);
    QueryResult saved = CharacterDatabase.Query(
        "SELECT origin FROM mod_bygdok_collectibles_spell_origins WHERE guid = {} AND spell_id = {}",
        player->GetGUID().GetCounter(), spell);
    if (!saved || saved->Fetch()[0].Get<uint8>() != origin)
    {
        Failure("character spell provenance save");
        return false;
    }
    return true;
}

bool Load(Player* player, std::vector<OwnedSpell>& spells)
{
    QueryResult result = CharacterDatabase.Query(
        "SELECT 0 AS spell_id, 0 AS learned, 0 AS required_stage UNION ALL "
        "SELECT spell_id, learned, required_stage FROM mod_bygdok_collectibles_account WHERE account_id = {}",
        player->GetSession()->GetAccountId());
    if (!result)
    {
        Failure("account collection load");
        return false;
    }
    do
    {
        Field* fields = result->Fetch();
        if (fields[0].Get<uint32>())
            spells.push_back({fields[0].Get<uint32>(), fields[1].Get<bool>(), fields[2].Get<uint8>()});
    } while (result->NextRow());
    return true;
}

bool Eligible(Player* player, uint32 id, CollectionSpell const& collection, uint8 stage)
{
    SpellInfo const* spell = sSpellMgr->GetSpellInfo(id);
    if (!spell || !player->IsSpellFitByClassAndRace(id) || player->GetLevel() < spell->BaseLevel ||
        player->GetLevel() < spell->SpellLevel)
        return false;
    if (sIndividualProgression->enabled && !sIndividualProgression->isExcludedFromProgression(player) &&
        !sIndividualProgression->hasPassedProgression(player, static_cast<ProgressionState>(stage)))
        return false;
    for (auto const& requirement : sSpellMgr->GetSpellsRequiredForSpellBounds(id))
        if (!player->HasSpell(requirement.second))
            return false;
    if (collection.items.empty() && collection.trainers.empty())
        return true;
    bool itemAllowed = std::any_of(collection.items.begin(), collection.items.end(), [player](ItemTemplate const* item)
    {
        return player->CanUseItem(item) == EQUIP_ERR_OK &&
            (!item->RequiredReputationFaction ||
                uint32(player->GetReputationRank(item->RequiredReputationFaction)) >= item->RequiredReputationRank);
    });
    return itemAllowed || std::any_of(collection.trainers.begin(), collection.trainers.end(),
        [player](CollectionSpell::Training const& trainer)
    {
        return player->GetLevel() >= trainer.level &&
            (!trainer.skill || player->GetSkillValue(trainer.skill) >= trainer.rank) &&
            std::all_of(trainer.abilities.begin(), trainer.abilities.end(), [player](uint32 ability)
            {
                return !ability || player->HasSpell(ability);
            });
    });
}

void Synchronize(Player* player)
{
    if (!ready || (!mounts && !companions) || !IsHumanPlayer(player))
        return;
    State* state = player->CustomData.GetDefault<State>(StateKey);
    if (state->synchronizing)
        return;
    std::vector<OwnedSpell> spells;
    if (!Load(player, spells))
        return;
    state->synchronizing = true;
    for (OwnedSpell const& owned : spells)
    {
        if (!ready)
            break;
        auto found = collectionSpells.find(owned.spell);
        if (!owned.learned || found == collectionSpells.end() || !Sharing(found->second) ||
            player->HasSpell(owned.spell) || !Eligible(player, owned.spell, found->second, owned.stage))
            continue;
        // Persist provenance before learning: a crash must not turn a shared spell into native evidence.
        if (!MarkOrigin(player, owned.spell, 2))
            break;
        player->learnSpell(owned.spell);
    }
    state->synchronizing = false;
}

void FindLearned(uint32 id, std::set<uint32>& visited, std::set<uint32>& found)
{
    if (!visited.insert(id).second)
        return;
    if (collectionSpells.count(id))
        found.insert(id);
    if (SpellInfo const* spell = sSpellMgr->GetSpellInfo(id))
        for (SpellEffectInfo const& effect : spell->GetEffects())
            if (effect.Effect == SPELL_EFFECT_LEARN_SPELL && effect.TriggerSpell)
                FindLearned(effect.TriggerSpell, visited, found);
}
}

void Configure()
{
    mounts = sConfigMgr->GetOption<bool>("BygdokCollectibles.AccountWideMounts", true);
    companions = sConfigMgr->GetOption<bool>("BygdokCollectibles.AccountWidePets", true);
}

void Initialize()
{
    ready = false;
    collectionSpells.clear();
    itemSpells.clear();
    for (uint32 id = 1; id < sSpellMgr->GetSpellInfoStoreSize(); ++id)
    {
        SpellInfo const* spell = sSpellMgr->GetSpellInfo(id);
        if (!spell)
            continue;
        if (spell->IsAbilityOfSkillType(SKILL_MOUNTS) && spell->HasAura(SPELL_AURA_MOUNTED))
            collectionSpells.emplace(id, CollectionSpell{Kind::Mount, {}, {}});
        else if (spell->IsAbilityOfSkillType(SKILL_COMPANIONS))
        {
            for (SpellEffectInfo const& effect : spell->GetEffects())
                if (effect.Effect == SPELL_EFFECT_SUMMON)
                    if (SummonPropertiesEntry const* properties = sSummonPropertiesStore.LookupEntry(effect.MiscValueB))
                        if (properties->Type == SUMMON_TYPE_MINIPET)
                        {
                            collectionSpells.emplace(id, CollectionSpell{Kind::Companion, {}, {}});
                            break;
                        }
        }
    }
    QueryResult trainers = WorldDatabase.Query(
        "SELECT 0 AS SpellId, 0 AS ReqSkillLine, 0 AS ReqSkillRank, 0 AS ReqLevel, "
        "0 AS ReqAbility1, 0 AS ReqAbility2, 0 AS ReqAbility3 UNION ALL "
        "SELECT SpellId, ReqSkillLine, ReqSkillRank, ReqLevel, ReqAbility1, ReqAbility2, ReqAbility3 FROM trainer_spell");
    if (!trainers)
    {
        Failure("trainer requirements load");
        return;
    }
    do
    {
        Field* fields = trainers->Fetch();
        std::set<uint32> visited, found;
        FindLearned(fields[0].Get<uint32>(), visited, found);
        for (uint32 spell : found)
            collectionSpells.at(spell).trainers.push_back({fields[1].Get<uint32>(), fields[2].Get<uint32>(),
                fields[3].Get<uint32>(), {fields[4].Get<uint32>(), fields[5].Get<uint32>(), fields[6].Get<uint32>()}});
    } while (trainers->NextRow());
    for (auto const& [itemId, item] : *sObjectMgr->GetItemTemplateStore())
    {
        std::set<uint32> found;
        for (auto const& source : item.Spells)
        {
            std::set<uint32> visited;
            if (source.SpellId <= 0)
                continue;
            if (source.SpellTrigger == ITEM_SPELLTRIGGER_LEARN_SPELL_ID)
            {
                if (collectionSpells.count(uint32(source.SpellId)))
                    found.insert(uint32(source.SpellId));
            }
            else if (source.SpellTrigger == ITEM_SPELLTRIGGER_ON_USE)
                if (SpellInfo const* spell = sSpellMgr->GetSpellInfo(uint32(source.SpellId)))
                    for (SpellEffectInfo const& effect : spell->GetEffects())
                        if (effect.Effect == SPELL_EFFECT_LEARN_SPELL && effect.TriggerSpell)
                            FindLearned(effect.TriggerSpell, visited, found);
        }
        for (uint32 spell : found)
        {
            itemSpells[itemId].insert(spell);
            collectionSpells.at(spell).items.push_back(&item);
        }
    }
    QueryResult schema = CharacterDatabase.Query(
        "SELECT 0 AS spell_id UNION ALL SELECT spell_id FROM mod_bygdok_collectibles_account LIMIT 1");
    QueryResult origins = CharacterDatabase.Query(
        "SELECT 0 AS spell_id UNION ALL SELECT spell_id FROM mod_bygdok_collectibles_spell_origins LIMIT 1");
    if (!schema || !origins)
    {
        Failure("account collection schema validation");
        return;
    }
    ready = true;
    LOG_INFO("module", "Bygdok account collections: classified {} mount/companion spells independently of loot catalogue",
        collectionSpells.size());
}

void Learn(Player* player, uint32 spell)
{
    if (!ready || !player || !player->GetSession() || !collectionSpells.count(spell))
        return;
    State* state = player->CustomData.GetDefault<State>(StateKey);
    auto known = player->GetSpellMap().find(spell);
    if (known == player->GetSpellMap().end() || known->second->State == PLAYERSPELL_REMOVED ||
        known->second->State == PLAYERSPELL_TEMPORARY)
        return;
    if (state->synchronizing)
    {
        if (MarkOrigin(player, spell, 2))
            state->observed.insert(spell);
        return;
    }
    if (!IsHumanPlayer(player))
    {
        if (!sPlayerbotAIConfig.IsInRandomAccountList(player->GetSession()->GetAccountId()) &&
            MarkOrigin(player, spell, 1))
            state->observed.insert(spell);
        return;
    }
    if (Save(player, spell, true) && MarkOrigin(player, spell, 0))
        state->observed.insert(spell);
}

void RecordItem(Player* player, uint32 item)
{
    if (!ready || !IsHumanPlayer(player))
        return;
    if (player->CustomData.GetDefault<State>(StateKey)->synchronizing)
        return;
    auto found = itemSpells.find(item);
    if (found != itemSpells.end())
        for (uint32 spell : found->second)
            if (!Save(player, spell, false))
                break;
}

void Login(Player* player)
{
    if (!ready || !player || !player->GetSession())
        return;
    State* state = player->CustomData.GetDefault<State>(StateKey);
    if (!IsHumanPlayer(player))
    {
        for (auto const& [spell, known] : player->GetSpellMap())
            Learn(player, spell);
        state->initialized = true;
        return;
    }
    QueryResult origins = CharacterDatabase.Query(
        "SELECT 0 AS spell_id UNION ALL SELECT spell_id FROM mod_bygdok_collectibles_spell_origins "
        "WHERE guid = {} AND origin <> 0", player->GetGUID().GetCounter());
    if (!origins)
    {
        Failure("character spell provenance load");
        return;
    }
    std::set<uint32> excluded;
    do
    {
        excluded.insert(origins->Fetch()[0].Get<uint32>());
    } while (origins->NextRow());
    for (auto const& [spell, known] : player->GetSpellMap())
        if (!excluded.count(spell))
            Learn(player, spell);
        else
            state->observed.insert(spell);
    state->initialized = true;
    Synchronize(player);
}

void Snapshot(Player* player)
{
    if (!ready || !player || !player->GetSession() ||
        sPlayerbotAIConfig.IsInRandomAccountList(player->GetSession()->GetAccountId()))
        return;
    State* state = player->CustomData.GetDefault<State>(StateKey);
    if (!state->initialized)
        return;
    for (auto const& [spell, known] : player->GetSpellMap())
        if (!state->observed.count(spell))
            Learn(player, spell);
}

void Update(Player* player, uint32 diff)
{
    if (!ready || !player || !player->GetSession() ||
        sPlayerbotAIConfig.IsInRandomAccountList(player->GetSession()->GetAccountId()))
        return;
    State* state = player->CustomData.GetDefault<State>(StateKey);
    if (diff < state->timer)
    {
        state->timer -= diff;
        return;
    }
    state->timer = SyncInterval;
    Snapshot(player);
    Synchronize(player);
}

bool OwnsItem(Player* player, uint32 item)
{
    auto found = itemSpells.find(item);
    if (found == itemSpells.end() || !IsHumanPlayer(player))
        return false;
    bool shared = std::any_of(found->second.begin(), found->second.end(), [](uint32 spell)
    {
        return Sharing(collectionSpells.at(spell));
    });
    if (!shared)
        return false;
    if (!ready)
        return true;
    std::vector<OwnedSpell> spells;
    if (!Load(player, spells))
        return true;
    return std::any_of(spells.begin(), spells.end(), [&](OwnedSpell const& owned)
    {
        return found->second.count(owned.spell) && Sharing(collectionSpells.at(owned.spell));
    });
}

bool GuaranteesAvailable()
{
    return ready || (!mounts && !companions);
}
}
