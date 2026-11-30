#include "Chat.h"
#include "CellImpl.h"
#include "ChatCommandTags.h"
#include "Config.h"
#include "GridNotifiersImpl.h"
#include "Log.h"
#include "Player.h"
#include "ScriptMgr.h"
#include "Spell.h"
#include "SpellMgr.h"
#include "Timer.h"
#include "WorldSession.h"
#include "RotationEngine.h"

#include <ctime>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <list>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <unordered_map>
#include <sys/stat.h>

namespace
{
    constexpr char const* ADDON_PREFIX = "BygdokSBA";
    constexpr char const* REQUEST = "PRESS";
    constexpr uint32 REQUEST_INTERVAL_MS = 250;
    constexpr uint32 UPDATE_INTERVAL_MS = 250;
    constexpr float DEFAULT_ENEMY_DETECTION_RANGE = 10.0f;

    float GetEnemyDetectionRange()
    {
        float range = sConfigMgr->GetOption<float>(
            "SingleButtonAssistant.EnemyDetectionRange", DEFAULT_ENEMY_DETECTION_RANGE);
        if (!std::isfinite(range) || range < 1.0f || range > 100.0f)
        {
            LOG_ERROR("module", "Single Button Assistant enemy detection range must be between 1 and 100 yards; using {}",
                DEFAULT_ENEMY_DETECTION_RANGE);
            return DEFAULT_ENEMY_DETECTION_RANGE;
        }
        return range;
    }

    bool IsValidTarget(Player* player, Unit* target)
    {
        return target && target->IsInWorld() && target->IsAlive() && target->GetMap() == player->GetMap() &&
            player->IsValidAttackTarget(target);
    }

    bool IsCrowdControlled(Unit* unit)
    {
        return unit->HasUnitState(
            UNIT_STATE_CONFUSED | UNIT_STATE_FLEEING | UNIT_STATE_STUNNED | UNIT_STATE_DISTRACTED);
    }

    uint32 CountNearbyEnemies(Player* player, Unit* target)
    {
        bool validTarget = IsValidTarget(player, target);
        float range = GetEnemyDetectionRange();
        std::list<Unit*> nearbyUnits;
        Acore::AnyUnfriendlyUnitInObjectRangeCheck check(player, player, range);
        Acore::UnitListSearcher<Acore::AnyUnfriendlyUnitInObjectRangeCheck> searcher(player, nearbyUnits, check);
        Cell::VisitObjects(player, searcher, range);

        uint32 count = validTarget ? 1 : 0;
        for (Unit* unit : nearbyUnits)
            if (unit != target && unit->IsInWorld() && unit->IsAlive() && unit->GetMap() == player->GetMap() &&
                player->IsValidAttackTarget(unit) && player->IsWithinLOSInMap(unit) &&
                !IsCrowdControlled(unit) &&
                (unit->IsInCombatWith(player) || (validTarget && unit->IsInCombatWith(target))))
                ++count;
        return count;
    }

    struct CachedConfiguration
    {
        std::shared_ptr<BygdokSBA::RotationConfiguration const> config;
        std::string source;
        uint64 modified = 0;
        uint64 pendingModified = 0;
        uint32 checkedAt = 0;
        bool loaded = false;
    };

    std::mutex configurationMutex;
    std::map<std::string, CachedConfiguration> configurations;
    std::mutex pendingRotationMutex;

        void InvalidateRotationConfigurations()
        {
            std::lock_guard<std::mutex> lock(configurationMutex);
            configurations.clear();
        }

    std::string GetRotationDirectory()
    {
        return sConfigMgr->GetOption<std::string>(
            "SingleButtonAssistant.RotationDirectory", "data/single-button-assistant");
    }

    std::string EscapeJsonString(std::string const& value)
    {
        std::string escaped;
        for (unsigned char character : value)
        {
            switch (character)
            {
                case '"': escaped += "\\\""; break;
                case '\\': escaped += "\\\\"; break;
                case '\b': escaped += "\\b"; break;
                case '\f': escaped += "\\f"; break;
                case '\n': escaped += "\\n"; break;
                case '\r': escaped += "\\r"; break;
                case '\t': escaped += "\\t"; break;
                default:
                    if (character < 0x20)
                    {
                        static char const hex[] = "0123456789abcdef";
                        escaped += "\\u00";
                        escaped += hex[character >> 4];
                        escaped += hex[character & 0x0f];
                    }
                    else
                        escaped += static_cast<char>(character);
            }
        }
        return escaped;
    }

