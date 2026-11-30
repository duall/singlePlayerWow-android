#include "Group.h"
#include "GlyphDiagnostics.h"
#include "Player.h"
#include "ScriptMgr.h"
#include "SpellAuraEffects.h"
#include "SpellScript.h"
#include "SpellMgr.h"

namespace
{
constexpr uint32 GlyphOfLight = 900003;
constexpr uint32 GlyphOfBattleHealer = 900001;
constexpr uint32 SealOfLight = 20165;
constexpr uint32 SealOfWisdom = 20166;
constexpr uint32 BattleHealerHeal = 900008;
constexpr float HealingRange = 40.0f;

class spell_glyph_of_light : public AuraScript
{
    PrepareAuraScript(spell_glyph_of_light);

    BygdokGlyphs::DiagnosticSampler diagnostics;
    bool traceProc = false;

    bool Validate(SpellInfo const*) override
    {
        return ValidateSpellInfo({ BattleHealerHeal });
    }

    bool CheckProc(ProcEventInfo& event)
    {
        Unit* actor = event.GetActor();
        DamageInfo* damage = event.GetDamageInfo();
        bool allowed = actor && actor->IsPlayer() && actor->IsAlive() &&
            actor->HasAura(SealOfLight) &&
            damage && damage->GetDamage() &&
            actor != event.GetActionTarget();
        traceProc = actor && actor->IsPlayer() && diagnostics.Permit();
        if (traceProc)
            LOG_INFO("server", "BYGDOK_GLYPH_LIGHT_CHECK player={} alive={} light={} wisdom={} source={} damage={} self_target={} allowed={}",
                actor->GetName(), actor->IsAlive(), actor->HasAura(SealOfLight), actor->HasAura(SealOfWisdom),
                damage && damage->GetSpellInfo() ? damage->GetSpellInfo()->Id : 0,
                damage ? damage->GetDamage() : 0, actor == event.GetActionTarget(), allowed);
        return allowed;
    }

    void HandleProc(AuraEffect const*, ProcEventInfo& event)
    {
        PreventDefaultAction();
        Player* actor = event.GetActor()->ToPlayer();
        if (traceProc)
            LOG_INFO("server", "BYGDOK_GLYPH_LIGHT_HANDLER player={} light={} damage={}",
                actor->GetName(), actor->HasAura(SealOfLight), event.GetDamageInfo()->GetDamage());
        if (!actor->HasAura(SealOfLight))
            return;
        Player* target = nullptr;
        uint32 members = 0, missing = 0, self = 0, offline = 0, dead = 0, wrongMap = 0, wrongPhase = 0, range = 0, eligible = 0;
        if (Group* group = actor->GetGroup())
        {
            for (GroupReference* ref = group->GetFirstMember(); ref; ref = ref->next())
            {
                Player* member = ref->GetSource();
                if (traceProc)
                {
                    ++members;
                    if (!member) ++missing;
                    else if (member == actor) ++self;
                    else if (!member->IsInWorld()) ++offline;
                    else if (!member->IsAlive()) ++dead;
                    else if (member->GetMap() != actor->GetMap()) ++wrongMap;
                    else if (!actor->InSamePhase(member)) ++wrongPhase;
                    else if (!actor->IsWithinDistInMap(member, HealingRange, true, false, false)) ++range;
                    else ++eligible;
                }
                if (member && member != actor && member->IsInWorld() && member->IsAlive() &&
                    actor->IsWithinDistInMap(member, HealingRange, true, false, false) &&
                    (!target || member->GetHealthPct() < target->GetHealthPct()))
                    target = member;
            }
        }

        uint32 amount = event.GetDamageInfo()->GetDamage() / 2;
        if (traceProc)
            LOG_INFO("server", "BYGDOK_GLYPH_LIGHT_TARGET player={} grouped={} members={} missing={} self={} offline={} dead={} wrong_map={} wrong_phase={} out_of_range={} eligible={} target={} requested={}",
                actor->GetName(), actor->GetGroup() != nullptr, members, missing, self, offline, dead,
                wrongMap, wrongPhase, range, eligible, target ? target->GetName() : "-", amount);
        if (target && amount)
        {
            SpellInfo const* healSpell = sSpellMgr->GetSpellInfo(BattleHealerHeal);
            HealInfo heal(actor, target, amount, healSpell, healSpell->GetSchoolMask());
            int32 gain = actor->HealBySpell(heal);
            if (traceProc)
                LOG_INFO("server", "BYGDOK_GLYPH_LIGHT_HEAL player={} target={} requested={} modified={} effective={} absorbed={} overheal={} spell={}",
                    actor->GetName(), target->GetName(), amount, heal.GetHeal(), gain,
                    heal.GetAbsorb(), heal.GetHeal() - heal.GetEffectiveHeal(), BattleHealerHeal);
            target->GetThreatMgr().ForwardThreatForAssistingMe(actor, float(gain) * 0.25f, healSpell);
        }
    }

    void Register() override
    {
        DoCheckProc += AuraCheckProcFn(spell_glyph_of_light::CheckProc);
        OnEffectProc += AuraEffectProcFn(spell_glyph_of_light::HandleProc, EFFECT_0, SPELL_AURA_DUMMY);
    }
};

class spell_seal_of_light_glyph : public AuraScript
{
    PrepareAuraScript(spell_seal_of_light_glyph);

    bool CheckProc(ProcEventInfo& event)
    {
        return !event.GetActor() ||
            (!event.GetActor()->HasAura(GlyphOfLight) && !event.GetActor()->HasAura(GlyphOfBattleHealer));
    }

    void Register() override
    {
        DoCheckProc += AuraCheckProcFn(spell_seal_of_light_glyph::CheckProc);
    }
};
}

void AddSC_GlyphOfLight()
{
    RegisterSpellScript(spell_glyph_of_light);
    RegisterSpellScript(spell_seal_of_light_glyph);
}
