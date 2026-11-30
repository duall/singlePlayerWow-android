/*
 * This file is part of the mod-playerbots module for AzerothCore. See AUTHORS file for Copyright
 * information; released under GNU GPL v2 license, redistribute/modify under version 2 of the License,
 * or (at your option) any later version.
 */

#include "AcceptInvitationAction.h"
#include "Event.h"
#include "ObjectAccessor.h"
#include "PlayerbotAIConfig.h"
#include "PlayerbotSecurity.h"
#include "PlayerbotTextMgr.h"
#include "Playerbots.h"
#include "StallDiagnostics.h"
#include "WorldPacket.h"

bool AcceptInvitationAction::Execute(Event /*event*/)
{
    auto trace = [this](char const* stage)
    {
        if (BygdokDiagnostics::Enabled())
            LOG_INFO("server", "BYGDOK_INVITE stage={} bot={} guid={}", stage, bot->GetName(), bot->GetGUID().ToString());
    };
    BygdokDiagnostics::Scope diagnostic("bot-accept-invitation", BygdokDiagnostics::Enabled() ?
        "bot=" + bot->GetName() + " guid=" + bot->GetGUID().ToString() : "");
    trace("action-start");
    Group* grp = bot->GetGroupInvite();
    if (!grp)
    {
        trace("no-pending-invite");
        return false;
    }
    Player* inviter = ObjectAccessor::FindPlayer(grp->GetLeaderGUID());
    if (!inviter)
    {
        trace("inviter-not-found");
        return false;
    }

    if (!botAI->GetSecurity()->CheckLevelFor(PLAYERBOT_SECURITY_INVITE, false, inviter))
    {
        trace("security-denied");
        WorldPacket data(SMSG_GROUP_DECLINE, 10);
        data << bot->GetName();
        inviter->SendDirectMessage(&data);
        bot->UninviteFromGroup();
        return false;
    }

    if (bot->isAFK() && !IsSelfBot(bot))
        bot->ToggleAFK();

    WorldPacket p;
    uint32 roles_mask = 0;
    p << roles_mask;
    trace("core-accept-start");
    bot->GetSession()->HandleGroupAcceptOpcode(p);

    if (!bot->GetGroup() || !bot->GetGroup()->IsMember(inviter->GetGUID()))
    {
        trace("core-accept-failed");
        return false;
    }
    trace("accepted");

    if (sRandomPlayerbotMgr.IsRandomBot(bot))
        botAI->SetMaster(inviter);
    // else
    // PlayerbotRepository::instance().Save(botAI);

    botAI->ResetStrategies();
    botAI->ChangeStrategy("+follow,-lfg,-bg", BOT_STATE_NON_COMBAT);
    botAI->Reset();

    botAI->TellMaster(PlayerbotTextMgr::instance().GetBotTextOrDefault("hello", "Hello", {}));

    if (sPlayerbotAIConfig.SummonWhenGroup && bot->GetDistance(inviter) > sPlayerbotAIConfig.SightDistance)
    {
        Teleport(inviter, bot, true);
    }
    trace("action-complete");
    return true;
}
