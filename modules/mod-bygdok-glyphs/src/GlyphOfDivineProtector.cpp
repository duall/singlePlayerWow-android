#include "DivineProtectorShield.h"
#include "GlyphDiagnostics.h"
#include "Chat.h"
#include "CombatManager.h"
#include "Group.h"
#include "Player.h"
#include "ScriptMgr.h"
#include "SpellAuraEffects.h"
#include "SpellAuras.h"
#include "SpellScript.h"
#include "WorldSession.h"

#include <algorithm>
#include <limits>
#include <string>
#include <vector>

namespace
{
constexpr uint32 SealOfRighteousness = 20154;
constexpr uint32 SealOfRighteousnessAlternate = 21084;
constexpr uint32 DivineProtectorShield = 900007;
constexpr float CleaveRange = 8.0f;

class bygdok_glyph_shield_tooltip : public PlayerScript
{
public:
    bygdok_glyph_shield_tooltip() : PlayerScript("bygdok_glyph_shield_tooltip",
        { PLAYERHOOK_CAN_PLAYER_USE_PRIVATE_CHAT }) { }

    bool OnPlayerCanUseChat(Player* player, uint32 type, uint32 language,
        std::string& message, Player* receiver) override
    {
        if (type != CHAT_MSG_WHISPER || language != LANG_ADDON || receiver != player ||
            message != "BYGDOK_GLYPH\tSHIELD")
            return true;

        AuraEffect const* shield = player->GetAuraEffect(DivineProtectorShield, EFFECT_0);
        int32 amount = shield ? std::max(shield->GetAmount(), 0) : 0;
        WorldPacket response;
        ChatHandler::BuildChatPacket(response, CHAT_MSG_WHISPER, LANG_ADDON, player, player,
            "BYGDOK_GLYPH\tSHIELD:" + std::to_string(amount));
        player->GetSession()->SendPacket(&response);
        return false;
    }
};

class spell_glyph_of_divine_protector : public AuraScript
{
    PrepareAuraScript(spell_glyph_of_divine_protector);

    BygdokGlyphs::DiagnosticSampler diagnostics;
    bool traceProc = false;

    bool CheckProc(ProcEventInfo& event)
    {
        Unit* actor = event.GetActor();
        DamageInfo* damage = event.GetDamageInfo();
        bool allowed = actor && actor->IsPlayer() && actor->IsAlive() &&
            (actor->HasAura(SealOfRighteousness) || actor->HasAura(SealOfRighteousnessAlternate)) &&
            damage && damage->GetDamage() &&
            actor != event.GetActionTarget();
        traceProc = actor && actor->IsPlayer() && diagnostics.Permit();
        if (traceProc)
            LOG_INFO("server", "BYGDOK_GLYPH_SHIELD_CHECK player={} alive={} righteous={} alternate={} damage={} self_target={} allowed={}",
                actor->GetName(), actor->IsAlive(), actor->HasAura(SealOfRighteousness),
                actor->HasAura(SealOfRighteousnessAlternate), damage ? damage->GetDamage() : 0,
                actor == event.GetActionTarget(), allowed);
        return allowed;
    }

    void HandleProc(AuraEffect const*, ProcEventInfo& event)
    {
        PreventDefaultAction();
        Player* actor = event.GetActor()->ToPlayer();
        AuraEffect* existing = actor->GetAuraEffect(DivineProtectorShield, EFFECT_0);
        uint32 current = existing ? uint32(std::max(existing->GetAmount(), 0)) : 0;
        uint32 amount = BygdokGlyphs::CalculateDivineProtectorShield(
            current, event.GetDamageInfo()->GetDamage(), actor->GetMaxHealth());
        int32 value = int32(std::min(amount, uint32(std::numeric_limits<int32>::max())));
        if (existing)
        {
            existing->ChangeAmount(value);
            existing->GetBase()->RefreshDuration();
        }
        else if (value)
            actor->CastCustomSpell(DivineProtectorShield, SPELLVALUE_BASE_POINT0, value, actor, true);

        if (traceProc)
        {
            AuraEffect const* result = actor->GetAuraEffect(DivineProtectorShield, EFFECT_0);
            SpellInfo const* source = event.GetDamageInfo()->GetSpellInfo();
            LOG_INFO("server", "BYGDOK_GLYPH_SHIELD_AMOUNT player={} source={} damage={} previous={} added={} max_health={} cap={} calculated={} requested={} refreshed={} present={} actual={}",
                actor->GetName(), source ? source->Id : 0, event.GetDamageInfo()->GetDamage(), current,
                uint64(event.GetDamageInfo()->GetDamage()) * 50 / 100, actor->GetMaxHealth(),
                uint64(actor->GetMaxHealth()) * 20 / 100, amount, value, existing != nullptr,
                result != nullptr, result ? result->GetAmount() : 0);
        }

        Cleave(actor, event);
    }

