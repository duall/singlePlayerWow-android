package com.denartes.bygdoketernal.realm

import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Test
import java.io.File

class RealmForegroundServiceSchemaTest {
    @Test
    fun `process readiness signals match each daemon and ignore routine output`() {
        assertTrue(matchesReadinessSignal("mariadbd", "mariadbd: ready for connections"))
        assertTrue(matchesReadinessSignal("authserver", "BYGDOK_READY:authserver"))
        assertTrue(matchesReadinessSignal("worldserver", "BYGDOK_READY:worldserver"))
        assertFalse(matchesReadinessSignal("worldserver", "Creating random bot characters"))
        assertFalse(matchesReadinessSignal("playerbots", "BYGDOK_READY:worldserver"))
    }

    @Test
    fun `realm settings parser skips client warnings and validates the returned row`() {
        val parsed = parseRealmDatabaseSettings(
            "Warning: insecure passwordless login\nRealm One\t192.168.1.10\tlocalhost\n"
        )

        assertEquals(PersistedRealmSettings("Realm One", "192.168.1.10", "localhost"), parsed)
        assertNull(parseRealmDatabaseSettings("Warning: insecure passwordless login\n"))
    }

    @Test
    fun `realm address accepts hostnames and rejects sql syntax`() {
        assertTrue(isValidRealmAddress("192.168.0.100"))
        assertTrue(isValidRealmAddress("realm.example.com"))
        assertFalse(isValidRealmAddress("192.168.0.100; DROP TABLE realmlist"))
        assertFalse(isValidRealmAddress(""))
    }

    @Test
    fun `realm name permits normal labels and rejects control characters or excess length`() {
        assertTrue(isValidRealmName("My Realm's Home"))
        assertFalse(isValidRealmName("Realm\nName"))
        assertFalse(isValidRealmName("R".repeat(33)))
    }

    @Test
    fun `initial account credentials match fixed size SRP6 database fields`() {
        val credentials = RealmAccountCredentialGenerator.generate("PLAYER", "password123")

        assertTrue(credentials.saltHex.matches(Regex("[0-9A-F]{64}")))
        assertTrue(credentials.verifierHex.matches(Regex("[0-9A-F]{64}")))
    }

    @Test
    fun `module base sql supports data and legacy module layouts`() {
        val modulesDir = File.createTempFile("module-sql", "")
        modulesDir.delete()
        modulesDir.mkdirs()
        try {
            val worldSql = File(modulesDir, "mod-individual-progression/sql/world/base/quest_xp_table.sql")
            val playerbotsSql = File(modulesDir, "mod-playerbots/data/sql/playerbots/base/playerbots.sql")
            val transmogSql = File(modulesDir, "mod-transmog-plus/sql/characters/mod_transmog_plus_characters.sql")
            worldSql.parentFile?.mkdirs()
            playerbotsSql.parentFile?.mkdirs()
            transmogSql.parentFile?.mkdirs()
            worldSql.writeText("CREATE TABLE custom_quest_xp (entry INT);\n")
            playerbotsSql.writeText("CREATE TABLE playerbots (id INT);\n")
            transmogSql.writeText("CREATE TABLE mod_transmog_plus_appearances (id INT);\n")

            val batches = realmModuleDatabaseBootstrapFiles(modulesDir)

            assertEquals(3, batches.size)
            assertTrue(batches.any { it.moduleName == "mod-individual-progression" && it.database == "acore_world" })
            assertTrue(batches.any { it.moduleName == "mod-playerbots" && it.database == "acore_playerbots" })
            assertTrue(batches.any { it.moduleName == "mod-transmog-plus" && it.database == "acore_characters" })
        } finally {
            modulesDir.deleteRecursively()
        }
    }

    @Test
    fun `base schema import only runs when neither marker nor core schema exists`() {
        assertTrue(RealmForegroundService.shouldImportDatabaseSchema(markerExists = false, coreSchemaExists = false))
        assertFalse(RealmForegroundService.shouldImportDatabaseSchema(markerExists = true, coreSchemaExists = false))
        assertFalse(RealmForegroundService.shouldImportDatabaseSchema(markerExists = false, coreSchemaExists = true))
    }

    @Test
    fun `module schema marker is trusted only when required table exists`() {
        assertTrue(RealmForegroundService.shouldSkipModuleDatabaseBootstrap(markerExists = true, requiredTableExists = true))
        assertFalse(RealmForegroundService.shouldSkipModuleDatabaseBootstrap(markerExists = true, requiredTableExists = false))
        assertFalse(RealmForegroundService.shouldSkipModuleDatabaseBootstrap(markerExists = false, requiredTableExists = true))
    }

