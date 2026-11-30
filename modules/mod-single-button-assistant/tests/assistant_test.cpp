#include "../src/SingleButtonAssistant.cpp"

#include <algorithm>
#include <cassert>
#include <filesystem>
#include <fstream>
#include <functional>
#include <stdexcept>

namespace
{
    bool Throws(std::function<void()> const& action)
    {
        try
        {
            action();
        }
        catch (std::exception const&)
        {
            return true;
        }
        return false;
    }

    char const* CONDITIONAL_CONFIG = R"json({
        "schemaVersion":1,
        "classId":2,
        "specialisationIndex":2,
        "profiles":[
          {
            "id":"glyph-playstyle",
            "name":"Glyph playstyle",
            "activationConditions":{"operator":"AND","rules":[
              {"type":"glyphEquipped","glyphId":900001},
              {"operator":"OR","rules":[
                {"type":"healthPercent","subject":"currentTarget","operator":"<=","value":50},
                {"type":"auraPresent","subject":"self","spellId":59578}
              ]}
            ]},
            "rotations":{"singleTarget":[
              {"id":"conditional-judgement","spellId":53408,"target":"currentTarget"}
            ],"cleave":[],"aoe":[]}
          },
          {
            "id":"fallback",
            "name":"Fallback",
            "fallback":true,
            "rotations":{"singleTarget":[
              {"id":"fallback-strike","spellId":35395,"target":"currentTarget"}
            ],"cleave":[],"aoe":[]}
          }
        ]
    })json";
}

