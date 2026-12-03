package com.denartes.bygdoketernal.realm

import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
import org.junit.Test
import java.util.concurrent.CountDownLatch
import kotlin.concurrent.thread

class ConsoleLogTest {
    @Test
    fun `process and file tags select their corresponding console`() {
        val cases = mapOf(
            "[mariadbd] ready" to ConsoleComponent.DATABASE,
            "[mariadbd-init] start" to ConsoleComponent.DATABASE,
            "[db-schema:acore_world] import" to ConsoleComponent.DATABASE,
            "[database-client] warning" to ConsoleComponent.DATABASE,
            "[database] Preparing runtime configuration and assets" to ConsoleComponent.DATABASE,
            "[database] Startup failed: temporary directory unavailable" to ConsoleComponent.DATABASE,
            "[database] MariaDB startup failed: exited with code 1" to ConsoleComponent.DATABASE,
            "[authserver] started" to ConsoleComponent.AUTH,
            "[authserver-file] log" to ConsoleComponent.AUTH,
            "[worldserver] started" to ConsoleComponent.WORLD,
            "[worldserver-file] log" to ConsoleComponent.WORLD,
            "[playerbots-file] log" to ConsoleComponent.WORLD,
            "[console] Command submitted" to ConsoleComponent.WORLD,
            "[realm] Startup failed" to ConsoleComponent.WORLD,
            "[realm] Database phase: starting MariaDB" to ConsoleComponent.DATABASE,
            "[realm] Authserver phase: readiness event received" to ConsoleComponent.AUTH,
            "[setup] MariaDB startup failed" to ConsoleComponent.DATABASE,
            "[bot-accounts] Database loaded" to ConsoleComponent.DATABASE,
            "[network] Failed to load realm addresses" to ConsoleComponent.DATABASE,
            "[authserver] Startup failed: exited with code 1" to ConsoleComponent.AUTH,
            "[worldserver] Startup failed: exited with code 1" to ConsoleComponent.WORLD,
            "untagged message" to ConsoleComponent.WORLD,
            "[ollama] started" to ConsoleComponent.OLLAMA,
            "[ollama-native] log" to ConsoleComponent.OLLAMA,
            "[llm-chatter] log" to ConsoleComponent.OLLAMA
        )
        cases.forEach { (line, expected) -> assertEquals(line, expected, consoleLogComponent(line)) }
    }

    @Test
    fun `clear markers survive buffer rollover and do not hide other tabs`() {
        val buffer = ConsoleLogBuffer(3)
        buffer.append("[worldserver] first")
        val clearedThrough = buffer.entries.value.last().id
        buffer.append("[authserver] auth")
        buffer.append("[worldserver] second")
        buffer.append("[worldserver] third")

        assertEquals(
            listOf("[worldserver] second", "[worldserver] third"),
            visibleConsoleEntries(buffer.entries.value, ConsoleComponent.WORLD, clearedThrough).map { it.text }
        )
        assertEquals(
            listOf("[authserver] auth"),
            visibleConsoleEntries(buffer.entries.value, ConsoleComponent.AUTH, 0).map { it.text }
        )
        assertEquals(buffer.lines.value, buffer.entries.value.map { it.text })
    }

    @Test
    fun `busy world output cannot evict database or auth diagnostics`() {
        val buffer = ConsoleLogBuffer(2)
        buffer.append("[database] Startup failed")
        buffer.append("[authserver] Startup failed")
        repeat(10) { buffer.append("[worldserver] line $it") }

        assertEquals(listOf("[database] Startup failed"),
            visibleConsoleEntries(buffer.entries.value, ConsoleComponent.DATABASE, 0).map { it.text })
        assertEquals(listOf("[authserver] Startup failed"),
            visibleConsoleEntries(buffer.entries.value, ConsoleComponent.AUTH, 0).map { it.text })
        assertEquals(listOf("[worldserver] line 8", "[worldserver] line 9"),
            visibleConsoleEntries(buffer.entries.value, ConsoleComponent.WORLD, 0).map { it.text })
        assertEquals(buffer.entries.value.map { it.text }, buffer.lines.value)
    }

