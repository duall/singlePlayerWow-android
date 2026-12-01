bool LootItem::AllowedForPlayer(Player const* player, ObjectGuid source) const
{
    CollectiblesEligibility eligibility;
    return player->allowed && eligibility.CanLootItem(player, *this, source);
}

struct Fixture
{
    Player source, alt, other;
    CollectiblesPlayer script;
    Fixture()
    {
        source.guid = {1};
        alt.guid = {2};
        other.guid = {3};
        other.session.account = 2;
        source.skills[762] = alt.skills[762] = other.skills[762] = 75;
        spellMgr.spells[100] = {SKILL_MOUNTS, 20, 20, true, {}};
        spellMgr.spells[101] = {SKILL_MOUNTS, 20, 20, true, {}};
        spellMgr.spells[200] = {SKILL_COMPANIONS, 0, 0, false, {{SPELL_EFFECT_SUMMON, 0, 1}}};
        spellMgr.spells[201] = {SKILL_COMPANIONS, 0, 0, false, {{SPELL_EFFECT_SUMMON, 0, 2}}};
        spellMgr.spells[202] = {0, 0, 0, false, {{SPELL_EFFECT_SUMMON, 0, 1}}};
        spellMgr.spells[203] = {0, 0, 0, true, {}};
        spellMgr.spells[500] = {0, 0, 0, false, {{SPELL_EFFECT_LEARN_SPELL, 501, 0}}};
        spellMgr.spells[501] = {0, 0, 0, false, {{SPELL_EFFECT_LEARN_SPELL, 100, 0}}};
        sSummonPropertiesStore.entries[1] = {SUMMON_TYPE_MINIPET};
        sSummonPropertiesStore.entries[2] = {1};
        ItemTemplate mount;
        mount.RequiredLevel = 20;
        mount.RequiredSkill = 762;
        mount.RequiredSkillRank = 75;
        mount.Spells[0] = {100, ITEM_SPELLTRIGGER_LEARN_SPELL_ID};
        objectMgr.items[13335] = mount;
        ItemTemplate wrapped = mount;
        wrapped.Spells[0] = {500, ITEM_SPELLTRIGGER_ON_USE};
        objectMgr.items[444] = wrapped;
        ItemTemplate pet;
        pet.Spells[0] = {200, ITEM_SPELLTRIGGER_LEARN_SPELL_ID};
        objectMgr.items[555] = pet;
        WorldDatabase.queued.push_back(Rows({{0, 0, 0, 0, 0, 0, 0}, {101, 762, 150, 40, 999, 0, 0}}));
        BygdokCollections::Configure();
        BygdokCollections::Initialize();
        assert(BygdokCollections::ready);
        learnCallback = [](Player* player, uint32 spell)
        {
            CollectiblesPlayer hook;
            hook.OnPlayerLearnSpell(player, spell);
        };
    }
    void native(Player& player, uint32 spell) { player.learnSpell(spell); }
    void login(Player& player) { script.OnPlayerLogin(&player); }
    void update(Player& player) { script.OnPlayerAfterUpdate(&player, 10000); }
};

void Classification()
{
    Fixture f;
    assert(BygdokCollections::collectionSpells.size() == 3);
    assert(BygdokCollections::itemSpells.at(444).count(100));
    f.native(f.source, 100);
    f.native(f.source, 200);
    f.native(f.source, 201); // Guardian, not a minipet.
    f.native(f.source, 202); // Non-collection summon.
    f.native(f.source, 203); // Temporary/vehicle mount aura, not a collection spell.
    assert(CharacterDatabase.accounts.size() == 2);
    f.login(f.alt);
    assert(f.alt.HasSpell(100) && f.alt.HasSpell(200));
    assert(!f.alt.HasSpell(201) && !f.alt.HasSpell(202) && !f.alt.HasSpell(203));
    f.login(f.other);
    assert(f.other.spells.empty());
}

void Migration()
{
    Fixture f;
    f.source.spells.insert(100);
    f.source.spellMap[100] = &f.source.permanent;
    f.source.spells.insert(200);
    f.source.spellMap[200] = &f.source.permanent;
    f.source.spellMap[101] = &f.source.temporary;
    f.login(f.source);
    assert(CharacterDatabase.accounts.size() == 2);
    f.login(f.alt); // Also covers first login of a newly created character.
    assert(f.alt.HasSpell(100) && f.alt.HasSpell(200));
    f.script.OnPlayerDeleteFromDB(std::make_shared<Transaction>(), 1);
    assert(CharacterDatabase.accounts.size() == 2);
    f.alt.CustomData.Erase(BygdokCollections::StateKey);
    f.alt.spells.clear();
    f.alt.spellMap.clear();
    BygdokCollections::Initialize(); // Restart: no in-memory account cache is authoritative.
    f.login(f.alt);
    assert(f.alt.HasSpell(100) && f.alt.HasSpell(200));
    assert(f.alt.learns == 4);
    f.login(f.alt);
    assert(f.alt.learns == 4 && CharacterDatabase.accounts.size() == 2);
}