    void ExportSpellCatalog()
    {
        std::string root = GetRotationDirectory();
        if (mkdir(root.c_str(), 0700) != 0 && errno != EEXIST)
        {
            LOG_ERROR("module", "Single Button Assistant could not create catalog root: {}", root);
            return;
        }

        std::string directory = root + "/catalog";
        if (mkdir(directory.c_str(), 0700) != 0 && errno != EEXIST)
        {
            LOG_ERROR("module", "Single Button Assistant could not create spell catalog directory: {}", directory);
            return;
        }

        std::string path = directory + "/spells.json";
        std::string temporaryPath = path + ".tmp";
        std::ofstream output(temporaryPath.c_str(), std::ios::out | std::ios::trunc);
        if (!output)
        {
            LOG_ERROR("module", "Single Button Assistant could not write spell catalog: {}", temporaryPath);
            return;
        }

        output << "{\"schemaVersion\":1,\"spells\":[";
        bool first = true;
        for (uint32 spellId = 1; spellId < sSpellMgr->GetSpellInfoStoreSize(); ++spellId)
        {
            SpellInfo const* spell = sSpellMgr->GetSpellInfo(spellId);
            if (!spell || !spell->SpellName[0] || !spell->SpellName[0][0])
                continue;
            if (!first)
                output << ',';
            first = false;
            output << "{\"spellId\":" << spellId
                << ",\"name\":\"" << EscapeJsonString(spell->SpellName[0]) << '"'
                << ",\"rank\":\"" << EscapeJsonString(spell->Rank[0] ? spell->Rank[0] : "") << '"'
                << ",\"rankChainId\":" << spell->GetFirstRankSpell()->Id
                << ",\"spellFamilyId\":" << spell->SpellFamilyName
                << ",\"iconId\":" << spell->SpellIconID
                << ",\"requiredLevel\":" << spell->SpellLevel
                << ",\"powerType\":" << spell->PowerType
                << ",\"manaCost\":" << spell->ManaCost
                << ",\"cooldownMs\":" << spell->RecoveryTime
                << ",\"passive\":" << (spell->IsPassive() ? "true" : "false")
                << ",\"selectable\":" << (spell->IsSpellValid() && !spell->IsPassive() ? "true" : "false") << '}';
        }
        output << "]}\n";
        output.flush();
        if (!output)
        {
            output.close();
            std::remove(temporaryPath.c_str());
            LOG_ERROR("module", "Single Button Assistant failed while writing spell catalog: {}", temporaryPath);
            return;
        }
        output.close();
        if (std::rename(temporaryPath.c_str(), path.c_str()) != 0)
        {
            std::remove(temporaryPath.c_str());
            LOG_ERROR("module", "Single Button Assistant could not atomically install spell catalog: {}", path);
            return;
        }
    }

    void ExportReferenceCatalog()
    {
        std::string root = GetRotationDirectory();
        if (mkdir(root.c_str(), 0700) != 0 && errno != EEXIST)
        {
            LOG_ERROR("module", "Single Button Assistant could not create reference catalog root: {}", root);
            return;
        }

        std::string directory = root + "/catalog";
        if (mkdir(directory.c_str(), 0700) != 0 && errno != EEXIST)
        {
            LOG_ERROR("module", "Single Button Assistant could not create reference catalog directory: {}", directory);
            return;
        }

        std::string path = directory + "/references.json";
        std::string temporaryPath = path + ".tmp";
        std::ofstream output(temporaryPath.c_str(), std::ios::out | std::ios::trunc);
        if (!output)
        {
            LOG_ERROR("module", "Single Button Assistant could not write reference catalog: {}", temporaryPath);
            return;
        }

        output << "{\"schemaVersion\":1,\"items\":[";
        bool first = true;
        for (auto const& [id, item] : *sObjectMgr->GetItemTemplateStore())
        {
            if (item.Name1.empty())
                continue;
            if (!first)
                output << ',';
            first = false;
            output << "{\"id\":" << id << ",\"name\":\"" << EscapeJsonString(item.Name1) << "\"}";
        }

        output << "],\"itemSets\":[";
        first = true;
        for (uint32 id = 1; id < sItemSetStore.GetNumRows(); ++id)
        {
            ItemSetEntry const* itemSet = sItemSetStore.LookupEntry(id);
            if (!itemSet || !itemSet->name[0] || !itemSet->name[0][0])
                continue;
            if (!first)
                output << ',';
            first = false;
            output << "{\"id\":" << id << ",\"name\":\"" << EscapeJsonString(itemSet->name[0]) << "\"}";
        }

        output << "],\"talents\":[";
        first = true;
        for (uint32 id = 1; id < sTalentStore.GetNumRows(); ++id)
        {
            TalentEntry const* talent = sTalentStore.LookupEntry(id);
            if (!talent || !talent->RankID[0])
                continue;
            SpellInfo const* spell = sSpellMgr->GetSpellInfo(talent->RankID[0]);
            if (!spell || !spell->SpellName[0] || !spell->SpellName[0][0])
                continue;
            if (!first)
                output << ',';
            first = false;
            output << "{\"id\":" << talent->TalentID << ",\"name\":\""
                << EscapeJsonString(spell->SpellName[0]) << "\"}";
        }

        output << "],\"glyphs\":[";
        first = true;
        for (uint32 id = 1; id < sGlyphPropertiesStore.GetNumRows(); ++id)
        {
            GlyphPropertiesEntry const* glyph = sGlyphPropertiesStore.LookupEntry(id);
            if (!glyph || !glyph->SpellId)
                continue;
            SpellInfo const* spell = sSpellMgr->GetSpellInfo(glyph->SpellId);
            if (!spell || !spell->SpellName[0] || !spell->SpellName[0][0])
                continue;
            if (!first)
                output << ',';
            first = false;
            output << "{\"id\":" << glyph->Id << ",\"name\":\""
                << EscapeJsonString(spell->SpellName[0]) << "\",\"spellId\":" << glyph->SpellId << '}';
        }
        output << "]}\n";
        output.flush();
        if (!output)
        {
            output.close();
            std::remove(temporaryPath.c_str());
            LOG_ERROR("module", "Single Button Assistant failed while writing reference catalog: {}", temporaryPath);
            return;
        }
        output.close();
        if (std::rename(temporaryPath.c_str(), path.c_str()) != 0)
        {
            std::remove(temporaryPath.c_str());
            LOG_ERROR("module", "Single Button Assistant could not atomically install reference catalog: {}", path);
        }
    }

