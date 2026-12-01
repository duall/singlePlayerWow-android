#include "AccountCollections.h"
#include "Config.h"
#include "Creature.h"
#include "DatabaseEnv.h"
#include "GlobalScript.h"
#include "Group.h"
#include "Item.h"
#include "Log.h"
#include "LootMgr.h"
#include "Map.h"
#include "MiscScript.h"
#include "ObjectMgr.h"
#include "Player.h"
#include "PlayerScript.h"
#include "ScriptMgr.h"
#include "SpellMgr.h"
#include "WorldScript.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace
{
constexpr char HistoryKey[] = "mod-bygdok-collectibles.history";
constexpr char GuaranteeKey[] = "mod-bygdok-collectibles.guarantee";
constexpr std::array<char const*, 6> CategoryKeys = {
    "BygdokCollectibles.GuaranteeBossMounts", "BygdokCollectibles.GuaranteeBossPets",
    "BygdokCollectibles.GuaranteeLegendaryEquipment", "BygdokCollectibles.GuaranteeRareEquipment",
    "BygdokCollectibles.GuaranteeProfessionRecipes", "BygdokCollectibles.GuaranteeToys"
};
constexpr std::array<bool, 6> Defaults = {true, true, false, false, false, true};
std::atomic<bool> enabled{true};
std::atomic<bool> healthy{false};
std::array<std::atomic<bool>, 6> categories;

struct History : DataMap::Base
{
    bool loaded = false;
    std::set<uint32> items;
};

struct Guarantee : DataMap::Base
{
    GuidSet recipients;
};

struct Entry
{
    uint32 id;
    uint32 item;
    uint32 creature;
    uint32 lootEntry;
    uint16 lootMode;
    uint8 category;
    uint32 leafEntry;
    bool leafReference;
    bool quest;
};

std::map<uint32, std::vector<Entry>> catalogue;
std::set<uint32> trackedItems;
std::map<uint32, std::vector<uint32>> learnedSpells;

void DatabaseFailure(char const* operation)
{
    healthy = false;
    LOG_ERROR("module", "Bygdok collectibles: {} failed; guarantees disabled until restart. Check database logs.",
        operation);
}

bool IsHuman(Player const* player)
{
    return BygdokCollections::IsHumanPlayer(player);
}

History* LoadHistory(Player* player)
{
    History* history = player->CustomData.GetDefault<History>(HistoryKey);
    if (history->loaded)
        return history;

    // The sentinel distinguishes an empty history from a failed database query.
    QueryResult result = CharacterDatabase.Query(
        "SELECT 0 AS item_entry UNION ALL SELECT item_entry "
        "FROM mod_bygdok_collectibles_acquisitions WHERE guid = {}", player->GetGUID().GetCounter());
    if (!result)
    {
        DatabaseFailure("acquisition history load");
        return nullptr;
    }
    do
    {
        uint32 item = result->Fetch()[0].Get<uint32>();
        if (item)
            history->items.insert(item);
    } while (result->NextRow());
    history->loaded = true;
    return history;
}

void Record(Player* player, uint32 item)
{
    BygdokCollections::RecordItem(player, item);
    if (!healthy || !trackedItems.count(item) || !IsHuman(player))
        return;
    History* history = LoadHistory(player);
    if (!history || history->items.count(item))
        return;

    CharacterDatabase.DirectExecute(
        "INSERT INTO mod_bygdok_collectibles_acquisitions (guid, item_entry) VALUES ({}, {}) "
        "ON DUPLICATE KEY UPDATE item_entry = VALUES(item_entry)", player->GetGUID().GetCounter(), item);
    QueryResult saved = CharacterDatabase.Query(
        "SELECT item_entry FROM mod_bygdok_collectibles_acquisitions WHERE guid = {} AND item_entry = {}",
        player->GetGUID().GetCounter(), item);
    if (!saved)
    {
        DatabaseFailure("acquisition history save");
        return;
    }
    history->items.insert(item);
}

bool HasAcquired(Player* player, uint32 item)
{
    if (BygdokCollections::OwnsItem(player, item))
        return true;
    History* history = LoadHistory(player);
    if (!history)
        return true;
    if (history->items.count(item))
        return true;

    bool owned = player->HasItemCount(item, 1, true);
    auto spells = learnedSpells.find(item);
    if (spells != learnedSpells.end())
        for (uint32 spell : spells->second)
            owned |= player->HasSpell(spell);
    if (owned)
        Record(player, item);
    return owned;
}

void ImportOwnership(Player* player)
{
    if (!healthy || !IsHuman(player) || !LoadHistory(player))
        return;
    // Include retained item-recovery history as evidence of prior acquisition.
    QueryResult items = CharacterDatabase.Query(
        "SELECT 0 AS itemEntry UNION SELECT itemEntry FROM item_instance WHERE owner_guid = {} "
        "UNION SELECT i.itemEntry FROM mail_items m JOIN item_instance i ON i.guid = m.item_guid WHERE m.receiver = {} "
        "UNION SELECT ItemEntry FROM recovery_item WHERE Guid = {}",
        player->GetGUID().GetCounter(), player->GetGUID().GetCounter(), player->GetGUID().GetCounter());
    if (!items)
    {
        DatabaseFailure("existing item ownership load");
        return;
    }
    do
    {
        Record(player, items->Fetch()[0].Get<uint32>());
    } while (items->NextRow());
    for (uint32 item : LoadHistory(player)->items)
        BygdokCollections::RecordItem(player, item);
    for (auto const& [item, spells] : learnedSpells)
        HasAcquired(player, item);
}

bool ValidatePath(Entry& entry)
{
    QueryResult path = WorldDatabase.Query(
        "SELECT node_index, entry, item, reference, chance, quest_required, loot_mode, group_id, min_count, max_count "
        "FROM mod_bygdok_collectibles_path WHERE catalogue_id = {} ORDER BY node_index", entry.id);
    if (!path)
    {
        LOG_ERROR("module", "Bygdok collectibles: catalogue {} has no readable source path", entry.id);
        return false;
    }
    uint32 expectedEntry = entry.lootEntry;
    uint32 index = 0;
    uint16 modes = 0xFFFF;
    bool leaf = false;
    do
    {
        Field* node = path->Fetch();
        uint32 source = node[1].Get<uint32>();
        uint32 item = node[2].Get<uint32>();
        int32 reference = node[3].Get<int32>();
        if (leaf || node[0].Get<uint32>() != index || source != expectedEntry || reference < 0)
            return false;
        char const* table = index ? "reference_loot_template" : "creature_loot_template";
        QueryResult actual = WorldDatabase.Query(
            "SELECT Reference, Chance, QuestRequired, LootMode, GroupId, MinCount, MaxCount FROM {} "
            "WHERE Entry = {} AND Item = {}", table, source, item);
        if (!actual || actual->GetRowCount() != 1)
            return false;
        Field* fields = actual->Fetch();
        if (fields[0].Get<int32>() != reference ||
            std::abs(fields[1].Get<float>() - node[4].Get<float>()) > 0.00001f ||
            fields[2].Get<bool>() != node[5].Get<bool>() ||
            fields[3].Get<uint16>() != node[6].Get<uint16>() ||
            fields[4].Get<uint8>() != node[7].Get<uint8>() ||
            fields[5].Get<uint32>() != node[8].Get<uint32>() ||
            fields[6].Get<uint32>() != node[9].Get<uint32>())
            return false;
        modes &= fields[3].Get<uint16>();
        if (reference)
        {
            QueryResult conditions = WorldDatabase.Query(
                "SELECT COUNT(*) FROM conditions WHERE SourceTypeOrReferenceId = {} "
                "AND SourceGroup = {} AND SourceEntry = {}", index ? 10 : 1, source, item);
            if (!conditions || conditions->Fetch()[0].Get<uint32>() || fields[2].Get<bool>())
                return false;
            expectedEntry = uint32(reference);
        }
        else
        {
            leaf = item == entry.item && source == entry.leafEntry && bool(index) == entry.leafReference;
            if (!leaf || !fields[5].Get<uint32>() || !fields[6].Get<uint32>())
                return false;
            entry.quest = fields[2].Get<bool>();
        }
        ++index;
    } while (path->NextRow());
    return leaf && modes && entry.lootMode == modes;
}

bool CopyConditions(Entry const& entry, LootItem& item)
{
    LootStore const& store = entry.leafReference ? LootTemplates_Reference : LootTemplates_Creature;
    LootTemplate const* leaf = store.GetLootFor(entry.leafEntry);
    if (!leaf || !leaf->CopyConditions(&item, entry.leafEntry))
        return false;
    for (Condition const* condition : item.conditions)
        if (condition->SourceGroup != entry.leafEntry || condition->SourceEntry != int32(entry.item))
            return false;
    return true;
}

void LoadCatalogue()
{
    healthy = false;
    catalogue.clear();
    trackedItems.clear();
    learnedSpells.clear();
    QueryResult version = WorldDatabase.Query("SELECT version FROM mod_bygdok_collectibles_version");
    QueryResult characters = CharacterDatabase.Query("SELECT COUNT(*) FROM mod_bygdok_collectibles_acquisitions");
    if (!version || version->GetRowCount() != 1 || version->Fetch()[0].Get<uint32>() != 1 || !characters)
    {
        DatabaseFailure("schema validation");
        return;
    }
    QueryResult rows = WorldDatabase.Query(
        "SELECT 0 AS id, 0 AS item_entry, 0 AS creature_entry, 0 AS loot_entry, 0 AS loot_mode, "
        "0 AS category, 0 AS enabled, 0 AS leaf_entry, 0 AS leaf_reference "
        "UNION ALL SELECT id, item_entry, creature_entry, loot_entry, loot_mode, category, enabled, leaf_entry, "
        "leaf_reference FROM mod_bygdok_collectibles_catalogue ORDER BY id");
    if (!rows)
    {
        DatabaseFailure("catalogue load");
        return;
    }
    do
    {
        Field* fields = rows->Fetch();
        if (!fields[0].Get<uint32>())
            continue;
        uint32 itemId = fields[1].Get<uint32>();
        trackedItems.insert(itemId);
        if (!fields[6].Get<bool>())
            continue;
        Entry entry{fields[0].Get<uint32>(), itemId, fields[2].Get<uint32>(), fields[3].Get<uint32>(),
            fields[4].Get<uint16>(), fields[5].Get<uint8>(), fields[7].Get<uint32>(), fields[8].Get<bool>(), false};
        CreatureTemplate const* creature = sObjectMgr->GetCreatureTemplate(entry.creature);
        ItemTemplate const* item = sObjectMgr->GetItemTemplate(entry.item);
        if (entry.category >= categories.size() || !creature || creature->lootid != entry.lootEntry || !item ||
            item->HasFlag(ITEM_FLAG_MULTI_DROP) || !ValidatePath(entry))
        {
            LOG_ERROR("module", "Bygdok collectibles: invalid or stale catalogue {} (item {}, creature {}); skipped",
                entry.id, entry.item, entry.creature);
            continue;
        }
        LootStoreItem source(entry.item, 0, 100.0f, entry.quest, entry.lootMode, 0, 1, 1);
        LootItem candidate(source);
        if (!CopyConditions(entry, candidate))
        {
            LOG_ERROR("module", "Bygdok collectibles: cannot resolve conditions for catalogue {}; skipped", entry.id);
            continue;
        }
        catalogue[entry.creature].push_back(entry);
    } while (rows->NextRow());
    QueryResult spells = WorldDatabase.Query(
        "SELECT 0 AS item_entry, 0 AS spell_id UNION ALL "
        "SELECT item_entry, spell_id FROM mod_bygdok_collectibles_spells");
    if (!spells)
    {
        DatabaseFailure("collection spell load");
        return;
    }
    do
    {
        uint32 item = spells->Fetch()[0].Get<uint32>();
        uint32 spell = spells->Fetch()[1].Get<uint32>();
        if (!item)
            continue;
        if (!sSpellMgr->GetSpellInfo(spell))
        {
            LOG_ERROR("module", "Bygdok collectibles: invalid learned spell {} for item {}; guarantees disabled", spell, item);
            return;
        }
        learnedSpells[item].push_back(spell);
    } while (spells->NextRow());
    for (auto& [creature, entries] : catalogue)
        entries.erase(std::remove_if(entries.begin(), entries.end(), [](Entry const& entry)
        {
            if (entry.category <= 1 && learnedSpells[entry.item].empty())
            {
                LOG_ERROR("module", "Bygdok collectibles: collection item {} has no learned spell; skipped", entry.item);
                return true;
            }
            return false;
        }), entries.end());
    healthy = true;
    LOG_INFO("module", "Bygdok collectibles: loaded {} creature sources and {} tracked items",
        catalogue.size(), trackedItems.size());
    if (catalogue.empty())
        LOG_WARN("module", "Bygdok collectibles: no enabled reviewed catalogue entries; no guarantees will be generated");
}

void Generate(Loot* loot, LootStore const& store, Player* owner, bool personal, uint16 lootMode)
{
    if (!enabled || !healthy || !BygdokCollections::GuaranteesAvailable() ||
        personal || &store != &LootTemplates_Creature)
        return;
    Creature* creature = owner->GetMap()->GetCreature(loot->sourceWorldObjectGUID);
    if (!creature || loot != &creature->loot)
        return;
    auto found = catalogue.find(creature->GetCreatureTemplate()->Entry);
    if (found == catalogue.end())
        return;
    std::vector<Player*> humans;
    auto addHuman = [&](Player* player)
    {
        if (IsHuman(player) && player->GetSession() && !player->HasPendingBind() &&
            player->GetMap() == creature->GetMap() &&
            player->InSamePhase(creature) &&
            player->IsAtLootRewardDistance(creature) &&
            sScriptMgr->OnAllowedToLootContainerCheck(player, creature->GetGUID()) &&
            (creature->GetLootRecipient() == player ||
                (creature->GetLootRecipientGroup() && player->GetGroup() == creature->GetLootRecipientGroup())))
            humans.push_back(player);
    };
    if (Group* group = owner->GetGroup())
        for (GroupReference* itr = group->GetFirstMember(); itr; itr = itr->next())
            addHuman(itr->GetSource());
    else
        addHuman(owner);
    if (humans.empty())
        return;
    std::set<uint32> present;
    for (LootItem const& item : loot->items)
        present.insert(item.itemid);
    for (LootItem const& item : loot->quest_items)
        present.insert(item.itemid);
    for (Entry const& entry : found->second)
    {
        if (!categories[entry.category] || !(entry.lootMode & lootMode) || present.count(entry.item))
            continue;
        LootStoreItem source(entry.item, 0, 100.0f, entry.quest, entry.lootMode, 0, 1, 1);
        LootItem item(source);
        if (!CopyConditions(entry, item))
        {
            LOG_ERROR("module", "Bygdok collectibles: source conditions changed for catalogue {}; restart required", entry.id);
            continue;
        }
        auto data = std::make_shared<DataMap>();
        Guarantee* guarantee = data->GetDefault<Guarantee>(GuaranteeKey);
        for (Player* human : humans)
            if (item.AllowedForPlayer(human, loot->sourceWorldObjectGUID) && !HasAcquired(human, entry.item))
                guarantee->recipients.insert(human->GetGUID());
        if (!healthy || !BygdokCollections::GuaranteesAvailable() || guarantee->recipients.empty())
            continue;
        auto& items = entry.quest ? loot->quest_items : loot->items;
        if (loot->items.size() + loot->quest_items.size() >= MAX_NR_LOOT_ITEMS)
        {
            LOG_ERROR("module", "Bygdok collectibles: loot capacity reached for creature {}, item {}; no normal loot removed",
                entry.creature, entry.item);
            continue;
        }
        item.customData = std::move(data);
        item.count = 1;
        item.itemIndex = items.size();
        item.follow_loot_rules = true;
        items.push_back(std::move(item));
        if (!entry.quest && items.back().conditions.empty())
            ++loot->unlootedCount;
        present.insert(entry.item);
    }
}

class CollectiblesWorld : public WorldScript
{
public:
    CollectiblesWorld() : WorldScript("BygdokCollectiblesWorld") { }

    void OnAfterConfigLoad(bool /*reload*/) override
    {
        enabled = sConfigMgr->GetOption<bool>("BygdokCollectibles.Enable", true);
        for (std::size_t i = 0; i < categories.size(); ++i)
            categories[i] = sConfigMgr->GetOption<bool>(CategoryKeys[i], Defaults[i]);
        BygdokCollections::Configure();
    }

    void OnStartup() override
    {
        BygdokCollections::Initialize();
        LoadCatalogue();
    }
};

class CollectiblesLoot : public MiscScript
{
public:
    CollectiblesLoot() : MiscScript("BygdokCollectiblesLoot") { }
    void OnAfterLootTemplateProcess(Loot* loot, LootTemplate const* /*tab*/, LootStore const& store,
        Player* owner, bool personal, bool /*noEmptyError*/, uint16 lootMode) override
    {
        Generate(loot, store, owner, personal, lootMode);
    }
};

class CollectiblesEligibility : public GlobalScript
{
public:
    CollectiblesEligibility() : GlobalScript("BygdokCollectiblesEligibility", {GLOBALHOOK_CAN_LOOT_ITEM}) { }
    bool CanLootItem(Player const* player, LootItem const& item, ObjectGuid /*source*/) override
    {
        Guarantee const* guarantee = item.customData ? item.customData->Get<Guarantee>(GuaranteeKey) : nullptr;
        return !guarantee || (IsHuman(player) && guarantee->recipients.count(player->GetGUID()));
    }
};

class CollectiblesPlayer : public PlayerScript
{
public:
    CollectiblesPlayer() : PlayerScript("BygdokCollectiblesPlayer") { }
    void OnPlayerLogin(Player* player) override
    {
        BygdokCollections::Login(player);
        ImportOwnership(player);
    }
    void OnPlayerAfterUpdate(Player* player, uint32 diff) override { BygdokCollections::Update(player, diff); }
    void OnPlayerLogout(Player* player) override { BygdokCollections::Snapshot(player); }
    void OnPlayerStoreNewItem(Player* player, Item* item, uint32 /*count*/) override
    {
        if (item)
            Record(player, item->GetEntry());
    }
    void OnPlayerEquip(Player* player, Item* item, uint8 /*bag*/, uint8 /*slot*/, bool /*update*/) override
    {
        if (item)
            Record(player, item->GetEntry());
    }
    void OnPlayerAfterMoveItemToInventory(Player* player, Item* item, bool /*update*/) override
    {
        if (item)
            Record(player, item->GetEntry());
    }
    void OnPlayerAfterTakeItemFromMail(Player* player, Item* item, uint32 /*count*/) override
    {
        if (item)
            Record(player, item->GetEntry());
    }
    void OnPlayerLootItem(Player* player, Item* item, uint32 /*count*/, ObjectGuid /*source*/) override
    {
        if (item)
            Record(player, item->GetEntry());
    }
    void OnPlayerGroupRollRewardItem(Player* player, Item* item, uint32 /*count*/, RollVote /*vote*/, Roll* /*roll*/) override
    {
        if (item)
            Record(player, item->GetEntry());
    }
    void OnPlayerLearnSpell(Player* player, uint32 spell) override
    {
        BygdokCollections::Learn(player, spell);
        for (auto const& [item, spells] : learnedSpells)
            if (std::find(spells.begin(), spells.end(), spell) != spells.end())
                Record(player, item);
    }
    void OnPlayerDeleteFromDB(CharacterDatabaseTransaction transaction, uint32 guid) override
    {
        transaction->Append("DELETE FROM mod_bygdok_collectibles_acquisitions WHERE guid = {}", guid);
        transaction->Append("DELETE FROM mod_bygdok_collectibles_spell_origins WHERE guid = {}", guid);
    }
};
}

void AddSC_BygdokCollectibles()
{
    new CollectiblesWorld();
    new CollectiblesLoot();
    new CollectiblesEligibility();
    new CollectiblesPlayer();
}
