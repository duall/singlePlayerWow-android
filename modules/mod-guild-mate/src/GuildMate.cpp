/*
 * Copyright (C) 2016+ AzerothCore <www.azerothcore.org>
 * Released under GNU GPL v2 license
 *
 * Guild Mate Module Implementation
 */

#include "GuildMate.h"

#include <algorithm>
#include "CharacterCache.h"
#include "Group.h"
#include "Config.h"
#include "DatabaseEnv.h"
#include "GameTime.h"
#include "GuildMgr.h"
#include "Map.h"
#include "MapMgr.h"
#include "ObjectAccessor.h"
#include "PlayerbotAI.h"
#include "PlayerbotAIConfig.h"
#include "PlayerbotFactory.h"
#include "Playerbots.h"
#include "Position.h"
#include "Random.h"
#include "RandomPlayerbotMgr.h"
#include "ScriptMgr.h"
#include "StallDiagnostics.h"
#include "WorldScript.h"
#include "WorldSession.h"
#include "WorldSessionMgr.h"

GuildMateMgr::GuildMateMgr()
    : PlayerbotHolder(),
      enabled(false),
      startupDelay(60),
      loginBatchSize(5),
      loginBatchDelay(1000),
      excludeRandomBotAccounts(true),
      includeOfflineOnly(true),
      teleportOnLogin(true),
      periodicTeleport(true),
      initialized(false),
      loginStarted(false),
      loginStartTime(0),
      lastBatchTime(0),
      loginQueueIndex(0)
{
}

GuildMateMgr::~GuildMateMgr()
{
}

void GuildMateMgr::Initialize()
{
    if (initialized)
        return;

    // Load configuration
    enabled = sConfigMgr->GetOption<bool>("GuildMate.Enable", true);
    startupDelay = sConfigMgr->GetOption<uint32>("GuildMate.StartupDelay", 60);
    loginBatchSize = sConfigMgr->GetOption<uint32>("GuildMate.LoginBatchSize", 5);
    loginBatchDelay = sConfigMgr->GetOption<uint32>("GuildMate.LoginBatchDelay", 1000);
    guildIds = sConfigMgr->GetOption<std::string>("GuildMate.GuildIds", "");
    excludeRandomBotAccounts = sConfigMgr->GetOption<bool>("GuildMate.ExcludeRandomBotAccounts", true);
    includeOfflineOnly = sConfigMgr->GetOption<bool>("GuildMate.IncludeOfflineOnly", true);
    teleportOnLogin = sConfigMgr->GetOption<bool>("GuildMate.TeleportOnLogin", true);
    periodicTeleport = sConfigMgr->GetOption<bool>("GuildMate.PeriodicTeleport", true);

    if (!enabled)
    {
        LOG_INFO("module.guildmate", "Guild Mate: Module is disabled");
        initialized = true;
        return;
    }

    // Check if Playerbots is enabled
    if (!sPlayerbotAIConfig.Enabled && !sPlayerbotAIConfig.RandomBotAutologin)
    {
        LOG_ERROR("module.guildmate", "Guild Mate: Playerbots module is not enabled. Guild Mate requires Playerbots.");
        enabled = false;
        initialized = true;
        return;
    }

    // Load excluded accounts from database
    LoadExcludedAccounts();

    LOG_INFO("module.guildmate", "Guild Mate: Initialized with startup delay {} seconds", startupDelay);

    initialized = true;
}

void GuildMateMgr::LoadExcludedAccounts()
{
    excludedAccounts.clear();

    QueryResult result = CharacterDatabase.Query("SELECT account_id FROM guildmate_excluded_accounts");
    if (result)
    {
        do
        {
            Field* fields = result->Fetch();
            uint32 accountId = fields[0].Get<uint32>();
            excludedAccounts.insert(accountId);
        } while (result->NextRow());

        LOG_INFO("module.guildmate", "Guild Mate: Loaded {} excluded accounts", excludedAccounts.size());
    }
}

