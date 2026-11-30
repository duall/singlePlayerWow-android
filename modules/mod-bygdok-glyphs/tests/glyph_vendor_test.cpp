#include "vendor-stubs/VendorStubs.h"
#include "../src/GlyphVendorCatalog.h"

#include <cassert>

void AddSC_GlyphVendor();

int main()
{
    AddSC_GlyphVendor();
    assert(creatureScript && playerScript && worldScript);
    objectMgr.trainers[1] = {Trainer::Type::Class, 2};
    objectMgr.items[41109] = {41109, 16, 2, 58832, 64};
    objectMgr.items[43368] = {43368, 16, 2, 58833, 64};
    objectMgr.items[900001] = {900001, 16, 2, 58832, 64};
    objectMgr.items[900003] = {900003, 16, 2, 58832, 64};
    objectMgr.items[900005] = {900005, 16, 2, 58832, 64};
    objectMgr.items[42954] = {42954, 16, 4, 58836, 64};
    objectMgr.items[43343] = {43343, 16, 4, 58837, 64};
    objectMgr.vendors[9000104].items.push_back({42954, 0, 0});
    worldScript->OnStartup();

    Creature trainer;
    Player player;
    player.creature = &trainer;
    creatureScript->OnCreatureAddWorld(&trainer);
    assert(trainer.HasNpcFlag(UNIT_NPC_FLAG_TRAINER));
    assert(trainer.HasNpcFlag(UNIT_NPC_FLAG_VENDOR));
    uint32 flags = trainer.flags;
    playerScript->OnPlayerGetGossipNpcFlags(&player, &trainer, flags);
    assert((flags & UNIT_NPC_FLAG_VENDOR) == 0);
    objectMgr.vendors[trainer.entry].items.push_back({123, 0, 0});
    flags = trainer.flags;
    playerScript->OnPlayerGetGossipNpcFlags(&player, &trainer, flags);
    assert((flags & UNIT_NPC_FLAG_VENDOR) != 0);
    objectMgr.vendors.erase(trainer.entry);
    player.menu.menu.AddMenuItem(-1, 0, "Training", 0, 5, "", 0);
    player.playerClass = 4;
    playerScript->OnPlayerBeforeSendGossipMenu(&player, trainer.GetGUID());
    assert(player.menu.menu.GetMenuItemCount() == 1);
    player.playerClass = 2;
    playerScript->OnPlayerBeforeSendGossipMenu(&player, trainer.GetGUID());
    playerScript->OnPlayerBeforeSendGossipMenu(&player, trainer.GetGUID());
    assert(player.menu.menu.GetMenuItemCount() == 3);
    assert(player.menu.menu.items.at(0).OptionType == 5);
    assert(player.menu.menu.items.at(1).Message == "Browse class major glyphs");
    assert(player.menu.menu.items.at(2).Message == "Browse class minor glyphs");
    Player crowded;
    crowded.creature = &trainer;
    for (uint32 i = 0; i < GOSSIP_MAX_MENU_ITEMS - 1; ++i)
        crowded.menu.menu.AddMenuItem(-1, 0, "Existing", 0, 5, "", 0);
    unsigned const menuErrors = testErrors;
    playerScript->OnPlayerBeforeSendGossipMenu(&crowded, trainer.GetGUID());
    assert(crowded.menu.menu.GetMenuItemCount() == GOSSIP_MAX_MENU_ITEMS - 1);
    assert(testErrors > menuErrors);
    crowded.menu.menu.items.clear();
    crowded.menu.menu.AddMenuItem(-1, 1, "Browse class major glyphs", 9000100, 9000101, "", 0);
    playerScript->OnPlayerBeforeSendGossipMenu(&crowded, trainer.GetGUID());
    assert(crowded.menu.menu.GetMenuItemCount() == 2);
    assert(crowded.menu.menu.items.at(1).Message == "Browse class minor glyphs");
    assert(!creatureScript->CanCreatureGossipSelect(&player, &trainer, 0, 5));
    assert(creatureScript->CanCreatureGossipSelect(&player, &trainer, 9000100, 9000101));
    assert(player.session.currentVendor == 9000102);
    VendorItemData const& catalog = objectMgr.vendors.at(9000102);
    assert(catalog.GetItemCount() == 3);
    assert(catalog.items[0].item == 41109 && catalog.items[1].item == 900001);
    assert(catalog.items[2].item == 900005);
    assert(creatureScript->CanCreatureGossipSelect(&player, &trainer, 9000100, 9000102));
    assert(player.session.currentVendor == 9000202);
    VendorItemData const& minorCatalog = objectMgr.vendors.at(9000202);
    assert(minorCatalog.GetItemCount() == 1 && minorCatalog.items[0].item == 43368);
    assert(!objectMgr.GetNpcVendorItemList(trainer.entry));

    int64 price = 400;
    playerScript->OnPlayerGetVendorItemPrice(&player, &trainer, 9000102, &objectMgr.items.at(41109), price);
    assert(price == 2500);
    price = 400;
    playerScript->OnPlayerGetVendorItemPrice(&player, &trainer, 9000202, &objectMgr.items.at(43368), price);
    assert(price == 1000);
    price = 400;
    playerScript->OnPlayerGetVendorItemPrice(&player, &trainer, 9000102, &objectMgr.items.at(43368), price);
    assert(price == 400);
    price = 400;
    playerScript->OnPlayerGetVendorItemPrice(&player, &trainer, 0, &objectMgr.items.at(41109), price);
    assert(price == 400);

    uint32 item = 43368;
    playerScript->OnPlayerBeforeBuyItemFromVendor(&player, trainer.GetGUID(), 0, item, 1, 0, 0);
    assert(item == 43368 && player.buyErrors == 0);
    item = 41109;
    playerScript->OnPlayerBeforeBuyItemFromVendor(&player, trainer.GetGUID(), 0, item, 1, 0, 0);
    assert(item == 0 && player.buyErrors == 1);
    player.session.currentVendor = 9000102;
    item = 43368;
    playerScript->OnPlayerBeforeBuyItemFromVendor(&player, trainer.GetGUID(), 0, item, 1, 0, 0);
    assert(item == 0 && player.buyErrors == 2);
    item = 41109;
    playerScript->OnPlayerBeforeBuyItemFromVendor(&player, trainer.GetGUID(), 0, item, 1, 0, 0);
    assert(item == 41109 && player.buyErrors == 2);
    item = 42954;
    playerScript->OnPlayerBeforeBuyItemFromVendor(&player, trainer.GetGUID(), 0, item, 1, 0, 0);
    assert(item == 0 && player.buyErrors == 3);
    Creature other;
    other.entry = 2;
    other.flags = UNIT_NPC_FLAG_VENDOR;
    player.creature = &other;
    item = 41109;
    playerScript->OnPlayerBeforeBuyItemFromVendor(&player, other.GetGUID(), 0, item, 1, 0, 0);
    assert(item == 0 && player.buyErrors == 4);

    player.creature = &trainer;
    objectMgr.vendors.erase(9000102);
    unsigned const missingErrors = testErrors;
    assert(creatureScript->CanCreatureGossipSelect(&player, &trainer, 9000100, 9000101));
    assert(testErrors > missingErrors);
    assert(!objectMgr.GetNpcVendorItemList(9000102));
    objectMgr.vendors[9000102].items = {{41109, 0, 0}, {900001, 0, 0}, {900005, 0, 0}};
    objectMgr.vendors.at(9000102).items.push_back({42, 0, 0});
    unsigned const errors = testErrors;
    assert(creatureScript->CanCreatureGossipSelect(&player, &trainer, 9000100, 9000101));
    assert(testErrors > errors);
    assert(objectMgr.vendors.at(9000102).GetItemCount() == 4);
    assert(creatureScript->CanCreatureGossipSelect(&player, &trainer, 9000100, 9000102));
    assert(player.session.currentVendor == 9000202);

    Creature rogueTrainer;
    rogueTrainer.entry = 3;
    objectMgr.trainers[3] = {Trainer::Type::Class, 4};
    creatureScript->OnCreatureAddWorld(&rogueTrainer);
    player.creature = &rogueTrainer;
    player.playerClass = 4;
    player.session.currentVendor = 9000104;
    item = 42954;
    playerScript->OnPlayerBeforeBuyItemFromVendor(&player, rogueTrainer.GetGUID(), 0, item, 1, 0, 0);
    assert(item == 42954);
    unsigned const previousErrors = testErrors;
    assert(creatureScript->CanCreatureGossipSelect(&player, &rogueTrainer, 9000100, 9000101));
    assert(testErrors > previousErrors);
    assert(objectMgr.vendors.at(9000104).GetItemCount() == 1);
    assert(creatureScript->CanCreatureGossipSelect(&player, &rogueTrainer, 9000100, 9000102));
    assert(player.session.currentVendor == 9000204);
    assert(objectMgr.vendors.at(9000204).GetItemCount() == 1);
    assert(objectMgr.vendors.at(9000204).items[0].item == 43343);

    Creature profession;
    profession.entry = 4;
    objectMgr.trainers[4] = {Trainer::Type::Mount, 2};
    creatureScript->OnCreatureAddWorld(&profession);
    assert(!profession.HasNpcFlag(UNIT_NPC_FLAG_VENDOR));
}
