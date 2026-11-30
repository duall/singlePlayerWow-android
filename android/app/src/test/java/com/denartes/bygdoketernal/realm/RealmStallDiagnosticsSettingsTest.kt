package com.denartes.bygdoketernal.realm

import java.io.File
import java.nio.file.Files
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test

class RealmStallDiagnosticsSettingsTest {
    @Test
    fun `toggle persists both values and survives installer merge without changing other settings`() {
        val root = Files.createTempDirectory("stall-settings").toFile()
        try {
            val config = File(root, "etc/worldserver.conf")
            val baseline = "[worldserver]\nUseProcessors = 3\nMapUpdate.Threads = 4\nBygdok.StallDiagnostics.Enable = 0\n"
            val store = RealmStallDiagnosticsSettingsStore(config) { baseline }
            assertFalse(store.load())
            store.save(true)
            assertTrue(RealmStallDiagnosticsSettingsStore(config) { baseline }.load())
            config.writeText(mergeRealmServerConfig(baseline, config.readText()))
            assertTrue(store.load())
            assertTrue(config.readText().contains("UseProcessors = 3"))
            assertTrue(config.readText().contains("MapUpdate.Threads = 4"))
            store.save(false)
            assertFalse(store.load())
        } finally {
            root.deleteRecursively()
        }
    }

    @Test
    fun `old config gains missing directive and existing enabled value is respected`() {
        val root = Files.createTempDirectory("stall-settings-old").toFile()
        try {
            val config = File(root, "worldserver.conf")
            config.writeText("[worldserver]\nUseProcessors = 3\n")
            val store = RealmStallDiagnosticsSettingsStore(config) { error("Must use saved config") }
            assertFalse(store.load())
            store.save(true)
            assertTrue(store.load())
            store.save(true)
            assertEquals(1, config.readLines().count { it.startsWith(RealmStallDiagnosticsSettingsStore.KEY) })
        } finally {
            root.deleteRecursively()
        }
    }

    @Test
    fun `quoted value with comment loads and failed directory creation propagates`() {
        val root = Files.createTempDirectory("stall-settings-io").toFile()
        try {
            val config = File(root, "worldserver.conf")
            config.writeText("Bygdok.StallDiagnostics.Enable = \"1\" # diagnostic test\n")
            assertTrue(RealmStallDiagnosticsSettingsStore(config) { "" }.load())
            val blockedParent = File(root, "blocked")
            blockedParent.writeText("not a directory")
            val store = RealmStallDiagnosticsSettingsStore(File(blockedParent, "worldserver.conf")) { "" }
            try {
                store.save(true)
                throw AssertionError("Expected save failure")
            } catch (_: IllegalStateException) { }
            assertEquals("not a directory", blockedParent.readText())
        } finally {
            root.deleteRecursively()
        }
    }

    @Test
    fun `invalid and duplicate saved settings fail explicitly`() {
        val root = Files.createTempDirectory("stall-settings-invalid").toFile()
        try {
            val config = File(root, "worldserver.conf")
            val store = RealmStallDiagnosticsSettingsStore(config) { "" }
            config.writeText("Bygdok.StallDiagnostics.Enable = nope\n")
            try {
                store.load()
                throw AssertionError("Expected invalid setting failure")
            } catch (_: IllegalArgumentException) { }
            config.writeText("Bygdok.StallDiagnostics.Enable = 0\nBygdok.StallDiagnostics.Enable = 1\n")
            try {
                store.save(false)
                throw AssertionError("Expected duplicate setting failure")
            } catch (_: IllegalStateException) { }
        } finally {
            root.deleteRecursively()
        }
    }
}