void Eligibility()
{
    Fixture f;
    f.native(f.source, 100);
    f.alt.level = 19;
    f.login(f.alt);
    assert(!f.alt.HasSpell(100));
    f.alt.level = 80;
    f.alt.skills[762] = 74;
    f.update(f.alt);
    assert(!f.alt.HasSpell(100));
    f.alt.skills[762] = 75;
    f.alt.fit = false;
    f.update(f.alt);
    assert(!f.alt.HasSpell(100));
    f.alt.fit = true;
    for (auto& [item, proto] : objectMgr.items)
        if (item != 555)
        {
            proto.faction = 2;
            proto.classMask = 2;
            proto.raceMask = 2;
            proto.RequiredSkill = 202;
            proto.RequiredSkillRank = 300;
            proto.RequiredReputationFaction = 99;
            proto.RequiredReputationRank = 7;
        }
    f.update(f.alt);
    assert(!f.alt.HasSpell(100));
    f.alt.faction = 2;
    f.update(f.alt);
    assert(!f.alt.HasSpell(100));
    f.alt.classMask = 2;
    f.update(f.alt);
    assert(!f.alt.HasSpell(100));
    f.alt.raceMask = 2;
    f.update(f.alt);
    assert(!f.alt.HasSpell(100));
    f.alt.skills[202] = 300;
    f.update(f.alt);
    assert(!f.alt.HasSpell(100));
    f.alt.reputations[99] = 7;
    f.alt.useAllowed = false; // Existing module item-use veto.
    f.update(f.alt);
    assert(!f.alt.HasSpell(100));
    f.alt.useAllowed = true;
    spellMgr.required[100] = {{100, 999}};
    f.update(f.alt);
    assert(!f.alt.HasSpell(100));
    f.alt.spells.insert(999);
    f.alt.canLearn = false; // Existing OnPlayerCanLearnSpell veto.
    f.update(f.alt);
    assert(!f.alt.HasSpell(100));
    f.alt.canLearn = true;
    f.update(f.alt);
    assert(f.alt.HasSpell(100));

    f.native(f.source, 101);
    f.update(f.alt);
    assert(!f.alt.HasSpell(101));
    f.alt.skills[762] = 150;
    f.update(f.alt);
    assert(f.alt.HasSpell(101)); // Trainer-only class mount requirements.
}

void Toggles()
{
    Fixture f;
    BygdokCollections::mounts = false;
    f.native(f.source, 100);
    f.native(f.source, 200);
    f.login(f.alt);
    assert(!f.alt.HasSpell(100) && f.alt.HasSpell(200));
    assert(!BygdokCollections::OwnsItem(&f.alt, 13335));
    BygdokCollections::mounts = true;
    BygdokCollections::companions = false;
    enabled = false; // Account switches are independent of guarantee generation.
    f.update(f.alt);
    assert(f.alt.HasSpell(100) && BygdokCollections::OwnsItem(&f.alt, 13335));
    f.login(f.other);
    assert(f.other.spells.empty());
    f.update(f.alt);
    assert(f.alt.HasSpell(200)); // Disabling does not revoke already learned spells.
}

void Bots()
{
    Fixture f;
    f.source.session.headless = true; // Also excludes bots before their AI is attached.
    f.native(f.source, 100);
    assert(CharacterDatabase.accounts.empty());
    assert(CharacterDatabase.origins.at({1, 100}) == 1);
    f.login(f.source);
    f.source.spells.insert(200);
    f.source.spellMap[200] = &f.source.permanent;
    f.script.OnPlayerLogout(&f.source);
    assert(CharacterDatabase.origins.at({1, 200}) == 1);
    f.source.session.headless = false;
    f.login(f.source);
    assert(CharacterDatabase.accounts.empty());
    f.source.spells.erase(100);
    f.source.spellMap.erase(100);
    f.native(f.source, 100); // A later genuine human acquisition can contribute.
    assert(CharacterDatabase.accounts.size() == 1);
    f.alt.human = false;
    f.alt.selfbot = true;
    f.login(f.alt);
    assert(f.alt.HasSpell(100));
    sPlayerbotAIConfig.randomAccounts.insert(2);
    f.native(f.other, 200);
    assert(!CharacterDatabase.accounts.count({2, 200}));
}

