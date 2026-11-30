#include "Player.h"
#include "ScriptMgr.h"
#include "SpellAuraEffects.h"
#include "SpellScript.h"

namespace
{
constexpr uint32 GlyphOfWisdom = 900001;
constexpr uint32 SealOfWisdom = 20166;
constexpr uint32 SealOfLight = 20165;
constexpr uint32 SealOfWisdomMana = 20168;

class spell_glyph_of_wisdom : public AuraScript
{
    PrepareAuraScript(spell_glyph_of_wisdom);

    bool CheckProc(ProcEventInfo& event)
    {
        Unit* actor = event.GetActor();
        DamageInfo* damage = event.GetDamageInfo();
        return actor && actor->IsPlayer() && actor->IsAlive() &&
            actor->HasAura(SealOfLight) &&
            damage && damage->GetDamage() &&
            actor != event.GetActionTarget();
    }

    void HandleProc(AuraEffect const*, ProcEventInfo&)
    {
        PreventDefaultAction();
        // Compatibility with previously installed bindings; Wisdom is now entirely stock.
    }

    void Register() override
    {
        DoCheckProc += AuraCheckProcFn(spell_glyph_of_wisdom::CheckProc);
        OnEffectProc += AuraEffectProcFn(spell_glyph_of_wisdom::HandleProc, EFFECT_0, SPELL_AURA_DUMMY);
    }
};

class spell_seal_of_wisdom_glyph : public AuraScript
{
    PrepareAuraScript(spell_seal_of_wisdom_glyph);

    bool CheckProc(ProcEventInfo&)
    {
        return true;
    }

    void Register() override
    {
        DoCheckProc += AuraCheckProcFn(spell_seal_of_wisdom_glyph::CheckProc);
    }
};
}

void AddSC_GlyphOfWisdom()
{
    RegisterSpellScript(spell_glyph_of_wisdom);
    RegisterSpellScript(spell_seal_of_wisdom_glyph);
}
