package com.denartes.bygdoketernal.realm

import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test
import java.io.File
import java.nio.file.Files

class RealmModConfigTest {
    @Test
    fun `collectibles can be disabled without losing category preferences or requiring bots`() {
        val collectibles = RealmMods.all.single { it.id == "mod-bygdok-collectibles" }
        assertFalse(collectibles.requiresPlayerbots)
        val defaults = """
            BygdokCollectibles.Enable = 1
            BygdokCollectibles.AccountWideMounts = 1
            BygdokCollectibles.AccountWidePets = 1
            BygdokCollectibles.GuaranteeBossMounts = 1
            BygdokCollectibles.GuaranteeBossPets = 1
            BygdokCollectibles.GuaranteeLegendaryEquipment = 0
            BygdokCollectibles.GuaranteeRareEquipment = 0
            BygdokCollectibles.GuaranteeProfessionRecipes = 0
            BygdokCollectibles.GuaranteeToys = 1
        """.trimIndent()
        val directory = Files.createTempDirectory("realm-collectibles").toFile()
        try {
            val store = RealmModConfigStore(directory) { defaults }
            store.setEnabled(collectibles, false)
            val settings = RealmModConfig.values(store.load(collectibles))
            assertEquals("0", settings[RealmModConfig.ENABLED_KEY])
            assertFalse(RealmModConfig.enabled(collectibles, store.load(collectibles)))
            assertEquals("1", settings["BygdokCollectibles.GuaranteeBossMounts"])
            assertEquals("0", settings["BygdokCollectibles.GuaranteeRareEquipment"])
            assertEquals("1", settings["BygdokCollectibles.AccountWideMounts"])
            assertEquals("1", settings["BygdokCollectibles.AccountWidePets"])
            store.setEnabled(collectibles, true)
            assertTrue(RealmModConfig.enabled(collectibles, store.load(collectibles)))
            try {
                store.save(collectibles, store.load(collectibles)
                    .replace("BygdokCollectibles.GuaranteeBossMounts = 1", "BygdokCollectibles.GuaranteeBossMounts = 2"))
                throw AssertionError("Invalid category boolean accepted")
            } catch (expected: IllegalArgumentException) {
                assertTrue(expected.message.orEmpty().contains("GuaranteeBossMounts"))
            }
        } finally {
            directory.deleteRecursively()
        }
    }

    @Test
    fun `account mounts and pets have independent persistent validated switches`() {
        val collectibles = RealmMods.all.single { it.id == "mod-bygdok-collectibles" }
        val defaults = """
            BygdokCollectibles.Enable = 1
            BygdokCollectibles.AccountWideMounts = 1
            BygdokCollectibles.AccountWidePets = 1
            BygdokCollectibles.GuaranteeBossMounts = 1
        """.trimIndent()
        val directory = Files.createTempDirectory("realm-account-collections").toFile()
        try {
            val store = RealmModConfigStore(directory) { defaults }
            store.save(collectibles, store.load(collectibles)
                .replace("AccountWideMounts = 1", "AccountWideMounts = 0"))
            store.setEnabled(collectibles, false)
            store.setEnabled(collectibles, true)
            val restored = RealmModConfigStore(directory) { defaults }
            var settings = RealmModConfig.values(restored.load(collectibles))
            assertEquals("0", settings["BygdokCollectibles.AccountWideMounts"])
            assertEquals("1", settings["BygdokCollectibles.AccountWidePets"])
            assertEquals("1", settings["BygdokCollectibles.GuaranteeBossMounts"])
            restored.save(collectibles, restored.load(collectibles)
                .replace("AccountWideMounts = 0", "AccountWideMounts = 1")
                .replace("AccountWidePets = 1", "AccountWidePets = false"))
            settings = RealmModConfig.values(restored.load(collectibles))
            assertEquals("1", settings["BygdokCollectibles.AccountWideMounts"])
            assertEquals("false", settings["BygdokCollectibles.AccountWidePets"])
            for (key in listOf("AccountWideMounts", "AccountWidePets")) {
                try {
                    restored.save(collectibles, defaults.replace("$key = 1", "$key = invalid"))
                    throw AssertionError("Invalid collection boolean accepted")
                } catch (expected: IllegalArgumentException) {
                    assertTrue(expected.message.orEmpty().contains(key))
                }
            }
        } finally {
            directory.deleteRecursively()
        }
    }

    private val mod = RealmMods.all.first()
    private val defaults = """
        [worldserver]
        # Keep the bundled documentation
        Account.Achievements.Enable = 1
        Account.Achievements.Excluded = 0
    """.trimIndent()

