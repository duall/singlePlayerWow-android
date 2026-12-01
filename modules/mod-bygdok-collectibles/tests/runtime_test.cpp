bool LootItem::AllowedForPlayer(Player const* player, ObjectGuid source) const
{
    CollectiblesEligibility eligibility;
    return player->allowed && eligibility.CanLootItem(player, *this, source);
}

int main()
{
    CollectiblesWorld world;
    world.OnAfterConfigLoad(false);
    assert(enabled);
    for (unsigned i = 0; i < categories.size(); ++i)
        assert(categories[i] == Defaults[i]);
    healthy = true;
    BygdokCollections::ready = true;
    trackedItems = {13335, 900};
    learnedSpells = {{13335, {17481}}};
    catalogue = {{100, {{1, 13335, 100, 10, 1, 0, 10, false, false}}}};

    Map map;
    Creature boss;
    boss.map = &map;
    map.creature = &boss;
    Player human, second, bot;
    human.guid = {1}; second.guid = {2}; bot.guid = {3};
    human.map = second.map = bot.map = &map;
    bot.human = false;
    Group group;
    std::array<Player, 23> bots;
    std::array<GroupReference, 25> members;
    members[0].player = &human;
    members[1].player = &second;
    for (unsigned i = 0; i < bots.size(); ++i)
    {
        bots[i].guid = {uint32(i + 10)};
        bots[i].human = false;
        bots[i].map = &map;
        bots[i].group = &group;
        members[i + 2].player = &bots[i];
    }
    for (unsigned i = 0; i + 1 < members.size(); ++i)
        members[i].nextMember = &members[i + 1];
    group.first = &members[0];
    human.group = second.group = bot.group = &group;
    boss.group = &group;
    boss.recipient = &human;
    auto generate = [&]
    {
        Generate(&boss.loot, LootTemplates_Creature, &human, false, 1);
    };
    CollectiblesEligibility eligibility;
    auto can = [&](LootItem const& item, Player const& player)
    {
        return eligibility.CanLootItem(&player, item, {100});
    };

    generate();
    assert(boss.loot.items.size() == 1 && boss.loot.items[0].count == 1);
    assert(boss.loot.unlootedCount == 1);
    assert(can(boss.loot.items[0], human) && can(boss.loot.items[0], second));
    for (auto const& player : bots)
        assert(!can(boss.loot.items[0], player));
    LootItem moved = boss.loot.items[0];
    assert(can(moved, human) && !can(moved, bot));
    generate();
    assert(boss.loot.items.size() == 1);
    boss.loot.items[0].is_looted = true;
    generate();
    assert(boss.loot.items.size() == 1);

    auto clear = [&] { boss.loot.items.clear(); boss.loot.unlootedCount = 0; };
    clear();
    LootStoreItem naturalSource(13335, 0, 1, false, 1, 0, 1, 1);
    boss.loot.items.emplace_back(naturalSource);
    boss.loot.items[0].count = 2;
    generate();
    assert(boss.loot.items.size() == 1 && !boss.loot.items[0].customData);
    assert(boss.loot.items[0].count == 2);
    assert(can(boss.loot.items[0], bot));
    clear();
    categories[0] = false;
    generate();
    assert(boss.loot.items.empty());
    categories[0] = true;
    human.near = second.near = false;
    generate();
    assert(boss.loot.items.empty());
    human.near = second.near = true;
    human.pending = second.pending = true;
    generate();
    assert(boss.loot.items.empty());
    human.pending = second.pending = false;
    human.phase = second.phase = false;
    generate();
    assert(boss.loot.items.empty());
    human.phase = second.phase = true;
    human.allowed = second.allowed = false;
    generate();
    assert(boss.loot.items.empty());
    human.allowed = second.allowed = true;
    human.spells.insert(17481);
    second.inventory.insert(13335);
    generate();
    assert(boss.loot.items.empty());
    assert(CharacterDatabase.history[1].count(13335) && CharacterDatabase.history[2].count(13335));
    human.spells.clear(); second.inventory.clear();
    human.CustomData.Erase(HistoryKey); second.CustomData.Erase(HistoryKey);
    generate();
    assert(boss.loot.items.empty()); // Persisted ownership survives destruction and restart.
    CollectiblesPlayer playerScript;
    playerScript.OnPlayerDeleteFromDB(std::make_shared<Transaction>(), human.GetGUID().GetCounter());
    human.CustomData.Erase(HistoryKey);
    generate();
    assert(boss.loot.items.size() == 1 && can(boss.loot.items[0], human));
    assert(!can(boss.loot.items[0], second));
    enabled = false;
    assert(!can(boss.loot.items[0], bot)); // Reload cannot expose existing restricted items.
    Item received{13335};
    playerScript.OnPlayerLootItem(&human, &received, 1, {100});
    assert(CharacterDatabase.history[1].count(13335)); // Tracking continues while disabled.
    enabled = true;
    clear();
    Generate(&boss.loot, LootTemplates_Reference, &human, false, 1);
    Generate(&boss.loot, LootTemplates_Creature, &human, true, 1);
    Generate(&boss.loot, LootTemplates_Creature, &human, false, 2);
    assert(boss.loot.items.empty());

    Item traded{900};
    playerScript.OnPlayerAfterMoveItemToInventory(&human, &traded, true);
    assert(CharacterDatabase.history[1].count(900));
    trackedItems.insert(901);
    Item equipped{901};
    playerScript.OnPlayerEquip(&human, &equipped, 0, 0, true);
    assert(CharacterDatabase.history[1].count(901));
    CharacterDatabase.owned[1].insert(777);
    trackedItems.insert(777);
    ImportOwnership(&human);
    assert(CharacterDatabase.history[1].count(777));
    CharacterDatabase.failWrite = true;
    trackedItems.insert(888);
    Record(&human, 888);
    assert(!healthy && errors);
    CharacterDatabase.failWrite = false;
    healthy = true;
    CharacterDatabase.fail = true;
    second.CustomData.Erase(HistoryKey);
    assert(HasAcquired(&second, 999));
    assert(!healthy);
    CharacterDatabase.fail = false;
    healthy = true;

    // Validate direct and referenced source paths against the actual row shape.
    Entry direct{1, 13335, 100, 10, 1, 0, 10, false, false};
    WorldDatabase.queued = {
        Rows({{0, 10, 13335, 0, 1, 0, 1, 0, 1, 1}}),
        Rows({{0, 1, 0, 1, 0, 1, 1}})
    };
    assert(ValidatePath(direct));
    Entry referenced{2, 13335, 100, 10, 1, 0, 20, true, false};
    WorldDatabase.queued = {
        Rows({{0, 10, 1, 20, 100, 0, 1, 0, 1, 1},
              {1, 20, 13335, 0, 1, 0, 1, 0, 1, 1}}),
        Rows({{20, 100, 0, 1, 0, 1, 1}}), Rows({{0}}),
        Rows({{0, 1, 0, 1, 0, 1, 1}})
    };
    assert(ValidatePath(referenced));
    WorldDatabase.queued = {
        Rows({{0, 10, 13335, 0, 1, 0, 1, 0, 1, 1}}),
        Rows({{0, 2, 0, 1, 0, 1, 1}})
    };
    assert(!ValidatePath(direct)); // Changed original chance invalidates stale catalogue.

    // The normal entry is retained by Creature; difficulty-specific template is authoritative.
    CharacterDatabase.history.clear();
    human.CustomData.Erase(HistoryKey);
    second.CustomData.Erase(HistoryKey);
    boss.entry = 999;
    clear();
    generate();
    assert(boss.loot.items.size() == 1);
    clear();
    for (unsigned i = 0; i < MAX_NR_LOOT_ITEMS; ++i)
    {
        LootStoreItem source(900 + i, 0, 100, false, 1, 0, 1, 1);
        boss.loot.items.emplace_back(source);
    }
    int beforeErrors = errors;
    generate();
    assert(boss.loot.items.size() == MAX_NR_LOOT_ITEMS && errors > beforeErrors);
    boss.loot.items.pop_back();
    LootStoreItem questSource(999, 0, 100, true, 1, 0, 1, 1);
    boss.loot.quest_items.emplace_back(questSource);
    beforeErrors = errors;
    generate();
    assert(boss.loot.items.size() == MAX_NR_LOOT_ITEMS - 1 && errors > beforeErrors);
    boss.loot.quest_items.clear();
    clear();
    human.human = second.human = false;
    generate();
    assert(boss.loot.items.empty()); // An all-bot raid receives no guarantees.
    human.selfbot = true;
    generate();
    assert(boss.loot.items.size() == 1 && can(boss.loot.items[0], human));
    for (uint8 category = 0; category < categories.size(); ++category)
    {
        clear();
        catalogue[100][0].category = category;
        categories[category] = false;
        generate();
        assert(boss.loot.items.empty());
        categories[category] = true;
        generate();
        assert(boss.loot.items.size() == 1 && boss.loot.items[0].count == 1);
        categories[category] = Defaults[category];
    }
    catalogue[100][0].category = 0;
    clear();
    LootTemplates_Creature.leaf.readable = false;
    generate();
    assert(boss.loot.items.empty());
    LootTemplates_Creature.leaf.readable = true;
    Condition condition{10, 13335};
    LootTemplates_Creature.leaf.conditions = {&condition};
    generate();
    assert(boss.loot.items.size() == 1 && boss.loot.items[0].conditions[0] == &condition);
    assert(boss.loot.items[0].follow_loot_rules);
}
