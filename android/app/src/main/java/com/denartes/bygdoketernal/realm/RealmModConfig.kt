package com.denartes.bygdoketernal.realm

import java.io.File
import java.nio.file.Files
import java.nio.file.StandardCopyOption

data class RealmModDefinition(
    val id: String,
    val title: String,
    val configFile: String,
    val enableKeys: List<String>,
    val requiresPlayerbots: Boolean = false,
    val warning: String = ""
)

object RealmMods {
    val all = listOf(
        RealmModDefinition("mod-account-achievements", "Account Achievements", "mod_achievements.conf", listOf("Account.Achievements.Enable")),
        RealmModDefinition("mod-aoe-loot", "AoE Loot", "mod_aoe_loot.conf", listOf("AOELoot.Enable")),
        RealmModDefinition("mod-ah-bot-plus", "Auction House Bot", "mod_ahbot.conf", listOf("AuctionHouseBot.EnableSeller", "AuctionHouseBot.EnableBuyer"),
            warning = "Turning this off stops buying and selling, but does not remove existing auctions."),
        RealmModDefinition("mod-duel-reset", "Duel Reset", "duelreset.conf", listOf("DuelReset.Cooldowns", "DuelReset.HealthMana")),
        RealmModDefinition("mod-emblem-transfer", "Emblem Transfer", "emblem_transfer.conf", listOf("EmblemTransfer.Enable"),
            warning = "Pending transfers are retained while disabled."),
        RealmModDefinition("mod-guildhouse", "Guildhouse", "mod_guildhouse.conf", listOf("GuildHouse.Enable"),
            warning = "Existing houses, NPCs and objects are retained while disabled."),
        RealmModDefinition("mod-instance-reset", "Instance Reset", "instance-reset.conf", listOf("instanceReset.Enable")),
        RealmModDefinition("mod-bygdok-collectibles", "Bygdok Collectibles", "mod_bygdok_collectibles.conf", listOf("BygdokCollectibles.Enable"),
            warning = "Human-only guarantees and account-wide mount/pet collections. History and learned spells are retained while disabled."),
        RealmModDefinition("mod-bygdok-enchanting", "Bygdok Enchanting (Experimental)", "mod_bygdok_enchanting.conf", listOf("BygdokEnchanting.Enable"),
            warning = "Only reviewed enchantments are available. Disenchanting is not yet supported; the existing NPC Enchanter is unaffected."),
        RealmModDefinition("mod-npc-enchanter", "NPC Enchanter", "npc_enchanter.conf", listOf("Enchanter.Enable")),
        RealmModDefinition("mod-reagent-bank", "Reagent Bank", "reagent_bank.conf", listOf("ReagentBank.Enable"),
            warning = "Stored items are retained but inaccessible while disabled."),
        RealmModDefinition("mod-playerbots", "Playerbots", "playerbots.conf", listOf("Playerbots.Enabled"),
            warning = "Turning this off also disables Guild Mate, Bot Level Brackets and LLM Chatter for that server session."),
        RealmModDefinition("mod-player-bot-level-brackets", "Bot Level Brackets", "mod_player_bot_level_brackets.conf", listOf("BotLevelBrackets.Enabled"), true),
        RealmModDefinition("mod-individual-progression", "Individual Progression", "individualProgression.conf", listOf("IndividualProgression.Enable"),
            warning = "Disabling runtime behavior does not undo world SQL changes or restore a stock WotLK realm."),
        RealmModDefinition("mod-pvp-titles", "PvP Titles", "mod_pvptitles.conf", listOf("PvPTitles.Enable")),
        RealmModDefinition("mod-lfg-expansion", "Dungeon Finder Expansion", "mod_lfg_expansion.conf", listOf("LfgExpansion.Enable"),
            warning = "Random dungeon choices can be redirected to the group's progression expansion."),
        RealmModDefinition("mod-guild-mate", "Guild Mate", "mod_guild_mate.conf", listOf("GuildMate.Enable"), true),
        RealmModDefinition("mod-transmog-plus", "Transmog Plus", "mod_transmog_plus.conf", listOf("Transmog.Enable"),
            warning = "Saved appearances remain when disabled."),
        RealmModDefinition("mod-llm-chatter", "LLM Chatter", "mod_llm_chatter.conf", listOf("LLMChatter.Enable"), true,
            "The bridge starts with the realm. Configure a local Ollama or hosted provider in this file."),
        RealmModDefinition("mod-single-button-assistant", "Single Button Assistant", "mod_single_button_assistant.conf",
            listOf("SingleButtonAssistant.Enable"))
    )
    val playerbots = all.single { it.id == "mod-playerbots" }
    val individualProgression = all.single { it.id == "mod-individual-progression" }
    val singleButtonAssistant = all.single { it.id == "mod-single-button-assistant" }
}

object RealmModConfig {
    const val ENABLED_KEY = "Bygdok.Mod.Enabled"
    private val assignment = Regex("""^([A-Za-z][A-Za-z0-9_.]*)\s*=\s*(.*)$""")
    private val booleans = setOf("0", "1", "true", "false")