    void Cleave(Player* actor, ProcEventInfo& event)
    {
        SpellInfo const* source = event.GetDamageInfo()->GetSpellInfo();
        if (source)
        {
            if (source->Id == GetSpellInfo()->Id || source->IsTargetingArea())
                return;
            for (auto const& effect : source->Effects)
                if (effect.ChainTarget > 1)
                    return;
        }

        Unit* primary = event.GetActionTarget();
        uint32 damage = uint32(std::min(
            uint64(event.GetDamageInfo()->GetDamage()) * 30 / 100,
            uint64(std::numeric_limits<int32>::max())));
        if (!primary || !damage)
            return;

        std::vector<Unit*> targets;
        auto collect = [&](Player* member)
        {
            if (!member || !member->IsInWorld() || !member->IsAlive())
                return;
            for (auto const& pair : member->GetCombatManager().GetPvECombatRefs())
            {
                Unit* target = pair.second->GetOther(member);
                if (target != primary && target != actor && target->IsAlive() &&
                    actor->IsValidAttackTarget(target) &&
                    primary->IsWithinDistInMap(target, CleaveRange, true, false, false) &&
                    actor->IsWithinLOSInMap(target) &&
                    !target->HasUnitState(UNIT_STATE_CONTROLLED) &&
                    !target->HasBreakableByDamageCrowdControlAura() &&
                    std::find(targets.begin(), targets.end(), target) == targets.end())
                    targets.push_back(target);
            }
        };
        collect(actor);
        if (Group* group = actor->GetGroup())
            for (GroupReference* ref = group->GetFirstMember(); ref; ref = ref->next())
                collect(ref->GetSource());

        std::sort(targets.begin(), targets.end(), [primary](Unit* left, Unit* right)
        {
            float leftDistance = primary->GetExactDist(left);
            float rightDistance = primary->GetExactDist(right);
            return leftDistance == rightDistance ? left->GetGUID() < right->GetGUID() :
                leftDistance < rightDistance;
        });
        if (targets.size() > 2)
            targets.resize(2);
        for (Unit* target : targets)
        {
            if (!actor->IsAlive() || !target->IsAlive() ||
                target->HasUnitState(UNIT_STATE_CONTROLLED) ||
                target->HasBreakableByDamageCrowdControlAura() ||
                target->IsImmunedToDamage(SPELL_SCHOOL_MASK_NORMAL))
                continue;
            SpellNonMeleeDamage hit(actor, target, GetSpellInfo(), SPELL_SCHOOL_MASK_NORMAL);
            actor->CalculateSpellDamageTaken(&hit, int32(damage), GetSpellInfo(), BASE_ATTACK, false);
            Unit::DealDamageMods(target, hit.damage, &hit.absorb);
            actor->SendSpellNonMeleeDamageLog(&hit);
            // DealSpellDamage supplies normal threat without dispatching another melee proc.
            actor->DealSpellDamage(&hit, true);
        }
    }

    void Register() override
    {
        DoCheckProc += AuraCheckProcFn(spell_glyph_of_divine_protector::CheckProc);
        OnEffectProc += AuraEffectProcFn(spell_glyph_of_divine_protector::HandleProc, EFFECT_0, SPELL_AURA_DUMMY);
    }
};
}

void AddSC_GlyphOfDivineProtector()
{
    RegisterSpellScript(spell_glyph_of_divine_protector);
    new bygdok_glyph_shield_tooltip();
}
