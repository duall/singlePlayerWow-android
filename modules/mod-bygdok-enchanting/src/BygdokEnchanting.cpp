#include "EnchantingCatalogue.h"
#include "EnchantingProgression.h"

#include "DBCStores.h"
#include "DBCStructure.h"
#include "DatabaseEnv.h"
#include "Item.h"
#include "Log.h"
#include "ObjectMgr.h"
#include "QueryResult.h"
#include "SpellInfo.h"
#include "SpellMgr.h"
#include "WorldScript.h"

#include <map>
#include <set>
#include <utility>
#include <vector>

namespace
{
std::vector<BygdokEnchanting::Recipe> recipes;

void AddLowestCost(std::map<uint32, uint32>& costs, uint32 spell, uint32 cost)
{
    auto [it, inserted] = costs.emplace(spell, cost);
    if (!inserted && cost && (!it->second || cost < it->second))
        it->second = cost;
}

void BuildCatalogue()
{
    recipes.clear();
    std::map<uint32, uint32> trainerCosts;
    QueryResult trainers = WorldDatabase.Query(
        "SELECT ts.SpellId, ts.MoneyCost FROM trainer_spell ts "
        "JOIN trainer t ON t.Id = ts.TrainerId WHERE t.Type = 2");
    if (!trainers)
    {
        LOG_ERROR("module", "Bygdok enchanting: unable to load trainer prices; catalogue disabled");
        return;
    }
    do
    {
        Field* fields = trainers->Fetch();
        uint32 id = fields[0].Get<uint32>();
        uint32 cost = fields[1].Get<uint32>();
        SpellInfo const* spell = sSpellMgr->GetSpellInfo(id);
        if (!spell)
            continue;
        if (spell->IsAbilityOfSkillType(SKILL_ENCHANTING))
            AddLowestCost(trainerCosts, id, cost);
        for (SpellEffectInfo const& effect : spell->GetEffects())
            if (effect.Effect == SPELL_EFFECT_LEARN_SPELL && effect.TriggerSpell)
                AddLowestCost(trainerCosts, effect.TriggerSpell, cost);
    } while (trainers->NextRow());

    std::map<uint32, uint32> formulaCosts;
    for (auto const& [id, item] : *sObjectMgr->GetItemTemplateStore())
    {
        if (item.Class != ITEM_CLASS_RECIPE || item.SubClass != ITEM_SUBCLASS_ENCHANTING_FORMULA)
            continue;
        uint32 cost = item.BuyPrice > 0 ? uint32(item.BuyPrice) : 0;
        for (auto const& itemSpell : item.Spells)
        {
            if (itemSpell.SpellTrigger == ITEM_SPELLTRIGGER_LEARN_SPELL_ID && itemSpell.SpellId > 0)
                AddLowestCost(formulaCosts, uint32(itemSpell.SpellId), cost);
            else if (itemSpell.SpellTrigger == ITEM_SPELLTRIGGER_ON_USE && itemSpell.SpellId > 0 &&
                itemSpell.SpellId != 483 && itemSpell.SpellId != 55884)
                if (SpellInfo const* teaching = sSpellMgr->GetSpellInfo(itemSpell.SpellId))
                    for (SpellEffectInfo const& effect : teaching->GetEffects())
                        if (effect.Effect == SPELL_EFFECT_LEARN_SPELL && effect.TriggerSpell)
                            AddLowestCost(formulaCosts, effect.TriggerSpell, cost);
        }
    }
    std::set<uint32> seen;
    uint32 unclassified = 0;
    for (SkillLineAbilityEntry const* ability : GetSkillLineAbilitiesBySkillLine(SKILL_ENCHANTING))
    {
        if (!seen.insert(ability->Spell).second)
            continue;

        SpellInfo const* spell = sSpellMgr->GetSpellInfo(ability->Spell);
        if (!spell)
            continue;
        SpellItemEnchantmentEntry const* enchantment = nullptr;
        bool invalid = false;
        for (SpellEffectInfo const& effect : spell->GetEffects())
        {
            if (effect.Effect == SPELL_EFFECT_ENCHANT_ITEM && effect.MiscValue > 0 && !enchantment)
                enchantment = sSpellItemEnchantmentStore.LookupEntry(effect.MiscValue);
            else if (effect.Effect != 0)
                invalid = true;
        }
        if (invalid || !enchantment || enchantment->requiredSkill ||
            (enchantment->slot & ENCHANTMENT_CAN_SOULBOUND))
            continue;

        auto stage = BygdokEnchanting::ProgressionStage(spell->Id);
        if (!stage)
        {
            ++unclassified;
            LOG_DEBUG("module", "Bygdok enchanting: spell {} has no reviewed progression stage", spell->Id);
            continue;
        }

        std::map<uint32, uint32> reagents;
        for (std::size_t i = 0; i < spell->Reagent.size(); ++i)
        {
            if (spell->Reagent[i] <= 0)
                continue;
            uint32 item = uint32(spell->Reagent[i]);
            uint32 count = spell->ReagentCount[i];
            if (!count || !sObjectMgr->GetItemTemplate(item) ||
                UINT32_MAX - reagents[item] < count)
            {
                invalid = true;
                break;
            }
            reagents[item] += count;
        }
        if (invalid || reagents.empty())
        {
            LOG_ERROR("module", "Bygdok enchanting: spell {} has invalid or empty reagents", spell->Id);
            continue;
        }
        auto trainer = trainerCosts.find(spell->Id);
        auto formula = formulaCosts.find(spell->Id);
        uint32 acquisitionCost = trainer != trainerCosts.end() ? trainer->second :
            formula != formulaCosts.end() ? formula->second : 0;
        if (!acquisitionCost)
        {
            LOG_ERROR("module", "Bygdok enchanting: spell {} has missing or zero {} price",
                spell->Id, trainer != trainerCosts.end() ? "training" : "formula");
            continue;
        }
        recipes.push_back({spell, enchantment, std::move(reagents), *stage, acquisitionCost});
    }

    LOG_INFO("module", "Bygdok enchanting: {} classified recipes, {} unclassified candidates unavailable",
        recipes.size(), unclassified);
    for (auto const& mapping : BygdokEnchanting::Mappings)
    {
        bool found = false;
        for (BygdokEnchanting::Recipe const& recipe : recipes)
            found |= recipe.spell->Id == mapping.spell;
        if (!found)
            LOG_ERROR("module", "Bygdok enchanting: mapped spell {} is missing or failed catalogue validation",
                mapping.spell);
    }
}

class BygdokEnchantingWorldScript : public WorldScript
{
public:
    BygdokEnchantingWorldScript() : WorldScript("BygdokEnchantingWorld") { }

    void OnStartup() override
    {
        BuildCatalogue();
    }
};
}

std::vector<BygdokEnchanting::Recipe> const& BygdokEnchanting::Catalogue()
{
    return recipes;
}

void AddSC_BygdokEnchanting()
{
    new BygdokEnchantingWorldScript();
}
