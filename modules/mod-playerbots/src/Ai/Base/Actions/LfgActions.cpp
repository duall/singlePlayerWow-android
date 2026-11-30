/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "LfgActions.h"
#include "AiFactory.h"
#include "ItemVisitors.h"
#include "LFGMgr.h"
#include "LfgDiagnostics.h"
#include "Opcodes.h"
#include "Playerbots.h"
#include "RandomPlayerbotMgr.h"
#include "StallDiagnostics.h"
#include "World.h"
#include "WorldPacket.h"

#if __has_include("lfg_expansion_rules.h")
#include "lfg_expansion_rules.h"
#endif

using namespace lfg;

namespace
{
    constexpr uint8 CLASSIC_MAX_LEVEL = 60;
    constexpr uint8 TBC_MAX_LEVEL = 70;

    bool IsExpansionOutleveled(LFGDungeonEntry const* dungeon, uint8 level)
    {
        // Seasonal bosses keep their original expansion but are level 78-82.
        if (dungeon->Flags & LFG_FLAG_SEASONAL)
            return false;

        switch (dungeon->ExpansionLevel)
        {
            case EXPANSION_CLASSIC:
                return level > CLASSIC_MAX_LEVEL;
            case EXPANSION_THE_BURNING_CRUSADE:
                return level > TBC_MAX_LEVEL;
            default:
                return false;
        }
    }
}

bool LfgJoinAction::Execute(Event /*event*/) { return JoinLFG(); }

uint32 LfgJoinAction::GetRoles()
{
    if (!RandomPlayerbotMgr::instance().IsRandomBot(bot))
    {
        if (PlayerbotAI::IsTank(bot))
            return PLAYER_ROLE_TANK;
        if (PlayerbotAI::IsHeal(bot))
            return PLAYER_ROLE_HEALER;
        else
            return PLAYER_ROLE_DAMAGE;
    }

    uint8 spec = AiFactory::GetPlayerSpecTab(bot);
    switch (bot->getClass())
    {
        case CLASS_DRUID:
            if (spec == 2)
                return PLAYER_ROLE_HEALER;
            else if (spec == 1 && bot->HasAura(16931) /* thick hide */)
                return PLAYER_ROLE_TANK;
            else
                return PLAYER_ROLE_DAMAGE;
            break;
        case CLASS_PALADIN:
            if (spec == 1)
                return PLAYER_ROLE_TANK;
            else if (!spec)
                return PLAYER_ROLE_HEALER;
            else
                return PLAYER_ROLE_DAMAGE;
            break;
        case CLASS_PRIEST:
            if (spec != 2)
                return PLAYER_ROLE_HEALER;
            else
                return PLAYER_ROLE_DAMAGE;
            break;
        case CLASS_SHAMAN:
            if (spec == 2)
                return PLAYER_ROLE_HEALER;
            else
                return PLAYER_ROLE_DAMAGE;
            break;
        case CLASS_WARRIOR:
            if (spec == 2)
                return PLAYER_ROLE_TANK;
            else
                return PLAYER_ROLE_DAMAGE;
            break;
        case CLASS_DEATH_KNIGHT:
            if (spec == 0)
                return PLAYER_ROLE_TANK;
            else
                return PLAYER_ROLE_DAMAGE;
            break;

        default:
            return PLAYER_ROLE_DAMAGE;
            break;
    }

    return PLAYER_ROLE_DAMAGE;
}