void GuildMateMgr::StartLogin()
{
    if (!enabled || loginStarted)
        return;

    loginStarted = true;
    loginStartTime = time(nullptr);
    lastBatchTime = 0;

    LoadEligibleCharacters();

    if (eligibleCharacters.empty())
    {
        LOG_INFO("module.guildmate", "Guild Mate: No eligible characters found for auto-login");
        return;
    }

    LOG_INFO("module.guildmate", "Guild Mate: Discovered {} eligible characters for autonomous login",
             eligibleCharacters.size());
    LOG_INFO("module.guildmate", "Guild Mate: {} characters queued for autonomous login", eligibleCharacters.size());
}

void GuildMateMgr::LoadEligibleCharacters()
{
    eligibleCharacters.clear();
    guildMateGuids.clear();

    // First try to load from guild IDs if specified
    if (!guildIds.empty())
    {
        std::vector<uint32> parsedGuildIds;
        std::stringstream ss(guildIds);
        std::string item;
        while (std::getline(ss, item, ','))
        {
            try
            {
                uint32 guildId = std::stoul(item);
                if (guildId > 0)
                    parsedGuildIds.push_back(guildId);
            }
            catch (...)
            {
                LOG_WARN("module.guildmate", "Guild Mate: Invalid guild ID in configuration: {}", item);
            }
        }

        for (uint32 guildId : parsedGuildIds)
        {
            Guild* guild = sGuildMgr->GetGuildById(guildId);
            if (!guild)
            {
                LOG_WARN("module.guildmate", "Guild Mate: Guild {} not found", guildId);
                continue;
            }

            LOG_INFO("module.guildmate", "Guild Mate: Loading members from guild '{}' (ID: {})",
                     guild->GetName(), guildId);

            // Get all characters in this guild
            QueryResult result = CharacterDatabase.Query(
                "SELECT gm.guid, c.account FROM guild_member gm "
                "JOIN characters c ON gm.guid = c.guid "
                "WHERE gm.guildId = {}",
                guildId);

            if (result)
            {
                do
                {
                    Field* fields = result->Fetch();
                    ObjectGuid::LowType guid = fields[0].Get<uint32>();
                    uint32 accountId = fields[1].Get<uint32>();

                    // Skip random bot accounts if configured
                    if (excludeRandomBotAccounts && sPlayerbotAIConfig.IsInRandomAccountList(accountId))
                    {
                        continue;
                    }

                    // Skip excluded accounts (human player accounts)
                    if (excludedAccounts.find(accountId) != excludedAccounts.end())
                    {
                        continue;
                    }

                    // Skip if already online (human player currently playing)
                    if (includeOfflineOnly && IsCharacterOnline(guid))
                    {
                        continue;
                    }

                    eligibleCharacters.push_back(guid);
                    guildMateGuids.insert(guid);
                } while (result->NextRow());
            }
        }
    }
    else
    {
        LOG_ERROR("module.guildmate", "Guild Mate: GuildMate.GuildIds is not configured. "
                  "Set GuildMate.GuildIds in mod_guild_mate.conf to specify which guilds to use.");
    }

    loginQueueIndex = 0;
}

bool GuildMateMgr::IsCharacterOnline(ObjectGuid::LowType guid)
{
    ObjectGuid fullGuid = ObjectGuid::Create<HighGuid::Player>(guid);
    Player* player = ObjectAccessor::FindConnectedPlayer(fullGuid);
    return player && player->IsInWorld();
}

void GuildMateMgr::UpdateAIInternal(uint32 /*elapsed*/, bool /*minimal*/)
{
    BygdokDiagnostics::Scope diagnostic("guild-mate-update");
    if (!enabled || !initialized)
        return;

    // Wait for startup delay
    time_t uptime = GameTime::GetUptime().count();
    if (uptime < startupDelay)
    {
        SetNextCheckDelay(1000);
        return;
    }

    // Start login process after startup delay
    if (!loginStarted)
    {
        StartLogin();
    }

    TrackOnlineGuildMates();

    // Process login queue
    if (!eligibleCharacters.empty() && loginQueueIndex < eligibleCharacters.size())
    {
        uint32 nowMs = GameTime::GetGameTimeMS().count();

        // Check if enough time has passed since last batch
        if (lastBatchTime == 0 || nowMs - lastBatchTime >= loginBatchDelay)
        {
            ProcessLoginBatch();
            lastBatchTime = nowMs;
        }

        // Check more frequently while logging in
        SetNextCheckDelay(loginBatchDelay / 2);
    }
    else
    {
        // All logins complete, check less frequently
        SetNextCheckDelay(5000);

        // Periodically reconcile autonomy for all online Guild Mates
        ReconcileAutonomy();
    }

    // Bot sessions are updated by RandomPlayerbotMgr, which owns masterless bot logins.
}

