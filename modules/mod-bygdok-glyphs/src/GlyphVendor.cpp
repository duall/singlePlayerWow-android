#include "GlyphVendorCatalog.h"

#include "AllCreatureScript.h"
#include "Chat.h"
#include "Creature.h"
#include "DataMap.h"
#include "GossipDef.h"
#include "ItemTemplate.h"
#include "Log.h"
#include "ObjectMgr.h"
#include "Player.h"
#include "PlayerScript.h"
#include "ScriptMgr.h"
#include "Trainer.h"
#include "WorldSession.h"
#include "WorldScript.h"

#include <algorithm>
#include <set>
#include <vector>

namespace
{
constexpr uint32 GlyphVendorSender = 9000100;
constexpr uint32 MajorGlyphAction = 9000101;
constexpr uint32 MinorGlyphAction = 9000102;
using BygdokGlyphVendor::Type;
std::set<uint32> ownedCatalogs;
constexpr char AddedVendorFlagKey[] = "BygdokGlyphVendor.AddedVendorFlag";
struct AddedVendorFlag : DataMap::Base { };

uint32 TrainerClass(Creature const* creature)
{
    if (!creature || !creature->HasNpcFlag(UNIT_NPC_FLAG_TRAINER))
        return 0;
    Trainer::Trainer const* trainer = sObjectMgr->GetTrainer(creature->GetEntry());
    if (!trainer || trainer->GetTrainerType() != Trainer::Type::Class)
        return 0;
    uint32 const playerClass = trainer->GetTrainerRequirement();
    return BygdokGlyphVendor::DisplaysForClass(playerClass).major ? playerClass : 0;
}

bool MatchesItem(uint32 playerClass, Type type, ItemTemplate const* item)
{
    return item && BygdokGlyphVendor::IsCatalogItem(playerClass, item->ItemId,
        item->Class, item->SubClass, item->DisplayInfoID, item->HasFlag(ITEM_FLAG_PLAYERCAST)) &&
        BygdokGlyphVendor::IsType(playerClass, item->DisplayInfoID, type);
}

bool IsGlyphVendorEntry(uint32 entry)
{
    for (Type type : {Type::Major, Type::Minor})
    {
        uint32 const base = BygdokGlyphVendor::VendorEntry(0, type);
        if (entry > base && BygdokGlyphVendor::DisplaysForClass(entry - base).major)
            return true;
    }
    return false;
}

bool BuildCatalog(uint32 playerClass, Type type, bool allowCreate)
{
    uint32 const entry = BygdokGlyphVendor::VendorEntry(playerClass, type);
    std::vector<uint32> items;
    for (auto const& [id, item] : *sObjectMgr->GetItemTemplateStore())
        if (MatchesItem(playerClass, type, &item))
            items.push_back(id);
    std::sort(items.begin(), items.end());

    if (items.empty() || items.size() > MAX_VENDOR_ITEMS)
    {
        LOG_ERROR("module", "Bygdok glyph vendor: invalid catalogue size {} for class {}", items.size(), playerClass);
        return false;
    }
    if (playerClass == 2 && type == Type::Major &&
        (!std::binary_search(items.begin(), items.end(), 900001) ||
         !std::binary_search(items.begin(), items.end(), 900005)))
        LOG_ERROR("module", "Bygdok glyph vendor: one or more custom Paladin glyph items are missing or invalid");

    if (VendorItemData const* existing = sObjectMgr->GetNpcVendorItemList(entry))
    {
        if (!ownedCatalogs.count(entry) || existing->GetItemCount() != items.size())
        {
            LOG_ERROR("module", "Bygdok glyph vendor: inventory entry {} is already in use", entry);
            return false;
        }
        for (std::size_t i = 0; i < items.size(); ++i)
        {
            VendorItem const* vendorItem = existing->GetItem(i);
            if (!vendorItem || vendorItem->item != items[i] || vendorItem->maxcount || vendorItem->ExtendedCost)
            {
                LOG_ERROR("module", "Bygdok glyph vendor: inventory entry {} is already in use", entry);
                return false;
            }
        }
        return true;
    }

    if (!allowCreate)
    {
        LOG_ERROR("module", "Bygdok glyph vendor: inventory entry {} is missing; restart the realm", entry);
        return false;
    }

    for (uint32 item : items)
        sObjectMgr->AddVendorItem(entry, item, 0, 0, 0, false);
    ownedCatalogs.insert(entry);
    return true;
}

class GlyphVendorWorldScript : public WorldScript
{
public:
    GlyphVendorWorldScript() : WorldScript("BygdokGlyphVendorWorld") { }

    void OnStartup() override
    {
        for (uint32 playerClass : {1u, 2u, 3u, 4u, 5u, 6u, 7u, 8u, 9u, 11u})
            for (Type type : {Type::Major, Type::Minor})
                BuildCatalog(playerClass, type, true);
    }
};

class GlyphTrainerScript : public AllCreatureScript
{
public:
    GlyphTrainerScript() : AllCreatureScript("BygdokGlyphTrainers") { }