bool LfgJoinAction::JoinLFG()
{
    auto traceJoin = [&](char const* reason)
    {
        if (BygdokLfgDiagnostics::Permit("bot-join:" + bot->GetGUID().ToString()))
            LOG_INFO("server", "BYGDOK_LFG_BOT_JOIN bot={} guid={} level={} class={} reason={}",
                bot->GetName(), bot->GetGUID().ToString(), bot->GetLevel(), bot->getClass(), reason);
    };
    // check if already in lfg
    LfgState state = sLFGMgr->GetState(bot->GetGUID());
    if (state != LFG_STATE_NONE)
    {
        traceJoin("already-in-lfg");
        return false;
    }

    /*ItemCountByQuality visitor;
    IterateItems(&visitor, ITERATE_ITEMS_IN_EQUIP);
    bool random = urand(0, 100) < 20;
    bool heroic = urand(0, 100) < 50 &&
                  (visitor.count[ITEM_QUALITY_EPIC] >= 3 || visitor.count[ITEM_QUALITY_RARE] >= 10) &&
                  bot->GetLevel() >= 70;
    bool rbotAId = !heroic && (urand(0, 100) < 50 && visitor.count[ITEM_QUALITY_EPIC] >= 5 &&
                               (bot->GetLevel() == 60 || bot->GetLevel() == 70 || bot->GetLevel() == 80));*/

    LfgDungeonSet list;
    std::vector<uint32> selected;

    std::vector<uint32> dungeons = RandomPlayerbotMgr::instance().LfgDungeons[bot->GetTeamId()];
    if (!dungeons.size())
    {
        traceJoin("no-player-dungeon-demand");
        return false;
    }

    uint32 invalid = 0, levelFiltered = 0, expansionFiltered = 0;
    for (std::vector<uint32>::iterator i = dungeons.begin(); i != dungeons.end(); ++i)
    {
        LFGDungeonEntry const* dungeon = sLFGDungeonStore.LookupEntry(*i);
        if (!dungeon || (dungeon->TypeID != LFG_TYPE_RANDOM && dungeon->TypeID != LFG_TYPE_DUNGEON &&
                         dungeon->TypeID != LFG_TYPE_HEROIC && dungeon->TypeID != LFG_TYPE_RAID))
        {
            ++invalid;
            continue;
        }

        auto const& botLevel = bot->GetLevel();

        uint32 minLevel = dungeon->MinLevel;
        uint32 maxLevel = dungeon->MaxLevel;
#if __has_include("lfg_expansion_rules.h")
        if (dungeon->TypeID == LFG_TYPE_RANDOM)
            LfgExpansion::BotRandomLevelRange(LfgExpansion::GetSettings(), dungeon->ID, minLevel, maxLevel);
#endif
        if ((minLevel && (botLevel < minLevel || botLevel > maxLevel)) ||
            (botLevel > dungeon->MinLevel + 10 && dungeon->TypeID == LFG_TYPE_DUNGEON))
        {
            ++levelFiltered;
            continue;
        }

        // LFG level ranges run past the expansion cap: Stratholme is 55-65.
        if (!sPlayerbotAIConfig.RandomBotJoinLfgOutleveledExpansion && IsExpansionOutleveled(dungeon, botLevel))
        {
            ++expansionFiltered;
            continue;
        }

        selected.push_back(dungeon->ID);
        list.insert(dungeon->ID);
    }

    if (!selected.size())
    {
        if (BygdokLfgDiagnostics::Permit("bot-join:" + bot->GetGUID().ToString()))
            LOG_INFO("server", "BYGDOK_LFG_BOT_JOIN bot={} guid={} level={} reason=no-eligible-demand candidates={} invalid={} level_filtered={} expansion_filtered={} requested={}",
                bot->GetName(), bot->GetGUID().ToString(), bot->GetLevel(), dungeons.size(), invalid,
                levelFiltered, expansionFiltered, BygdokLfgDiagnostics::Ids(dungeons));
        return false;
    }

    if (list.empty())
        return false;

    bool many = list.size() > 1;
    LFGDungeonEntry const* dungeon = sLFGDungeonStore.LookupEntry(*list.begin());

    // check role for console msg
    std::string _roles = "multiple roles";
    uint32 roleMask = GetRoles();
    if (BygdokLfgDiagnostics::Permit("bot-join:" + bot->GetGUID().ToString()))
        LOG_INFO("server", "BYGDOK_LFG_BOT_JOIN bot={} guid={} level={} class={} reason=request-enqueued roles={} dungeons={}",
            bot->GetName(), bot->GetGUID().ToString(), bot->GetLevel(), bot->getClass(), roleMask,
            BygdokLfgDiagnostics::Ids(list));
    if (roleMask & PLAYER_ROLE_TANK)
        _roles = "TANK";

    if (roleMask & PLAYER_ROLE_HEALER)
        _roles = "HEAL";

    if (roleMask & PLAYER_ROLE_DAMAGE)
        _roles = "DPS";

    LOG_INFO("playerbots", "Bot {} {}:{} <{}>: queues LFG, Dungeon as {} ({})", bot->GetGUID().ToString().c_str(),
             bot->GetTeamId() == TEAM_ALLIANCE ? "A" : "H", bot->GetLevel(), bot->GetName().c_str(), _roles,
             many ? "several dungeons" : dungeon->Name[0]);

    // Set RbotAId Browser comment
    std::string const _gs = std::to_string(botAI->GetEquipGearScore(bot/*, false, false*/));

    // JoinLfg is not threadsafe, so make packet and queue into session
    // sLFGMgr->JoinLfg(bot, roleMask, list, _gs);

    WorldPacket* data = new WorldPacket(CMSG_LFG_JOIN);
    *data << (uint32)roleMask;
    *data << (bool)false;
    *data << (bool)false;
    // Slots
    *data << (uint8)(list.size());
    for (uint32 dungeon : list)
        *data << (uint32)dungeon;
    // Needs
    *data << (uint8)3 << (uint8)0 << (uint8)0 << (uint8)0;
    *data << _gs;
    bot->GetSession()->QueuePacket(data);

    return true;
}