void GuildMateMgr::ProcessLoginBatch()
{
    uint32 loggedIn = 0;

    while (loginQueueIndex < eligibleCharacters.size() && loggedIn < loginBatchSize)
    {
        ObjectGuid::LowType guid = eligibleCharacters[loginQueueIndex];
        loginQueueIndex++;

        // Skip if already online (could have logged in manually)
        if (IsCharacterOnline(guid))
        {
            LOG_DEBUG("module.guildmate", "Guild Mate: Skipping {} (now online)", guid);
            continue;
        }

        // Skip if already a playerbot
        ObjectGuid fullGuid = ObjectGuid::Create<HighGuid::Player>(guid);
        if (sRandomPlayerbotMgr.GetPlayerBot(fullGuid))
        {
            LOG_DEBUG("module.guildmate", "Guild Mate: Skipping {} (already a bot)", guid);
            continue;
        }

        // Log in the character with no master (0 = autonomous)
        AddPlayerBot(fullGuid, 0);
        loggedIn++;

        LOG_DEBUG("module.guildmate", "Guild Mate: Queued character {} for login", guid);
    }

    if (loggedIn > 0)
    {
        LOG_INFO("module.guildmate", "Guild Mate: Batch login {}/{} ({} this batch)",
                 loginQueueIndex, eligibleCharacters.size(), loggedIn);
    }

    // Check if login complete
    if (loginQueueIndex >= eligibleCharacters.size())
    {
        LOG_INFO("module.guildmate", "Guild Mate: all {} queued logins submitted", eligibleCharacters.size());
    }
}

Player* GuildMateMgr::FindGuildMateBot(ObjectGuid::LowType guid)
{
    // Masterless logins complete through RandomPlayerbotMgr::OnBotLogin, so that holder owns the bot
    // and its session updates. Registration there also means Playerbots' login reset has finished.
    Player* bot = sRandomPlayerbotMgr.GetPlayerBot(guid);
    if (!bot || !bot->IsInWorld() || bot->IsBeingTeleported() || !GET_PLAYERBOT_AI(bot))
        return nullptr;

    return bot;
}

void GuildMateMgr::TrackOnlineGuildMates()
{
    // Membership, not world state: bots are briefly out of the world during far teleports.
    for (auto itr = initializedGuildMates.begin(); itr != initializedGuildMates.end();)
    {
        if (!sRandomPlayerbotMgr.GetPlayerBot(*itr))
        {
            playerControlledBots.erase(*itr);
            itr = initializedGuildMates.erase(itr);
        }
        else
            ++itr;
    }

    for (ObjectGuid::LowType guid : guildMateGuids)
    {
        if (initializedGuildMates.count(guid))
            continue;

        if (Player* bot = FindGuildMateBot(guid))
            InitializeGuildMate(bot);
    }
}

void GuildMateMgr::OnBotLoginInternal(Player* const bot)
{
    // Only reached if a Guild Mate login is dispatched to this holder; normal setup is via TrackOnlineGuildMates().
    InitializeGuildMate(bot);
}

void GuildMateMgr::ProtectGuildMateGear(Player* bot)
{
    // ProcessBot() randomizes gear when this event expires, and SetValue() only lasts a day.
    // Guild Mates are real characters, so keep the event set before every ProcessBot() call.
    uint32 botId = bot->GetGUID().GetCounter();
    if (!sRandomPlayerbotMgr.GetValue(botId, "randomize"))
        sRandomPlayerbotMgr.SetValue(botId, "randomize", 1);
}

