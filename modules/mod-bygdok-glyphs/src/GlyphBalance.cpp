#include "Player.h"
#include "ScriptMgr.h"
#include "SpellAuraEffects.h"
#include "SpellAuras.h"
#include "SpellMgr.h"
#include "SpellScript.h"

namespace
{
constexpr uint32 ArtOfWar = 59578;
constexpr uint32 ProtectorHeal = 900009;

bool IsCrusaderStrike(SpellInfo const* spell)
{
    return spell && (spell->Id == 35395 || spell->Id == 56575 || spell->Id == 66003 ||
        spell->GetFirstRankSpell()->Id == 35395);
}

class spell_battle_healer_crusader_strike : public SpellScript
{
    PrepareSpellScript(spell_battle_healer_crusader_strike);

    bool Validate(SpellInfo const*) override
    {
        return ValidateSpellInfo({ 53489, ArtOfWar });
    }

    void GenerateStack()
    {
        Unit* caster = GetCaster();
        if (caster->IsAlive() && caster->HasBattleHealerArtOfWar() &&
            GetHitUnit() && GetHitUnit() != caster)
        {
            uint32 proc = caster->HasAura(53489) ||
                (caster->HasAura(53486) && !caster->HasAura(53488)) ? 53489 : ArtOfWar;
            caster->CastSpell(caster, proc, true);
        }
    }

    void Register() override
    {
        AfterHit += SpellHitFn(spell_battle_healer_crusader_strike::GenerateStack);
    }
};

class spell_battle_healer_art_of_war_talent : public AuraScript
{
    PrepareAuraScript(spell_battle_healer_art_of_war_talent);

    bool CheckProc(ProcEventInfo& event)
    {
        // The successful-hit script supplies exactly one stack, including critical strikes.
        return !event.GetActor() || !event.GetActor()->HasBattleHealerArtOfWar() ||
            !IsCrusaderStrike(event.GetSpellInfo());
    }

    void Register() override
    {
        DoCheckProc += AuraCheckProcFn(spell_battle_healer_art_of_war_talent::CheckProc);
    }
};

class spell_divine_protector_divine_storm : public SpellScript
{
    PrepareSpellScript(spell_divine_protector_divine_storm);

    bool Validate(SpellInfo const*) override
    {
        return ValidateSpellInfo({ ProtectorHeal });
    }

    void RestoreHealth()
    {
        Unit* caster = GetCaster();
        if (!caster->IsPlayer() || !caster->IsAlive() || !caster->HasAura(900005) ||
            !(caster->HasAura(20154) || caster->HasAura(21084)))
            return;

        Player* player = caster->ToPlayer();
        SpellInfo const* spell = sSpellMgr->GetSpellInfo(ProtectorHeal);
        HealInfo heal(player, player, player->GetMaxHealth() / 4, spell, spell->GetSchoolMask());
        int32 gain = player->HealBySpell(heal);
        player->GetThreatMgr().ForwardThreatForAssistingMe(player, float(gain) * 0.25f, spell);
    }

    void Register() override
    {
        AfterCast += SpellCastFn(spell_divine_protector_divine_storm::RestoreHealth);
    }
};

class bygdok_art_of_war_conditions : public UnitScript
{
public:
    bygdok_art_of_war_conditions() : UnitScript("bygdok_art_of_war_conditions") { }

    void OnAuraApply(Unit* unit, Aura* aura) override
    {
        Update(unit, aura->GetId());
    }

    void OnAuraRemove(Unit* unit, AuraApplication* application, AuraRemoveMode) override
    {
        Update(unit, application->GetBase()->GetId());
    }

private:
    static void Update(Unit* unit, uint32 changed)
    {
        if (!unit->IsPlayer() || (changed != 900001 && changed != 20165))
            return;
        for (uint32 id : { 53489u, ArtOfWar })
        {
            if (Aura* aura = unit->GetAura(id))
            {
                if (!unit->HasBattleHealerArtOfWar() && aura->GetCharges() > 1)
                    aura->SetCharges(1);
                aura->RecalculateAmountOfEffects();
            }
        }
    }
};
}

void AddSC_GlyphBalance()
{
    RegisterSpellScript(spell_battle_healer_crusader_strike);
    RegisterSpellScript(spell_battle_healer_art_of_war_talent);
    RegisterSpellScript(spell_divine_protector_divine_storm);
    new bygdok_art_of_war_conditions();
}