bool LfgRoleCheckAction::Execute(Event /*event*/)
{
    if (bot->GetGroup())
    {
        uint32 newRoles = GetRoles();
        // if (currentRoles == newRoles)
        //     return false;

        WorldPacket* packet = new WorldPacket(CMSG_LFG_SET_ROLES);
        *packet << (uint8)newRoles;
        bot->GetSession()->QueuePacket(packet);
        // sLFGMgr->SetRoles(bot->GetGUID(), newRoles);
        // sLFGMgr->UpdateRoleCheck(group->GetGUID(), bot->GetGUID(), newRoles);

        LOG_INFO("playerbots", "Bot {} {}:{} <{}>: LFG roles checked", bot->GetGUID().ToString().c_str(),
                 bot->GetTeamId() == TEAM_ALLIANCE ? "A" : "H", bot->GetLevel(), bot->GetName().c_str());

        return true;
    }

    return false;
}

bool LfgAcceptAction::Execute(Event event)
{
    uint32 id = AI_VALUE(uint32, "lfg proposal");
    bool pending = true;
    if (!event.getPacket().empty())
    {
        WorldPacket p(event.getPacket());
        uint32 dungeonId;
        uint8 state;
        p >> dungeonId >> state >> id;
        pending = state == LFG_PROPOSAL_INITIATING;
        if (pending)
        {
            uint32 encounters;
            uint8 silent, count;
            p >> encounters >> silent >> count;
            bool foundSelf = false;
            for (uint8 i = 0; i < count; ++i)
            {
                uint32 role;
                uint8 self, inDungeon, sameGroup, answered, accepted;
                p >> role >> self >> inDungeon >> sameGroup >> answered >> accepted;
                if (self)
                {
                    foundSelf = true;
                    pending = !answered;
                }
            }
            if (!foundSelf)
                LOG_ERROR("playerbots", "LFG proposal {} has no self participant for bot {}", id, bot->GetName());
            pending = pending && foundSelf;
        }
    }

    botAI->GetAiObjectContext()->GetValue<uint32>("lfg proposal")->Set(0);
    if (!botAI->TryRespondToLfgProposal(id, pending))
        return false;

    bool accept = !bot->IsInCombat() && !bot->isDead();
    BygdokDiagnostics::Scope response("bot-lfg-response", BygdokDiagnostics::Enabled() ?
        "proposal=" + std::to_string(id) + " accept=" + std::to_string(accept) +
        " combat=" + std::to_string(bot->IsInCombat()) + " dead=" + std::to_string(bot->isDead()) : "");
    if (BygdokDiagnostics::Enabled())
        LOG_INFO("server", "BYGDOK_LFG_RESPONSE bot={} proposal={} accept={} combat={} dead={}",
            bot->GetName(), id, accept, bot->IsInCombat(), bot->isDead());
    WorldPacket* packet = new WorldPacket(CMSG_LFG_PROPOSAL_RESULT);
    *packet << id << accept;
    bot->GetSession()->QueuePacket(packet);

    if (!accept)
        return true;

    bot->ClearUnitState(UNIT_STATE_ALL_STATE);
    if (RandomPlayerbotMgr::instance().IsRandomBot(bot) && !bot->GetGroup())
    {
        {
            BygdokDiagnostics::Scope phase("bot-lfg-refresh");
            // Refresh supplies and health without changing the matched role.
            RandomPlayerbotMgr::instance().Refresh(bot, false);
        }
        {
            BygdokDiagnostics::Scope phase("bot-lfg-reset-strategies");
            botAI->ResetStrategies();
        }
    }

    {
        BygdokDiagnostics::Scope phase("bot-lfg-reset");
        botAI->Reset();
    }
    return true;
}