void GuildMateMgr::InitializeGuildMate(Player* bot)
{
    if (!bot)
        return;

    ObjectGuid::LowType lowGuid = bot->GetGUID().GetCounter();
    if (!initializedGuildMates.insert(lowGuid).second)
        return;

    guildMateGuids.insert(lowGuid);

    LOG_INFO("module.guildmate", "Guild Mate: {} logged in ({}/{})",
             bot->GetName(), initializedGuildMates.size(), eligibleCharacters.size());

    // Ensure the bot can gain XP (unlike fixed-level RandomBots)
    bot->RemovePlayerFlag(PLAYER_FLAGS_NO_XP_GAIN);

    ProtectGuildMateGear(bot);

    // Already following a real player (e.g. invited before this check): leave Playerbots' follow setup intact.
    // ReconcileAutonomy() applies autonomous strategies via RestoreAutonomy() once the group ends.
    if (IsUnderPlayerControl(bot))
    {
        playerControlledBots.insert(lowGuid);
        LOG_INFO("module.guildmate", "Guild Mate: {} is under player control at login", bot->GetName());
        return;
    }

    PlayerbotAI* ai = GET_PLAYERBOT_AI(bot);
    if (ai)
    {
        EnsureHunterAmmo(bot);

        // Add autonomous non-combat strategies since we're not RandomBots
        // (RandomBots get these in AiFactory::AddDefaultNonCombatStrategies via IsRandomBot check)
        ai->ChangeStrategy("+grind", BOT_STATE_NON_COMBAT);

        // Add RPG strategy based on configuration
        if (sPlayerbotAIConfig.EnableNewRpgStrategy)
        {
            ai->ChangeStrategy("+new rpg", BOT_STATE_NON_COMBAT);
            LOG_DEBUG("module.guildmate", "Guild Mate: {} enabled with grind + new rpg strategies", bot->GetName());
        }
        else if (sPlayerbotAIConfig.AutoDoQuests)
        {
            ai->ChangeStrategy("+rpg", BOT_STATE_NON_COMBAT);
            LOG_DEBUG("module.guildmate", "Guild Mate: {} enabled with grind + rpg strategies", bot->GetName());
        }
        else
        {
            ai->ChangeStrategy("+move random", BOT_STATE_NON_COMBAT);
            LOG_DEBUG("module.guildmate", "Guild Mate: {} enabled with grind + move random strategies", bot->GetName());
        }

        // Remove follow strategy since we're autonomous (no master)
        ai->ChangeStrategy("-follow", BOT_STATE_NON_COMBAT);

        // Apply ranged strategy for hunters to enable automatic ammo management
        if (bot->getClass() == CLASS_HUNTER)
        {
            ai->ChangeStrategy("+ranged", BOT_STATE_COMBAT);
            LOG_DEBUG("module.guildmate", "Guild Mate: {} (Hunter) enabled with ranged combat strategy for ammo management", bot->GetName());
        }
    }

    // Teleport to level-appropriate zone (like RandomBots do)
    // This ensures the RPG system has valid grind/camp locations nearby
    if (teleportOnLogin && !bot->GetGroup())
    {
        sRandomPlayerbotMgr.RandomTeleportForLevel(bot);
        LOG_INFO("module.guildmate", "Guild Mate: {} teleported to level-appropriate zone", bot->GetName());
    }
}

bool GuildMateMgr::IsUnderPlayerControl(Player* bot)
{
    PlayerbotAI* ai = GET_PLAYERBOT_AI(bot);
    if (!ai)
        return false;

    Player* master = ai->GetMaster();
    if (!master || !master->IsInWorld() || GET_PLAYERBOT_AI(master))
        return false;

    // Bot must be in the same group as the real player master
    Group* group = bot->GetGroup();
    if (!group)
        return false;

    return group->IsMember(master->GetGUID());
}

bool GuildMateMgr::ShouldRelocateForLevel(Player* bot)
{
    if (!bot || bot->GetGroup() || bot->IsInCombat() || bot->IsBeingTeleported() ||
        bot->HasUnitState(UNIT_STATE_IN_FLIGHT) || bot->InBattleground())
        return false;

    std::string zoneBracket = sConfigMgr->GetOption<std::string>(
        "Playerbots.ZoneBracket." + std::to_string(bot->GetZoneId()), "", false);
    if (zoneBracket.empty())
        return false;

    size_t commaPos = zoneBracket.find(',');
    if (commaPos == std::string::npos)
        return false;

    uint32 maxLevel = 0;
    try
    {
        maxLevel = std::stoul(zoneBracket.substr(commaPos + 1));
    }
    catch (...)
    {
        return false;
    }

    return maxLevel && bot->GetLevel() > maxLevel;
}