    @Test
    fun `component clear removes shared history without clearing other consoles`() {
        val buffer = ConsoleLogBuffer(3)
        buffer.append("[database] failed")
        buffer.append("[worldserver] running")
        val oldId = buffer.entries.value.last().id
        buffer.clear(ConsoleComponent.DATABASE)
        assertTrue(visibleConsoleEntries(buffer.entries.value, ConsoleComponent.DATABASE, 0).isEmpty())
        assertEquals(listOf("[worldserver] running"), buffer.lines.value)
        buffer.append("[database] retry")
        assertTrue(buffer.entries.value.last().id > oldId)
        assertEquals(listOf("[database] retry"),
            visibleConsoleEntries(buffer.entries.value, ConsoleComponent.DATABASE, 0).map { it.text })
        buffer.clear()
        assertTrue(buffer.entries.value.isEmpty())
        assertTrue(buffer.lines.value.isEmpty())
    }

    @Test
    fun `starting retrying failing and resetting state preserve console output`() {
        RealmRuntime.clearLog()
        try {
            RealmRuntime.appendLog("[database] first failure")
            RealmRuntime.beginStart()
            RealmRuntime.failStart(ConsoleComponent.DATABASE)
            assertEquals(RealmPhase.FAILED, RealmRuntime.state.value.phase)
            assertEquals(ComponentStatus.FAILED, RealmRuntime.state.value.database)
            RealmRuntime.beginDatabaseOnlyStart()
            RealmRuntime.resetToDefault()
            assertEquals(listOf("[database] first failure"), RealmRuntime.logLines.value)
            RealmRuntime.appendLog("[authserver] second failure")
            RealmRuntime.failStart(ConsoleComponent.AUTH)
            assertEquals(ComponentStatus.FAILED, RealmRuntime.state.value.authserver)
            assertEquals(ComponentStatus.STOPPED, RealmRuntime.state.value.database)
            assertEquals(2, RealmRuntime.consoleLogEntries.value.size)
            RealmRuntime.clearLog(ConsoleComponent.DATABASE)
            assertEquals(listOf("[authserver] second failure"), RealmRuntime.logLines.value)
            RealmRuntime.updateState { it.copy(ollama = ComponentStatus.RUNNING) }
            RealmRuntime.failStart(ConsoleComponent.WORLD)
            assertEquals(ComponentStatus.FAILED, RealmRuntime.state.value.worldserver)
            assertEquals(ComponentStatus.STOPPED, RealmRuntime.state.value.ollama)
            assertEquals(listOf("[authserver] second failure"), RealmRuntime.logLines.value)
        } finally {
            RealmRuntime.clearLog()
            RealmRuntime.resetToDefault()
        }
    }

    @Test
    fun `paused snapshot stays unchanged while new lines arrive and resume includes them`() {
        val buffer = ConsoleLogBuffer(2)
        buffer.append("[worldserver] first")
        buffer.append("[worldserver] second")
        val frozen = buffer.entries.value.toList()
        val clearedThrough = frozen.last().id
        buffer.append("[worldserver] third")
        buffer.append("[worldserver] fourth")

        assertEquals(listOf("[worldserver] first", "[worldserver] second"), frozen.map { it.text })
        assertTrue(visibleConsoleEntries(frozen, ConsoleComponent.WORLD, clearedThrough).isEmpty())
        assertEquals(
            listOf("[worldserver] third", "[worldserver] fourth"),
            visibleConsoleEntries(buffer.entries.value, ConsoleComponent.WORLD, clearedThrough).map { it.text }
        )
    }

    @Test
    fun `runtime reset does not reuse cleared entry ids`() {
        val buffer = ConsoleLogBuffer(2)
        buffer.append("[worldserver] old")
        val oldId = buffer.entries.value.last().id
        buffer.clear()
        assertTrue(buffer.lines.value.isEmpty())
        buffer.append("[worldserver] new")
        assertEquals(listOf("[worldserver] new"), visibleConsoleEntries(buffer.entries.value, ConsoleComponent.WORLD, oldId).map { it.text })
    }

    @Test
    fun `concurrent log writers retain unique ordered ids and synchronized legacy lines`() {
        val buffer = ConsoleLogBuffer(500)
        val start = CountDownLatch(1)
        val writers = (1..4).map { writer ->
            thread {
                start.await()
                repeat(100) { buffer.append("[worldserver] $writer-$it") }
            }
        }
        start.countDown()
        writers.forEach { it.join() }

        val entries = buffer.entries.value
        assertEquals(400, entries.size)
        assertEquals((1L..400L).toList(), entries.map { it.id })
        assertEquals(entries.map { it.text }, buffer.lines.value)
    }
}
