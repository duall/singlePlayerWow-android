package com.denartes.bygdoketernal.realm

import java.io.File
import java.nio.file.Files
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test

class RealmConfigInstallerTest {
    @Test
    fun `maximum player level updates exactly one setting in each config`() {
        val worldserver = setRealmConfigInteger(
            "MaxPlayerLevel = 80\nOtherSetting = 1\n",
            RealmMaxPlayerLevelSettingsStore.WORLD_SERVER_KEY,
            60
        )
        val playerbots = setRealmConfigInteger(
            "Playerbots.RandomBotMaxLevel = 80\nOtherSetting = 1\n",
            RealmMaxPlayerLevelSettingsStore.PLAYERBOTS_KEY,
            60
        )

        assertTrue(worldserver.contains("MaxPlayerLevel = 60"))
        assertTrue(playerbots.contains("Playerbots.RandomBotMaxLevel = 60"))
        assertTrue(worldserver.contains("OtherSetting = 1"))
        assertTrue(playerbots.contains("OtherSetting = 1"))
    }

    @Test(expected = IllegalArgumentException::class)
    fun `maximum player level rejects values above supported cap`() {
        setRealmConfigInteger(
            "MaxPlayerLevel = 80",
            RealmMaxPlayerLevelSettingsStore.WORLD_SERVER_KEY,
            81
        )
    }

    @Test
    fun `SBA rotation directory is written as an escaped config string`() {
        val updated = setRealmConfigString(
            "[worldserver]\nSingleButtonAssistant.RotationDirectory = \"old/path\"\n",
            "SingleButtonAssistant.RotationDirectory",
            "/data/realm with space/rotation"
        )

        assertTrue(updated.contains("SingleButtonAssistant.RotationDirectory = \"/data/realm with space/rotation\""))
    }

    @Test
    fun `runtime module regeneration preserves app managed paths and level for normal and portable startup`() {
        val root = Files.createTempDirectory("realm-runtime-modules").toFile()
        try {
            val store = RealmModConfigStore(File(root, "saved")) { mod ->
                val settings = mod.enableKeys.joinToString("\n") { "$it = 1" }
                when (mod) {
                    RealmMods.singleButtonAssistant ->
                        "$settings\nSingleButtonAssistant.RotationDirectory = \"data/single-button-assistant\"\n"
                    RealmMods.playerbots -> "$settings\nPlayerbots.RandomBotMaxLevel = 80\n"
                    else -> settings
                }
            }
            val saved = RealmModConfig.replace(
                store.load(RealmMods.singleButtonAssistant),
                mapOf("SingleButtonAssistant.RotationDirectory" to "\"saved/other\"")
            )
            store.save(RealmMods.singleButtonAssistant, saved)
            val runtime = File(root, "runtime")
            val rotation = File(root, "realm data/single-button-assistant")
            val portable = mapOf(
                RealmMods.singleButtonAssistant to "SingleButtonAssistant.RotationDirectory = \"portable/other\""
            )
            for (configs in listOf(emptyMap(), portable)) {
                installRealmModuleConfigs(store, runtime, rotation, 60, configs)
                val effective = RealmModConfig.values(File(runtime, RealmMods.singleButtonAssistant.configFile).readText())
                assertEquals("\"${rotation.absolutePath.replace("\\", "\\\\")}\"", effective["SingleButtonAssistant.RotationDirectory"])
                assertEquals("1", effective["SingleButtonAssistant.Enable"])
                assertEquals("60", RealmModConfig.values(File(runtime, RealmMods.playerbots.configFile).readText())[
                    RealmMaxPlayerLevelSettingsStore.PLAYERBOTS_KEY
                ])
            }
            assertEquals("\"saved/other\"", RealmModConfig.values(store.load(RealmMods.singleButtonAssistant))[
                "SingleButtonAssistant.RotationDirectory"
            ])
        } finally {
            root.deleteRecursively()
        }
    }

    @Test
    fun `SQL replacement removes moved migrations and retired modules without touching realm data`() {
        val root = Files.createTempDirectory("realm-sql-install").toFile()
        try {
            val sql = File(root, "sql")
            val stale = File(sql, "data/sql/updates/db_auth/2024_01_20_00.sql")
            requireNotNull(stale.parentFile).mkdirs()
            stale.writeText("old migration")
            val retired = File(sql, "modules/mod-ollama-chat/old.sql")
            requireNotNull(retired.parentFile).mkdirs()
            retired.writeText("retired module")
            val data = File(root, "data/characters.ibd")
            requireNotNull(data.parentFile).mkdirs()
            data.writeText("persistent character data")

            repeat(2) {
                replaceBundledRealmSql(sql) { destination ->
                    val archived = File(destination, "data/sql/archive/db_auth/2024_01_20_00.sql")
                    requireNotNull(archived.parentFile).mkdirs()
                    archived.writeText("archived migration")
                }
                assertFalse(stale.exists())
                assertFalse(retired.exists())
                assertEquals(1, sql.walkTopDown().count { it.name == "2024_01_20_00.sql" })
                assertEquals("persistent character data", data.readText())
            }
        } finally {
            root.deleteRecursively()
        }
    }

    @Test
    fun `SQL copy failure propagates and a later attempt replaces partial files`() {
        val root = Files.createTempDirectory("realm-sql-retry").toFile()
        try {
            val sql = File(root, "sql")
            val failure = IllegalStateException("asset copy failed")
            try {
                replaceBundledRealmSql(sql) { destination ->
                    File(destination, "partial.sql").writeText("partial")
                    throw failure
                }
                throw AssertionError("Expected asset copy failure")
            } catch (actual: IllegalStateException) {
                assertTrue(actual === failure)
            }
            replaceBundledRealmSql(sql) { destination ->
                File(destination, "complete.sql").writeText("complete")
            }
            assertFalse(File(sql, "partial.sql").exists())
            assertEquals("complete", File(sql, "complete.sql").readText())
        } finally {
            root.deleteRecursively()
        }
    }
}