bool GuildMateMgr::TryRelocateGuildMateForLevel(Player* bot)
{
    if (!bot || !bot->IsInWorld())
        return false;

    PlayerbotAI* ai = GET_PLAYERBOT_AI(bot);
    if (!ai)
        return false;

    uint8 level = bot->GetLevel();
    std::vector<WorldLocation> locs = sTravelMgr.GetTeleportLocations(bot, level);
    std::vector<WorldLocation> fallbackLocs;

    if (sPlayerbotAIConfig.EnableNewRpgStrategy)
        fallbackLocs = sTravelMgr.GetLocsPerLevelCache(level);

    if (level >= 10 && urand(0, 100) < sPlayerbotAIConfig.ProbTeleToBankers * 100)
    {
        std::vector<WorldLocation> bankerLocs = sTravelMgr.GetCityLocations(bot);
        if (!bankerLocs.empty())
            locs = std::move(bankerLocs);
    }

    for (uint8 pass = 0; pass < 2; ++pass)
    {
        std::vector<WorldLocation> const& candidates = pass == 0 ? locs : fallbackLocs;
        if (candidates.empty())
            continue;

        uint32 start = urand(0, candidates.size() - 1);
        for (uint32 offset = 0; offset < candidates.size(); ++offset)
        {
            WorldLocation loc = candidates[(start + offset) % candidates.size()];
            Map* map = sMapMgr->FindMap(loc.GetMapId(), 0);
            if (!map)
                continue;

            float x = loc.GetPositionX();
            float y = loc.GetPositionY();
            float z = loc.GetPositionZ();
            float orientation = loc.GetOrientation();

            AreaTableEntry const* zone = sAreaTableStore.LookupEntry(map->GetZoneId(bot->GetPhaseMask(), x, y, z));
            if (!zone)
                continue;

            AreaTableEntry const* area = sAreaTableStore.LookupEntry(map->GetAreaId(bot->GetPhaseMask(), x, y, z));
            if (!area)
                continue;

            if (zone->team == 4 && bot->GetTeamId() == TEAM_ALLIANCE)
                continue;

            if (zone->team == 2 && bot->GetTeamId() == TEAM_HORDE)
                continue;

            if (map->IsInWater(bot->GetPhaseMask(), x, y, z, bot->GetCollisionHeight()))
                continue;

            float ground = map->GetHeight(bot->GetPhaseMask(), x, y, z + 0.5f);
            if (ground <= INVALID_HEIGHT)
                continue;

            z = ground + 0.05f;

            bot->GetMotionMaster()->Clear();
            ai->Reset(true);
            bot->TeleportTo(loc.GetMapId(), x, y, z, orientation);
            bot->SendMovementFlagUpdate();

            LOG_INFO("module.guildmate", "Guild Mate: {} relocated for level {} to map:{} zone:{} area:{} x:{:.1f} y:{:.1f}",
                bot->GetName(), level, loc.GetMapId(), zone->ID, area->ID, x, y);
            return true;
        }
    }

    return false;
}

void GuildMateMgr::EnsureLevelAppropriateZone(Player* bot)
{
    if (!ShouldRelocateForLevel(bot))
        return;

    ObjectGuid::LowType lowGuid = bot->GetGUID().GetCounter();
    time_t now = time(nullptr);
    auto lastAttempt = lastLevelRelocationAttempt.find(lowGuid);
    if (lastAttempt != lastLevelRelocationAttempt.end() && now - lastAttempt->second < 300)
        return;

    lastLevelRelocationAttempt[lowGuid] = now;

    uint32 zoneId = bot->GetZoneId();
    uint8 level = bot->GetLevel();
    if (TryRelocateGuildMateForLevel(bot))
    {
        sRandomPlayerbotMgr.ScheduleTeleport(lowGuid);
        return;
    }

    LOG_WARN("module.guildmate", "Guild Mate: {} needs level relocation from zone {} at level {}, but no valid destination was found",
        bot->GetName(), zoneId, level);
}

