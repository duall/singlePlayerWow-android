#include "Transmog.h"
#include "TransmogAddonProtocol.h"
#include "Chat.h"
#include "QuestDef.h"

namespace
{
void CollectAppearance(Player* player, uint32 itemId, bool notify)
{
    ItemTemplate const* itemTemplate = sObjectMgr->GetItemTemplate(itemId);
    if (!TransmogRules_CanCollectAppearance(itemTemplate))
        return;

    uint32 accountId = player->GetSession()->GetAccountId();
    sTransmog->LoadCollectionForAccount(accountId);

    if (!sTransmog->AddCollectedAppearance(accountId, itemId))
        return;

    CharacterDatabase.Execute("INSERT IGNORE INTO mod_transmog_plus_appearances (account_id, item_template_id) VALUES ({}, {})", accountId, itemId);
    if (notify && sTransmog->Enable)
        TransmogAddon::SendCollectedTipUpdate(player, itemId);
    if (notify)
        ChatHandler(player->GetSession()).PSendSysMessage("{} {}", Transmog::GetItemLink(itemId, player->GetSession()), Tstr(player->GetSession(), LANG_TRANSMOG_APPEARANCE_ADDED));
}

void CollectQuestAppearances(Player* player, Quest const* quest, bool notify)
{
    if (!quest)
        return;

    for (uint8 i = 0; i < QUEST_REWARD_CHOICES_COUNT; ++i)
        if (quest->RewardChoiceItemId[i])
            CollectAppearance(player, quest->RewardChoiceItemId[i], notify);

    for (uint8 i = 0; i < QUEST_REWARDS_COUNT; ++i)
        if (quest->RewardItemId[i])
            CollectAppearance(player, quest->RewardItemId[i], notify);
}
}

// Player hooks maintain account collections and slot state across lifecycle events.
class TransmogPlayerScript : public PlayerScript
{
public:
    TransmogPlayerScript() : PlayerScript("TransmogPlayerScript", {
        PLAYERHOOK_ON_LOGIN,
        PLAYERHOOK_ON_LOGOUT,
        PLAYERHOOK_ON_DELETE,
        PLAYERHOOK_ON_EQUIP,
        PLAYERHOOK_ON_STORE_NEW_ITEM,
        PLAYERHOOK_ON_AFTER_MOVE_ITEM_FROM_INVENTORY,
        PLAYERHOOK_ON_PLAYER_COMPLETE_QUEST,
        PLAYERHOOK_ON_LEARN_SPELL,
        PLAYERHOOK_ON_AFTER_SET_VISIBLE_ITEM_SLOT
    }) { }

// Load shared account data before applying stored visible appearances.
    void OnPlayerLogin(Player* player) override
    {
        uint32 accountId = player->GetSession()->GetAccountId();
        sTransmog->LoadCollectionForAccount(accountId);

        {
            std::unique_lock<std::shared_mutex> lock(sTransmog->collectionMutex);
            // Keep the account cache alive until the last character using it logs out.
            ++sTransmog->collectionRefCounts[accountId];
        }

        QueryResult migration = CharacterDatabase.Query("SELECT 1 FROM mod_transmog_plus_quest_migrations WHERE character_guid = {}", player->GetGUID().GetCounter());
        if (!migration)
        {
            for (uint32 questId : player->getRewardedQuests())
                CollectQuestAppearances(player, sObjectMgr->GetQuestTemplate(questId), false);

            CharacterDatabase.Execute("INSERT IGNORE INTO mod_transmog_plus_quest_migrations (character_guid) VALUES ({})", player->GetGUID().GetCounter());
        }

        sTransmog->LoadPlayerSlots(player->GetGUID());
        sTransmog->RefreshAllSlots(player);
    }

// Release both per-player state and the account cache reference.
    void OnPlayerLogout(Player* player) override
    {
        sTransmog->UnloadPlayerSlots(player->GetGUID());
        sTransmog->ClearSelection(player->GetGUID());
        sTransmog->UnrefCollectionForAccount(player->GetSession()->GetAccountId());
    }

// Character-owned slot records must not survive character deletion.
    void OnPlayerDelete(ObjectGuid guid, uint32) override
    {
        CharacterDatabase.Execute("DELETE FROM mod_transmog_plus WHERE Owner = {}", guid.GetCounter());
        CharacterDatabase.Execute("DELETE FROM mod_transmog_plus_quest_migrations WHERE character_guid = {}", guid.GetCounter());
    }

// Re-evaluate the stored appearance against the newly equipped item.
    void OnPlayerEquip(Player* player, Item* item, uint8, uint8, bool) override
    {
        if (!item)
            return;

        CollectAppearance(player, item->GetTemplate()->ItemId, true);
    }

    void OnPlayerStoreNewItem(Player* player, Item* item, uint32) override
    {
        if (!item)
            return;

        CollectAppearance(player, item->GetTemplate()->ItemId, true);
    }

    void OnPlayerCompleteQuest(Player* player, Quest const* quest) override
    {
        CollectQuestAppearances(player, quest, true);
    }

// Clear the visible override while the equipment slot is empty.
    void OnPlayerAfterMoveItemFromInventory(Player* player, Item*, uint8, uint8, bool) override
    {
        if (!sTransmog->Enable)
            return;

        ObjectGuid guid = player->GetGUID();
        for (uint8 slot = EQUIPMENT_SLOT_START; slot < EQUIPMENT_SLOT_END; ++slot)
        {
            if (!player->GetItemByPos(INVENTORY_SLOT_BAG_0, slot) && sTransmog->GetSlotAppearance(guid, slot) != 0)
                sTransmog->RefreshSlot(player, slot);
        }
    }

// New armor proficiency can make additional collected tiers valid.
    void OnPlayerLearnSpell(Player* player, uint32 spellId) override
    {
        if (!sTransmog->Enable)
            return;

        if (TransmogRules_IsArmorProficiencySpell(spellId))
            sTransmog->RefreshAllSlots(player);
    }

// Reapply after core visibility updates so the client keeps the transmog display.
    void OnPlayerAfterSetVisibleItemSlot(Player* player, uint8 slot, Item* item) override
    {
        if (!sTransmog->Enable)
            return;

        sTransmog->ApplySlot(player, slot, item);
    }
};

void AddSC_TransmogPlayerScript()
{
    new TransmogPlayerScript();
}