    void ExportConditionCatalog()
    {
        std::string root = GetRotationDirectory();
        if (mkdir(root.c_str(), 0700) != 0 && errno != EEXIST)
        {
            LOG_ERROR("module", "Single Button Assistant could not create condition catalog root: {}", root);
            return;
        }

        std::string directory = root + "/catalog";
        if (mkdir(directory.c_str(), 0700) != 0 && errno != EEXIST)
        {
            LOG_ERROR("module", "Single Button Assistant could not create condition catalog directory: {}", directory);
            return;
        }

        std::string path = directory + "/conditions.json";
        std::string temporaryPath = path + ".tmp";
        std::ofstream output(temporaryPath.c_str(), std::ios::out | std::ios::trunc);
        if (!output)
        {
            LOG_ERROR("module", "Single Button Assistant could not write condition catalog: {}", temporaryPath);
            return;
        }

        output << "{\"schemaVersion\":1,\"conditions\":[";
        bool firstCondition = true;
        for (BygdokSBA::ConditionMetadata const& condition : BygdokSBA::GetConditionMetadata())
        {
            if (!firstCondition)
                output << ',';
            firstCondition = false;
            output << "{\"id\":\"" << EscapeJsonString(condition.type)
                << "\",\"label\":\"" << EscapeJsonString(condition.displayName)
                << "\",\"description\":\"" << EscapeJsonString(condition.description) << "\",\"subjects\":[";
            for (size_t index = 0; index < condition.subjects.size(); ++index)
            {
                if (index)
                    output << ',';
                output << '"' << EscapeJsonString(condition.subjects[index]) << '"';
            }
            output << "],\"operators\":[";
            for (size_t index = 0; index < condition.operators.size(); ++index)
            {
                if (index)
                    output << ',';
                output << '"' << EscapeJsonString(condition.operators[index]) << '"';
            }
            output << "],\"parameters\":[";
            for (size_t index = 0; index < condition.parameters.size(); ++index)
            {
                if (index)
                    output << ',';
                BygdokSBA::ConditionParameterMetadata const& parameter = condition.parameters[index];
                output << "{\"name\":\"" << EscapeJsonString(parameter.name)
                    << "\",\"type\":\"" << EscapeJsonString(parameter.dataType)
                    << "\",\"required\":true";
                if (!parameter.referenceCatalog.empty())
                    output << ",\"catalog\":\"" << EscapeJsonString(parameter.referenceCatalog) << '"';
                if (parameter.hasRange)
                    output << ",\"minimum\":" << static_cast<uint64>(parameter.minimum)
                        << ",\"maximum\":" << static_cast<uint64>(parameter.maximum);
                output << '}';
            }
            output << "]}";
        }
        output << "]}\n";
        output.flush();
        if (!output)
        {
            output.close();
            std::remove(temporaryPath.c_str());
            LOG_ERROR("module", "Single Button Assistant failed while writing condition catalog: {}", temporaryPath);
            return;
        }
        output.close();
        if (std::rename(temporaryPath.c_str(), path.c_str()) != 0)
        {
            std::remove(temporaryPath.c_str());
            LOG_ERROR("module", "Single Button Assistant could not atomically install condition catalog: {}", path);
        }
    }

    void WriteRotationStatus(uint32 classId, uint32 specialisation, std::string const& revision,
                             char const* state, std::string const& detail)
    {
        std::string directory = GetRotationDirectory() + "/status";
        if (mkdir(directory.c_str(), 0700) != 0 && errno != EEXIST)
        {
            LOG_ERROR("module", "Single Button Assistant could not create status directory: {}", directory);
            return;
        }
        std::string path = directory + "/class-" + std::to_string(classId) +
            "/spec-" + std::to_string(specialisation) + ".json";
        std::string parent = directory + "/class-" + std::to_string(classId);
        if (mkdir(parent.c_str(), 0700) != 0 && errno != EEXIST)
        {
            LOG_ERROR("module", "Single Button Assistant could not create status directory: {}", parent);
            return;
        }
        std::string temporary = path + ".tmp";
        {
            std::ofstream output(temporary.c_str(), std::ios::out | std::ios::trunc);
            if (!output)
            {
                LOG_ERROR("module", "Single Button Assistant could not write status file: {}", temporary);
                return;
            }
            output << "{\"revision\":\"" << EscapeJsonString(revision) << "\",\"status\":\""
                   << state << "\",\"detail\":\"" << EscapeJsonString(detail) << "\"}\n";
            output.close();
            if (!output)
            {
                LOG_ERROR("module", "Single Button Assistant could not finish status file: {}", temporary);
                return;
            }
        }
        if (std::rename(temporary.c_str(), path.c_str()) != 0)
        {
            std::remove(temporary.c_str());
            LOG_ERROR("module", "Single Button Assistant could not replace status file: {}", path);
        }
    }