    @Test
    fun `settings survive store recreation runtime regeneration and updated bundled defaults`() {
        val directory = Files.createTempDirectory("realm-mod-settings").toFile()
        try {
            val store = RealmModConfigStore(directory) { defaults }
            store.setEnabled(mod, false)
            val updated = "$defaults\nNew.Setting = 25\n"
            val recreated = RealmModConfigStore(directory) { updated }
            val loaded = recreated.load(mod)
            assertFalse(RealmModConfig.enabled(mod, loaded))
            assertEquals("25", RealmModConfig.values(loaded)["New.Setting"])
            assertTrue(loaded.contains("# Keep the bundled documentation"))
            assertTrue(File(directory, mod.configFile).isFile)
        } finally {
            directory.deleteRecursively()
        }
    }

    @Test
    fun `legacy ollama chat settings migrate into llm chatter config`() {
        val directory = Files.createTempDirectory("realm-mod-migration").toFile()
        try {
            val chatter = RealmMods.all.single { it.id == "mod-llm-chatter" }
            val legacy = File(directory, "mod_ollama_chat.conf")
            legacy.writeText("""
                OllamaChat.Enable = 1
                OllamaChat.Model = llama3.2:1b
                OllamaChat.Url = http://localhost:11434/api/generate
                Bygdok.Ollama.Managed = 1
                Bygdok.Ollama.AllowModelDownload = 1
            """.trimIndent())
            val store = RealmModConfigStore(directory) { definition ->
                if (definition == chatter) """
                    LLMChatter.Enable = 0
                    LLMChatter.Provider = ollama
                    LLMChatter.Model = qwen2.5:0.5b
                    LLMChatter.Ollama.BaseUrl = http://127.0.0.1:11435
                    Bygdok.Ollama.Managed = 0
                    Bygdok.Ollama.AllowModelDownload = 0
                """.trimIndent() else defaults
            }

            val migrated = RealmModConfig.values(store.load(chatter))

            assertEquals("1", migrated["LLMChatter.Enable"])
            assertEquals("llama3.2:1b", migrated["LLMChatter.Model"])
            assertEquals("http://localhost:11434", migrated["LLMChatter.Ollama.BaseUrl"])
            assertEquals("1", migrated[RealmOllamaConfig.MANAGED])
            assertEquals("1", migrated[RealmOllamaConfig.DOWNLOAD])
            assertTrue(File(directory, chatter.configFile).isFile)
            assertTrue(legacy.isFile)
        } finally {
            directory.deleteRecursively()
        }
    }

    @Test
    fun `playerbots dependency affects effective configs without losing user preferences`() {
        val configs = RealmMods.all.associateWith { definition ->
            "[worldserver]\n" + definition.enableKeys.joinToString("\n") { "$it = 1" } + "\n"
        }.toMutableMap()
        configs[RealmMods.playerbots] = "Playerbots.Enabled = 0\n"
        val runtime = RealmModConfig.runtimeConfigs(configs)
        for (dependent in RealmMods.all.filter { it.requiresPlayerbots }) {
            assertFalse(RealmModConfig.enabled(dependent, runtime.getValue(dependent)))
            assertTrue(RealmModConfig.enabled(dependent, configs.getValue(dependent)))
        }
        configs[RealmMods.playerbots] = "Playerbots.Enabled = 1\n"
        assertTrue(RealmModConfig.runtimeConfigs(configs)
            .filterKeys { it.requiresPlayerbots }.all { (mod, text) -> RealmModConfig.enabled(mod, text) })
    }

    @Test
    fun `dungeon finder expansion remains enabled without playerbots and persists its settings`() {
        val directory = Files.createTempDirectory("realm-lfg-expansion").toFile()
        try {
            val lfg = RealmMods.all.single { it.id == "mod-lfg-expansion" }
            val store = RealmModConfigStore(File(directory, "saved")) { definition ->
                if (definition == lfg) {
                    "LfgExpansion.Enable = 1\nLfgExpansion.BotLock = 1\nLfgExpansion.BotTier = 0\n"
                } else {
                    definition.enableKeys.joinToString("\n") { "$it = 1" }
                }
            }
            store.setEnabled(RealmMods.playerbots, false)
            store.save(lfg, store.load(lfg).replace("LfgExpansion.BotTier = 0", "LfgExpansion.BotTier = 1"))
            val runtime = File(directory, "runtime")
            store.install(runtime)
            val effective = File(runtime, lfg.configFile).readText()
            assertTrue(RealmModConfig.enabled(lfg, effective))
            assertEquals("1", RealmModConfig.values(effective)["LfgExpansion.BotTier"])
            assertTrue(File(runtime, "${lfg.configFile}.dist").isFile)
            store.setEnabled(lfg, false)
            store.install(runtime)
            assertFalse(RealmModConfig.enabled(lfg, File(runtime, lfg.configFile).readText()))
            assertEquals("1", RealmModConfig.values(store.load(lfg))["LfgExpansion.BotTier"])
        } finally {
            directory.deleteRecursively()
        }
    }