    void OnCreatureAddWorld(Creature* creature) override
    {
        if (TrainerClass(creature))
        {
            if (!creature->HasNpcFlag(UNIT_NPC_FLAG_VENDOR))
                creature->CustomData.GetDefault<AddedVendorFlag>(AddedVendorFlagKey);
            creature->SetNpcFlag(UNIT_NPC_FLAG_GOSSIP);
            creature->SetNpcFlag(UNIT_NPC_FLAG_VENDOR);
        }
    }

    bool CanCreatureGossipSelect(Player* player, Creature* creature, uint32 sender, uint32 action) override
    {
        if (sender != GlyphVendorSender || (action != MajorGlyphAction && action != MinorGlyphAction))
            return false;

        Type const type = action == MajorGlyphAction ? Type::Major : Type::Minor;
        uint32 const playerClass = TrainerClass(creature);
        if (playerClass != player->getClass() || !BuildCatalog(playerClass, type, false))
        {
            ChatHandler(player->GetSession()).SendSysMessage("The glyph catalogue is unavailable.");
            return true;
        }

        player->GetSession()->SendListInventory(creature->GetGUID(), BygdokGlyphVendor::VendorEntry(playerClass, type));
        return true;
    }
};

class GlyphVendorPlayerScript : public PlayerScript
{
public:
    GlyphVendorPlayerScript() : PlayerScript("BygdokGlyphVendor", {
        PLAYERHOOK_ON_BEFORE_SEND_GOSSIP_MENU,
        PLAYERHOOK_ON_GET_VENDOR_ITEM_PRICE,
        PLAYERHOOK_ON_GET_GOSSIP_NPC_FLAGS,
        PLAYERHOOK_ON_BEFORE_BUY_ITEM_FROM_VENDOR
    }) { }

    void OnPlayerGetGossipNpcFlags(Player*, Creature* creature, uint32& flags) override
    {
        if (!creature->CustomData.Get<AddedVendorFlag>(AddedVendorFlagKey))
            return;
        VendorItemData const* items = creature->GetVendorItems();
        if (!items || items->Empty())
            flags &= ~uint32(UNIT_NPC_FLAG_VENDOR);
    }

    void OnPlayerBeforeSendGossipMenu(Player* player, ObjectGuid source) override
    {
        Creature* creature = player->GetNPCIfCanInteractWith(source, UNIT_NPC_FLAG_TRAINER);
        uint32 const playerClass = TrainerClass(creature);
        if (!playerClass || playerClass != player->getClass())
            return;

        GossipMenu& menu = player->PlayerTalkClass->GetGossipMenu();
        bool hasMajor = false;
        bool hasMinor = false;
        for (auto const& [id, item] : menu.GetMenuItems())
            if (item.Sender == GlyphVendorSender)
            {
                hasMajor |= item.OptionType == MajorGlyphAction;
                hasMinor |= item.OptionType == MinorGlyphAction;
            }
        uint32 const missing = uint32(!hasMajor) + uint32(!hasMinor);
        if (menu.GetMenuItemCount() + missing > GOSSIP_MAX_MENU_ITEMS)
        {
            LOG_ERROR("module", "Bygdok glyph vendor: gossip menu has insufficient space for trainer {}", creature->GetEntry());
            return;
        }
        if (!hasMajor)
            menu.AddMenuItem(-1, GOSSIP_ICON_VENDOR, "Browse class major glyphs", GlyphVendorSender, MajorGlyphAction, "", 0);
        if (!hasMinor)
            menu.AddMenuItem(-1, GOSSIP_ICON_VENDOR, "Browse class minor glyphs", GlyphVendorSender, MinorGlyphAction, "", 0);
    }

    void OnPlayerGetVendorItemPrice(Player* player, Creature* vendor, uint32 vendorEntry,
        ItemTemplate const* item, int64& price) override
    {
        for (Type type : {Type::Major, Type::Minor})
            if (vendorEntry == BygdokGlyphVendor::VendorEntry(player->getClass(), type) &&
                ownedCatalogs.count(vendorEntry) && TrainerClass(vendor) == player->getClass() &&
                MatchesItem(player->getClass(), type, item))
                price = BygdokGlyphVendor::Price(player->getClass(), item->DisplayInfoID);
    }

    void OnPlayerBeforeBuyItemFromVendor(Player* player, ObjectGuid vendorGuid, uint32, uint32& item,
        uint8, uint8, uint8) override
    {
        uint32 const entry = player->GetSession()->GetCurrentVendor();
        if (!IsGlyphVendorEntry(entry) || !ownedCatalogs.count(entry))
            return;
        Creature* vendor = player->GetNPCIfCanInteractWith(vendorGuid, UNIT_NPC_FLAG_VENDOR);
        Type const type = entry == BygdokGlyphVendor::VendorEntry(player->getClass(), Type::Minor)
            ? Type::Minor : Type::Major;
        if (!vendor || TrainerClass(vendor) != player->getClass() ||
            entry != BygdokGlyphVendor::VendorEntry(player->getClass(), type) ||
            !MatchesItem(player->getClass(), type, sObjectMgr->GetItemTemplate(item)))
        {
            player->SendBuyError(BUY_ERR_CANT_FIND_ITEM, vendor, item, 0);
            item = 0;
        }
    }
};
}

void AddSC_GlyphVendor()
{
    new GlyphVendorWorldScript();
    new GlyphTrainerScript();
    new GlyphVendorPlayerScript();
}