    bool ConsumeDebugRequest(uint32 classId, uint32 specialisation, std::string& requestId)
    {
        std::string path = GetRotationDirectory() + "/debug/requests/class-" + std::to_string(classId) +
            "/spec-" + std::to_string(specialisation) + ".request";
        std::ifstream input(path);
        if (!input)
            return false;
        std::getline(input, requestId);
        input.close();
        if (std::remove(path.c_str()) != 0)
        {
            LOG_ERROR("module", "Single Button Assistant could not consume debugger request: {}", path);
            return false;
        }
        return !requestId.empty() && requestId.size() <= 128;
    }

    void WriteRotationDebugReport(BygdokSBA::RotationTrace const& trace, std::string const& requestId)
    {
        std::string directory = GetRotationDirectory() + "/debug/reports/class-" + std::to_string(trace.classId);
        std::string root = GetRotationDirectory() + "/debug";
        std::string classes = root + "/reports";
        if (mkdir(root.c_str(), 0700) != 0 && errno != EEXIST)
        {
            LOG_ERROR("module", "Single Button Assistant could not create debugger directory: {}", root);
            return;
        }
        if (mkdir(classes.c_str(), 0700) != 0 && errno != EEXIST)
        {
            LOG_ERROR("module", "Single Button Assistant could not create debugger directory: {}", classes);
            return;
        }
        std::string parent = root + "/reports/class-" + std::to_string(trace.classId);
        if (mkdir(parent.c_str(), 0700) != 0 && errno != EEXIST)
        {
            LOG_ERROR("module", "Single Button Assistant could not create debugger directory: {}", parent);
            return;
        }

        std::string path = directory + "/spec-" + std::to_string(trace.specialisationIndex) + ".json";
        std::string temporary = path + ".tmp";
        std::ofstream output(temporary.c_str(), std::ios::out | std::ios::trunc);
        if (!output)
        {
            LOG_ERROR("module", "Single Button Assistant could not write debugger report: {}", temporary);
            return;
        }
        output << "{\"requestId\":\"" << EscapeJsonString(requestId)
               << "\",\"characterName\":\"" << EscapeJsonString(trace.characterName)
               << "\",\"revision\":\"" << EscapeJsonString(trace.revision) << "\",\"classId\":" << trace.classId
               << ",\"specialisationIndex\":" << trace.specialisationIndex
               << ",\"health\":" << trace.health << ",\"maxHealth\":" << trace.maxHealth
               << ",\"power\":" << trace.power << ",\"maxPower\":" << trace.maxPower
               << ",\"enemyCount\":" << trace.enemyCount << ",\"scenario\":\""
               << EscapeJsonString(trace.scenario) << "\",\"selectedProfile\":\""
               << EscapeJsonString(trace.selectedProfile) << "\",\"selectedAbility\":\""
               << EscapeJsonString(trace.selectedAbility) << "\",\"profiles\":[";
        for (size_t i = 0; i < trace.profiles.size(); ++i)
        {
            auto const& profile = trace.profiles[i];
            if (i)
                output << ',';
            output << "{\"id\":\"" << EscapeJsonString(profile.id) << "\",\"name\":\""
                   << EscapeJsonString(profile.name) << "\",\"enabled\":" << (profile.enabled ? "true" : "false")
                   << ",\"matched\":" << (profile.matched ? "true" : "false") << ",\"result\":\""
                   << EscapeJsonString(profile.result) << "\",\"conditions\":[";
            for (size_t j = 0; j < profile.conditions.size(); ++j)
            {
                auto const& condition = profile.conditions[j];
                if (j)
                    output << ',';
                output << "{\"path\":\"" << EscapeJsonString(condition.path) << "\",\"type\":\""
                       << EscapeJsonString(condition.type) << "\",\"matched\":"
                       << (condition.matched ? "true" : "false") << ",\"expression\":\""
                       << EscapeJsonString(condition.expression) << "\",\"observed\":\""
                       << EscapeJsonString(condition.observed) << "\"}";
            }
            output << "]}";
        }
        output << "],\"abilities\":[";
        for (size_t i = 0; i < trace.abilities.size(); ++i)
        {
            auto const& ability = trace.abilities[i];
            if (i)
                output << ',';
            output << "{\"id\":\"" << EscapeJsonString(ability.id) << "\",\"spellId\":" << ability.spellId
                   << ",\"resolvedSpellId\":" << ability.resolvedSpellId << ",\"castResult\":"
                   << ability.castResult << ",\"cooldownRemainingMs\":" << ability.cooldownRemainingMs << ",\"result\":\""
                   << EscapeJsonString(ability.result) << "\",\"conditions\":[";
            for (size_t j = 0; j < ability.conditions.size(); ++j)
            {
                auto const& condition = ability.conditions[j];
                if (j)
                    output << ',';
                output << "{\"path\":\"" << EscapeJsonString(condition.path) << "\",\"type\":\""
                       << EscapeJsonString(condition.type) << "\",\"matched\":"
                       << (condition.matched ? "true" : "false") << ",\"expression\":\""
                       << EscapeJsonString(condition.expression) << "\",\"observed\":\""
                       << EscapeJsonString(condition.observed) << "\"}";
            }
            output << "]}";
        }
        output << "]}\n";
        output.close();
        if (!output || std::rename(temporary.c_str(), path.c_str()) != 0)
        {
            std::remove(temporary.c_str());
            LOG_ERROR("module", "Single Button Assistant could not finish debugger report: {}", path);
        }
    }