bool LfgLeaveAction::Execute(Event /*event*/)
{
    // Don't leave if lfg strategy enabled
    // if (botAI->HasStrategy("lfg", BOT_STATE_NON_COMBAT))
    //    return false;

    // Don't leave if already invited / in dungeon
    if (sLFGMgr->GetState(bot->GetGUID()) > LFG_STATE_QUEUED)
        return false;

    // Don't drop a queue we deliberately joined. The "seldom" tick (RandomTrigger, ~300s)
    // otherwise pulls random bots straight back out, so LFGQueue::CheckCompatibility never
    // sees a role-complete pool that holds still long enough to form a group. Turning
    // RandomBotJoinLfg off still lets whoever is mid-queue fall through and leave.
    // Config bool is tested first so the O(currentBots) IsRandomBot() scan is skipped
    // whenever the feature is disabled.
    if (sPlayerbotAIConfig.RandomBotJoinLfg && RandomPlayerbotMgr::instance().IsRandomBot(bot))
        return false;

    WorldPacket* packet = new WorldPacket(CMSG_LFG_LEAVE);
    bot->GetSession()->QueuePacket(packet);
    // sLFGMgr->LeaveLfg(bot->GetGUID());
    return true;
}

bool LfgLeaveAction::isUseful() { return true; }

bool LfgTeleportAction::Execute(Event event)
{
    bool out = false;

    WorldPacket p(event.getPacket());
    if (!p.empty())
    {
        p.rpos(0);
        p >> out;
    }

    bot->ClearUnitState(UNIT_STATE_ALL_STATE);

    WorldPacket* packet = new WorldPacket(CMSG_LFG_TELEPORT);
    *packet << out;
    bot->GetSession()->QueuePacket(packet);
    // sLFGMgr->TeleportPlayer(bot, out);

    return true;
}

bool LfgJoinAction::isUseful()
{
    auto decision = [&](char const* reason, bool useful)
    {
        if (BygdokLfgDiagnostics::Permit("bot-lfg-evaluation:" + bot->GetGUID().ToString()))
            LOG_INFO("server", "BYGDOK_LFG_BOT_EVALUATION bot={} guid={} level={} class={} useful={} reason={}",
                bot->GetName(), bot->GetGUID().ToString(), bot->GetLevel(), bot->getClass(), useful, reason);
        return useful;
    };
    if (!sPlayerbotAIConfig.RandomBotJoinLfg)
    {
        // botAI->ChangeStrategy("-lfg", BOT_STATE_NON_COMBAT);
        return decision("autoqueue-disabled", false);
    }

    if (bot->GetLevel() < 15)
        return decision("below-level-15", false);

    // Don't use for SelfBots (a real player is at the keyboard).
    if (IsSelfBot(bot))
        return decision("self-bot", false);

    if (bot->GetGroup() && bot->GetGroup()->GetLeaderGUID() != bot->GetGUID())
    {
        // botAI->ChangeStrategy("-lfg", BOT_STATE_NON_COMBAT);
        return decision("not-group-leader", false);
    }

    if (bot->IsBeingTeleported())
        return decision("teleporting", false);

    if (bot->InBattleground())
        return decision("battleground", false);

    if (bot->InBattlegroundQueue())
        return decision("battleground-queue", false);

    if (bot->isDead())
        return decision("dead", false);

    if (!RandomPlayerbotMgr::instance().IsRandomBot(bot))
        return decision("not-random-bot", false);

    Map* map = bot->GetMap();
    if (map && map->Instanceable())
        return decision("instance-map", false);

    LfgState state = sLFGMgr->GetState(bot->GetGUID());
    if (state != LFG_STATE_NONE)
        return decision("already-in-lfg", false);

    return decision("eligible", true);
}