int main(int argc, char** argv)
{
    assert(argc == 2);
    assert(BygdokSBA::GetConditionMetadata().size() == 43);
    std::string rotationDirectory = argv[1];
    configMgr.rotationDirectory = rotationDirectory;
    AddSC_SingleButtonAssistant();
    assert(!std::filesystem::exists(rotationDirectory + "/catalog/references.json"));
    assert(!std::filesystem::exists(rotationDirectory + "/catalog/spells.json"));
    assert(!std::filesystem::exists(rotationDirectory + "/catalog/conditions.json"));
    BygdokSBA::Condition meleeCondition = BygdokSBA::ParseCondition(
        BygdokSBA::JsonParser(
            R"json({"type":"targetInMeleeRange","operator":"true"})json").Parse(), "condition");
    assert(meleeCondition.subject == "currentTarget");
    assert(Throws([&]()
    {
        BygdokSBA::ParseCondition(BygdokSBA::JsonParser(
            R"json({"type":"targetInMeleeRange","subject":"self","operator":"true"})json").Parse(), "condition");
    }));

    BygdokSBA::RotationConfiguration config = BygdokSBA::LoadRotationConfiguration(
        rotationDirectory + "/defaults/class-2/spec-2.json", CLASS_PALADIN, 2);
    assert(config.profiles.size() == 1);
    assert(config.profiles.front().fallback);
    for (uint32 classId : {1u, 2u, 3u, 4u, 5u, 6u, 7u, 8u, 9u, 11u})
        for (uint32 specialisation = 0; specialisation < 3; ++specialisation)
        {
            std::string path = rotationDirectory + "/defaults/class-" + std::to_string(classId) +
                "/spec-" + std::to_string(specialisation) + ".json";
            BygdokSBA::RotationConfiguration starter =
                BygdokSBA::LoadRotationConfiguration(path, classId, specialisation);
            assert(starter.profiles.size() == 1);
            assert(starter.profiles.front().fallback);
        }

    Player player;
    player.guid = {1};
    player.talentTreePoints = {3, 5, 10};
    player.known = {24275, 24274, 24239, 27180, 48805, 48806, 53385, 35395, 53408, 879};
    spellMgr.nextRanks = {{24275, 24274}, {24274, 24239}, {24239, 27180}, {27180, 48805}, {48805, 48806}};
    BygdokSBA::AbilityEntry rankChoice;
    rankChoice.spellId = 48806;
    player.known.erase(48806);
    assert(BygdokSBA::ResolveSpellRank(&player, rankChoice) == 48805);
    player.known.erase(24275);
    assert(BygdokSBA::ResolveSpellRank(&player, rankChoice) == 48805);
    player.known.insert(24275);
    player.known.insert(48806);
    BygdokSBA::RotationConfiguration explicitRankInChain = BygdokSBA::ParseRotationConfiguration(
        R"json({"schemaVersion":1,"classId":2,"specialisationIndex":2,"profiles":[{"id":"ranked","name":"Ranked","fallback":true,"rotations":{"singleTarget":[{"id":"ranked-spell","spellId":24275,"rankSelection":"explicit","explicitRank":48806}],"cleave":[],"aoe":[]}}]})json",
        CLASS_PALADIN, 2);
    BygdokSBA::ValidateSpellReferences(explicitRankInChain);
    BygdokSBA::RotationConfiguration explicitRankOutOfChain = BygdokSBA::ParseRotationConfiguration(
        R"json({"schemaVersion":1,"classId":2,"specialisationIndex":2,"profiles":[{"id":"ranked","name":"Ranked","fallback":true,"rotations":{"singleTarget":[{"id":"ranked-spell","spellId":35395,"rankSelection":"explicit","explicitRank":48806}],"cleave":[],"aoe":[]}}]})json",
        CLASS_PALADIN, 2);
    assert(Throws([&] { BygdokSBA::ValidateSpellReferences(explicitRankOutOfChain); }));
    Unit enemy;
    enemy.guid = {2};
    enemy.health = 20;
    auto comboCondition = BygdokSBA::ParseCondition(
        BygdokSBA::JsonParser(R"json({"type":"comboPoints","operator":">=","value":3})json").Parse(), "combo");
    player.comboPoints = 2;
    assert(!BygdokSBA::EvaluateCondition(comboCondition, &player, &enemy));
    player.comboPoints = 3;
    assert(BygdokSBA::EvaluateCondition(comboCondition, &player, &enemy));
    assert(BygdokSBA::ConditionObservedValue(comboCondition, &player, &enemy, 1) == "3");
    assert(Throws([&] { BygdokSBA::ParseCondition(
        BygdokSBA::JsonParser(R"json({"type":"comboPoints","operator":">=","value":6})json").Parse(), "combo"); }));

    BygdokSBA::RotationConfiguration emptyOrActivation = BygdokSBA::ParseRotationConfiguration(
        R"json({"schemaVersion":1,"classId":2,"specialisationIndex":2,"profiles":[{"id":"fallback","name":"Fallback","fallback":true,"activationConditions":{"operator":"OR","rules":[]},"rotations":{"singleTarget":[{"id":"judgement","spellId":53408}],"cleave":[],"aoe":[]}}]})json",
        CLASS_PALADIN, 2);
    assert(BygdokSBA::EvaluateRotation(&player, &enemy, emptyOrActivation).spellId == 53408);

    BygdokSBA::RotationConfiguration scenarioConfig = BygdokSBA::ParseRotationConfiguration(
        R"json({"schemaVersion":1,"classId":2,"specialisationIndex":2,"profiles":[{"id":"fallback","name":"Fallback","fallback":true,"rotations":{"singleTarget":[{"id":"single","spellId":53408}],"cleave":[{"id":"cleave","spellId":35395}],"aoe":[{"id":"aoe","spellId":53385}]}}]})json",
        CLASS_PALADIN, 2);
    assert(BygdokSBA::EvaluateRotation(&player, &enemy, scenarioConfig, 1).spellId == 53408);
    assert(BygdokSBA::EvaluateRotation(&player, &enemy, scenarioConfig, 2).spellId == 35395);
    assert(BygdokSBA::EvaluateRotation(&player, &enemy, scenarioConfig, 3).spellId == 53385);
    BygdokSBA::RotationTrace firstMatchTrace;
    BygdokSBA::RotationConfiguration overlappingProfiles = BygdokSBA::ParseRotationConfiguration(
        R"json({"schemaVersion":1,"classId":2,"specialisationIndex":2,"profiles":[{"id":"first-match","name":"First match","activationConditions":{"operator":"AND","rules":[{"type":"inCombat","operator":"true"}]},"rotations":{"singleTarget":[{"id":"first-spell","spellId":53408}],"cleave":[],"aoe":[]}},{"id":"second-match","name":"Second match","activationConditions":{"operator":"AND","rules":[{"type":"inCombat","operator":"true"}]},"rotations":{"singleTarget":[{"id":"second-spell","spellId":35395}],"cleave":[],"aoe":[]}},{"id":"fallback","name":"Fallback","fallback":true,"rotations":{"singleTarget":[{"id":"fallback-spell","spellId":53385}],"cleave":[],"aoe":[]}}]})json",
        CLASS_PALADIN, 2);
    player.inCombat = true;
    assert(BygdokSBA::EvaluateRotation(&player, &enemy, overlappingProfiles, 1, &firstMatchTrace).spellId == 53408);
    assert(firstMatchTrace.selectedProfile == "first-match");
    assert(firstMatchTrace.profiles[1].result == "notEvaluatedAfterSelection");
    player.inCombat = false;
    BygdokSBA::RotationConfiguration enemyConditionConfig = BygdokSBA::ParseRotationConfiguration(
        R"json({"schemaVersion":1,"classId":2,"specialisationIndex":2,"profiles":[{"id":"multi","name":"Multi","activationConditions":{"operator":"AND","rules":[{"type":"enemyCount","operator":">=","value":2}]},"rotations":{"singleTarget":[{"id":"multi-spell","spellId":35395}],"cleave":[{"id":"multi-cleave-spell","spellId":35395}],"aoe":[]}},{"id":"fallback","name":"Fallback","fallback":true,"rotations":{"singleTarget":[{"id":"single-spell","spellId":53408}],"cleave":[],"aoe":[]}}]})json",
        CLASS_PALADIN, 2);
    assert(BygdokSBA::EvaluateRotation(&player, &enemy, enemyConditionConfig, 1).spellId == 53408);
    assert(BygdokSBA::EvaluateRotation(&player, &enemy, enemyConditionConfig, 2).spellId == 35395);
    BygdokSBA::RotationTrace trace;
    BygdokSBA::SpellChoice tracedChoice =
        BygdokSBA::EvaluateRotation(&player, &enemy, enemyConditionConfig, 2, &trace);
    assert(tracedChoice.spellId == 35395);
    assert(trace.scenario == "cleave");
    assert(trace.characterName == player.GetName());
    assert(trace.revision == enemyConditionConfig.revision);
    assert(trace.health == player.GetHealth());
    assert(trace.power == player.GetPower(player.getPowerType()));
    assert(trace.selectedProfile == "multi");
    assert(trace.selectedAbility == "multi-cleave-spell");
    assert(!trace.profiles.empty() && trace.profiles.front().matched);
    assert(!trace.profiles.front().conditions.empty());
    assert(trace.profiles.front().conditions.front().expression == "self >= 2");
    assert(trace.profiles.front().conditions.front().observed == "2");
    assert(!trace.abilities.empty() && trace.abilities.front().result == "selected");
    Unit engagedEnemy;
    engagedEnemy.guid = {3};
    engagedEnemy.distance = 5;
    engagedEnemy.inCombatWithAnyone = true;
    Unit crowdControlledEnemy;
    crowdControlledEnemy.guid = {4};
    crowdControlledEnemy.distance = 3;
    crowdControlledEnemy.unitState = UNIT_STATE_CONFUSED;
    player.nearby = {&enemy, &engagedEnemy, &crowdControlledEnemy};
    assert(CountNearbyEnemies(&player, &enemy) == 2);
    Unit engagedEnemyTwo;
    engagedEnemyTwo.guid = {5};
    engagedEnemyTwo.distance = 6;
    engagedEnemyTwo.inCombatWithAnyone = true;
    Unit engagedEnemyThree;
    engagedEnemyThree.guid = {6};
    engagedEnemyThree.distance = 7;
    engagedEnemyThree.inCombatWithAnyone = true;
    Unit engagedEnemyFour;
    engagedEnemyFour.guid = {7};
    engagedEnemyFour.distance = 8;
    engagedEnemyFour.inCombatWithAnyone = true;
    player.nearby = {&enemy, &engagedEnemy, &crowdControlledEnemy, &engagedEnemyTwo,
        &engagedEnemyThree, &engagedEnemyFour};
    uint32 actualEnemyCount = CountNearbyEnemies(&player, &enemy);
    assert(actualEnemyCount == 5);
    BygdokSBA::RotationConfiguration enemyThresholdConfig = BygdokSBA::ParseRotationConfiguration(
        R"json({"schemaVersion":1,"classId":2,"specialisationIndex":2,"profiles":[{"id":"five-enemies","name":"Five enemies","activationConditions":{"operator":"AND","rules":[{"type":"enemyCount","operator":">=","value":5}]},"rotations":{"singleTarget":[],"cleave":[],"aoe":[{"id":"five-spell","spellId":35395}]}},{"id":"two-enemies","name":"Two enemies","activationConditions":{"operator":"AND","rules":[{"type":"enemyCount","operator":"==","value":2}]},"rotations":{"singleTarget":[],"cleave":[{"id":"two-spell","spellId":53408}],"aoe":[]}},{"id":"fewer-than-four","name":"Fewer than four","activationConditions":{"operator":"AND","rules":[{"type":"enemyCount","operator":"<","value":4}]},"rotations":{"singleTarget":[],"cleave":[],"aoe":[{"id":"under-four-spell","spellId":24275}]}},{"id":"fallback","name":"Fallback","fallback":true,"rotations":{"singleTarget":[],"cleave":[],"aoe":[]}}]})json",
        CLASS_PALADIN, 2);
    BygdokSBA::RotationTrace enemyCountTrace;
    assert(BygdokSBA::EvaluateRotation(&player, &enemy, enemyThresholdConfig, actualEnemyCount, &enemyCountTrace).spellId == 35395);
    assert(enemyCountTrace.enemyCount == 5 && enemyCountTrace.scenario == "aoe");
    assert(BygdokSBA::EvaluateRotation(&player, &enemy, enemyThresholdConfig, 2).spellId == 53408);
    assert(BygdokSBA::EvaluateRotation(&player, &enemy, enemyThresholdConfig, 3).spellId == 48806);
    player.nearby = {&enemy};
    configMgr.enemyDetectionRange = 4;
    assert(CountNearbyEnemies(&player, &enemy) == 1);
    configMgr.enemyDetectionRange = 10;
    engagedEnemy.inCombatWithAnyone = false;
    assert(CountNearbyEnemies(&player, &enemy) == 1);
    player.nearby.clear();
    BygdokSBA::RotationConfiguration characterStateConfig = BygdokSBA::ParseRotationConfiguration(
        R"json({"schemaVersion":1,"classId":2,"specialisationIndex":2,"profiles":[{"id":"combat","name":"Combat","activationConditions":{"operator":"AND","rules":[{"type":"inCombat","subject":"self","operator":"true"},{"type":"petPresent","operator":"false"},                {"type":"health","subject":"self","operator":">=","value":1},{"type":"maxHealth","subject":"currentTarget","operator":">=","value":100},{"type":"resourcePercent","subject":"self","operator":">=","value":60},{"type":"resource","subject":"self","operator":">=","value":60},{"type":"maxResource","subject":"currentTarget","operator":">=","value":100},{"type":"classId","operator":"==","value":2},{"type":"specialisationIndex","operator":"==","value":2},{"type":"shapeshiftForm","operator":"==","value":3}]},"rotations":{"singleTarget":[{"id":"combat-spell","spellId":35395}],"cleave":[],"aoe":[]}},{"id":"fallback","name":"Fallback","fallback":true,"rotations":{"singleTarget":[{"id":"fallback-spell","spellId":53408}],"cleave":[],"aoe":[]}}]})json",
        CLASS_PALADIN, 2);
    player.inCombat = true;
    player.mana = 60;
    player.shapeshiftForm = 3;
    BygdokSBA::Condition missingHealthCondition = BygdokSBA::ParseCondition(BygdokSBA::JsonParser(
        R"json({"type":"missingHealth","subject":"currentTarget","operator":">=","value":80})json").Parse(), "missingHealth");
    BygdokSBA::Condition missingResourceCondition = BygdokSBA::ParseCondition(BygdokSBA::JsonParser(
        R"json({"type":"missingResource","subject":"self","operator":"==","value":40})json").Parse(), "missingResource");
    BygdokSBA::Condition targetExistsCondition = BygdokSBA::ParseCondition(BygdokSBA::JsonParser(
        R"json({"type":"targetExists","operator":"true"})json").Parse(), "targetExists");
    BygdokSBA::Condition targetValidCondition = BygdokSBA::ParseCondition(BygdokSBA::JsonParser(
        R"json({"type":"targetValid","operator":"true"})json").Parse(), "targetValid");
    BygdokSBA::Condition petAliveCondition = BygdokSBA::ParseCondition(BygdokSBA::JsonParser(
        R"json({"type":"petAlive","operator":"true"})json").Parse(), "petAlive");
    assert(Throws([] {
        BygdokSBA::ParseCondition(BygdokSBA::JsonParser(
            R"json({"type":"petAlive","subject":"self","operator":"true"})json").Parse(), "petAlive");
    }));
    enemy.health = 20;
    assert(BygdokSBA::EvaluateCondition(missingHealthCondition, &player, &enemy));
    assert(BygdokSBA::EvaluateCondition(missingResourceCondition, &player, &enemy));
    assert(BygdokSBA::EvaluateCondition(targetExistsCondition, &player, &enemy));
    assert(BygdokSBA::EvaluateCondition(targetValidCondition, &player, &enemy));
    assert(!BygdokSBA::EvaluateCondition(targetExistsCondition, &player, nullptr));
    assert(!BygdokSBA::EvaluateCondition(targetValidCondition, &player, nullptr));
    enemy.attackable = false;
    assert(BygdokSBA::EvaluateCondition(targetExistsCondition, &player, &enemy));
    assert(!BygdokSBA::EvaluateCondition(targetValidCondition, &player, &enemy));
    enemy.attackable = true;
    Unit pet;
    player.pet = &pet;
    assert(BygdokSBA::EvaluateCondition(petAliveCondition, &player, &enemy));
    pet.alive = false;
    assert(!BygdokSBA::EvaluateCondition(petAliveCondition, &player, &enemy));
    BygdokSBA::Condition petHealthCondition = BygdokSBA::ParseCondition(BygdokSBA::JsonParser(
        R"json({"type":"healthPercent","subject":"pet","operator":"<=","value":50})json").Parse(), "petHealth");
    pet.health = 40;
    assert(BygdokSBA::EvaluateCondition(petHealthCondition, &player, &enemy));
    player.pet = nullptr;
    auto const& characterConditions = characterStateConfig.profiles.front().activation.children;
    assert(BygdokSBA::EvaluateCondition(characterConditions[3], &player, &enemy));
    assert(BygdokSBA::EvaluateCondition(characterConditions[4], &player, &enemy));
    assert(BygdokSBA::EvaluateCondition(characterConditions[6], &player, &enemy));
    assert(BygdokSBA::EvaluateCondition(characterStateConfig.profiles.front().activation, &player, &enemy));
    assert(BygdokSBA::EvaluateRotation(&player, &enemy, characterStateConfig).spellId == 35395);
    player.shapeshiftForm = 0;
    assert(BygdokSBA::EvaluateRotation(&player, &enemy, characterStateConfig).spellId == 53408);
    player.shapeshiftForm = 3;
    player.inCombat = false;
    assert(BygdokSBA::EvaluateRotation(&player, &enemy, characterStateConfig).spellId == 53408);
    player.inCombat = true;
    player.mana = 50;
    assert(BygdokSBA::EvaluateRotation(&player, &enemy, characterStateConfig).spellId == 53408);
    player.mana = 100;
    BygdokSBA::RotationConfiguration auraAndCooldownConfig = BygdokSBA::ParseRotationConfiguration(
        R"json({"schemaVersion":1,"classId":2,"specialisationIndex":2,"profiles":[{"id":"conditions","name":"Conditions","activationConditions":{"operator":"AND","rules":[{"type":"auraStacks","subject":"currentTarget","spellId":900001,"operator":">=","value":3},{"type":"auraCharges","subject":"currentTarget","spellId":900001,"operator":">=","value":2},{"type":"auraRemaining","subject":"currentTarget","spellId":900001,"operator":">","value":20000},{"type":"cooldownRemaining","spellId":53408,"operator":">=","value":5000},{"type":"isCasting","subject":"currentTarget","operator":"true"},{"type":"isChanneling","subject":"currentTarget","operator":"true"},{"type":"isHostile","subject":"currentTarget","operator":"true"},{"type":"targetInFront","subject":"currentTarget","operator":"true"},{"type":"targetBehind","subject":"currentTarget","operator":"false"},{"type":"isMoving","subject":"currentTarget","operator":"true"},{"type":"targetCreatureType","subject":"currentTarget","operator":"==","value":1},{"type":"targetDistance","subject":"currentTarget","operator":"<=","value":10},{"type":"targetInMeleeRange","subject":"currentTarget","operator":"true"}]},"rotations":{"singleTarget":[{"id":"condition-spell","spellId":35395}],"cleave":[],"aoe":[]}},{"id":"fallback","name":"Fallback","fallback":true,"rotations":{"singleTarget":[{"id":"fallback-spell","spellId":53408}],"cleave":[],"aoe":[]}}]})json",
        CLASS_PALADIN, 2);
    enemy.activeAuras[900001] = Aura{3, 2, 30000};
    enemy.casting = true;
    enemy.channeling = true;
    enemy.hostile = true;
    player.facingTarget = false;
    assert(BygdokSBA::EvaluateRotation(&player, &enemy, auraAndCooldownConfig).spellId == 53408);
    player.facingTarget = true;
    enemy.behindTarget = true;
    assert(BygdokSBA::EvaluateRotation(&player, &enemy, auraAndCooldownConfig).spellId == 53408);
    enemy.behindTarget = false;
    enemy.moving = true;
    enemy.distance = 5;
    player.inMelee = true;
    player.cooldownDelay[53408] = 5500;
    assert(BygdokSBA::EvaluateRotation(&player, &enemy, auraAndCooldownConfig).spellId == 35395);
    enemy.activeAuras[900001].stacks = 2;
    assert(BygdokSBA::EvaluateRotation(&player, &enemy, auraAndCooldownConfig).spellId == 53408);
    enemy.activeAuras[900001].stacks = 3;
    enemy.activeAuras[900001].charges = 1;
    assert(BygdokSBA::EvaluateRotation(&player, &enemy, auraAndCooldownConfig).spellId == 53408);
    enemy.activeAuras[900001].charges = 2;
    player.cooldownDelay[53408] = 1000;
    assert(BygdokSBA::EvaluateRotation(&player, &enemy, auraAndCooldownConfig).spellId == 53408);
    player.cooldownDelay[53408] = 5500;
    enemy.casting = false;
    assert(BygdokSBA::EvaluateRotation(&player, &enemy, auraAndCooldownConfig).spellId == 53408);
    enemy.casting = true;
    enemy.channeling = false;
    assert(BygdokSBA::EvaluateRotation(&player, &enemy, auraAndCooldownConfig).spellId == 53408);
    enemy.channeling = true;
    enemy.casting = false;
    assert(BygdokSBA::EvaluateRotation(&player, &enemy, auraAndCooldownConfig).spellId == 53408);
    enemy.casting = true;
    enemy.hostile = false;
    assert(BygdokSBA::EvaluateRotation(&player, &enemy, auraAndCooldownConfig).spellId == 53408);
    enemy.hostile = true;
    enemy.moving = false;
    assert(BygdokSBA::EvaluateRotation(&player, &enemy, auraAndCooldownConfig).spellId == 53408);
    enemy.moving = true;
    enemy.creatureType = 2;
    assert(BygdokSBA::EvaluateRotation(&player, &enemy, auraAndCooldownConfig).spellId == 53408);
    enemy.creatureType = 1;
    player.inMelee = false;
    assert(BygdokSBA::EvaluateRotation(&player, &enemy, auraAndCooldownConfig).spellId == 53408);
    player.inMelee = true;
    enemy.distance = 15;
    assert(BygdokSBA::EvaluateRotation(&player, &enemy, auraAndCooldownConfig).spellId == 53408);
    enemy.distance = 5;
    assert(!Throws([] {
        BygdokSBA::ParseRotationConfiguration(
            R"json({"schemaVersion":1,"classId":2,"specialisationIndex":2,"profiles":[{"id":"multi","name":"Multi","activationConditions":{"operator":"AND","rules":[{"type":"enemyCount","operator":">=","value":5}]},"rotations":{"singleTarget":[],"cleave":[],"aoe":[]}},{"id":"fallback","name":"Fallback","fallback":true,"rotations":{"singleTarget":[],"cleave":[],"aoe":[]}}]})json",
            CLASS_PALADIN, 2);
    }));

    BygdokSBA::RotationConfiguration itemConditionConfig = BygdokSBA::ParseRotationConfiguration(
        R"json({"schemaVersion":1,"classId":2,"specialisationIndex":2,"profiles":[{"id":"equipped","name":"Equipped","activationConditions":{"operator":"AND","rules":[{"type":"itemEquipped","itemId":70001,"operator":"present"},{"type":"weaponSubclass","operator":"==","value":7}]},"rotations":{"singleTarget":[{"id":"equipped-spell","spellId":35395}],"cleave":[],"aoe":[]}},{"id":"fallback","name":"Fallback","fallback":true,"rotations":{"singleTarget":[{"id":"fallback-spell","spellId":53408}],"cleave":[],"aoe":[]}}]})json",
        CLASS_PALADIN, 2);
    objectMgr.itemTemplates.emplace(70001, ItemTemplate{70001, ITEM_CLASS_WEAPON, 7});
    BygdokSBA::ValidateSpellReferences(itemConditionConfig);
    BygdokSBA::RotationConfiguration unknownItemConfig = BygdokSBA::ParseRotationConfiguration(
        R"json({"schemaVersion":1,"classId":2,"specialisationIndex":2,"profiles":[{"id":"equipped","name":"Equipped","activationConditions":{"operator":"AND","rules":[{"type":"itemEquipped","itemId":70002,"operator":"present"}]},"rotations":{"singleTarget":[{"id":"equipped-spell","spellId":35395}],"cleave":[],"aoe":[]}},{"id":"fallback","name":"Fallback","fallback":true,"rotations":{"singleTarget":[{"id":"fallback-spell","spellId":53408}],"cleave":[],"aoe":[]}}]})json",
        CLASS_PALADIN, 2);
    assert(Throws([&] { BygdokSBA::ValidateSpellReferences(unknownItemConfig); }));
    assert(BygdokSBA::EvaluateRotation(&player, &enemy, itemConditionConfig).spellId == 53408);
    player.equipment.emplace(EQUIPMENT_SLOT_MAINHAND, Item{70001, ITEM_CLASS_WEAPON, 7});
    assert(BygdokSBA::EvaluateRotation(&player, &enemy, itemConditionConfig).spellId == 35395);
    player.equipment.insert_or_assign(
        EQUIPMENT_SLOT_MAINHAND, Item{70001, ITEM_CLASS_WEAPON, 8});
    assert(BygdokSBA::EvaluateRotation(&player, &enemy, itemConditionConfig).spellId == 53408);
    player.equipment.clear();

    BygdokSBA::RotationConfiguration glyphConditionConfig = BygdokSBA::ParseRotationConfiguration(
        R"json({"schemaVersion":1,"classId":2,"specialisationIndex":2,"profiles":[{"id":"glyph","name":"Glyph","activationConditions":{"operator":"AND","rules":[{"type":"glyphEquipped","glyphId":81005}]},"rotations":{"singleTarget":[{"id":"glyph-spell","spellId":35395}],"cleave":[],"aoe":[]}},{"id":"fallback","name":"Fallback","fallback":true,"rotations":{"singleTarget":[{"id":"fallback-spell","spellId":53408}],"cleave":[],"aoe":[]}}]})json",
        CLASS_PALADIN, 2);
    sGlyphPropertiesStore.entries.emplace(81005, GlyphPropertiesEntry{81005, 81003});
    BygdokSBA::ValidateSpellReferences(glyphConditionConfig);
    BygdokSBA::RotationConfiguration unknownGlyphConfig = BygdokSBA::ParseRotationConfiguration(
        R"json({"schemaVersion":1,"classId":2,"specialisationIndex":2,"profiles":[{"id":"glyph","name":"Glyph","activationConditions":{"operator":"AND","rules":[{"type":"glyphEquipped","glyphId":81006}]},"rotations":{"singleTarget":[{"id":"glyph-spell","spellId":35395}],"cleave":[],"aoe":[]}},{"id":"fallback","name":"Fallback","fallback":true,"rotations":{"singleTarget":[{"id":"fallback-spell","spellId":53408}],"cleave":[],"aoe":[]}}]})json",
        CLASS_PALADIN, 2);
    assert(Throws([&] { BygdokSBA::ValidateSpellReferences(unknownGlyphConfig); }));

    BygdokSBA::RotationConfiguration itemSetConditionConfig = BygdokSBA::ParseRotationConfiguration(
        R"json({"schemaVersion":1,"classId":2,"specialisationIndex":2,"profiles":[{"id":"set-bonus","name":"Set bonus","activationConditions":{"operator":"AND","rules":[{"type":"itemSetBonus","itemSetId":70010,"operator":"present"}]},"rotations":{"singleTarget":[{"id":"set-spell","spellId":35395}],"cleave":[],"aoe":[]}},{"id":"fallback","name":"Fallback","fallback":true,"rotations":{"singleTarget":[{"id":"fallback-spell","spellId":53408}],"cleave":[],"aoe":[]}}]})json",
        CLASS_PALADIN, 2);
    sItemSetStore.entries.emplace(70010, ItemSetEntry{70010});
    BygdokSBA::ValidateSpellReferences(itemSetConditionConfig);
    assert(BygdokSBA::EvaluateRotation(&player, &enemy, itemSetConditionConfig).spellId == 53408);
    SpellInfo activeSetBonusSpell;
    ItemSetEffect activeSetEffect;
    activeSetEffect.setid = 70010;
    activeSetEffect.item_count = 2;
    activeSetEffect.spells[0] = &activeSetBonusSpell;
    player.ItemSetEff.push_back(&activeSetEffect);
    assert(BygdokSBA::EvaluateRotation(&player, &enemy, itemSetConditionConfig).spellId == 35395);
    activeSetEffect.spells[0] = nullptr;
    assert(BygdokSBA::EvaluateRotation(&player, &enemy, itemSetConditionConfig).spellId == 53408);
    player.ItemSetEff.clear();
    BygdokSBA::RotationConfiguration unknownItemSetConfig = BygdokSBA::ParseRotationConfiguration(
        R"json({"schemaVersion":1,"classId":2,"specialisationIndex":2,"profiles":[{"id":"set-bonus","name":"Set bonus","activationConditions":{"operator":"AND","rules":[{"type":"itemSetBonus","itemSetId":70011,"operator":"present"}]},"rotations":{"singleTarget":[{"id":"set-spell","spellId":35395}],"cleave":[],"aoe":[]}},{"id":"fallback","name":"Fallback","fallback":true,"rotations":{"singleTarget":[{"id":"fallback-spell","spellId":53408}],"cleave":[],"aoe":[]}}]})json",
        CLASS_PALADIN, 2);
    assert(Throws([&] { BygdokSBA::ValidateSpellReferences(unknownItemSetConfig); }));

    BygdokSBA::RotationConfiguration talentRankConfig = BygdokSBA::ParseRotationConfiguration(
        R"json({"schemaVersion":1,"classId":2,"specialisationIndex":2,"profiles":[{"id":"talent-rank","name":"Talent rank","activationConditions":{"operator":"AND","rules":[{"type":"talentRank","talentId":70020,"operator":">=","value":2}]},"rotations":{"singleTarget":[{"id":"talented-spell","spellId":35395}],"cleave":[],"aoe":[]}},{"id":"fallback","name":"Fallback","fallback":true,"rotations":{"singleTarget":[{"id":"fallback-spell","spellId":53408}],"cleave":[],"aoe":[]}}]})json",
        CLASS_PALADIN, 2);
    sTalentStore.entries.emplace(70020, TalentEntry{70020, {8001, 8002, 0, 0, 0}});
    BygdokSBA::ValidateSpellReferences(talentRankConfig);
    assert(BygdokSBA::EvaluateRotation(&player, &enemy, talentRankConfig).spellId == 53408);
    player.knownTalents.emplace(0, 8001);
    player.activeSpec = 0;
    assert(BygdokSBA::EvaluateRotation(&player, &enemy, talentRankConfig).spellId == 53408);
    player.knownTalents.emplace(0, 8002);
    assert(BygdokSBA::EvaluateRotation(&player, &enemy, talentRankConfig).spellId == 35395);
    player.activeSpec = 1;
    assert(BygdokSBA::EvaluateRotation(&player, &enemy, talentRankConfig).spellId == 53408);
    player.activeSpec = 0;
    player.knownTalents.clear();
    BygdokSBA::RotationConfiguration unknownTalentConfig = BygdokSBA::ParseRotationConfiguration(
        R"json({"schemaVersion":1,"classId":2,"specialisationIndex":2,"profiles":[{"id":"talent-rank","name":"Talent rank","activationConditions":{"operator":"AND","rules":[{"type":"talentRank","talentId":70021,"operator":">=","value":1}]},"rotations":{"singleTarget":[{"id":"talented-spell","spellId":35395}],"cleave":[],"aoe":[]}},{"id":"fallback","name":"Fallback","fallback":true,"rotations":{"singleTarget":[{"id":"fallback-spell","spellId":53408}],"cleave":[],"aoe":[]}}]})json",
        CLASS_PALADIN, 2);
    assert(Throws([&] { BygdokSBA::ValidateSpellReferences(unknownTalentConfig); }));

    BygdokSBA::SpellChoice choice = BygdokSBA::EvaluateRotation(&player, &enemy, config);
    assert(choice.spellId == 48806 && choice.target == &enemy);
    player.globalCooldown = true;
    choice = BygdokSBA::EvaluateRotation(&player, &enemy, config);
    assert(choice.spellId == 48806 && choice.target == &enemy);
    assert(player.CastSpell(choice.target, choice.spellId, TRIGGERED_SILENT_NORMAL_CAST) ==
        SPELL_FAILED_NOT_READY);
    player.strictCastCheckResult = SPELL_FAILED_BAD_TARGETS;
    choice = BygdokSBA::EvaluateRotation(&player, &enemy, config);
    assert(choice.spellId == 48806);
    player.strictCastCheckResult = SPELL_CAST_OK;
    choice = BygdokSBA::EvaluateRotation(&player, &enemy, config);
    assert(choice.spellId == 48806 && choice.target == &enemy);
    player.globalCooldown = false;
    player.strictCastCheckResult = SPELL_FAILED_BAD_TARGETS;
    choice = BygdokSBA::EvaluateRotation(&player, &enemy, config);
    assert(choice.spellId == 48806);
    player.strictCastCheckResult = SPELL_CAST_OK;

    enemy.health = 100;
    player.cooldown.insert(53385);
    choice = BygdokSBA::EvaluateRotation(&player, &enemy, config);
    assert(choice.spellId == 35395 && choice.target == &enemy);
    assert(BygdokSBA::EvaluateRotation(&player, &enemy, config, 1, nullptr, true).spellId == 35395);
    player.cooldown.insert(35395);
    choice = BygdokSBA::EvaluateRotation(&player, &enemy, config);
    assert(choice.spellId == 53408);
    player.cooldown.insert(53408);
    player.cooldownDelay[53385] = 1200;
    choice = BygdokSBA::EvaluateRotation(&player, &enemy, config);
    assert(!choice);
    BygdokSBA::RotationTrace cooldownTrace;
    choice = BygdokSBA::EvaluateRotation(&player, &enemy, config, 1, &cooldownTrace, true);
    assert(choice.spellId == 53385);
    assert(cooldownTrace.selectedAbility == "divine-storm");
    assert(std::find_if(cooldownTrace.abilities.begin(), cooldownTrace.abilities.end(),
        [](BygdokSBA::AbilityTrace const& ability) {
            return ability.result == "previewOnCooldown" && ability.cooldownRemainingMs == 1200;
        }) !=
        cooldownTrace.abilities.end());
    player.strictCastCheckResult = SPELL_FAILED_NO_POWER;
    assert(BygdokSBA::EvaluateRotation(&player, &enemy, config, 1, nullptr, true).spellId == 53385);
    player.strictCastCheckResult = SPELL_CAST_OK;

    player.cooldown.clear();
    player.cooldownDelay.clear();
    player.castCheckResult = SPELL_FAILED_NO_POWER;
    BygdokSBA::RotationTrace failedEligibilityTrace;
    choice = BygdokSBA::EvaluateRotation(&player, &enemy, config, 1, &failedEligibilityTrace, true);
    assert(choice.spellId == 53385);
    assert(std::find_if(failedEligibilityTrace.abilities.begin(), failedEligibilityTrace.abilities.end(),
        [](BygdokSBA::AbilityTrace const& ability) { return ability.result == "insufficientResources"; }) !=
        failedEligibilityTrace.abilities.end());
    assert(failedEligibilityTrace.selectedAbility == "divine-storm");
    player.castCheckResult = SPELL_FAILED_OUT_OF_RANGE;
    BygdokSBA::RotationTrace rangeTrace;
    choice = BygdokSBA::EvaluateRotation(&player, &enemy, config, 1, &rangeTrace, true);
    assert(choice.spellId == 53385 && choice.target == &enemy);
    assert(rangeTrace.selectedAbility == "divine-storm" && rangeTrace.abilities[1].result == "outOfRange");
    assert(BygdokSBA::EvaluateRotation(&player, &enemy, config).spellId == 53385);
    assert(BygdokSBA::SpellCastFailureResult(SPELL_FAILED_OUT_OF_RANGE) == "outOfRange");
    assert(BygdokSBA::SpellCastFailureResult(SPELL_FAILED_LINE_OF_SIGHT) == "lineOfSight");
    assert(BygdokSBA::SpellCastFailureResult(SPELL_FAILED_NOT_READY) == "onCooldown");
    player.castCheckResult = SPELL_CAST_OK;
    BygdokSBA::RotationConfiguration noTargetConfig = BygdokSBA::ParseRotationConfiguration(
        R"json({"schemaVersion":1,"classId":2,"specialisationIndex":2,"profiles":[{"id":"fallback","name":"Fallback","fallback":true,"rotations":{"singleTarget":[{"id":"execute","spellId":24275,"conditions":{"operator":"AND","rules":[{"type":"healthPercent","subject":"currentTarget","operator":"<=","value":20}]}},{"id":"unlearned","spellId":53385},{"id":"judgement","spellId":53408},{"id":"strike","spellId":35395}],"cleave":[],"aoe":[]}}]})json",
        CLASS_PALADIN, 2);
    player.known = {53408, 35395};
    BygdokSBA::RotationTrace noTargetTrace;
    choice = BygdokSBA::EvaluateRotation(&player, nullptr, noTargetConfig, 0, &noTargetTrace, true);
    assert(choice.spellId == 53408 && choice.target == nullptr);
    assert(noTargetTrace.selectedAbility == "judgement");
    assert(noTargetTrace.abilities[0].result == "conditionNotMet");
    assert(noTargetTrace.abilities[1].result == "notLearned");
    assert(noTargetTrace.abilities[2].result == "previewNoTarget");
    assert(!BygdokSBA::EvaluateRotation(&player, nullptr, noTargetConfig, 0));
    player.cooldown.insert(53408);
    assert(BygdokSBA::EvaluateRotation(&player, nullptr, noTargetConfig, 0, nullptr, true).spellId == 35395);
    player.cooldown.insert(35395);
    BygdokSBA::RotationTrace noTargetCooldownTrace;
    assert(BygdokSBA::EvaluateRotation(&player, nullptr, noTargetConfig, 0, &noTargetCooldownTrace, true).spellId == 53408);
    assert(noTargetCooldownTrace.abilities[2].result == "previewNoTargetOnCooldown");
    player.cooldown.clear();
    player.known = {53408, 35395};
    BygdokSBA::RotationConfiguration conditional = BygdokSBA::ParseRotationConfiguration(
        CONDITIONAL_CONFIG, CLASS_PALADIN, 2);
    choice = BygdokSBA::EvaluateRotation(&player, &enemy, conditional);
    assert(choice.spellId == 35395);
    player.glyphs[0] = 900001;
    enemy.health = 50;
    choice = BygdokSBA::EvaluateRotation(&player, &enemy, conditional);
    assert(choice.spellId == 53408);
    enemy.health = 100;
    player.artOfWar = true;
    choice = BygdokSBA::EvaluateRotation(&player, &enemy, conditional);
    assert(choice.spellId == 53408);

    player.glyphs[0] = 0;
    player.playerClass = 1;
    assert(!BygdokSBA::EvaluateRotation(&player, &enemy, conditional));

    assert(Throws([] {
        BygdokSBA::ParseRotationConfiguration("{\"schemaVersion\":2}", CLASS_PALADIN, 2);
    }));
    assert(Throws([] {
        BygdokSBA::ParseRotationConfiguration(
            R"json({"schemaVersion":1,"classId":2,"specialisationIndex":2,"profiles":[]})json",
            CLASS_PALADIN, 2);
    }));
    assert(Throws([] {
        BygdokSBA::ParseRotationConfiguration(
            R"json({"schemaVersion":1,"classId":2,"specialisationIndex":2,"profiles":[{"id":"x","name":"x","fallback":true,"activationConditions":{"operator":"AND","rules":[{"type":"futureCondition"}]},"rotations":{"singleTarget":[],"cleave":[],"aoe":[]}}]})json",
            CLASS_PALADIN, 2);
    }));

    player.playerClass = CLASS_PALADIN;
    player.talentTreePoints = {0, 0, 10};
    player.known = {53408};
    player.cooldown.clear();
    SingleButtonAssistantScript script;
    player.selected = nullptr;
    std::string noTargetWatch = "BygdokSBA\tWATCH";
    script.OnPlayerCanUseChat(&player, CHAT_MSG_WHISPER, LANG_ADDON, noTargetWatch, &player);
    assert(player.session.packets[0] == "BygdokSBA\tSPELL:53408");
    assert(player.session.packets[1] == "BygdokSBA\tCASTTARGET:currentTarget");
    player.castSpell = 0;
    player.attemptedSpell = 0;
    std::string noTargetPress = "BygdokSBA\tPRESS";
    script.OnPlayerCanUseChat(&player, CHAT_MSG_WHISPER, LANG_ADDON, noTargetPress, &player);
    assert(player.attemptedSpell == 0 && player.castSpell == 0 && player.selected == nullptr);
    script.OnPlayerLogout(&player);
    player.session.packets.clear();
    player.selected = &enemy;
    std::string watch = "BygdokSBA\tWATCH";
    std::string press = "BygdokSBA\tPRESS";
    player.castCheckResult = SPELL_FAILED_OUT_OF_RANGE;
    script.OnPlayerCanUseChat(&player, CHAT_MSG_WHISPER, LANG_ADDON, watch, &player);
    assert(player.session.packets[0] == "BygdokSBA\tSPELL:53408");
    assert(player.session.packets[1] == "BygdokSBA\tCASTTARGET:currentTarget");
    player.attemptedSpell = 0;
    player.castSpell = 0;
    fakeTime = 300;
    script.OnPlayerAfterUpdate(&player, 250);
    script.OnPlayerCanUseChat(&player, CHAT_MSG_WHISPER, LANG_ADDON, press, &player);
    assert(player.attemptedSpell == 53408 && player.castSpell == 0 && player.selected == &enemy);
    player.castCheckResult = SPELL_CAST_OK;
    fakeTime = 600;
    script.OnPlayerCanUseChat(&player, CHAT_MSG_WHISPER, LANG_ADDON, press, &player);
    assert(player.castSpell == 53408);
    player.castSpell = 0;
    std::filesystem::create_directories(rotationDirectory + "/debug/requests/class-2");
    {
        std::ofstream request(rotationDirectory + "/debug/requests/class-2/spec-2.request");
        request << "test-debug-request\n";
    }
    BygdokSBA::EvaluatePlayerRotation(&player, &enemy);
    assert(std::filesystem::exists(rotationDirectory + "/debug/requests/class-2/spec-2.request"));
    BygdokSBA::RotationEvaluation debugEvaluation = BygdokSBA::EvaluatePlayerRotation(&player, &enemy, true);
    assert(debugEvaluation.configured);
    assert(!std::filesystem::exists(rotationDirectory + "/debug/requests/class-2/spec-2.request"));
    std::ifstream debugFile(rotationDirectory + "/debug/reports/class-2/spec-2.json");
    std::ostringstream debugContents;
    debugContents << debugFile.rdbuf();
    BygdokSBA::JsonValue debugReport = BygdokSBA::JsonParser(debugContents.str()).Parse();
    assert(debugReport.object.at("requestId").string == "test-debug-request");
    assert(debugReport.object.at("characterName").string == player.GetName());
    assert(debugReport.object.at("health").number == player.GetHealth());
    assert(debugReport.object.at("power").number == player.GetPower(player.getPowerType()));
    assert(debugReport.object.count("revision") == 1);
    assert(debugReport.object.at("scenario").string == "singleTarget");
    assert(debugReport.object.at("abilities").array.size() > 0);
    assert(debugReport.object.at("abilities").array.front().object.count("cooldownRemainingMs") == 1);
    assert(debugContents.str().find("\"expression\":\"currentTarget <= 20\"") != std::string::npos);
    assert(debugContents.str().find("\"observed\":\"100\"") != std::string::npos);
    std::ifstream applied(rotationDirectory + "/status/class-2/spec-2.json");
    std::string status((std::istreambuf_iterator<char>(applied)), std::istreambuf_iterator<char>());
    assert(status.find("\"status\":\"applied\"") != std::string::npos);
    fakeTime = 1000;
    script.OnPlayerCanUseChat(&player, CHAT_MSG_WHISPER, LANG_ADDON, press, &player);
    assert(player.castSpell == 53408 && player.castTarget == &enemy);
    assert(player.selected == &enemy);
    player.castSpell = 0;
    player.globalCooldown = true;
    fakeTime = 1300;
    assert(BygdokSBA::EvaluatePlayerRotation(&player, &enemy).choice.spellId == 53408);
    script.OnPlayerCanUseChat(&player, CHAT_MSG_WHISPER, LANG_ADDON, press, &player);
    assert(player.castSpell == 0);
    player.globalCooldown = false;

    std::string customPath = rotationDirectory + "/custom/class-2/spec-2.json";
    std::filesystem::create_directories(rotationDirectory + "/custom/class-2");
    {
        std::ofstream invalid(customPath);
        invalid << R"json({"revision":"bad-revision","schemaVersion":1,"classId":2,"specialisationIndex":2,"profiles":[{"id":"bad","name":"Bad","activationConditions":{"operator":"AND","rules":[{"type":"futureCondition"}]},"rotations":{"singleTarget":[],"cleave":[],"aoe":[]}},{"id":"fallback","name":"Fallback","fallback":true,"rotations":{"singleTarget":[],"cleave":[],"aoe":[]}}]})json";
    }
    fakeTime = 2000;
    script.OnPlayerAfterUpdate(&player, 250);
    std::ifstream rejected(rotationDirectory + "/status/class-2/spec-2.json");
    status.assign(std::istreambuf_iterator<char>(rejected), std::istreambuf_iterator<char>());
    assert(status.find("\"revision\":\"bad-revision\"") != std::string::npos);
    assert(status.find("\"status\":\"rejected\"") != std::string::npos);
    assert(SelectRotationSpell(&player, &enemy).spellId == 53408);
    player.known.insert(35395);
    std::string pendingPath = rotationDirectory + "/pending/class-2/spec-2.json";
    std::filesystem::create_directories(rotationDirectory + "/pending/class-2");
    {
        std::ofstream pending(pendingPath);
        pending << R"json({"revision":"pending-revision","schemaVersion":1,"classId":2,"specialisationIndex":2,"profiles":[{"id":"pending","name":"Pending","fallback":true,"rotations":{"singleTarget":[{"id":"pending-strike","spellId":35395}],"cleave":[],"aoe":[]}}]})json";
    }
    fakeTime = 4000;
    assert(ProcessPendingRotation(2, 2));
    assert(!std::filesystem::exists(pendingPath));
    assert(!std::filesystem::exists(pendingPath + ".processing"));
    assert(SelectRotationSpell(&player, &enemy).spellId == 35395);
    std::ifstream accepted(rotationDirectory + "/status/class-2/spec-2.json");
    status.assign(std::istreambuf_iterator<char>(accepted), std::istreambuf_iterator<char>());
    assert(status.find("\"revision\":\"pending-revision\"") != std::string::npos);
    assert(status.find("\"status\":\"applied\"") != std::string::npos);
    std::ifstream active(rotationDirectory + "/custom/class-2/spec-2.json");
    std::string activeContents((std::istreambuf_iterator<char>(active)), std::istreambuf_iterator<char>());
    assert(activeContents.find("\"revision\":\"pending-revision\"") != std::string::npos);

    {
        std::ofstream pending(pendingPath);
        pending << R"json({"revision":"rejected-pending-revision","schemaVersion":1,"classId":2,"specialisationIndex":2,"profiles":[{"id":"bad","name":"Bad","activationConditions":{"operator":"AND","rules":[{"type":"futureCondition"}]},"rotations":{"singleTarget":[],"cleave":[],"aoe":[]}},{"id":"fallback","name":"Fallback","fallback":true,"rotations":{"singleTarget":[],"cleave":[],"aoe":[]}}]})json";
    }
    fakeTime = 5000;
    assert(!ProcessPendingRotation(2, 2));
    assert(SelectRotationSpell(&player, &enemy).spellId == 35395);
    std::ifstream rejectedPending(rotationDirectory + "/status/class-2/spec-2.json");
    status.assign(std::istreambuf_iterator<char>(rejectedPending), std::istreambuf_iterator<char>());
    assert(status.find("\"revision\":\"rejected-pending-revision\"") != std::string::npos);
    assert(status.find("\"status\":\"rejected\"") != std::string::npos);
    std::ifstream retained(rotationDirectory + "/custom/class-2/spec-2.json");
    activeContents.assign(std::istreambuf_iterator<char>(retained), std::istreambuf_iterator<char>());
    assert(activeContents.find("\"revision\":\"pending-revision\"") != std::string::npos);
    player.cooldown.insert(53408);
    player.cooldown.insert(35395);
    fakeTime = 6000;
    size_t beforeCooldownWatch = player.session.packets.size();
    script.OnPlayerCanUseChat(&player, CHAT_MSG_WHISPER, LANG_ADDON, watch, &player);
    assert(std::find(player.session.packets.begin() + beforeCooldownWatch, player.session.packets.end(),
        "BygdokSBA\tSPELL:35395") != player.session.packets.end());
    player.castSpell = 0;
    player.attemptedSpell = 0;
    script.OnPlayerCanUseChat(&player, CHAT_MSG_WHISPER, LANG_ADDON, press, &player);
    assert(player.attemptedSpell == 0 && player.castSpell == 0);
    script.OnPlayerLogout(&player);

    std::string offlinePendingPath = rotationDirectory + "/pending/class-8/spec-1.json";
    std::filesystem::create_directories(rotationDirectory + "/pending/class-8");
    {
        std::ofstream pending(offlinePendingPath);
        pending << R"json({"revision":"offline-class-revision","schemaVersion":1,"classId":8,"specialisationIndex":1,"profiles":[{"id":"offline","name":"Offline class","fallback":true,"rotations":{"singleTarget":[{"id":"offline-spell","spellId":35395}],"cleave":[],"aoe":[]}}]})json";
    }
    SingleButtonAssistantWorldScript pendingProcessor;
    pendingProcessor.OnUpdate(999);
    assert(std::filesystem::exists(offlinePendingPath));
    pendingProcessor.OnUpdate(1);
    assert(!std::filesystem::exists(offlinePendingPath));
    assert(configurations.at("8/1").config->profiles.front().id == "offline");
    std::ifstream offlineApplied(rotationDirectory + "/status/class-8/spec-1.json");
    std::string offlineStatus((std::istreambuf_iterator<char>(offlineApplied)), std::istreambuf_iterator<char>());
    assert(offlineStatus.find("\"revision\":\"offline-class-revision\"") != std::string::npos);
    assert(offlineStatus.find("\"status\":\"applied\"") != std::string::npos);

    std::string restoreRequest = rotationDirectory + "/pending/class-8/spec-1.json.restore";
    {
        std::ofstream request(restoreRequest);
        request << "restore-class-revision\n";
    }
    pendingProcessor.OnUpdate(1000);
    assert(!std::filesystem::exists(rotationDirectory + "/custom/class-8/spec-1.json"));
    assert(!std::filesystem::exists(restoreRequest));
    assert(configurations.at("8/1").config->profiles.front().id != "offline");
    std::ifstream restored(rotationDirectory + "/status/class-8/spec-1.json");
    offlineStatus.assign(std::istreambuf_iterator<char>(restored), std::istreambuf_iterator<char>());
    assert(offlineStatus.find("\"revision\":\"restore-class-revision\"") != std::string::npos);
    assert(offlineStatus.find("\"status\":\"applied\"") != std::string::npos);

    player.playerClass = 8;
    player.known = {35395};
    player.cooldown.clear();
    player.selected = &enemy;
    std::string mageDefaultPath = rotationDirectory + "/defaults/class-8/spec-2.json";
    {
        std::ofstream mageDefault(mageDefaultPath);
        mageDefault << R"json({"schemaVersion":1,"classId":8,"specialisationIndex":2,"profiles":[{"id":"mage-test","name":"Mage test","fallback":true,"rotations":{"singleTarget":[{"id":"mage-spell","spellId":35395}],"cleave":[],"aoe":[]}}]})json";
    }
    InvalidateRotationConfigurations();
    fakeTime = 7000;
    script.OnPlayerCanUseChat(&player, CHAT_MSG_WHISPER, LANG_ADDON, watch, &player);
    assert(std::find(player.session.packets.begin(), player.session.packets.end(), "BygdokSBA\tSPELL:35395") !=
        player.session.packets.end());
    script.OnPlayerCanUseChat(&player, CHAT_MSG_WHISPER, LANG_ADDON, press, &player);
    assert(player.castSpell == 35395 && player.castTarget == &enemy);
    script.OnPlayerLogout(&player);

    Unit friendlyTarget;
    friendlyTarget.hostile = false;
    friendlyTarget.attackable = false;
    friendlyTarget.name = "friendly";
    player.playerClass = CLASS_PALADIN;
    player.talentTreePoints = {0, 0, 10};
    player.known = {53408};
    player.cooldown.clear();
    player.validTarget = true;
    player.selected = &friendlyTarget;
    {
        std::ofstream custom(rotationDirectory + "/custom/class-2/spec-2.json");
        custom << R"json({"schemaVersion":1,"classId":2,"specialisationIndex":2,"profiles":[{"id":"target-exists","name":"Target exists","fallback":true,"rotations":{"singleTarget":[{"id":"self-spell","spellId":53408,"target":"self","conditions":{"operator":"AND","rules":[{"type":"targetExists","operator":"true"}]}}],"cleave":[],"aoe":[]}}]})json";
    }
    InvalidateRotationConfigurations();
    size_t packetCountBeforeWatch = player.session.packets.size();
    script.OnPlayerCanUseChat(&player, CHAT_MSG_WHISPER, LANG_ADDON, watch, &player);
    assert(std::find(player.session.packets.begin() + packetCountBeforeWatch, player.session.packets.end(),
                     "BygdokSBA\tCASTTARGET:self") != player.session.packets.end());
    assert(std::find(player.session.packets.begin() + packetCountBeforeWatch, player.session.packets.end(), "BygdokSBA\tTARGET:") !=
        player.session.packets.end());
    player.attemptedSpell = 0;
    fakeTime = 7000;
    script.OnPlayerCanUseChat(&player, CHAT_MSG_WHISPER, LANG_ADDON, press, &player);
    assert(player.attemptedSpell == 0 && player.selected == &friendlyTarget);
    script.OnPlayerLogout(&player);

    ItemTemplate referenceItem;
    referenceItem.Name1 = "SBA \"Catalog\"\nTest Item";
    objectMgr.itemTemplates.emplace(81001, referenceItem);
    ItemSetEntry referenceSet;
    referenceSet.name[0] = "SBA Catalog Test Set";
    sItemSetStore.entries.emplace(81002, referenceSet);
    SpellInfo referenceSpell;
    referenceSpell.Id = 81003;
    referenceSpell.SpellFamilyName = 10;
    referenceSpell.SpellName[0] = "SBA Catalog Test Spell";
    spellMgr.spells.emplace(81003, referenceSpell);
    sTalentStore.entries.emplace(81004, TalentEntry{81004, {81003, 0, 0, 0, 0}});
    sGlyphPropertiesStore.entries.emplace(81005, GlyphPropertiesEntry{81005, 81003});
    SingleButtonAssistantWorldScript worldScript;
    assert(std::find(worldScript.registeredHooks.begin(), worldScript.registeredHooks.end(),
        WORLDHOOK_ON_STARTUP) != worldScript.registeredHooks.end());
    worldScript.OnStartup();
    std::ifstream spells(rotationDirectory + "/catalog/spells.json");
    std::string spellContents{std::istreambuf_iterator<char>(spells), std::istreambuf_iterator<char>()};
    assert(spellContents.find("\"spellId\":81003") != std::string::npos);
    assert(spellContents.find("\"rankChainId\":81003") != std::string::npos);
    assert(spellContents.find("\"spellFamilyId\":10") != std::string::npos);
    assert(spellContents.find("\"selectable\":true") != std::string::npos);
    std::ifstream references(rotationDirectory + "/catalog/references.json");
    std::string referenceContents{
        std::istreambuf_iterator<char>(references), std::istreambuf_iterator<char>()};
    assert(referenceContents.find("\"name\":\"SBA \\\"Catalog\\\"\\nTest Item\"") != std::string::npos);
    assert(referenceContents.find("\"name\":\"SBA Catalog Test Set\"") != std::string::npos);
    assert(referenceContents.find("\"name\":\"SBA Catalog Test Spell\"") != std::string::npos);
    assert(referenceContents.find("\"id\":81005,\"name\":\"SBA Catalog Test Spell\",\"spellId\":81003") != std::string::npos);

    BygdokSBA::RotationConfiguration historyConfig = BygdokSBA::ParseRotationConfiguration(
        R"json({"schemaVersion":1,"classId":8,"specialisationIndex":2,"profiles":[{"id":"history","name":"History","activationConditions":{"operator":"AND","rules":[{"type":"lastSuccessfulCast","spellId":81003,"operator":"present"},{"type":"timeSinceSuccessfulCast","spellId":81003,"operator":">=","value":0}]},"rotations":{"singleTarget":[{"id":"history-spell","spellId":35395}],"cleave":[],"aoe":[]}},{"id":"fallback","name":"Fallback","fallback":true,"rotations":{"singleTarget":[{"id":"fallback-spell","spellId":53408}],"cleave":[],"aoe":[]}}]})json",
        8, 2);
    BygdokSBA::ValidateSpellReferences(historyConfig);
    player.playerClass = 8;
    player.known.insert(35395);
    player.known.insert(53408);
    assert(BygdokSBA::EvaluateRotation(&player, &enemy, historyConfig).spellId == 53408);
    Spell successfulCast(&player, &referenceSpell, TRIGGERED_NONE);
    script.OnPlayerSpellCast(&player, &successfulCast, false);
    assert(BygdokSBA::EvaluateRotation(&player, &enemy, historyConfig).spellId == 53408);
    script.OnPlayerCanUseChat(&player, CHAT_MSG_WHISPER, LANG_ADDON, watch, &player);
    script.OnPlayerSpellCast(&player, &successfulCast, false);
    assert(BygdokSBA::EvaluateRotation(&player, &enemy, historyConfig).spellId == 35395);
    script.OnPlayerLogout(&player);
    assert(BygdokSBA::EvaluateRotation(&player, &enemy, historyConfig).spellId == 53408);
    BygdokSBA::Condition combatDuration = BygdokSBA::ParseCondition(BygdokSBA::JsonParser(
        R"json({"type":"combatDuration","operator":">=","value":0})json").Parse(), "combatDuration");
    assert(!BygdokSBA::EvaluateCondition(combatDuration, &player, &enemy));
    BygdokSBA::RecordCombatState(&player, true);
    assert(BygdokSBA::EvaluateCondition(combatDuration, &player, &enemy));
    BygdokSBA::RecordCombatState(&player, false);
    assert(!BygdokSBA::EvaluateCondition(combatDuration, &player, &enemy));
    for (uint32 spellId = 1; spellId <= BygdokSBA::MAX_ABILITY_HISTORY_SPELLS_PER_PLAYER + 1; ++spellId)
        BygdokSBA::RecordSuccessfulCast(&player, spellId);
    assert(!BygdokSBA::GetTimeSinceSuccessfulCast(&player, 1));
    assert(BygdokSBA::GetLastSuccessfulCast(&player) ==
        BygdokSBA::MAX_ABILITY_HISTORY_SPELLS_PER_PLAYER + 1);
}