    std::string ReadRotationRevision(std::string const& path)
    {
        try
        {
            std::ifstream input(path);
            if (!input)
                return {};
            std::ostringstream contents;
            contents << input.rdbuf();
            BygdokSBA::JsonValue root = BygdokSBA::JsonParser(contents.str()).Parse();
            if (root.type != BygdokSBA::JsonValue::Type::Object)
                return {};
            auto revision = root.object.find("revision");
            return revision != root.object.end() && revision->second.type == BygdokSBA::JsonValue::Type::String ?
                revision->second.string : std::string();
        }
        catch (std::exception const&)
        {
            return {};
        }
    }

    bool ReadModificationTime(std::string const& path, uint64& modified)
    {
        struct stat status {};
        if (stat(path.c_str(), &status) != 0)
            return false;
        modified = static_cast<uint64>(status.st_mtime) * 1000000000ULL +
            static_cast<uint64>(status.st_mtim.tv_nsec) + static_cast<uint64>(status.st_size);
        return true;
    }

    std::string ConfigurationKey(uint32 classId, uint32 specialisation)
    {
        return std::to_string(classId) + "/" + std::to_string(specialisation);
    }

    bool ProcessPendingRotation(uint32 classId, uint32 specialisation)
    {
        std::string directory = GetRotationDirectory();
        std::string relativePath = "class-" + std::to_string(classId) +
            "/spec-" + std::to_string(specialisation) + ".json";
        std::string pending = directory + "/pending/" + relativePath;
        std::string processing = pending + ".processing";
        uint64 pendingModified = 0;
        std::lock_guard<std::mutex> pendingLock(pendingRotationMutex);
        if (!ReadModificationTime(processing, pendingModified))
        {
            if (!ReadModificationTime(pending, pendingModified))
                return false;
            if (std::rename(pending.c_str(), processing.c_str()) != 0)
            {
                LOG_ERROR("module", "Single Button Assistant could not claim pending rotation: {}", pending);
                return false;
            }
        }

        try
        {
            BygdokSBA::RotationConfiguration parsed = BygdokSBA::LoadRotationConfiguration(
                processing, classId, specialisation);
            std::string customRoot = directory + "/custom";
            std::string customParent = customRoot + "/class-" + std::to_string(classId);
            if ((mkdir(customRoot.c_str(), 0700) != 0 && errno != EEXIST) ||
                (mkdir(customParent.c_str(), 0700) != 0 && errno != EEXIST))
                throw std::runtime_error("Could not create persistent custom rotation directory");

            std::string custom = customRoot + "/" + relativePath;
            if (std::rename(processing.c_str(), custom.c_str()) != 0)
                throw std::runtime_error("Could not atomically persist the validated rotation");

            std::string revision = parsed.revision;
            uint64 customModified = 0;
            ReadModificationTime(custom, customModified);
            {
                std::lock_guard<std::mutex> lock(configurationMutex);
                CachedConfiguration& cached = configurations[ConfigurationKey(classId, specialisation)];
                cached.config = std::make_shared<BygdokSBA::RotationConfiguration const>(std::move(parsed));
                cached.source = custom;
                cached.modified = customModified;
                cached.checkedAt = getMSTime();
                cached.loaded = true;
            }
            WriteRotationStatus(classId, specialisation, revision, "applied", "");
            return true;
        }
        catch (std::exception const& error)
        {
            LOG_ERROR("module", "Single Button Assistant rejected pending rotation {}: {}", processing, error.what());
            WriteRotationStatus(classId, specialisation, ReadRotationRevision(processing),
                "rejected", error.what());
            std::remove(processing.c_str());
            return false;
        }
    }