    fun values(text: String): LinkedHashMap<String, String> {
        require(text.length <= 256 * 1024) { "Module config exceeds 256 KB" }
        val result = linkedMapOf<String, String>()
        text.lineSequence().forEachIndexed { index, raw ->
            val line = raw.trim()
            require(line.none { it.code < 32 && it != '\t' }) { "Control character on line ${index + 1}" }
            if (line.isEmpty() || line.startsWith("#")) return@forEachIndexed
            if (line == "[worldserver]") return@forEachIndexed
            val match = assignment.matchEntire(line)
                ?: throw IllegalArgumentException("Expected Key = value on line ${index + 1}")
            val key = match.groupValues[1]
            var quoted = false
            var escaped = false
            val value = match.groupValues[2]
            var end = value.length
            for ((position, char) in value.withIndex()) {
                if (escaped) {
                    escaped = false
                } else if (char == '\\' && quoted) {
                    escaped = true
                } else if (char == '"') {
                    quoted = !quoted
                } else if (char == '#' && !quoted) {
                    end = position
                    break
                }
            }
            require(!quoted) { "Unclosed quote for $key on line ${index + 1}" }
            require(key !in result) { "Duplicate setting: $key" }
            result[key] = value.substring(0, end).trim()
        }
        return result
    }

    fun merge(defaults: String, overrides: String?): String =
        replace(defaults, overrides?.let(::values).orEmpty())

    fun migrateLegacyOllamaChat(text: String): String {
        val legacy = values(text)
        val migrated = linkedMapOf<String, String>()
        legacy["OllamaChat.Enable"]?.let { migrated["LLMChatter.Enable"] = it }
        legacy["OllamaChat.Model"]?.let { migrated["LLMChatter.Model"] = it }
        legacy["OllamaChat.Url"]?.let { value ->
            migrated["LLMChatter.Ollama.BaseUrl"] = value.trim().trim('"')
                .trimEnd('/')
                .removeSuffix("/api/generate")
                .removeSuffix("/api/chat")
        }
        for (key in listOf("Bygdok.Ollama.Managed", "Bygdok.Ollama.AllowModelDownload")) {
            legacy[key]?.let { migrated[key] = it }
        }
        return replace("", migrated)
    }

    fun replace(text: String, settings: Map<String, String>): String {
        values(text)
        val remaining = settings.toMutableMap()
        val lines = text.lineSequence().filter { it.trim() != "[worldserver]" }.map { line ->
            val key = assignment.matchEntire(line.trim())?.groupValues?.get(1)
            if (key != null && remaining.containsKey(key)) "$key = ${remaining.remove(key)}" else line
        }.toMutableList()
        remaining.forEach { (key, value) -> lines.add("$key = $value") }
        return "[worldserver]\n" + lines.joinToString("\n").trim() + "\n"
    }

    fun enabled(mod: RealmModDefinition, text: String): Boolean {
        val settings = values(text)
        if (settings[ENABLED_KEY]?.lowercase() in setOf("0", "false")) return false
        return mod.enableKeys.any { key ->
            settings[key]?.trim('"')?.lowercase() in setOf("1", "true")
        }
    }

    fun validate(mod: RealmModDefinition, text: String, defaults: String) {
        val settings = values(text)
        val baseline = values(defaults)
        require(settings.keys.containsAll(baseline.keys)) { "Config is missing bundled settings" }
        for (key in mod.enableKeys) {
            require(settings[key]?.lowercase() in booleans) { "$key must be 0, 1, true or false" }
        }
        settings[ENABLED_KEY]?.let { require(it.lowercase() in booleans) { "$ENABLED_KEY must be 0, 1, true or false" } }
        if (mod.id == "mod-bygdok-collectibles") {
            for ((key, value) in settings.filterKeys {
                it.startsWith("BygdokCollectibles.Guarantee") ||
                    it == "BygdokCollectibles.AccountWideMounts" || it == "BygdokCollectibles.AccountWidePets"
            }) {
                require(value.lowercase() in booleans) { "$key must be 0, 1, true or false" }
            }
        }
        if (mod.id == "mod-bygdok-enchanting") {
            for (key in listOf("EnchanterNPC.ServiceMarkup", "EnchanterNPC.MaterialMarkup")) {
                settings[key]?.let { value ->
                    val multiplier = value.toBigDecimalOrNull()
                    require(value.matches(Regex("""(?:\d+(?:\.\d{0,6})?|\.\d{1,6})""")) &&
                        multiplier != null && multiplier.signum() > 0 &&
                        multiplier <= java.math.BigDecimal("2147483647")) {
                        "$key must be a positive decimal up to 2147483647 with at most six fractional digits"
                    }
                }
                settings["EnchanterNPC.ReagentFallbackPrice"]?.let { value ->
                    val price = value.trimStart('0').toLongOrNull()
                    require(value.matches(Regex("""[0-9]+""")) && price != null && price in 1L..2147483647L) {
                        "EnchanterNPC.ReagentFallbackPrice must be an integer from 1 to 2147483647 copper"
                    }
                }
            }
        }
        if (mod == RealmMods.individualProgression) {
            settings["IndividualProgression.RealmWideProgression"]?.let {
                require(it.lowercase() in booleans) { "IndividualProgression.RealmWideProgression must be 0, 1, true or false" }
            }
            settings["IndividualProgression.RealmProgressionStage"]?.let {
                require(RealmProgression.parseStage(it) != null) { "IndividualProgression.RealmProgressionStage must be an integer from 0 to 18" }
            }
        }
        for ((key, defaultValue) in baseline) {
            val value = settings.getValue(key)
            when {
                key in mod.enableKeys -> Unit
                defaultValue.lowercase() in setOf("true", "false") ->
                    require(value.lowercase() in booleans) { "$key must be 0, 1, true or false" }
                defaultValue in setOf("0", "1") && value.lowercase() in booleans -> Unit
                defaultValue.toDoubleOrNull() != null ->
                    require(value.toDoubleOrNull()?.isFinite() == true) { "$key must be a finite number" }
            }
        }
    }

