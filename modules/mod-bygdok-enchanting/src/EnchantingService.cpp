#include "EnchantingCatalogue.h"

#include "AllCreatureScript.h"
#include "Bag.h"
#include "Chat.h"
#include "Config.h"
#include "Creature.h"
#include "DataMap.h"
#include "DBCStores.h"
#include "DBCStructure.h"
#include "GossipDef.h"
#include "IndividualProgression.h"
#include "Item.h"
#include "ObjectMgr.h"
#include "Player.h"
#include "PlayerScript.h"
#include "ScriptedGossip.h"
#include "SpellInfo.h"
#include "SpellMgr.h"
#include "Trainer.h"
#include "WorldScript.h"
#include "WorldSession.h"

#include <algorithm>
#include <atomic>
#include <limits>
#include <sstream>
#include <string>
#include <vector>

namespace
{
using BygdokEnchanting::Recipe;
constexpr uint32 Sender = 9000200;
constexpr uint32 Start = 1;
constexpr uint32 SelectItem = 2;
constexpr uint32 SelectRecipe = 3;
constexpr uint32 Page = 4;
constexpr uint32 PayWithMaterials = 5;
constexpr uint32 PayWithGold = 6;
constexpr uint32 Back = 7;
constexpr uint32 PageSize = 25;
static_assert(PageSize + 3 <= GOSSIP_MAX_MENU_ITEMS);
constexpr char StateKey[] = "BygdokEnchanting.State";
std::atomic<bool> enabled{false};
constexpr uint64 MarkupScale = 1000000;
std::atomic<uint64> serviceMarkup{1300000};
std::atomic<uint64> materialMarkup{300000000};
std::atomic<uint32> reagentFallbackPrice{1};

struct State : DataMap::Base
{
    ObjectGuid trainer;
    ObjectGuid item;
    uint32 oldEnchant = 0;
    uint32 spell = 0;
    uint32 quotedFee = 0;
    uint32 quotedTotal = 0;
    bool trainerPriceAvailable = false;
    uint32 page = 0;
    uint32 nextId = 1000;
    std::vector<ObjectGuid> items;
    std::vector<uint32> spells;
};

bool IsEnchantingTrainer(Creature const* creature)
{
    if (!creature || !creature->HasNpcFlag(UNIT_NPC_FLAG_TRAINER))
        return false;
    Trainer::Trainer const* trainer = sObjectMgr->GetTrainer(creature->GetEntry());
    if (!trainer || trainer->GetTrainerType() != Trainer::Type::Tradeskill)
        return false;
    if (trainer->GetTrainerRequirement() == SKILL_ENCHANTING)
        return true;
    for (Trainer::Spell const& entry : trainer->GetSpells())
    {
        if (entry.ReqSkillLine == SKILL_ENCHANTING)
            return true;
        if (SpellInfo const* spell = sSpellMgr->GetSpellInfo(entry.SpellId))
        {
            if (spell->IsAbilityOfSkillType(SKILL_ENCHANTING))
                return true;
            for (SpellEffectInfo const& effect : spell->GetEffects())
                if (effect.TriggerSpell)
                    if (SpellInfo const* learned = sSpellMgr->GetSpellInfo(effect.TriggerSpell))
                        if (learned->IsAbilityOfSkillType(SKILL_ENCHANTING))
                            return true;
        }
    }
    return false;
}

bool Available(Player* player, Recipe const& recipe)
{
    return !sIndividualProgression->enabled ||
        sIndividualProgression->isExcludedFromProgression(player) ||
        sIndividualProgression->hasPassedProgression(player, static_cast<ProgressionState>(recipe.stage));
}

bool Eligible(Player* player, Item* item, Recipe const& recipe)
{
    if (!item || item->GetOwnerGUID() != player->GetGUID() || item->IsInTrade() || item->m_lootGenerated ||
        player->IsBankPos(item->GetPos()) || item->IsWeaponVellum() || item->IsArmorVellum() ||
        player->CanUseItem(item) != EQUIP_ERR_OK || !item->IsFitToSpellRequirements(recipe.spell) ||
        player->GetLevel() < recipe.enchantment->requiredLevel ||
        item->GetEnchantmentId(PERM_ENCHANTMENT_SLOT) == recipe.enchantment->ID)
        return false;

    ItemTemplate const* proto = item->GetTemplate();
    if (proto->Class != ITEM_CLASS_ARMOR && proto->Class != ITEM_CLASS_WEAPON)
        return false;
    if (!recipe.spell->HasAttribute(SPELL_ATTR2_ALLOW_LOW_LEVEL_BUFF))
    {
        uint32 level = proto->RequiredLevel ? proto->RequiredLevel : proto->ItemLevel;
        if (level < recipe.spell->BaseLevel)
            return false;
    }
    for (uint32 type : recipe.enchantment->type)
    {
        if (type == ITEM_ENCHANTMENT_TYPE_PRISMATIC_SOCKET)
            return false;
        if (type == ITEM_ENCHANTMENT_TYPE_USE_SPELL)
            for (auto const& itemSpell : proto->Spells)
                if (itemSpell.SpellId && (itemSpell.SpellTrigger == ITEM_SPELLTRIGGER_ON_USE ||
                    itemSpell.SpellTrigger == ITEM_SPELLTRIGGER_ON_NO_DELAY_USE))
                    return false;
    }
    return Available(player, recipe);
}

Recipe const* FindRecipe(uint32 id)
{
    for (Recipe const& recipe : BygdokEnchanting::Catalogue())
        if (recipe.spell->Id == id)
            return &recipe;
    return nullptr;
}

bool ParseMarkup(std::string const& text, uint64& result)
{
    uint64 value = 0;
    uint32 decimals = 0;
    bool dot = false, digit = false;
    for (char c : text)
    {
        if (c == '.' && !dot)
        {
            dot = true;
            continue;
        }
        if (c < '0' || c > '9' || (dot && ++decimals > 6))
            return false;
        digit = true;
        uint32 n = uint32(c - '0');
        if (value > (uint64(std::numeric_limits<int32>::max()) * MarkupScale - n) / 10)
            return false;
        value = value * 10 + n;
    }
    if (!digit)
        return false;
    while (decimals++ < 6)
    {
        if (value > uint64(std::numeric_limits<int32>::max()) * MarkupScale / 10)
            return false;
        value *= 10;
    }
    result = value;
    return value != 0;
}

bool ParseFallbackPrice(std::string const& text, uint32& result)
{
    uint32 value = 0;
    if (text.empty())
        return false;
    for (char c : text)
    {
        if (c < '0' || c > '9')
            return false;
        uint32 digit = uint32(c - '0');
        if (value > (uint32(std::numeric_limits<int32>::max()) - digit) / 10)
            return false;
        value = value * 10 + digit;
    }
    if (!value)
        return false;
    result = value;
    return true;
}

bool RoundedPrice(uint64 base, uint64 multiplier, uint32& result)
{
    uint64 limit = uint64(std::numeric_limits<int32>::max()) * MarkupScale;
    if (!base || !multiplier || base > limit / multiplier)
        return false;
    result = uint32((base * multiplier + MarkupScale - 1) / MarkupScale);
    return true;
}

bool ServicePrice(Recipe const& recipe, uint32& fee)
{
    return RoundedPrice(recipe.acquisitionCost, serviceMarkup.load(), fee);
}

bool Price(Recipe const& recipe, uint32 fee, uint32& total)
{
    uint64 multiplier = materialMarkup.load();
    if (fee > uint32(std::numeric_limits<int32>::max()) || !multiplier)
        return false;
    uint64 limit = uint64(std::numeric_limits<int32>::max() - fee) * MarkupScale / multiplier;
    uint64 material = 0;
    uint32 fallback = reagentFallbackPrice.load();
    for (auto const& [id, count] : recipe.reagents)
    {
        ItemTemplate const* item = sObjectMgr->GetItemTemplate(id);
        if (!item || !count || (!item->SellPrice && !fallback))
        {
            LOG_ERROR("module", "Bygdok enchanting: spell {} reagent {} has missing data or invalid fallback price",
                recipe.spell->Id, id);
            return false;
        }
        uint64 value = uint64(item->SellPrice ? item->SellPrice : fallback) * count;
        if (value > limit - material)
            return false;
        material += value;
    }
    uint32 rounded = 0;
    if (!RoundedPrice(material, multiplier, rounded) || rounded > uint32(std::numeric_limits<int32>::max()) - fee)
        return false;
    total = fee + rounded;
    return true;
}

std::string FormatMoney(uint32 amount)
{
    std::string result;
    auto add = [&](uint32 value, char const* suffix)
    {
        if (!value)
            return;
        if (!result.empty())
            result += " ";
        result += std::to_string(value) + suffix;
    };
    add(amount / 10000, "g");
    add(amount / 100 % 100, "s");
    add(amount % 100, "c");
    return result.empty() ? "0c" : result;
}

uint64 CarriedReagentCount(Player* player, uint32 entry)
{
    uint64 count = 0;
    auto add = [&](Item* item)
    {
        if (item && item->GetEntry() == entry && !item->IsInTrade())
            count += item->GetCount();
    };
    for (uint8 slot = INVENTORY_SLOT_ITEM_START; slot < INVENTORY_SLOT_ITEM_END; ++slot)
        add(player->GetItemByPos(INVENTORY_SLOT_BAG_0, slot));
    for (uint8 slot = KEYRING_SLOT_START; slot < CURRENCYTOKEN_SLOT_END; ++slot)
        add(player->GetItemByPos(INVENTORY_SLOT_BAG_0, slot));
    for (uint8 slot = INVENTORY_SLOT_BAG_START; slot < INVENTORY_SLOT_BAG_END; ++slot)
        if (Bag* bag = player->GetBagByPos(slot))
            for (uint32 i = 0; i < bag->GetBagSize(); ++i)
                add(bag->GetItemByPos(i));
    return count;
}

void Error(Player* player, char const* message)
{
    ClearGossipMenuFor(player);
    CloseGossipMenuFor(player);
    if (State* state = player->CustomData.Get<State>(StateKey))
    {
        state->trainer.Clear();
        state->item.Clear();
        state->spell = 0;
        state->items.clear();
        state->spells.clear();
    }
    ChatHandler(player->GetSession()).SendSysMessage(message);
}

bool AddOption(Player* player, State& state, std::string const& text, uint32 action,
    std::string const& confirmation = "")
{
    if (state.nextId >= uint32(std::numeric_limits<int32>::max()))
    {
        LOG_ERROR("module", "Bygdok enchanting: gossip option identifier exhausted for player {}", player->GetGUID().ToString());
        return false;
    }
    player->PlayerTalkClass->GetGossipMenu().AddMenuItem(int32(state.nextId++), GOSSIP_ICON_CHAT,
        text, Sender, action, confirmation, 0);
    return true;
}

void SendMenu(Player* player, Creature* creature)
{
    SendGossipMenuFor(player, DEFAULT_GOSSIP_MESSAGE, creature->GetGUID());
}

std::string ColoredItemName(ItemTemplate const& item)
{
    if (item.Quality >= MAX_ITEM_QUALITY)
    {
        LOG_ERROR("module", "Bygdok enchanting: item {} has invalid quality {}", item.ItemId, item.Quality);
        return item.Name1;
    }
    std::ostringstream text;
    text << "|c" << std::hex << ItemQualityColors[item.Quality] << item.Name1 << "|r";
    return text.str();
}

std::string EnchantmentDescription(SpellItemEnchantmentEntry const* enchantment)
{
    if (enchantment && enchantment->description[0] && *enchantment->description[0])
        return enchantment->description[0];
    return "";
}

std::string CurrentEnchantment(uint32 id)
{
    if (!id)
        return "Not enchanted";
    std::string description = EnchantmentDescription(sSpellItemEnchantmentStore.LookupEntry(id));
    return description.empty() ? "Currently enchanted" : "Current enchantment: " + description;
}

std::string RecipeName(Recipe const& recipe)
{
    std::string name = recipe.spell->SpellName[0];
    std::string description = EnchantmentDescription(recipe.enchantment);
    if (!description.empty() && name.find(description) == std::string::npos)
        name += " (" + description + ")";
    return name;
}

std::string ReagentList(Recipe const& recipe, char const* separator)
{
    std::string result;
    for (auto const& [id, count] : recipe.reagents)
    {
        ItemTemplate const* item = sObjectMgr->GetItemTemplate(id);
        if (!item)
        {
            LOG_ERROR("module", "Bygdok enchanting: spell {} reagent {} is missing", recipe.spell->Id, id);
            return "";
        }
        if (!result.empty())
            result += separator;
        result += std::to_string(count) + " x " + item->Name1;
    }
    return result;
}

void Items(Player* player, Creature* creature, State& state, uint32 page)
{
    state.item.Clear();
    state.spell = 0;
    state.items.clear();
    auto add = [&](Item* item)
    {
        if (!item)
            return;
        for (Recipe const& recipe : BygdokEnchanting::Catalogue())
            if (Eligible(player, item, recipe))
            {
                state.items.push_back(item->GetGUID());
                break;
            }
    };
    for (uint8 slot = EQUIPMENT_SLOT_START; slot < INVENTORY_SLOT_ITEM_END; ++slot)
        add(player->GetItemByPos(INVENTORY_SLOT_BAG_0, slot));
    for (uint8 slot = INVENTORY_SLOT_BAG_START; slot < INVENTORY_SLOT_BAG_END; ++slot)
        if (Bag* bag = player->GetBagByPos(slot))
            for (uint32 i = 0; i < bag->GetBagSize(); ++i)
                add(bag->GetItemByPos(i));
    state.page = page;
    ClearGossipMenuFor(player);
    for (uint32 i = page * PageSize; i < state.items.size() && i < (page + 1) * PageSize; ++i)
        if (Item* item = player->GetItemByGuid(state.items[i]))
            AddOption(player, state, ColoredItemName(*item->GetTemplate()) + " (" +
                CurrentEnchantment(item->GetEnchantmentId(PERM_ENCHANTMENT_SLOT)) + ")",
                SelectItem + i * 10);
    if (page)
        AddOption(player, state, "Previous page", Page + (page - 1) * 10);
    if ((page + 1) * PageSize < state.items.size())
        AddOption(player, state, "Next page", Page + (page + 1) * 10);
    if (state.items.empty())
        AddOption(player, state, "No eligible equipment is available.", Back);
    SendMenu(player, creature);
}

void Spells(Player* player, Creature* creature, State& state, uint32 page)
{
    Item* item = player->GetItemByGuid(state.item);
    if (!item || item->GetEnchantmentId(PERM_ENCHANTMENT_SLOT) != state.oldEnchant)
        return Error(player, "The selected item changed. Please start again.");
    state.spells.clear();
    for (Recipe const& recipe : BygdokEnchanting::Catalogue())
        if (Eligible(player, item, recipe))
            state.spells.push_back(recipe.spell->Id);
    state.page = page;
    state.spell = 0;
    ClearGossipMenuFor(player);
    for (uint32 i = page * PageSize; i < state.spells.size() && i < (page + 1) * PageSize; ++i)
        if (Recipe const* recipe = FindRecipe(state.spells[i]))
            AddOption(player, state, RecipeName(*recipe), SelectRecipe + i * 10);
    if (page)
        AddOption(player, state, "Previous page", Page + (page - 1) * 10);
    if ((page + 1) * PageSize < state.spells.size())
        AddOption(player, state, "Next page", Page + (page + 1) * 10);
    AddOption(player, state, "Choose another item", Back);
    SendMenu(player, creature);
}

void Quote(Player* player, Creature* creature, State& state, Recipe const& recipe)
{
    Item* item = player->GetItemByGuid(state.item);
    if (!Eligible(player, item, recipe) || item->GetEnchantmentId(PERM_ENCHANTMENT_SLOT) != state.oldEnchant)
        return Error(player, "The item or enchantment is no longer eligible.");
    if (!ServicePrice(recipe, state.quotedFee))
    {
        LOG_ERROR("module", "Bygdok enchanting: cannot calculate service fee for spell {}", recipe.spell->Id);
        return Error(player, "The service fee is unavailable.");
    }
    std::string materials = ReagentList(recipe, ", ");
    if (materials.empty())
        return Error(player, "Required material information is unavailable.");
    state.trainerPriceAvailable = Price(recipe, state.quotedFee, state.quotedTotal);
    state.spell = recipe.spell->Id;
    std::string confirm = RecipeName(recipe) + " on " + item->GetTemplate()->Name1 +
        ".\n" + CurrentEnchantment(state.oldEnchant) +
        (state.oldEnchant ? ". This enchantment will be replaced." : ".") +
        "\nMaterials: " + materials + "\n";
    ClearGossipMenuFor(player);
    AddOption(player, state, "I supply materials (" + FormatMoney(state.quotedFee) + "): " + materials,
        PayWithMaterials, confirm + "Service fee: " + FormatMoney(state.quotedFee) + ".");
    if (state.trainerPriceAvailable)
        AddOption(player, state, "Trainer supplies materials (" + FormatMoney(state.quotedTotal) + ")",
            PayWithGold, confirm + "Total: " + FormatMoney(state.quotedTotal) + ".");
    else
    {
        LOG_ERROR("module", "Bygdok enchanting: cannot price materials for spell {}", recipe.spell->Id);
        ChatHandler(player->GetSession()).SendSysMessage("Trainer-supplied materials are unavailable: pricing data is missing or invalid.");
    }
    AddOption(player, state, "Back to enchantments", Back);
    SendMenu(player, creature);
}

void Purchase(Player* player, Creature* creature, State& state, bool ownMaterials)
{
    Recipe const* recipe = FindRecipe(state.spell);
    Item* item = player->GetItemByGuid(state.item);
    uint32 total = 0, fee = 0;
    if (!recipe || !Eligible(player, item, *recipe) ||
        item->GetEnchantmentId(PERM_ENCHANTMENT_SLOT) != state.oldEnchant ||
        !ServicePrice(*recipe, fee) || state.quotedFee != fee ||
        (!ownMaterials && (!state.trainerPriceAvailable ||
            !Price(*recipe, state.quotedFee, total) || total != state.quotedTotal)))
        return Error(player, "The selection or price changed. Please start again.");
    uint32 cost = ownMaterials ? state.quotedFee : total;
    if (!player->HasEnoughMoney(cost))
    {
        std::string message = "You do not have enough money. Required: " + FormatMoney(cost) + ".";
        return Error(player, message.c_str());
    }
    if (ownMaterials)
        for (auto const& [id, count] : recipe->reagents)
            if (id == item->GetEntry() || CarriedReagentCount(player, id) < count)
                return Error(player, "You do not have all required materials in your bags.");

    ClearGossipMenuFor(player);
    state.spell = 0;
    if (!player->ModifyMoney(-int32(cost)))
        return Error(player, "Payment failed.");
    if (ownMaterials)
        for (auto const& [id, count] : recipe->reagents)
            player->DestroyItemCount(id, count, true);
    player->ApplyEnchantment(item, PERM_ENCHANTMENT_SLOT, false);
    item->SetEnchantment(PERM_ENCHANTMENT_SLOT, recipe->enchantment->ID, 0, 0, creature->GetGUID());
    player->ApplyEnchantment(item, PERM_ENCHANTMENT_SLOT, true);
    player->RemoveTradeableItem(item);
    item->ClearSoulboundTradeable(player);
    CloseGossipMenuFor(player);
    ChatHandler(player->GetSession()).SendSysMessage("Your item has been enchanted.");
}

class EnchantingWorld : public WorldScript
{
public:
    EnchantingWorld() : WorldScript("BygdokEnchantingConfig") { }
    void OnAfterConfigLoad(bool reload) override
    {
        enabled = sConfigMgr->GetOption<bool>("BygdokEnchanting.Enable", false);
        auto loadMarkup = [](char const* key, char const* fallback, std::atomic<uint64>& target)
        {
            std::string text = sConfigMgr->GetOption<std::string>(key, fallback);
            uint64 value = 0;
            if (!ParseMarkup(text, value))
                LOG_ERROR("module", "Bygdok enchanting: invalid {} '{}'; affected pricing is disabled", key, text);
            target = value;
        };
        loadMarkup("EnchanterNPC.ServiceMarkup", "1.30", serviceMarkup);
        loadMarkup("EnchanterNPC.MaterialMarkup", "300.0", materialMarkup);
        std::string fallback = sConfigMgr->GetOption<std::string>("EnchanterNPC.ReagentFallbackPrice", "1");
        uint32 fallbackValue = 0;
        if (!ParseFallbackPrice(fallback, fallbackValue))
            LOG_ERROR("module", "Bygdok enchanting: invalid EnchanterNPC.ReagentFallbackPrice '{}'; fallback pricing is disabled", fallback);
        reagentFallbackPrice = fallbackValue;
        if (reload)
            LOG_INFO("module", "Bygdok enchanting: restart the realm after changing the enable setting to refresh trainer flags");
    }
};

class EnchantingCreature : public AllCreatureScript
{
public:
    EnchantingCreature() : AllCreatureScript("BygdokEnchantingTrainers") { }
    void OnCreatureAddWorld(Creature* creature) override
    {
        if (enabled && IsEnchantingTrainer(creature))
            creature->SetNpcFlag(UNIT_NPC_FLAG_GOSSIP);
    }
    bool CanCreatureGossipSelect(Player* player, Creature* creature, uint32 sender, uint32 action) override
    {
        if (sender != Sender)
            return false;
        if (!enabled || !IsEnchantingTrainer(creature) ||
            player->GetNPCIfCanInteractWith(creature->GetGUID(), UNIT_NPC_FLAG_TRAINER) != creature)
        {
            Error(player, "The enchanting service is unavailable.");
            return true;
        }
        State& state = *player->CustomData.GetDefault<State>(StateKey);
        if (action == Start)
        {
            state.trainer = creature->GetGUID();
            Items(player, creature, state, 0);
            return true;
        }
        if (state.trainer != creature->GetGUID())
        {
            Error(player, "The enchanting session expired.");
            return true;
        }
        uint32 kind = action % 10;
        uint32 index = action / 10;
        if (kind == SelectItem && !state.item && index < state.items.size())
        {
            Item* item = player->GetItemByGuid(state.items[index]);
            if (!item)
                Error(player, "The selected item is no longer available.");
            else
            {
                state.item = item->GetGUID();
                state.oldEnchant = item->GetEnchantmentId(PERM_ENCHANTMENT_SLOT);
                Spells(player, creature, state, 0);
            }
        }
        else if (kind == SelectRecipe && state.item && !state.spell && index < state.spells.size())
        {
            if (Recipe const* recipe = FindRecipe(state.spells[index]))
                Quote(player, creature, state, *recipe);
            else
                Error(player, "The selected enchantment is unavailable.");
        }
        else if (kind == Page && !state.spell && index <= state.page + 1)
        {
            if (state.item)
                Spells(player, creature, state, index);
            else
                Items(player, creature, state, index);
        }
        else if (action == Back)
        {
            if (state.spell)
                Spells(player, creature, state, 0);
            else
                Items(player, creature, state, 0);
        }
        else if ((action == PayWithMaterials || action == PayWithGold) && state.spell)
            Purchase(player, creature, state, action == PayWithMaterials);
        else
            Error(player, "The enchanting selection expired.");
        return true;
    }
};

class EnchantingPlayer : public PlayerScript
{
public:
    EnchantingPlayer() : PlayerScript("BygdokEnchantingPlayer", {PLAYERHOOK_ON_BEFORE_SEND_GOSSIP_MENU}) { }
    void OnPlayerBeforeSendGossipMenu(Player* player, ObjectGuid source) override
    {
        if (!enabled)
            return;
        Creature* creature = player->GetNPCIfCanInteractWith(source, UNIT_NPC_FLAG_TRAINER);
        if (!IsEnchantingTrainer(creature))
            return;
        GossipMenu& menu = player->PlayerTalkClass->GetGossipMenu();
        for (auto const& [id, item] : menu.GetMenuItems())
            if (item.Sender == Sender)
                return;
        if (menu.GetMenuItemCount() >= GOSSIP_MAX_MENU_ITEMS)
        {
            LOG_ERROR("module", "Bygdok enchanting: trainer {} gossip menu is full", creature->GetEntry());
            return;
        }
        menu.AddMenuItem(-1, GOSSIP_ICON_CHAT, "I would like to enchant my equipment.", Sender, Start, "", 0);
    }
};
}

void AddSC_BygdokEnchantingService()
{
    new EnchantingWorld();
    new EnchantingCreature();
    new EnchantingPlayer();
}