    bool ProcessDefaultRestore(uint32 classId, uint32 specialisation)
    {
        std::string directory = GetRotationDirectory();
        std::string relativePath = "class-" + std::to_string(classId) +
            "/spec-" + std::to_string(specialisation) + ".json";
        std::string request = directory + "/pending/" + relativePath + ".restore";
        std::lock_guard<std::mutex> pendingLock(pendingRotationMutex);
        std::ifstream requestInput(request);
        if (!requestInput)
            return false;
        std::string revision;
        std::getline(requestInput, revision);
        requestInput.close();

        try
        {
            std::string defaultPath = directory + "/defaults/" + relativePath;
            BygdokSBA::RotationConfiguration parsed =
                BygdokSBA::LoadRotationConfiguration(defaultPath, classId, specialisation);
            std::string customPath = directory + "/custom/" + relativePath;
            if (std::remove(customPath.c_str()) != 0 && errno != ENOENT)
                throw std::runtime_error("Could not remove the custom rotation override");
            std::remove((directory + "/pending/" + relativePath).c_str());
            std::remove((directory + "/pending/" + relativePath + ".processing").c_str());

            uint64 modified = 0;
            ReadModificationTime(defaultPath, modified);
            {
                std::lock_guard<std::mutex> lock(configurationMutex);
                CachedConfiguration& cached = configurations[ConfigurationKey(classId, specialisation)];
                cached.config = std::make_shared<BygdokSBA::RotationConfiguration const>(std::move(parsed));
                cached.source = defaultPath;
                cached.modified = modified;
                cached.checkedAt = getMSTime();
                cached.loaded = true;
            }
            if (std::remove(request.c_str()) != 0 && errno != ENOENT)
                LOG_ERROR("module", "Single Button Assistant could not remove applied restore request: {}", request);
            WriteRotationStatus(classId, specialisation, revision, "applied", "Bundled default restored");
            return true;
        }
        catch (std::exception const& error)
        {
            LOG_ERROR("module", "Single Button Assistant could not restore default {}: {}", request, error.what());
            WriteRotationStatus(classId, specialisation, revision, "rejected", error.what());
            std::remove(request.c_str());
            return false;
        }
    }

    void ProcessAllPendingRotations()
    {
        static constexpr uint32 CLASS_IDS[] = {1, 2, 3, 4, 5, 6, 7, 8, 9, 11};
        for (uint32 classId : CLASS_IDS)
            for (uint32 specialisation = 0; specialisation < 3; ++specialisation)
            {
                ProcessDefaultRestore(classId, specialisation);
                ProcessPendingRotation(classId, specialisation);
            }
    }

    std::string GetRotationFile(Player* player, uint32 specialisation)
    {
        std::string directory = GetRotationDirectory();
        std::string const fileName = "class-" + std::to_string(player->getClass()) +
            "/spec-" + std::to_string(specialisation) + ".json";
        std::string custom = directory + "/custom/" + fileName;
        uint64 ignored = 0;
        return ReadModificationTime(custom, ignored) ? custom : directory + "/defaults/" + fileName;
    }

    std::shared_ptr<BygdokSBA::RotationConfiguration const> GetRotationConfiguration(
        Player* player, uint32 specialisation)
    {
        uint32 now = getMSTime();
        std::string key = ConfigurationKey(player->getClass(), specialisation);
        std::string path = GetRotationFile(player, specialisation);
        uint64 modified = 0;
        bool exists = ReadModificationTime(path, modified);
        {
            std::lock_guard<std::mutex> lock(configurationMutex);
            CachedConfiguration& cached = configurations[key];
            if (cached.loaded && now - cached.checkedAt < 1000)
                return cached.config;
            cached.checkedAt = now;
            if (cached.source == path && cached.modified == (exists ? modified : 0))
                return cached.config;
        }

        if (!exists)
        {
            bool missingWasReported = false;
            std::shared_ptr<BygdokSBA::RotationConfiguration const> active;
            {
                std::lock_guard<std::mutex> lock(configurationMutex);
                CachedConfiguration& cached = configurations[key];
                missingWasReported = cached.loaded && cached.source == path && cached.modified == 0;
                cached.source = path;
                cached.modified = 0;
                cached.checkedAt = now;
                cached.loaded = true;
                active = cached.config;
            }
            if (!missingWasReported)
                LOG_ERROR("module", "Single Button Assistant rotation file is missing: {}", path);
            return active;
        }

        try
        {
            BygdokSBA::RotationConfiguration parsed =
                BygdokSBA::LoadRotationConfiguration(path, player->getClass(), specialisation);
            std::string revision = parsed.revision;
            auto snapshot = std::make_shared<BygdokSBA::RotationConfiguration const>(std::move(parsed));
            uint64 loadedModified = 0;
            bool stillCurrent = ReadModificationTime(path, loadedModified) && loadedModified == modified;
            if (!stillCurrent)
                return snapshot;
            {
                std::lock_guard<std::mutex> lock(configurationMutex);
                CachedConfiguration& cached = configurations[key];
                cached.config = std::move(snapshot);
                cached.source = path;
                cached.modified = modified;
                cached.checkedAt = now;
                cached.loaded = true;
            }
            WriteRotationStatus(player->getClass(), specialisation, revision, "applied", "");
        }
        catch (std::exception const& error)
        {
            LOG_ERROR("module", "Single Button Assistant rejected {}: {}", path, error.what());
            WriteRotationStatus(player->getClass(), specialisation, ReadRotationRevision(path),
                "rejected", error.what());
            {
                std::lock_guard<std::mutex> lock(configurationMutex);
                CachedConfiguration& cached = configurations[key];
                cached.source = path;
                cached.modified = modified;
                cached.checkedAt = now;
                cached.loaded = true;
            }
        }
        std::lock_guard<std::mutex> lock(configurationMutex);
        return configurations[key].config;
    }