void GuildMateMgr::EnsureHunterAmmo(Player* bot)
{
    if (!bot || bot->getClass() != CLASS_HUNTER)
        return;

    PlayerbotFactory factory(bot, bot->GetLevel());
    factory.InitAmmo();

    PlayerbotAI* ai = GET_PLAYERBOT_AI(bot);
    if (ai && ai->FindAmmo())
        return;

    Item* rangedWeapon = bot->GetItemByPos(INVENTORY_SLOT_BAG_0, EQUIPMENT_SLOT_RANGED);
    if (!rangedWeapon)
    {
        LOG_WARN("module.guildmate", "Guild Mate: {} (Hunter) has no ranged weapon equipped, cannot initialize ammo", bot->GetName());
        return;
    }

    uint32 ammoEntry = 0;
    switch (rangedWeapon->GetTemplate()->SubClass)
    {
        case ITEM_SUBCLASS_WEAPON_GUN:
            ammoEntry = 2516; // Light Shot
            break;
        case ITEM_SUBCLASS_WEAPON_BOW:
        case ITEM_SUBCLASS_WEAPON_CROSSBOW:
            ammoEntry = 2512; // Rough Arrow
            break;
        default:
            LOG_WARN("module.guildmate", "Guild Mate: {} (Hunter) has unsupported ranged weapon subclass {} for ammo initialization",
                bot->GetName(), rangedWeapon->GetTemplate()->SubClass);
            return;
    }

    if (!bot->GetItemCount(ammoEntry))
        bot->AddItem(ammoEntry, 6000);

    bot->SetAmmo(ammoEntry);
    LOG_INFO("module.guildmate", "Guild Mate: {} (Hunter) initialized fallback ammo {}", bot->GetName(), ammoEntry);
}

bool GuildMateMgr::RestoreAutonomy(Player* bot)
{
    if (bot->IsInCombat())
        return false;

    PlayerbotAI* ai = GET_PLAYERBOT_AI(bot);
    if (!ai)
        return false;

    // Mirrors Playerbots' random-bot release in PlayerbotAI::UpdateAIGroupMaster(), which skips non-random bots.
    ai->SetMaster(nullptr);
    ai->Reset(true);
    ai->ResetStrategies();

    ai->ChangeStrategy("+grind", BOT_STATE_NON_COMBAT);

    if (sPlayerbotAIConfig.EnableNewRpgStrategy)
        ai->ChangeStrategy("+new rpg", BOT_STATE_NON_COMBAT);
    else if (sPlayerbotAIConfig.AutoDoQuests)
        ai->ChangeStrategy("+rpg", BOT_STATE_NON_COMBAT);
    else
        ai->ChangeStrategy("+move random", BOT_STATE_NON_COMBAT);

    ai->ChangeStrategy("-follow", BOT_STATE_NON_COMBAT);

    // Apply ranged strategy for hunters to enable automatic ammo management
    if (bot->getClass() == CLASS_HUNTER)
    {
        EnsureHunterAmmo(bot);
        ai->ChangeStrategy("+ranged", BOT_STATE_COMBAT);
        LOG_DEBUG("module.guildmate", "Guild Mate: {} (Hunter) restored to autonomous state with ranged combat strategy", bot->GetName());
    }

    LOG_INFO("module.guildmate", "Guild Mate: {} restored to autonomous state from current position", bot->GetName());
    return true;
}

