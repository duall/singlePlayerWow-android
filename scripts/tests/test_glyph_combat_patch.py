import os
from pathlib import Path
import re
import shutil
import subprocess
import tempfile
import unittest


ROOT = Path(__file__).resolve().parents[2]
PATCH = ROOT / "patches" / "azerothcore-android" / "0021-divine-protector-combat.patch"


class GlyphCombatPatchTest(unittest.TestCase):
    def test_stance_patch_preserves_protector_reuse_detection(self):
        if not shutil.which("git"):
            self.skipTest("Git unavailable")
        protector = PATCH.read_text()
        stance = (ROOT / "patches/azerothcore-android/0029-battle-healer-light-stance.patch").read_text()

        def damage_hunk(text):
            return next(part for part in re.split(r"(?=^@@ )", text, flags=re.M)
                        if part.startswith("@@ ") and "void Unit::CalcAbsorbResist" in part)

        protector_hunk, stance_hunk = damage_hunk(protector), damage_hunk(stance)
        header = ("diff --git a/Unit.cpp b/Unit.cpp\n"
                  "--- a/Unit.cpp\n+++ b/Unit.cpp\n")
        baseline = ("void Unit::CalcAbsorbResist()\n{\n"
                    "    if (!victim || !victim->IsAlive() || !damage)\n"
                    "        return;\n\n" +
                    "\n".join(line[1:] for line in protector_hunk.splitlines()
                              if line.startswith(" ")) + "\n}\n")
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            subprocess.run(["git", "init", "-q", directory], check=True)
            source = root / "Unit.cpp"
            source.write_text(baseline)
            for name, hunk in (("protector.patch", protector_hunk), ("stance.patch", stance_hunk)):
                (root / name).write_text(header + hunk)
                subprocess.run(["git", "apply", "--ignore-space-change", name],
                               cwd=root, check=True)
            for name in ("protector.patch", "stance.patch"):
                subprocess.run(["git", "apply", "--reverse", "--check",
                                "--ignore-space-change", name], cwd=root, check=True)
            for name in ("stance.patch", "protector.patch"):
                subprocess.run(["git", "apply", "--reverse", "--ignore-space-change", name],
                               cwd=root, check=True)
            self.assertEqual(source.read_text(), baseline)

    def test_battle_healer_light_damage_and_healing_pipeline(self):
        text = (ROOT / "patches/azerothcore-android/0029-battle-healer-light-stance.patch").read_text()
        hunks = text.split("@@")
        damage = "\n".join(line[1:] for line in hunks[2].splitlines() if line.startswith("+"))
        healing = "\n".join(line[1:] for line in hunks[4].splitlines() if line.startswith("+"))
        helper = (ROOT / "patches/azerothcore-android/0028-battle-healer-art-of-war.patch").read_text()
        qualifier = re.search(r"\+    \[\[nodiscard\]\] bool HasBattleHealerArtOfWar.*?\+    }",
                              helper, re.S).group()
        qualifier = "\n".join(line[1:] for line in qualifier.splitlines())
        source = r"""
#include <algorithm>
#include <cassert>
#include <cstdint>
#include <limits>
using uint32=uint32_t; using uint64=uint64_t; using int32=int32_t;
struct Unit {
    bool player=true, glyph=false, light=false, wisdom=false;
    bool IsPlayer() const { return player; }
    bool HasAura(uint32 id) const {
        return id==900001 ? glyph : id==20165 ? light : id==20166 ? wisdom : false;
    }
""" + qualifier + r"""
};
struct DamageInfo {
    uint32 value;
    uint32 GetDamage() const { return value; }
    void ReduceDamage(uint32 amount) { value -= std::min(amount,value); }
};
struct HealInfo {
    Unit* healer; uint32 value;
    Unit* GetHealer() { return healer; }
    uint32 GetHeal() { return value; }
    void SetHeal(uint32 amount) { value=amount; }
};
uint32 Damage(Unit* attacker,uint32 amount,bool Splited=false) {
    DamageInfo dmgInfo{amount}; uint32 damage=amount;
""" + damage + r"""
    return dmgInfo.GetDamage();
}
uint32 Heal(Unit* source,uint32 amount,uint32 absorb=0) {
    HealInfo healInfo{source,amount};
""" + healing + r"""
    return healInfo.GetHeal()-std::min(absorb,healInfo.GetHeal());
}
int main() {
    Unit player;
    for(bool glyph : {false,true}) for(bool light : {false,true})
        for(bool wisdom : {false,true}) for(bool isPlayer : {false,true}) {
            player.glyph=glyph; player.light=light; player.wisdom=wisdom; player.player=isPlayer;
            bool active=glyph && light && isPlayer;
            assert(Damage(&player,1001)==(active ? 500u : 1001u));
            assert(Heal(&player,1001)==(active ? 1501u : 1001u));
            assert(Heal(&player,1001,100)==(active ? 1401u : 901u));
            assert(Damage(&player,500,true)==500); // Redirected damage was already adjusted.
        }
    player={true,true,true,false};
    assert(Damage(&player,0)==0 && Damage(&player,1)==0);
    assert(Damage(&player,std::numeric_limits<uint32>::max())==2147483647u);
    assert(Heal(&player,std::numeric_limits<uint32>::max())==2147483647u);
    assert(Heal(&player,0)==0 && Heal(&player,1)==1);
    assert(Heal(&player,100,1000)==0);
    uint32 dealt=Damage(&player,1001);
    assert(dealt==500 && Heal(&player,dealt/2)==375);
    assert(Damage(nullptr,1001)==1001 && Heal(nullptr,1001)==1001);
}
"""
        self.compile_and_run(source)

    def test_art_of_war_native_charge_lifecycle(self):
        configured = os.environ.get("BYGDOK_CORE_SOURCE")
        candidates = ([Path(configured)] if configured else
                      list((Path.home() / ".cache" / "bygdok-eternal").glob("*/*/azerothcore")))
        core = next((p for p in candidates if
                     (p / "src/server/game/Spells/Auras/SpellAuras.cpp").is_file() and
                     "battleHealerArtOfWar" in
                     (p / "src/server/game/Spells/Auras/SpellAuras.cpp").read_text()), None)
        if core is None:
            self.skipTest("Patched core source unavailable; set BYGDOK_CORE_SOURCE")
        aura_text = (core / "src/server/game/Spells/Auras/SpellAuras.cpp").read_text()
        player_text = (core / "src/server/game/Entities/Player/Player.cpp").read_text()

        def method(text, signature):
            start = text.index(signature)
            opening = text.index("{", start)
            depth, end = 1, opening + 1
            while depth:
                depth += (text[end] == "{") - (text[end] == "}")
                end += 1
            return text[start:end]

        patch = (ROOT / "patches/azerothcore-android/0028-battle-healer-art-of-war.patch").read_text()
        init = patch[patch.index("     m_maxDuration"):patch.index("@@ -848")]
        init = "\n".join(line[1:] for line in init.splitlines()
                         if line.startswith((" ", "+")) and not line.startswith("+++"))
        source = r"""
#include <algorithm>
#include <cassert>
#include <cstdint>
#include <list>
#include <set>
using uint32=uint32_t; using int32=int32_t; using uint8=uint8_t; using AuraRemoveMode=int;
enum { SPELLMOD_CHARGES, SPELL_ATTR1_AURA_UNIQUE, AURA_REMOVE_BY_EXPIRE, MAX_SPELLMOD=2 };
enum Powers { POWER_HEALTH };
struct Player; struct Aura;
struct Unit {
    bool glyph=true, seal=true, player=true;
    bool HasBattleHealerArtOfWar() const { return glyph && seal && player; }
    Player* GetSpellModOwner() { return nullptr; }
    int GetLevel() { return 80; }
    uint32 GetHealth() { return 1000; }
    uint32 GetPower(Powers) { return 1000; }
    void ModifyHealth(int) {}
    void ModifyPower(Powers,int) {}
};
struct SpellInfo {
    uint32 Id=59578, ProcCharges=1, StackAmount=0, SpellFamilyFlags=1;
    int ManaPerSecond=0, ManaPerSecondPerLevel=0, PowerType=0;
    bool HasAttribute(int) const { return false; }
};
struct SpellProcEntry { uint8 Charges=1; };
struct SpellMgr { SpellProcEntry const* GetSpellProcEntry(uint32) { return nullptr; } } mgr;
SpellMgr* sSpellMgr=&mgr;
struct SpellModifier { Aura* ownerAura; uint32 spellId; uint32 mask=1; };
struct Spell {
    using UsedSpellMods=std::set<Aura*>;
    UsedSpellMods m_appliedMods;
    SpellInfo info;
    SpellInfo* m_spellInfo=&info;
};
struct Player {
    using SpellModContainer=std::list<SpellModifier*>;
    SpellModContainer m_spellMods[MAX_SPELLMOD];
    void ApplySpellMod(uint32,int,uint32&) {}
    void RemoveSpellMods(Spell*);
    void RestoreSpellMods(Spell*,uint32 ownerAuraId=0,Aura* aura=nullptr);
};
struct Aura {
    SpellInfo info;
    SpellInfo* m_spellInfo=&info;
    Unit* caster=nullptr; Player* owner=nullptr;
    int32 m_duration=15000, m_maxDuration=15000, m_timeCla=0;
    uint8 m_procCharges=1, m_stackAmount=1;
    bool m_isUsingCharges=true, removed=false;
    void Init(Unit* caster);
    uint32 GetId() const { return info.Id; }
    Unit* GetCaster() { return caster; }
    SpellInfo const* GetSpellInfo() { return m_spellInfo; }
    int CalcMaxDuration(Unit*) { return 15000; }
    int GetMaxDuration() { return m_maxDuration; }
    uint8 GetCharges() { return m_procCharges; }
    uint8 GetStackAmount() { return m_stackAmount; }
    bool IsUsingCharges() { return m_isUsingCharges; }
    void SetNeedClientUpdateForTargets() {}
    void SetStackAmount(uint8 value) { m_stackAmount=value; }
    void RefreshSpellMods() {}
    void RefreshTimers(bool) { m_duration=m_maxDuration; }
    void SetDuration(int32 value) { m_duration=value; }
    void Remove(int=0) {
        removed=true;
        if(owner) for(auto& mods:owner->m_spellMods)
            mods.remove_if([&](SpellModifier* mod){return mod->ownerAura==this;});
    }
    bool DropCharge(int mode) { return ModCharges(-1,mode); }
    void SetCharges(uint8);
    uint8 CalcMaxCharges(Unit* caster=nullptr) const;
    bool ModCharges(int32,AuraRemoveMode);
    bool ModStackAmount(int32,AuraRemoveMode,bool periodicReset=false);
    void Update(uint32,Unit*);
};
"""
        source += "void Aura::Init(Unit* caster) {\n" + init + "\n}\n"
        for signature in ("void Aura::SetCharges(", "uint8 Aura::CalcMaxCharges(",
                          "bool Aura::ModCharges(", "bool Aura::ModStackAmount(",
                          "void Aura::Update("):
            source += method(aura_text, signature) + "\n"
        for signature in ("void Player::RemoveSpellMods(", "void Player::RestoreSpellMods("):
            source += method(player_text, signature) + "\n"
        source += r"""
int main() {
    Unit unit;
    for(uint32 id : {53489u,59578u}) {
        Aura aura; aura.info.Id=id; aura.caster=&unit; aura.Init(&unit);
        assert(aura.GetCharges()==1 && aura.CalcMaxCharges(&unit)==3);
        aura.m_duration=10; aura.ModStackAmount(1,0);
        assert(aura.GetCharges()==2 && aura.m_duration==15000 && aura.GetStackAmount()==1);
        aura.ModStackAmount(1,0);
        assert(aura.GetCharges()==3);
        aura.m_duration=1; aura.ModStackAmount(1,0);
        assert(aura.GetCharges()==3 && aura.m_duration==15000);
        aura.Update(14999,&unit);
        assert(aura.GetCharges()==3 && aura.m_duration==1);
        aura.Update(1,&unit);
        assert(aura.GetCharges()==2 && aura.m_duration==15000);
        aura.Update(15000,&unit);
        assert(aura.GetCharges()==1 && aura.m_duration==15000);
        aura.Update(15000,&unit);
        assert(aura.m_duration==0);
        aura.SetCharges(3); aura.m_duration=15000;
        aura.Update(30001,&unit);
        assert(aura.GetCharges()==1 && aura.m_duration==14999);
        aura.SetCharges(3); aura.m_duration=15000;
        aura.Update(45000,&unit);
        assert(aura.GetCharges()==1 && aura.m_duration==0);

        Player player; aura.owner=&player; aura.SetCharges(3);
        SpellModifier mod{&aura,id}, second{&aura,id};
        player.m_spellMods[0]={&mod}; player.m_spellMods[1]={&second};
        Spell spell; spell.m_appliedMods.insert(&aura);
        player.RemoveSpellMods(&spell);
        assert(aura.GetCharges()==2 && !aura.removed);
        spell.m_appliedMods.insert(&aura); player.RestoreSpellMods(&spell);
        player.RemoveSpellMods(&spell);
        assert(aura.GetCharges()==2 && spell.m_appliedMods.empty());
        spell.m_appliedMods.insert(&aura); player.RemoveSpellMods(&spell);
        assert(aura.GetCharges()==1 && !aura.removed);
        spell.m_appliedMods.insert(&aura); player.RemoveSpellMods(&spell);
        assert(aura.removed);
        for(bool glyph : {false,true}) for(bool seal : {false,true}) {
            if(glyph && seal) continue;
            unit.glyph=glyph; unit.seal=seal; aura.owner=nullptr;
            aura.Init(&unit);
            assert(aura.GetCharges()==1 && aura.CalcMaxCharges(&unit)==1);
            aura.ModStackAmount(1,0);
            assert(aura.GetCharges()==1);
            aura.Update(15000,&unit);
            assert(aura.m_duration==0);
        }
        unit.glyph=true; unit.seal=true;
    }
}
"""
        self.compile_and_run(source)

    def compile_and_run(self, source):
        compiler = os.environ.get("CXX", "g++")
        if not shutil.which(compiler):
            self.skipTest("C++17 compiler not available")
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / "scaling.cpp"
            path.write_text(source)
            executable = Path(directory) / "scaling"
            subprocess.run([compiler, "-std=c++17", "-Wall", "-Wextra", "-Werror",
                            str(path), "-o", str(executable)], check=True)
            subprocess.run([str(executable)], check=True)

    def test_progression_glyph_heal_and_cleave_exemptions(self):
        text = (ROOT / "modules" / "mod-individual-progression" / "src" /
                "IndividualProgressionPlayer.cpp").read_text()

        def method(name):
            start = text.index("    void " + name, text.index("class IndividualPlayerProgression_UnitScript"))
            opening = text.index("{", start)
            depth = 1
            end = opening + 1
            while depth:
                depth += (text[end] == "{") - (text[end] == "}")
                end += 1
            return text[start:end].replace(" override", "")

        source = r"""
#include <cassert>
#include <cstdint>
#include <initializer_list>
using uint32=uint32_t; using uint8=uint8_t; using int32=int32_t;
enum { SPELL_ATTR0_NO_IMMUNITIES=1, MECHANIC_BANDAGE=2, SPELL_EFFECT_HEAL_MAX_HEALTH=3,
       SPELL_RUNE_TAP=48982, SPELL_LIFE_STEAL=20004, TYPEID_PLAYER=4,
       PROGRESSION_PRE_TBC=1, PROGRESSION_TBC_TIER_5=2, IP_LEVEL_VANILLA=60, IP_LEVEL_TBC=70 };
struct SpellInfo {
    uint32 Id; int Mechanic=0; bool attribute=false;
    struct EffectData { int Effect=0; } Effects[3]{};
    bool HasAttribute(int) const { return attribute; }
};
struct Player;
struct Unit {
    Unit* owner=nullptr; bool player=true;
    Unit* GetOwner() const { return owner; }
    int GetTypeId() const { return player ? TYPEID_PLAYER : 0; }
    Player* ToPlayer();
};
struct Player : Unit {
    uint8 level=60; int phase=0; float gear=0;
    uint8 GetLevel() const { return level; }
};
Player* Unit::ToPlayer() { return static_cast<Player*>(this); }
struct Settings {
    bool enabled=true;
    float vanillaHealingAdjustment=.5f,tbcHealingAdjustment=.5f;
    float vanillaPowerAdjustment=.6f,tbcPowerAdjustment=.6f;
    bool hasPassedProgression(Player* player,int tier) { return player->phase>=tier; }
    float ComputeVanillaAdjustment(uint8 level,float adjustment) {
        return level>10 ? 1.f-((1.f-adjustment)*(float(level)-10.f)/50.f) : 1.f;
    }
} settings;
Settings* sIndividualProgression=&settings;
struct Hooks {
    static float computeTotalGearTuning(Player* p) { return p->gear; }
HEAL
DAMAGE
};
int main() {
    Hooks hooks; Player p;
    for(uint8 level : {10,35,60,70,80})
    for(int phase : {0,1,2})
    for(float gear : {0.f,.03f}) {
        p.level=level; p.phase=phase; p.gear=gear;
        for(uint32 id : {900001u,900003u,900008u,900009u}) {
            SpellInfo info{id};
            uint32 heal=102; hooks.ModifyHealReceived(&p,&p,heal,&info);
            assert(heal==102);
        }
        SpellInfo cleave{900005};
        int32 damage=111; hooks.ModifySpellDamageTaken(&p,&p,damage,&cleave);
        assert(damage==111);
        SpellInfo ordinaryHeal{19750},ordinaryDamage{35395};
        uint32 heal=102; hooks.ModifyHealReceived(&p,&p,heal,&ordinaryHeal);
        float healFactor=phase<1 ? settings.ComputeVanillaAdjustment(level,.5f) :
                         phase<2 ? .5f : 1.f;
        assert(heal==uint32(102*(healFactor-gear)));
        damage=111; hooks.ModifySpellDamageTaken(&p,&p,damage,&ordinaryDamage);
        float damageFactor=phase<1 ? settings.ComputeVanillaAdjustment(level,.6f) :
                           phase<2 ? .6f : 1.f;
        assert(damage==int32(111*(damageFactor-gear)));
        damage=111; hooks.ModifySpellDamageTaken(&p,&p,damage,nullptr);
        assert(damage==int32(111*(damageFactor-gear)));
    }
    settings.enabled=false;
    SpellInfo ordinary{19750};
    uint32 heal=102; hooks.ModifyHealReceived(&p,&p,heal,&ordinary); assert(heal==102);
    int32 damage=111; hooks.ModifySpellDamageTaken(&p,&p,damage,&ordinary); assert(damage==111);
}
""".replace("\nHEAL\n", "\n" + method("ModifyHealReceived") + "\n").replace(
            "\nDAMAGE\n", "\n" + method("ModifySpellDamageTaken") + "\n")
        self.compile_and_run(source)

    def test_shield_progression_modifier_exemption(self):
        patch = (ROOT / "patches" / "azerothcore-android" /
                 "0027-glyph-progression-scaling.patch").read_text()
        guard = "\n".join(line[1:] for line in patch.splitlines()
                          if line.startswith("+") and not line.startswith("+++"))
        source = r"""
#include <cassert>
#include <initializer_list>
#include <cmath>
enum { SPELLMOD_PCT, SPELLMOD_FLAT, SPELLMOD_ALL_EFFECTS, SPELLMOD_EFFECT1,
       SPELLMOD_EFFECT2, SPELLMOD_DURATION };
struct SpellModifier { int spellId,type; float value; };
float Apply(int spellId,int op,float value,SpellModifier* mod,bool active=true) {
    auto HasBattleHealerArtOfWar=[&]() { return active; };
    auto calculateSpellMod=[&](SpellModifier* mod) {
GUARD
        value=mod->type==SPELLMOD_PCT ? value*(1.f+mod->value/100.f) : value+mod->value;
    };
    calculateSpellMod(mod);
    return value;
}
int main() {
    SpellModifier progression{89505,SPELLMOD_PCT,-23.f};
    for(int op : {SPELLMOD_ALL_EFFECTS,SPELLMOD_EFFECT1}) {
        for(int value : {47,54,84,185,581})
            assert(Apply(900007,op,value,&progression)==value);
        assert(int(Apply(17,op,185,&progression))==142);
        assert(int(Apply(900005,op,185,&progression))==142);
        SpellModifier other{12345,SPELLMOD_PCT,-23.f};
        assert(int(Apply(900007,op,185,&other))==142);
        SpellModifier flat{89505,SPELLMOD_FLAT,-23.f};
        assert(Apply(900007,op,185,&flat)==162);
        // Progression must not turn Art of War's -100% cast modifier into -77%.
        assert(Apply(59578,op,-100,&progression)==-100);
        assert(int(Apply(59578,op,-100,&progression,false))==-77);
        assert(Apply(53489,op,-750,&progression)==-750);
        assert(int(Apply(53489,op,-750,&progression,false))==-577);
        assert(1500*(1.f+Apply(59578,op,-100,&progression)/100.f)==0);
        assert(std::abs(1500*(1.f+Apply(12345,op,-100,&progression)/100.f)-345.f)<.001f);
        SpellModifier otherCastModifier{12345,SPELLMOD_PCT,-23.f};
        assert(int(Apply(59578,op,-100,&otherCastModifier))==-77);
    }
    assert(int(Apply(900007,SPELLMOD_DURATION,185,&progression))==142);
    assert(int(Apply(900007,SPELLMOD_EFFECT2,185,&progression))==142);
    assert(int(Apply(59578,SPELLMOD_DURATION,-100,&progression))==-77);
}
""".replace("GUARD", guard)
        self.compile_and_run(source)

    def test_damage_reduction_before_absorbs(self):
        compiler = os.environ.get("CXX", "g++")
        if not shutil.which(compiler):
            self.skipTest("C++17 compiler not available")
        patch = PATCH.read_text()
        section = patch.split("void Unit::CalcAbsorbResist", 1)[1].split("@@", 1)[0]
        fragment = "\n".join(line[1:] for line in section.splitlines() if line.startswith("+"))
        self.assertIn("dmgInfo.ReduceDamage", fragment)
        helper = patch.split("void DamageInfo::ReduceDamage(uint32 amount)", 1)[1].split("+}", 1)[0]
        helper = "\n".join(line[1:] for line in helper.splitlines() if line.startswith("+")) + "\n}"
        absorb = re.search(r"\+\s*tmpHitInfo\[i\] \|= \((.*) \? HITINFO_FULL_ABSORB", patch).group(1)
        resist = re.search(r"\+\s*tmpHitInfo\[i\] \|= \((.*) \? HITINFO_FULL_RESIST", patch).group(1)
        source = r"""
#include <cassert>
#include <cstdint>
#include <initializer_list>
#include <algorithm>
using uint32=uint32_t; using int32=int32_t;
struct Unit {
    bool player=true,glyph=true,seal=true,alternate=false;
    bool IsPlayer() const { return player; }
    bool HasAura(int id) const { return id==900005 ? glyph : id==20154 ? seal : id==21084 ? alternate : false; }
};
struct DamageInfo {
    uint32 m_damage;
    uint32 absorb=0,resist=0;
    void ReduceDamage(uint32 amount) HELPER
    uint32 GetDamage() const { return m_damage; }
    uint32 GetAbsorb() const { return absorb; }
    uint32 GetResist() const { return resist; }
};
bool FullAbsorb(DamageInfo const& dmgInfo) { return ABSORB; }
bool FullResist(DamageInfo const& dmgInfo) { return RESIST; }
uint32 Reduce(Unit* victim,uint32 damage) {
    DamageInfo dmgInfo{damage};
FRAGMENT
    return damage;
}
int main() {
    Unit p;
    for(uint32 value : {0u,1u,4u,5u,99u,100u,1000u,3000000000u,4294967295u})
        assert(Reduce(&p,value)==value-value/5);
    p.seal=false; assert(Reduce(&p,100)==100);
    p.alternate=true; assert(Reduce(&p,100)==80);
    p.glyph=false; assert(Reduce(&p,100)==100);
    p.glyph=true; p.player=false; assert(Reduce(&p,100)==100);
    p.player=true;
    // 100 post-armor damage becomes 80, then a 50 shield leaves 30 health damage.
    assert(Reduce(&p,100)-50==30);
    assert(FullAbsorb({0,80,0}));
    assert(!FullAbsorb({30,50,0}));
    assert(!FullAbsorb({0,50,30}));
    assert(FullResist({0,0,80}));
    assert(!FullResist({30,0,50}));
    assert(!FullResist({0,50,30}));
}
""".replace("FRAGMENT", fragment).replace("HELPER", helper).replace("ABSORB", absorb).replace("RESIST", resist)
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / "reduction.cpp"
            path.write_text(source)
            executable = Path(directory) / "reduction"
            subprocess.run([compiler, "-std=c++17", "-Wall", "-Wextra", "-Werror",
                            str(path), "-o", str(executable)], check=True)
            subprocess.run([str(executable)], check=True)

    def test_armor_bonus_and_aura_refresh(self):
        compiler = os.environ.get("CXX", "g++")
        if not shutil.which(compiler):
            self.skipTest("C++17 compiler not available")
        patch = PATCH.read_text()
        added = "\n".join(line[1:] for line in patch.splitlines()
                          if line.startswith("+") and not line.startswith("+++"))
        armor = re.search(r"    if \(HasAura\(900005\).*?\n        value \*= 2\.0f;", added).group()
        refreshes = re.findall(r"    if \(IsPlayer\(\) && \(aura->GetId\(\).*?\n        ToPlayer\(\)->UpdateArmor\(\);", added)
        self.assertEqual(len(refreshes), 2)
        source = r"""
#include <cassert>
#include <initializer_list>
struct Aura { int id; int GetId() const { return id; } };
struct Player {
    bool player=true, glyph=false, seal=false, alternate=false;
    int refreshes=0;
    float baseArmor=1234, armor=1234;
    bool IsPlayer() const { return player; }
    Player* ToPlayer() { return this; }
    bool HasAura(int id) const {
        return id==900005 ? glyph : id==20154 ? seal : id==21084 ? alternate : false;
    }
    void UpdateArmor() {
        ++refreshes;
        float value=baseArmor;
ARMOR
    armor=value;
    }
    void Apply(int id) {
        if(id==900005) glyph=true;
        if(id==20154) seal=true;
        if(id==21084) alternate=true;
        Aura data{id}; auto aura=&data;
APPLY
    }
    void Remove(int id) {
        if(id==900005) glyph=false;
        if(id==20154) seal=false;
        if(id==21084) alternate=false;
        Aura data{id}; auto aura=&data;
REMOVE
    }
};
int main() {
    for(int sealId : {20154,21084}) {
        Player p;
        p.Apply(900005); assert(p.armor==1234);
        p.Apply(sealId); assert(p.armor==2468);
        p.UpdateArmor(); assert(p.armor==2468);
        p.baseArmor=1500; p.UpdateArmor(); assert(p.armor==3000);
        p.Remove(sealId); assert(p.armor==1500);
        p.Apply(sealId); assert(p.armor==3000);
        p.Remove(900005); assert(p.armor==1500);
        p.Apply(900005); assert(p.armor==3000);
        p.Remove(900005); assert(p.armor==1500);
        int before=p.refreshes; p.Apply(123); p.Remove(123); assert(p.refreshes==before);
        Player npc; npc.player=false; npc.Apply(sealId); npc.Apply(900005); assert(npc.refreshes==0);
    }
}
"""
        source = source.replace("ARMOR", armor).replace("APPLY", refreshes[0]).replace("REMOVE", refreshes[1])
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / "armor.cpp"
            path.write_text(source)
            executable = Path(directory) / "armor"
            subprocess.run([compiler, "-std=c++17", "-Wall", "-Wextra", "-Werror",
                            str(path), "-o", str(executable)], check=True)
            subprocess.run([str(executable)], check=True)

    def test_combat_condition_matrix(self):
        compiler = os.environ.get("CXX", "g++")
        if not shutil.which(compiler):
            self.skipTest("C++17 compiler not available")
        added = "\n".join(line[1:] for line in PATCH.read_text().splitlines()
                          if line.startswith("+") and not line.startswith("+++"))

        def fragment(pattern):
            match = re.search(pattern, added, re.MULTILINE | re.DOTALL)
            self.assertIsNotNone(match, pattern)
            return match.group()

        threat = fragment(r"    if \(amount > 0\.0f.*\n        amount \*= 2\.0f;")
        melee = fragment(r"    if \(!GetCharmerOrOwnerPlayerOrPlayerItself\(\).*?\n        tmp = 0;")
        crit = fragment(r"    if \(caster && !caster->GetCharmerOrOwnerPlayerOrPlayerItself\(\).*?\n        return 0\.0f;")
        cost = fragment(r"    if \(unitCaster->IsPlayer\(\) &&.*?\n        return 0;")
        source = r"""
#include <cassert>
#include <initializer_list>
constexpr int SPELLFAMILY_PALADIN = 10, POWER_MANA = 0;
struct Unit {
    bool player, controlled, protector, battle, righteous, light, wisdom;
    bool alternateRighteous = false;
    bool IsPlayer() const { return player; }
    bool friendly = true;
    bool IsFriendlyTo(Unit const* target) const { return target->friendly; }
    Unit const* GetCharmerOrOwnerPlayerOrPlayerItself() const { return controlled || player ? this : nullptr; }
    bool HasAura(int id) const {
        switch (id) {
            case 900005: return protector; case 900001: return battle;
            case 20154: return righteous; case 20165: return light; case 20166: return wisdom;
            case 21084: return alternateRighteous;
            default: return false;
        }
    }
    float melee(Unit const* victim) const {
        float tmp = 42;
MELEE
    return tmp;
    }
    float spell(Unit const* caster, bool positive) const;
};
struct Spell {
    struct Targets {
    Unit const* target;
    Unit const* GetUnitTarget() const { return target; }
    } m_targets;
};
struct SpellInfo {
    int Id; bool positive;
    int SpellFamilyName = SPELLFAMILY_PALADIN;
    int PowerType = POWER_MANA;
    int firstRank = 0;
    SpellInfo const* GetFirstRankSpell() const {
        static SpellInfo holyShock{20473, true};
        return firstRank == 20473 ? &holyShock : this;
    }
    bool IsPositive() const { return positive; }
    int cost(Unit const* unitCaster, Spell* spell = nullptr) const {
COST
    return 100;
    }
};
float Unit::spell(Unit const* caster, bool positive) const {
    SpellInfo info{0, positive}; SpellInfo const* spellProto = &info;
CRIT
    return 42;
}
float threat(Unit const* target, float amount, bool ignoreModifiers, bool ignoreRedirects) {
THREAT
    return amount;
}
int main() {
    Unit tank{true, true, true, false, true, false, false};
    Unit npc{false, false, false, false, false, false, false};
    Unit pet{false, true, false, false, false, false, false};
    Unit player{true, true, false, false, false, false, false};
    assert(npc.melee(&tank) == 0 && pet.melee(&tank) == 42 && player.melee(&tank) == 42);
    assert(tank.spell(&npc, false) == 0 && tank.spell(&pet, false) == 42);
    assert(tank.spell(&player, false) == 42 && tank.spell(&npc, true) == 42);
    assert(threat(&tank, 10, false, false) == 20);
    assert(threat(&tank, -10, false, false) == -10);
    assert(threat(&tank, 10, true, false) == 10 && threat(&tank, 10, false, true) == 10);
    assert((SpellInfo{20154, false}.cost(&tank) == 0));
    assert((SpellInfo{20165, false}.cost(&tank) == 100));
    assert((SpellInfo{21084, false}.cost(&tank) == 0));
    assert((SpellInfo{20184, false}.cost(&tank) == 100));
    tank.righteous = false; tank.alternateRighteous = true;
    assert(npc.melee(&tank) == 0 && pet.melee(&tank) == 42 && player.melee(&tank) == 42);
    assert(tank.spell(&npc, false) == 0 && tank.spell(&pet, false) == 42);
    assert(tank.spell(&player, false) == 42 && tank.spell(&npc, true) == 42);
    assert(threat(&tank, 10, false, false) == 20);
    tank.alternateRighteous = false;
    tank.righteous = false;
    assert(npc.melee(&tank) == 42 && tank.spell(&npc, false) == 42);
    assert(threat(&tank, 10, false, false) == 10);
    assert((SpellInfo{20154, false}.cost(&tank) == 0));
    tank.protector = false; tank.battle = true;
    tank.alternateRighteous = true;
    assert(threat(&tank, 10, false, false) == 10);
    assert(npc.melee(&tank) == 42 && tank.spell(&npc, false) == 42);
    assert((SpellInfo{21084, false}.cost(&tank) == 100));
    assert((SpellInfo{20154, false}.cost(&tank) == 100));
    assert((SpellInfo{20165, false}.cost(&tank) == 0));
    assert((SpellInfo{20166, false}.cost(&tank) == 100));
    assert((SpellInfo{20167, false}.cost(&tank) == 100));
    for (int id : {53408, 20271, 53407, 35395, 53385, 879, 26573, 24275, 2812, 31935}) {
        tank.wisdom = true;
        assert((SpellInfo{id, false}.cost(&tank) == 100));
        assert((SpellInfo{id, true}.cost(&tank) == 100));
        assert((SpellInfo{id, false, 3}.cost(&tank) == 100));
        assert((SpellInfo{id, false, SPELLFAMILY_PALADIN, 1}.cost(&tank) == 100));
        tank.wisdom = false; tank.light = true;
        assert((SpellInfo{id, false}.cost(&tank) == 0));
        tank.light = false;
        assert((SpellInfo{id, false}.cost(&tank) == 100));
        tank.wisdom = true; tank.battle = false;
        assert((SpellInfo{id, false}.cost(&tank) == 100));
        tank.battle = true;
    }
    tank.wisdom = false;
    tank.light = true;
    Unit ally = player;
    Unit enemy = npc; enemy.friendly = false;
    Spell healingShock{&ally}, damageShock{&enemy}, missingTarget{nullptr};
    SpellInfo shock{48825, true, SPELLFAMILY_PALADIN, POWER_MANA, 20473};
    assert(shock.cost(&tank, &damageShock) == 0);
    assert(shock.cost(&tank, &healingShock) == 100);
    assert(shock.cost(&tank, &missingTarget) == 100);
    assert(shock.cost(&tank) == 100);
    tank.light = false;
    assert(shock.cost(&tank, &damageShock) == 100);
    tank.battle = false;
    assert((SpellInfo{20165, false}.cost(&tank) == 100));
    tank.player = false; tank.battle = true; tank.protector = true;
    assert((SpellInfo{20154, false}.cost(&tank) == 100));
    assert((SpellInfo{20166, false}.cost(&tank) == 100));
}
"""
        source = source.replace("MELEE", melee).replace("CRIT", crit).replace("COST", cost).replace("THREAT", threat)
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / "combat.cpp"
            path.write_text(source)
            executable = Path(directory) / "combat"
            subprocess.run([compiler, "-std=c++17", "-Wall", "-Wextra", "-Werror",
                            str(path), "-o", str(executable)], check=True)
            subprocess.run([str(executable)], check=True)