    BygdokSBA::SpellChoice SelectRotationSpell(Player* player, Unit* target)
    {
        return BygdokSBA::EvaluatePlayerRotation(player, target).choice;
    }

    class SingleButtonAssistantScript : public PlayerScript
    {
    public:
        SingleButtonAssistantScript()
            : PlayerScript("SingleButtonAssistantScript",
                           {PLAYERHOOK_CAN_PLAYER_USE_PRIVATE_CHAT, PLAYERHOOK_ON_LOGOUT,
                            PLAYERHOOK_ON_AFTER_UPDATE, PLAYERHOOK_ON_SPELL_CAST,
                            PLAYERHOOK_ON_PLAYER_ENTER_COMBAT, PLAYERHOOK_ON_PLAYER_LEAVE_COMBAT})
        {
        }

        bool OnPlayerCanUseChat(Player* player, uint32 /*type*/, uint32 lang, std::string& message,
                                Player* receiver) override
        {
            if (lang != LANG_ADDON || receiver != player)
                return true;

            std::string const prefix = std::string(ADDON_PREFIX) + "\t";
            if (message.compare(0, prefix.size(), prefix) != 0)
                return true;

            if (message.substr(prefix.size()) == REQUEST)
            {
                Send(player, "ACK");
                HandlePress(player);
            }
            else if (message.substr(prefix.size()) == "WATCH")
            {
                {
                    std::lock_guard<std::mutex> lock(stateMutex);
                    State& state = states[player->GetGUID().GetCounter()];
                    state.watching = true;
                    state.hasRecommendation = false;
                    state.hasTarget = false;
                    state.elapsed = 0;
                }
                BygdokSBA::RecordCombatState(player, player->IsInCombat());
                UpdateRecommendation(player);
            }

            return false;
        }

        void OnPlayerLogout(Player* player) override
        {
            std::lock_guard<std::mutex> lock(stateMutex);
            states.erase(player->GetGUID().GetCounter());
            BygdokSBA::ClearAbilityHistory(player);
        }

        void OnPlayerSpellCast(Player* player, Spell* spell, bool /*skipCheck*/) override
        {
            SpellInfo const* spellInfo = spell ? spell->GetSpellInfo() : nullptr;
            if (spellInfo && IsWatching(player))
                BygdokSBA::RecordSuccessfulCast(player, spellInfo->Id);
        }

        void OnPlayerEnterCombat(Player* player, Unit* /*enemy*/) override
        {
            if (IsWatching(player))
                BygdokSBA::RecordCombatState(player, true);
        }

        void OnPlayerLeaveCombat(Player* player) override
        {
            if (IsWatching(player))
                BygdokSBA::RecordCombatState(player, false);
        }

        void OnPlayerAfterUpdate(Player* player, uint32 diff) override
        {
            {
                std::lock_guard<std::mutex> lock(stateMutex);
                auto it = states.find(player->GetGUID().GetCounter());
                if (it == states.end() || !it->second.watching)
                    return;
                if (diff < UPDATE_INTERVAL_MS - it->second.elapsed)
                {
                    it->second.elapsed += diff;
                    return;
                }
                it->second.elapsed = 0;
            }
            UpdateRecommendation(player);
        }

    private:
        struct State
        {
            uint32 lastRequest = 0;
            uint32 elapsed = 0;
            uint32 recommendation = 0;
            uint64 target = 0;
            std::string castTargetType;
            bool hasRequest = false;
            bool watching = false;
            bool hasRecommendation = false;
            bool hasTarget = false;
            bool hasCastTargetType = false;
        };

        bool IsWatching(Player* player)
        {
            if (!player)
                return false;
            std::lock_guard<std::mutex> lock(stateMutex);
            auto it = states.find(player->GetGUID().GetCounter());
            return it != states.end() && it->second.watching;
        }

        void Send(Player* player, std::string const& payload)
        {
            WorldPacket response;
            ChatHandler::BuildChatPacket(response, CHAT_MSG_WHISPER, LANG_ADDON, player, player,
                                         std::string(ADDON_PREFIX) + "\t" + payload);
            player->GetSession()->SendPacket(&response);
        }