    @Test
    fun `transmog table validation only targets characters database`() {
        assertTrue(RealmForegroundService.requiresTransmogSchemaTableCheck("mod-transmog-plus", "acore_characters"))
        assertFalse(RealmForegroundService.requiresTransmogSchemaTableCheck("mod-transmog-plus", "acore_world"))
        assertFalse(RealmForegroundService.requiresTransmogSchemaTableCheck("mod-individual-progression", "acore_world"))
    }

    @Test
    fun `existing collectibles markers cannot skip missing account tables`() {
        val required = RealmForegroundService.requiredModuleSchemaTables("mod-bygdok-collectibles", "acore_characters")
        assertEquals(listOf(
            "mod_bygdok_collectibles_acquisitions",
            "mod_bygdok_collectibles_account",
            "mod_bygdok_collectibles_spell_origins"
        ), required)
        val oldTables = setOf("mod_bygdok_collectibles_acquisitions")
        assertFalse(RealmForegroundService.shouldSkipModuleDatabaseBootstrap(true, required.all { it in oldTables }))
        for (missing in required) {
            val partialSchema = required.toSet() - missing
            assertFalse(RealmForegroundService.shouldSkipModuleDatabaseBootstrap(true, required.all { it in partialSchema }))
        }
        assertTrue(RealmForegroundService.shouldSkipModuleDatabaseBootstrap(true, required.all { it in required }))
        assertTrue(RealmForegroundService.requiredModuleSchemaTables("mod-bygdok-collectibles", "acore_world").isEmpty())
        assertTrue(RealmForegroundService.requiredModuleSchemaTables("mod-playerbots", "acore_characters").isEmpty())
        assertEquals(listOf("mod_transmog_plus_appearances"),
            RealmForegroundService.requiredModuleSchemaTables("mod-transmog-plus", "acore_characters"))
    }

    @Test
    fun `collectibles character bootstrap includes additive account schema`() {
        val modulesDir = File.createTempFile("collectibles-sql", "")
        modulesDir.delete()
        modulesDir.mkdirs()
        try {
            val characterDir = File(modulesDir, "mod-bygdok-collectibles/data/sql/db-characters/base")
            characterDir.mkdirs()
            val history = File(characterDir, "bygdok_collectibles_acquisitions.sql")
            val account = File(characterDir, "bygdok_collectibles_account.sql")
            history.writeText("CREATE TABLE IF NOT EXISTS mod_bygdok_collectibles_acquisitions (guid INT);\n")
            account.writeText("CREATE TABLE IF NOT EXISTS mod_bygdok_collectibles_account (account_id INT);\n")
            val batch = realmModuleDatabaseBootstrapFiles(modulesDir).single()
            assertEquals("mod-bygdok-collectibles", batch.moduleName)
            assertEquals("acore_characters", batch.database)
            assertEquals(setOf(history, account), batch.sqlFiles.toSet())
        } finally {
            modulesDir.deleteRecursively()
        }
    }

    @Test
    fun `database bootstrap mapping keeps runtime database names aligned`() {
        val baseDir = File.createTempFile("sql-base", "")
        baseDir.delete()
        baseDir.mkdirs()
        try {
            val dbAuth = File(baseDir, "db_auth")
            val dbCharacters = File(baseDir, "db_characters")
            val dbWorld = File(baseDir, "db_world")
            dbAuth.mkdirs()
            dbCharacters.mkdirs()
            dbWorld.mkdirs()

            val authSql = File(dbAuth, "001_auth.sql")
            val characterSql = File(dbCharacters, "001_characters.sql")
            val worldSql = File(dbWorld, "001_world.sql")
            authSql.writeText("CREATE TABLE IF NOT EXISTS account;\n")
            characterSql.writeText("CREATE TABLE IF NOT EXISTS characters;\n")
            worldSql.writeText("CREATE TABLE IF NOT EXISTS creature;\n")

            val mapping = mapOf(
                "db_auth" to "acore_auth",
                "db_characters" to "acore_characters",
                "db_world" to "acore_world"
            )
            val runtimeDatabases = mutableListOf<String>()
            baseDir.listFiles()?.forEach { databaseDir ->
                if (!databaseDir.isDirectory) return@forEach
                if (databaseDir.listFiles { file -> file.isFile && file.extension == "sql" }?.isNotEmpty() == true) {
                    runtimeDatabases.add(mapping[databaseDir.name] ?: databaseDir.name)
                }
            }

            assertEquals(listOf("acore_auth", "acore_characters", "acore_world"), runtimeDatabases.sorted())
            assertTrue(File(dbAuth, "001_auth.sql").readText().contains("account"))
        } finally {
            baseDir.deleteRecursively()
        }
    }
}