    fun runtimeConfigs(configs: Map<RealmModDefinition, String>): Map<RealmModDefinition, String> {
        val botsEnabled = enabled(RealmMods.playerbots, configs.getValue(RealmMods.playerbots))
        return configs.mapValues { (mod, text) ->
            val effective = if (!enabled(mod, text) || (mod.requiresPlayerbots && !botsEnabled)) {
                replace(text, mod.enableKeys.associateWith { "0" })
            } else text
            effective.lineSequence().filterNot {
                assignment.matchEntire(it.trim())?.groupValues?.get(1) == ENABLED_KEY
            }.joinToString("\n")
        }
    }
}

class RealmModConfigStore(
    private val directory: File,
    private val defaults: (RealmModDefinition) -> String
) {
    fun load(mod: RealmModDefinition): String {
        migrateLegacyConfig(mod)
        val saved = File(directory, mod.configFile)
        return RealmModConfig.merge(defaults(mod), if (saved.isFile) saved.readText() else null)
    }

    private fun migrateLegacyConfig(mod: RealmModDefinition) {
        if (mod.id != "mod-llm-chatter") return
        val target = File(directory, mod.configFile)
        val legacy = File(directory, "mod_ollama_chat.conf")
        if (target.isFile || !legacy.isFile) return
        val migrated = RealmModConfig.merge(
            defaults(mod),
            RealmModConfig.migrateLegacyOllamaChat(legacy.readText())
        )
        save(mod, migrated)
    }

    fun save(mod: RealmModDefinition, text: String) {
        require(mod in RealmMods.all) { "Unknown module: ${mod.id}" }
        RealmModConfig.validate(mod, text, defaults(mod))
        check(directory.isDirectory || directory.mkdirs()) { "Could not create persistent module settings directory" }
        val target = File(directory, mod.configFile)
        val temporary = File.createTempFile(mod.configFile, ".tmp", directory)
        try {
            temporary.outputStream().use { output ->
                output.write(RealmModConfig.replace(text, emptyMap()).toByteArray(Charsets.UTF_8))
                output.fd.sync()
            }
            Files.move(temporary.toPath(), target.toPath(), StandardCopyOption.ATOMIC_MOVE, StandardCopyOption.REPLACE_EXISTING)
        } finally {
            temporary.delete()
        }
    }

    fun setEnabled(mod: RealmModDefinition, enabled: Boolean) {
        val text = load(mod)
        val changes = mutableMapOf(RealmModConfig.ENABLED_KEY to if (enabled) "1" else "0")
        if (enabled && mod.enableKeys.none { RealmModConfig.values(text)[it]?.lowercase() in setOf("1", "true") }) {
            changes.putAll(mod.enableKeys.associateWith { "1" })
        }
        save(mod, RealmModConfig.replace(text, changes))
    }

    fun install(destination: File, portableConfigs: Map<RealmModDefinition, String> = emptyMap()) {
        RealmMods.all.forEach(::migrateLegacyConfig)
        val configs = RealmMods.all.associateWith { mod ->
            val saved = File(directory, mod.configFile)
            val portable = RealmModConfig.merge(defaults(mod), portableConfigs[mod])
            RealmModConfig.merge(portable, if (saved.isFile) saved.readText() else null)
                .also { RealmModConfig.validate(mod, it, defaults(mod)) }
        }
        check(destination.isDirectory || destination.mkdirs()) { "Could not create module runtime config directory" }
        destination.listFiles()?.filter { it.isFile && (it.name.endsWith(".conf") || it.name.endsWith(".conf.dist")) }
            ?.forEach { check(it.delete()) { "Could not replace module config: ${it.name}" } }
        RealmModConfig.runtimeConfigs(configs).forEach { (mod, text) ->
            // AzerothCore requires the original .conf.dist before it loads the active .conf.
            File(destination, "${mod.configFile}.dist").writeText(RealmModConfig.merge(defaults(mod), null))
            File(destination, mod.configFile).writeText(text)
        }
    }
}