        void UpdateRecommendation(Player* player)
        {
            bool enabled = sConfigMgr->GetOption<bool>("SingleButtonAssistant.Enable", true);
            Unit* selectedTarget = player->GetSelectedUnit();
            Unit* validTarget = enabled && IsValidTarget(player, selectedTarget) ? selectedTarget : nullptr;
            BygdokSBA::SpellChoice choice;
            if (enabled)
                choice = BygdokSBA::EvaluatePlayerRotation(player, selectedTarget, true).choice;
            uint32 spell = choice.spellId;
            std::string castTargetType = "none";
            if (choice.target == player)
                castTargetType = "self";
            else if (choice.target && choice.target == player->GetPet())
                castTargetType = "pet";
            else if (choice.target)
                castTargetType = "currentTarget";
            else if (choice.spellId)
                castTargetType = "currentTarget";
            uint64 targetId = validTarget ? validTarget->GetGUID().GetRawValue() : 0;
            bool sendSpell = false;
            bool sendTarget = false;
            bool sendCastTargetType = false;
            {
                std::lock_guard<std::mutex> lock(stateMutex);
                auto it = states.find(player->GetGUID().GetCounter());
                if (it == states.end() || !it->second.watching)
                    return;
                State& state = it->second;
                sendSpell = !state.hasRecommendation || state.recommendation != spell;
                sendTarget = !state.hasTarget || state.target != targetId;
                sendCastTargetType = !state.hasCastTargetType || state.castTargetType != castTargetType;
                state.recommendation = spell;
                state.target = targetId;
                state.castTargetType = castTargetType;
                state.hasRecommendation = true;
                state.hasTarget = true;
                state.hasCastTargetType = true;
            }
            if (sendSpell)
                Send(player, "SPELL:" + std::to_string(spell));
            if (sendCastTargetType)
                Send(player, "CASTTARGET:" + castTargetType);
            if (sendTarget)
                Send(player, "TARGET:" + (validTarget ? validTarget->GetName() : std::string()));
        }

        void HandlePress(Player* player)
        {
            uint32 now = getMSTime();
            {
                std::lock_guard<std::mutex> lock(stateMutex);
                State& state = states[player->GetGUID().GetCounter()];
                if (state.hasRequest && now - state.lastRequest < REQUEST_INTERVAL_MS)
                    return;
                state.lastRequest = now;
                state.hasRequest = true;
            }

            if (!sConfigMgr->GetOption<bool>("SingleButtonAssistant.Enable", true))
                return;

            Unit* target = player->GetSelectedUnit();
            if (!IsValidTarget(player, target))
            {
                UpdateRecommendation(player);
                return;
            }

            BygdokSBA::SpellChoice choice = SelectRotationSpell(player, target);
            if (choice.spellId && choice.target && !player->HasSpellCooldown(choice.spellId))
            {
                SpellCastResult result = player->CastSpell(choice.target, choice.spellId, TRIGGERED_SILENT_NORMAL_CAST);
                if (result != SPELL_CAST_OK)
                    LOG_DEBUG("module", "Single Button Assistant spell {} failed with result {}", choice.spellId, uint32(result));
            }
            UpdateRecommendation(player);
        }

        std::mutex stateMutex;
        std::unordered_map<uint64, State> states;
    };

    using namespace Acore::ChatCommands;

    class SingleButtonAssistantCommandScript : public CommandScript
    {
    public:
        SingleButtonAssistantCommandScript() : CommandScript("SingleButtonAssistantCommandScript") {}

        ChatCommandTable GetCommands() const override
        {
            static ChatCommandTable assistantCommands = {
                {"reload", HandleReloadCommand, SEC_ADMINISTRATOR, Console::Yes},
            };
            static ChatCommandTable commandTable = {
                {"sba", assistantCommands},
            };
            return commandTable;
        }

    private:
        static bool HandleReloadCommand(ChatHandler* handler, char const* /*args*/)
        {
            InvalidateRotationConfigurations();
            handler->PSendSysMessage("Single Button Assistant rotation cache cleared; configurations reload on the next evaluation.");
            return true;
        }
    };

    class SingleButtonAssistantWorldScript : public WorldScript
    {
    public:
        SingleButtonAssistantWorldScript()
            : WorldScript("SingleButtonAssistantWorldScript", {WORLDHOOK_ON_STARTUP, WORLDHOOK_ON_UPDATE})
        {
        }

        void OnStartup() override
        {
            ExportSpellCatalog();
            ExportReferenceCatalog();
            ExportConditionCatalog();
        }

        void OnUpdate(uint32 diff) override
        {
            elapsed += diff;
            if (elapsed < PENDING_SCAN_INTERVAL_MS)
                return;
            elapsed %= PENDING_SCAN_INTERVAL_MS;
            ProcessAllPendingRotations();
        }

    private:
        static constexpr uint32 PENDING_SCAN_INTERVAL_MS = 1000;
        uint32 elapsed = 0;
    };
}

BygdokSBA::RotationEvaluation BygdokSBA::EvaluatePlayerRotation(Player* player, Unit* target, bool preview)
{
    if (!player || !sConfigMgr->GetOption<bool>("SingleButtonAssistant.Enable", true))
        return {};
    uint32 specialisation = DetectSpecialisation(player);
    std::shared_ptr<RotationConfiguration const> config = GetRotationConfiguration(player, specialisation);
    if (!config)
        return {};
    uint32 enemyCount = CountNearbyEnemies(player, target);
    std::string debugRequestId;
    if (preview && ConsumeDebugRequest(player->getClass(), specialisation, debugRequestId))
    {
        RotationTrace trace;
        SpellChoice choice = EvaluateRotation(player, target, *config, enemyCount, &trace, preview);
        WriteRotationDebugReport(trace, debugRequestId);
        return {true, choice};
    }
    return {true, EvaluateRotation(player, target, *config, enemyCount, nullptr, preview)};
}

void AddSC_SingleButtonAssistant()
{
    new SingleButtonAssistantScript();
    new SingleButtonAssistantWorldScript();
    new SingleButtonAssistantCommandScript();
}