    @Test
    fun `pvp title thresholds are installed and saved settings survive regeneration`() {
        val directory = Files.createTempDirectory("realm-pvp-titles").toFile()
        try {
            val repo = generateSequence(File(checkNotNull(System.getProperty("user.dir")))) { it.parentFile }
                .first { File(it, "modules/manifest.json").isFile }
            val pvp = RealmMods.all.single { it.id == "mod-pvp-titles" }
            val canonical = File(repo, "configs/modules/${pvp.configFile}").readText()
            val template = File(repo, "configs/modules/${pvp.configFile}.dist").readText()
            val expected = RealmModConfig.values(RealmModConfig.merge(template, canonical))
            val store = RealmModConfigStore(File(directory, "saved")) { definition ->
                if (definition == pvp) RealmModConfig.merge(template, canonical)
                else definition.enableKeys.joinToString("\n") { "$it = 1" }
            }
            val runtime = File(directory, "runtime")
            store.install(runtime)
            val installed = RealmModConfig.values(File(runtime, pvp.configFile).readText())
            assertEquals("1", installed["PvPTitles.Enable"])
            for (rank in 1..14) {
                assertTrue(expected.containsKey("PvPTitles.Rank_$rank"))
                assertEquals(expected["PvPTitles.Rank_$rank"], installed["PvPTitles.Rank_$rank"])
            }
            store.save(pvp, RealmModConfig.replace(store.load(pvp), mapOf("PvPTitles.Rank_1" to "17")))
            store.install(runtime)
            assertEquals("17", RealmModConfig.values(File(runtime, pvp.configFile).readText())["PvPTitles.Rank_1"])
            assertTrue(File(runtime, "${pvp.configFile}.dist").isFile)
        } finally {
            directory.deleteRecursively()
        }
    }

    @Test
    fun `disabled auction house and duel reset turn off both features`() {
        for (id in listOf("mod-ah-bot-plus", "mod-duel-reset")) {
            val definition = RealmMods.all.single { it.id == id }
            val text = definition.enableKeys.joinToString("\n") { "$it = 1" }
            val changed = RealmModConfig.replace(text, definition.enableKeys.associateWith { "0" })
            assertFalse(RealmModConfig.enabled(definition, changed))
            assertTrue(RealmModConfig.values(changed).values.all { it == "0" })
        }
    }

    @Test
    fun `master switch preserves independently configured auction buyer and seller`() {
        val directory = Files.createTempDirectory("realm-mod-switch").toFile()
        try {
            val auction = RealmMods.all.single { it.id == "mod-ah-bot-plus" }
            val store = RealmModConfigStore(directory) { definition ->
                definition.enableKeys.joinToString("\n") { "$it = ${if (it.endsWith("Buyer")) 0 else 1}" }
            }
            store.setEnabled(auction, false)
            assertFalse(RealmModConfig.enabled(auction, store.load(auction)))
            store.install(File(directory, "runtime"))
            val effective = File(directory, "runtime/${auction.configFile}").readText()
            assertTrue(RealmModConfig.values(effective).values.all { it == "0" })
            assertFalse(effective.contains(RealmModConfig.ENABLED_KEY))
            store.setEnabled(auction, true)
            val values = RealmModConfig.values(store.load(auction))
            assertEquals("1", values["AuctionHouseBot.EnableSeller"])
            assertEquals("0", values["AuctionHouseBot.EnableBuyer"])
        } finally {
            directory.deleteRecursively()
        }
    }

    @Test
    fun `portable import configs cannot overwrite app saved choices`() {
        val directory = Files.createTempDirectory("realm-mod-import").toFile()
        try {
            val store = RealmModConfigStore(File(directory, "saved")) { definition ->
                definition.enableKeys.joinToString("\n") { "$it = 1" }
            }
            val runtime = File(directory, "runtime")
            store.setEnabled(mod, false)
            store.install(runtime, mapOf(mod to mod.enableKeys.joinToString("\n") { "$it = 1" }))
            assertFalse(RealmModConfig.enabled(mod, File(runtime, mod.configFile).readText()))
            assertFalse(RealmModConfig.enabled(mod, store.load(mod)))
        } finally {
            directory.deleteRecursively()
        }
    }

