#include "../src/GlyphBalance.cpp"
#include <cassert>

int main()
{
    Player player;
    Unit enemy;
    spell_battle_healer_crusader_strike strike;
    strike.caster = &player;
    strike.target = &enemy;
    assert(strike.Validate(nullptr));
    spell_divine_protector_divine_storm storm;
    storm.caster = &player;
    assert(storm.Validate(nullptr));
    glyphSpellMgr.available = false;
    assert(!strike.Validate(nullptr) && !storm.Validate(nullptr));
    glyphSpellMgr.available = true;

    for (uint32 seal : {20165u})
    {
        player.auras = {900001, seal};
        unsigned before = player.procCasts;
        strike.GenerateStack();
        assert(player.procCasts == before + 1 && player.lastProc == 59578);
        strike.target = nullptr;
        strike.GenerateStack();
        assert(player.procCasts == before + 1);
        strike.target = &enemy;
        SpellInfo info;
        DamageInfo damage{100, &info};
        ProcEventInfo event{&player, &enemy, &damage};
        spell_battle_healer_art_of_war_talent talent;
        for (uint32 id : {35395u, 56575u, 66003u})
        {
            info.Id = id;
            assert(!talent.CheckProc(event));
        }
        info.Id = 53385;
        assert(talent.CheckProc(event));
        player.auras.erase(900001);
        info.Id = 35395;
        assert(talent.CheckProc(event));
        strike.GenerateStack();
        assert(player.procCasts == before + 1);
        player.auras = {900001, seal, 53486};
        strike.GenerateStack();
        assert(player.lastProc == 53489);
        player.auras.insert(53488);
        strike.GenerateStack();
        assert(player.lastProc == 59578);
    }
    player.auras = {900001, 20166};
    unsigned before = player.procCasts;
    strike.GenerateStack();
    assert(player.procCasts == before);
    SpellInfo wisdomStrike;
    wisdomStrike.Id = 35395;
    DamageInfo wisdomDamage{100, &wisdomStrike};
    ProcEventInfo wisdomEvent{&player, &enemy, &wisdomDamage};
    spell_battle_healer_art_of_war_talent talent;
    assert(talent.CheckProc(wisdomEvent));
    player.auras = {900001, 21084};
    strike.GenerateStack();
    assert(player.procCasts == before);
    player.auras = {900001, 20165};
    player.alive = false;
    strike.GenerateStack();
    assert(player.procCasts == before);
    player.alive = true;

    bygdok_art_of_war_conditions conditions;
    Aura art;
    art.id = 59578;
    art.charges = 3;
    player.auraObjects[59578] = &art;
    Aura sealAura;
    sealAura.id = 20165;
    conditions.OnAuraApply(&player, &sealAura);
    assert(art.charges == 3 && art.recalculations == 1);
    player.auras.erase(20165);
    AuraApplication application{&sealAura};
    conditions.OnAuraRemove(&player, &application, 0);
    assert(art.charges == 1 && art.recalculations == 2);
    player.auras = {900001, 20166};
    art.charges = 3;
    sealAura.id = 900001;
    player.auras.erase(900001);
    conditions.OnAuraRemove(&player, &application, 0);
    assert(art.charges == 1);

    for (uint32 seal : {20154u, 21084u})
    {
        player.auras = {900005, seal};
        player.received = 0;
        player.maxHealth = 2905;
        storm.RestoreHealth();
        assert(player.received == 726 && player.healLogSpell == 900009);
        player.auras.erase(900005);
        storm.RestoreHealth();
        assert(player.received == 726);
    }
    player.auras = {900005, 20165};
    player.received = 0;
    storm.RestoreHealth();
    assert(player.received == 0);
    player.auras = {900005, 21084};
    player.healAbsorb = 100;
    player.effectiveLimit = 200;
    storm.RestoreHealth();
    assert(player.received == 200);
    player.alive = false;
    storm.RestoreHealth();
    assert(player.received == 200);
}
