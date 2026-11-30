package com.denartes.bygdoketernal.realm

import java.io.File

class RealmStallDiagnosticsSettingsStore(
    private val config: File,
    private val baseline: () -> String
) {
    private val assignment = Regex("""^\s*${Regex.escape(KEY)}\s*=\s*(.*?)\s*(?:#.*)?$""")

    private fun readConfig(): String = if (config.isFile) config.readText() else baseline()

    fun load(): Boolean {
        val values = readConfig().lineSequence().mapNotNull {
            assignment.matchEntire(it)?.groupValues?.get(1)
        }.toList()
        check(values.size <= 1) { "Duplicate $KEY settings" }
        return when (values.singleOrNull()?.trim('"')) {
            null, "0" -> false
            "1" -> true
            else -> throw IllegalArgumentException("$KEY must be 0 or 1")
        }
    }

    fun save(enabled: Boolean) {
        val text = readConfig()
        check(text.lineSequence().count { assignment.matches(it) } <= 1) { "Duplicate $KEY settings" }
        val setting = "$KEY = ${if (enabled) 1 else 0}"
        val updated = if (text.lineSequence().any { assignment.matches(it) }) {
            text.lineSequence().joinToString("\n") { if (assignment.matches(it)) setting else it }
        } else {
            text.trimEnd() + "\n\n" + setting + "\n"
        }
        val parent = requireNotNull(config.parentFile)
        check(parent.isDirectory || parent.mkdirs()) { "Could not create realm configuration directory" }
        config.writeText(updated)
    }

    companion object {
        const val KEY = "Bygdok.StallDiagnostics.Enable"
    }
}