    @Test
    fun `mod controls lock during startup import and active processes`() {
        assertTrue(RealmState().canEditMods)
        assertTrue(RealmState(phase = RealmPhase.DATABASE_READY, database = ComponentStatus.RUNNING).canEditMods)
        for (phase in RealmPhase.entries.filter { RealmState(phase = it).isBusy }) {
            assertFalse(RealmState(phase = phase).canEditMods)
        }
        assertFalse(RealmState(authserver = ComponentStatus.STARTING).canEditMods)
        assertFalse(RealmState(worldserver = ComponentStatus.RUNNING).canEditMods)
        RealmRuntime.beginStart()
        try {
            var saved = false
            try {
                RealmRuntime.editModSettings { saved = true }
                throw AssertionError("Should reject edits while starting")
            } catch (_: IllegalStateException) {
                assertFalse(saved)
            }
        } finally {
            RealmRuntime.resetToDefault()
        }
    }

    @Test
    fun `rejects invalid configs without replacing saved settings`() {
        val directory = Files.createTempDirectory("realm-mod-validation").toFile()
        try {
            val store = RealmModConfigStore(directory) { defaults }
            store.save(mod, defaults)
            val previous = File(directory, mod.configFile).readText()
            val invalid = listOf(
                defaults + "\nAccount.Achievements.Enable = 0",
                defaults.replace("Enable = 1", "Enable = maybe"),
                defaults.replace("Excluded = 0", "Excluded = not-a-number"),
                defaults + "\nBroken syntax",
                defaults + "\nPrompt = \"unclosed",
                defaults + "\n[authserver]",
                defaults + "\nPath = bad\u0000path",
                "Account.Achievements.Enable = 1\n"
            )
            for (text in invalid) {
                try {
                    store.save(mod, text)
                    throw AssertionError("Invalid config was accepted: $text")
                } catch (_: IllegalArgumentException) {
                    assertEquals(previous, File(directory, mod.configFile).readText())
                }
            }
        } finally {
            directory.deleteRecursively()
        }
    }

    @Test
    fun `parser supports empty values quotes comments and equals in strings`() {
        val settings = RealmModConfig.values("""
            [worldserver]
            Blank =
            Prompt = "text # inside = quoted" # trailing comment
            Url = http://localhost:11434/api/generate
        """.trimIndent())
        assertEquals("", settings["Blank"])
        assertEquals("\"text # inside = quoted\"", settings["Prompt"])
        assertEquals("http://localhost:11434/api/generate", settings["Url"])
        val changed = RealmModConfig.replace("X = 1\n", mapOf("X" to "2", "New.Key" to "\"value\""))
        assertEquals(mapOf("X" to "2", "New.Key" to "\"value\""), RealmModConfig.values(changed))
        assertEquals(1, changed.lineSequence().count { it == "[worldserver]" })
    }

    @Test
    fun `installation replaces stale aliases and always reapplies saved preferences`() {
        val directory = Files.createTempDirectory("realm-mod-install").toFile()
        try {
            val store = RealmModConfigStore(File(directory, "saved")) { definition ->
                definition.enableKeys.joinToString("\n") { "$it = 1" }
            }
            val runtime = File(directory, "runtime").apply { mkdirs() }
            File(runtime, "guildmate.conf.dist").writeText("GuildMate.Enable = 1")
            File(runtime, "old-module.conf").writeText("Old.Enable = 1")
            store.setEnabled(mod, false)
            repeat(2) {
                store.install(runtime)
                assertEquals(RealmMods.all.flatMap { listOf(it.configFile, "${it.configFile}.dist") }.toSet(), runtime.list()?.toSet())
                assertFalse(RealmModConfig.enabled(mod, File(runtime, mod.configFile).readText()))
                for (definition in RealmMods.all) {
                    val template = File(runtime, "${definition.configFile}.dist").readText()
                    assertTrue(template.startsWith("[worldserver]\n"))
                    assertTrue(RealmModConfig.enabled(definition, template))
                }
            }
        } finally {
            directory.deleteRecursively()
        }
    }