void Progression()
{
    Fixture f;
    progression.enabled = true;
    f.source.stage = 13;
    f.native(f.source, 100);
    assert(CharacterDatabase.accounts.at({1, 100}).stage == 13);
    f.login(f.alt);
    assert(!f.alt.HasSpell(100));
    f.alt.stage = 13;
    f.update(f.alt);
    assert(f.alt.HasSpell(100));
    f.alt.stage = 0;
    f.login(f.alt);
    BygdokCollections::RecordItem(&f.alt, 13335);
    assert(CharacterDatabase.accounts.at({1, 100}).stage == 13);
    assert(CharacterDatabase.origins.at({2, 100}) == 2);
    f.other.session.account = 1;
    f.native(f.other, 100); // A native acquisition at a lower stage relaxes the floor.
    assert(CharacterDatabase.accounts.at({1, 100}).stage == 0);
    progression.realmWideProgression = true;
    progression.realmProgressionStage = 13;
    f.native(f.source, 200);
    assert(CharacterDatabase.accounts.at({1, 200}).stage == 13);
    f.update(f.alt);
    assert(f.alt.HasSpell(200)); // Realm progression, not the alt's stale character setting.
    progression.realmWideProgression = false;
    progression.excluded = true;
    f.native(f.source, 101);
    assert(CharacterDatabase.accounts.at({1, 101}).stage == 0);
}

void Guarantees()
{
    Fixture f;
    healthy = true;
    trackedItems = {13335, 900};
    learnedSpells = {{13335, {100}}};
    catalogue = {{100, {{1, 13335, 100, 10, 1, 0, 10, false, false}}}};
    categories[0] = true;
    Map map;
    Creature boss;
    boss.map = &map;
    map.creature = &boss;
    f.alt.map = &map;
    boss.recipient = &f.alt;
    Item item{13335};
    f.script.OnPlayerStoreNewItem(&f.source, &item, 1);
    assert(!CharacterDatabase.accounts.at({1, 100}).learned);
    assert(HasAcquired(&f.alt, 13335));
    f.login(f.alt);
    assert(!f.alt.HasSpell(100)); // Holding an unlearned item never teaches it.
    Generate(&boss.loot, LootTemplates_Creature, &f.alt, false, 1);
    assert(boss.loot.items.empty());
    f.native(f.source, 100);
    Generate(&boss.loot, LootTemplates_Creature, &f.alt, false, 1);
    assert(boss.loot.items.empty());
    BygdokCollections::mounts = false;
    assert(!HasAcquired(&f.alt, 13335));
    Generate(&boss.loot, LootTemplates_Creature, &f.alt, false, 1);
    assert(boss.loot.items.size() == 1);
    Record(&f.source, 900);
    assert(!HasAcquired(&f.alt, 900)); // Other categories remain character-specific.
    BygdokCollections::mounts = true;
    f.script.OnPlayerDeleteFromDB(std::make_shared<Transaction>(), 1);
    assert(BygdokCollections::OwnsItem(&f.alt, 13335));
}

void Synchronization()
{
    Fixture f;
    f.native(f.source, 100);
    f.script.OnPlayerAfterUpdate(&f.alt, 9999);
    assert(!f.alt.HasSpell(100));
    f.script.OnPlayerAfterUpdate(&f.alt, 1);
    assert(f.alt.HasSpell(100) && f.alt.learns == 1);
    assert(CharacterDatabase.accounts.size() == 1);
    assert(CharacterDatabase.origins.at({2, 100}) == 2);
    f.update(f.alt);
    f.login(f.alt);
    assert(f.alt.learns == 1); // Recursive callbacks and repeated synchronization are idempotent.
    f.source.spells.insert(200); // Some legitimate scripts call addSpell rather than learnSpell.
    f.source.spellMap[200] = &f.source.permanent;
    f.login(f.source);
    assert(CharacterDatabase.accounts.count({1, 200}));
    f.source.spells.insert(101);
    f.source.spellMap[101] = &f.source.permanent;
    f.script.OnPlayerLogout(&f.source);
    assert(CharacterDatabase.accounts.count({1, 101}));
}

void Failures()
{
    Fixture f;
    f.native(f.source, 100);
    CharacterDatabase.failWrite = true;
    f.login(f.alt);
    assert(!f.alt.HasSpell(100) && !BygdokCollections::ready && errors);
    CharacterDatabase.failWrite = false;
    BygdokCollections::Initialize();
    CharacterDatabase.fail = true;
    assert(BygdokCollections::OwnsItem(&f.alt, 13335));
    assert(!BygdokCollections::ready);
    assert(!BygdokCollections::GuaranteesAvailable());
    CharacterDatabase.fail = false;
    BygdokCollections::Initialize();
    CharacterDatabase.failWrite = true;
    f.native(f.source, 200);
    assert(!CharacterDatabase.accounts.count({1, 200}) && !BygdokCollections::ready);
}

int main(int argc, char** argv)
{
    assert(argc == 2);
    std::map<std::string, void(*)()> tests = {
        {"classification", Classification}, {"migration", Migration}, {"eligibility", Eligibility},
        {"toggles", Toggles}, {"bots", Bots}, {"progression", Progression}, {"guarantees", Guarantees},
        {"synchronization", Synchronization}, {"failures", Failures}
    };
    tests.at(argv[1])();
}