void GuildMateMgr::EnsureAutonomousStrategies(Player* bot)
{
    PlayerbotAI* ai = GET_PLAYERBOT_AI(bot);
    if (!ai)
        return;

    // Check if bot has grind strategy - if not, add required autonomous strategies
    std::vector<std::string> strategies = ai->GetStrategies(BOT_STATE_NON_COMBAT);
    bool hasGrind = std::find(strategies.begin(), strategies.end(), "grind") != strategies.end();
    
    if (!hasGrind)
    {
        LOG_INFO("module.guildmate", "Guild Mate: {} missing grind strategy, adding autonomous strategies", bot->GetName());
        
        ai->ChangeStrategy("+grind", BOT_STATE_NON_COMBAT);
        
        if (sPlayerbotAIConfig.EnableNewRpgStrategy)
            ai->ChangeStrategy("+new rpg", BOT_STATE_NON_COMBAT);
        else if (sPlayerbotAIConfig.AutoDoQuests)
            ai->ChangeStrategy("+rpg", BOT_STATE_NON_COMBAT);
        else
            ai->ChangeStrategy("+move random", BOT_STATE_NON_COMBAT);
        
        ai->ChangeStrategy("-follow", BOT_STATE_NON_COMBAT);
    }

    // Ensure ranged strategy for hunters to enable automatic ammo management
    if (bot->getClass() == CLASS_HUNTER)
    {
        EnsureHunterAmmo(bot);

        strategies = ai->GetStrategies(BOT_STATE_COMBAT);
        bool hasRanged = std::find(strategies.begin(), strategies.end(), "ranged") != strategies.end();
        if (!hasRanged)
        {
            ai->ChangeStrategy("+ranged", BOT_STATE_COMBAT);
            LOG_DEBUG("module.guildmate", "Guild Mate: {} (Hunter) ensured with ranged combat strategy", bot->GetName());
        }
    }
}

void GuildMateMgr::ReconcileAutonomy()
{
    for (ObjectGuid::LowType lowGuid : initializedGuildMates)
    {
        Player* bot = FindGuildMateBot(lowGuid);
        if (!bot)
            continue;

        BygdokDiagnostics::Scope diagnostic("guild-mate-reconcile", BygdokDiagnostics::Enabled() ?
            "bot=" + bot->GetName() + " guid=" + bot->GetGUID().ToString() : "");
        bool underControl = IsUnderPlayerControl(bot);
        bool wasControlled = playerControlledBots.count(lowGuid) > 0;

        if (underControl && !wasControlled)
        {
            playerControlledBots.insert(lowGuid);
            LOG_INFO("module.guildmate", "Guild Mate: {} is now under player control", bot->GetName());
        }
        else if (!underControl && wasControlled)
        {
            if (RestoreAutonomy(bot))
                playerControlledBots.erase(lowGuid);
            continue;
        }

        if (underControl)
            continue;

        // Playerbots only releases random bots when their group ends, so an ungrouped Guild Mate can keep
        // a stale master and follow strategy. Check state, not only transitions, to catch short invites.
        if (!bot->GetGroup())
        {
            PlayerbotAI* ai = GET_PLAYERBOT_AI(bot);
            if (ai->GetMaster() || ai->HasStrategy("follow", BOT_STATE_NON_COMBAT))
            {
                RestoreAutonomy(bot);
                continue;
            }

            // Let RandomPlayerbotMgr handle maintenance (revive, teleport, refresh)
            if (periodicTeleport)
            {
                ProtectGuildMateGear(bot);
                BygdokDiagnostics::Scope maintenance("guild-mate-process-bot");
                sRandomPlayerbotMgr.ProcessBot(bot);
            }
        }

        EnsureLevelAppropriateZone(bot);
        EnsureAutonomousStrategies(bot);
    }
}

bool GuildMateMgr::IsGuildMate(ObjectGuid::LowType guid)
{
    return guildMateGuids.find(guid) != guildMateGuids.end();
}

bool GuildMateMgr::IsGuildMate(Player* player)
{
    if (!player)
        return false;
    return IsGuildMate(player->GetGUID().GetCounter());
}

// World Script to hook into server startup
class GuildMateWorldScript : public WorldScript
{
public:
    GuildMateWorldScript() : WorldScript("GuildMateWorldScript", {
        WORLDHOOK_ON_STARTUP,
        WORLDHOOK_ON_UPDATE
    }) {}

    void OnStartup() override
    {
        sGuildMateMgr->Initialize();
    }

    void OnUpdate(uint32 diff) override
    {
        sGuildMateMgr->UpdateAI(diff);
    }
};

// Forward declaration for command scripts
void AddGuildMateCommandScripts();

void AddGuildMateScripts()
{
    new GuildMateWorldScript();
    AddGuildMateCommandScripts();
}