    @Test
    fun `enchanting multipliers must be supported positive decimals`() {
        val enchanting = RealmMods.all.single { it.id == "mod-bygdok-enchanting" }
        val defaults = "BygdokEnchanting.Enable = 0\nEnchanterNPC.ServiceMarkup = 1.30\nEnchanterNPC.MaterialMarkup = 300.0\n"
        for (keyValue in listOf("1.30", "300.0")) {
            for (value in listOf("0.5", "1", "300", ".000001", "2147483647")) {
                RealmModConfig.validate(enchanting, defaults.replace(keyValue, value), defaults)
            }
            for (value in listOf("0", "-1", "NaN", "Infinity", "invalid", "1e2", "0.0000001", "2147483648")) {
                try {
                    RealmModConfig.validate(enchanting, defaults.replace(keyValue, value), defaults)
                    throw AssertionError("Invalid multiplier was accepted: $value")
                } catch (_: IllegalArgumentException) {
                }
            }
        }
    }

    @Test
    fun `enchanting fallback price must be a positive copper integer`() {
        val enchanting = RealmMods.all.single { it.id == "mod-bygdok-enchanting" }
        val defaults = "BygdokEnchanting.Enable = 0\nEnchanterNPC.ReagentFallbackPrice = 1\n"
        for (value in listOf("1", "25", "2147483647", "00001")) {
            RealmModConfig.validate(enchanting, defaults.replace("Price = 1", "Price = $value"), defaults)
        }
        for (value in listOf("0", "-1", "1.5", "1e2", "2147483648", "invalid")) {
            try {
                RealmModConfig.validate(enchanting, defaults.replace("Price = 1", "Price = $value"), defaults)
                throw AssertionError("Invalid fallback price was accepted: $value")
            } catch (_: IllegalArgumentException) {
            }
        }
    }

    @Test
    fun `experimental enchanting switch preserves configured multipliers`() {
        val directory = Files.createTempDirectory("realm-enchanting").toFile()
        try {
            val enchanting = RealmMods.all.single { it.id == "mod-bygdok-enchanting" }
            val store = RealmModConfigStore(File(directory, "saved")) { definition ->
                if (definition == enchanting) {
                    "BygdokEnchanting.Enable = 0\nEnchanterNPC.ServiceMarkup = 1.5\nEnchanterNPC.MaterialMarkup = 250\nEnchanterNPC.ReagentFallbackPrice = 5\n"
                } else {
                    definition.enableKeys.joinToString("\n") { "$it = 1" }
                }
            }
            assertFalse(RealmModConfig.enabled(enchanting, store.load(enchanting)))
            store.setEnabled(enchanting, true)
            val runtime = File(directory, "runtime")
            store.install(runtime)
            val effective = File(runtime, enchanting.configFile).readText()
            assertTrue(RealmModConfig.enabled(enchanting, effective))
            assertEquals("1.5", RealmModConfig.values(effective)["EnchanterNPC.ServiceMarkup"])
            assertEquals("250", RealmModConfig.values(effective)["EnchanterNPC.MaterialMarkup"])
            assertEquals("5", RealmModConfig.values(effective)["EnchanterNPC.ReagentFallbackPrice"])
            store.setEnabled(enchanting, false)
            store.install(runtime)
            assertFalse(RealmModConfig.enabled(enchanting, File(runtime, enchanting.configFile).readText()))
            assertEquals("1.5", RealmModConfig.values(store.load(enchanting))["EnchanterNPC.ServiceMarkup"])
            assertEquals("250", RealmModConfig.values(store.load(enchanting))["EnchanterNPC.MaterialMarkup"])
            assertEquals("5", RealmModConfig.values(store.load(enchanting))["EnchanterNPC.ReagentFallbackPrice"])
        } finally {
            directory.deleteRecursively()
        }
    }

    @Test
    fun `catalog matches configurable modules and all bundled configs validate`() {
        val repo = generateSequence(File(checkNotNull(System.getProperty("user.dir")))) { it.parentFile }
            .first { File(it, "modules/manifest.json").isFile }
        val manifest = File(repo, "modules/manifest.json").readText()
        val ids = Regex(""""name"\s*:\s*"([^"]+)"""").findAll(manifest).map { it.groupValues[1] }.toSet()
        val catalog = RealmMods.all.map { it.id }.toSet()
        val alwaysEnabledModules = (ids - catalog).filter { !File(repo, "modules/$it/conf").isDirectory }.toSet()
        assertEquals(ids - alwaysEnabledModules, catalog)
        assertEquals(20, RealmMods.all.size)
        for (definition in RealmMods.all) {
            val canonical = File(repo, "configs/modules/${definition.configFile}")
            val template = File(repo, "configs/modules/${definition.configFile}.dist")
            val source = if (template.isFile) template else File(repo, "modules/${definition.id}/conf/${definition.configFile}.dist")
            val text = RealmModConfig.merge(source.readText(), if (canonical.isFile) canonical.readText() else null)
            RealmModConfig.validate(definition, RealmModConfig.merge(text, null), text)
        }
    }
}
