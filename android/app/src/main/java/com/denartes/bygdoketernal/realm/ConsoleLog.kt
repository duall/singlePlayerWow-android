package com.denartes.bygdoketernal.realm

import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.asStateFlow

enum class ConsoleComponent(val label: String) {
    DATABASE("Database"),
    AUTH("Auth"),
    WORLD("World"),
    OLLAMA("Ollama")
}

data class ConsoleLogEntry(val id: Long, val text: String, val component: ConsoleComponent)

fun consoleLogComponent(line: String): ConsoleComponent {
    val tag = line.substringAfter('[', "").substringBefore(']', "").lowercase()
    return when {
        !line.startsWith("[") -> ConsoleComponent.WORLD
        tag == "mariadbd" || tag.startsWith("database") || tag.startsWith("db-") ||
            tag.startsWith("mysql") || tag.startsWith("mariadb") ||
            tag == "setup" || tag == "bot-accounts" || tag == "network" ||
            (tag == "realm" && line.contains("Database phase:", ignoreCase = true)) -> ConsoleComponent.DATABASE
        tag.startsWith("authserver") ||
            (tag == "realm" && line.contains("Authserver phase:", ignoreCase = true)) -> ConsoleComponent.AUTH
        tag.startsWith("ollama") || tag == "llm-chatter" -> ConsoleComponent.OLLAMA
        else -> ConsoleComponent.WORLD
    }
}

fun visibleConsoleEntries(
    entries: List<ConsoleLogEntry>,
    component: ConsoleComponent,
    clearedThrough: Long
): List<ConsoleLogEntry> = entries.filter { it.component == component && it.id > clearedThrough }

class ConsoleLogBuffer(private val capacity: Int) {
    init {
        require(capacity > 0)
    }

    private val lock = Any()
    private var nextId = 0L
    private val mutableEntries = MutableStateFlow<List<ConsoleLogEntry>>(emptyList())
    private val mutableLines = MutableStateFlow<List<String>>(emptyList())
    val entries = mutableEntries.asStateFlow()
    val lines = mutableLines.asStateFlow()

    fun append(line: String) {
        synchronized(lock) {
            val component = consoleLogComponent(line)
            val entries = mutableEntries.value
            val oldest = entries.firstOrNull { it.component == component }
            val retained = if (entries.count { it.component == component } >= capacity && oldest != null) {
                entries.filterNot { it.id == oldest.id }
            } else entries
            val updated = retained + ConsoleLogEntry(++nextId, line, component)
            mutableEntries.value = updated
            mutableLines.value = updated.map { it.text }
        }
    }

    fun clear(component: ConsoleComponent? = null) {
        synchronized(lock) {
            val retained = if (component == null) emptyList() else mutableEntries.value.filterNot { it.component == component }
            mutableEntries.value = retained
            mutableLines.value = retained.map { it.text }
        }
    }
}
