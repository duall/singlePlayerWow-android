package com.denartes.bygdoketernal.realm

import java.io.File
import org.json.JSONObject

enum class SbaReferenceKind(val catalogKey: String, val label: String) {
    ITEM("items", "Item"),
    ITEM_SET("itemSets", "Item set"),
    TALENT("talents", "Talent"),
    GLYPH("glyphs", "Glyph")
}

data class SbaReferenceCatalogEntry(
    val id: Int,
    val name: String,
    val spellId: Int = 0
)

class RealmSbaReferenceCatalog(private val serverCatalog: File) {
    @Volatile
    private var cachedEntries: Map<SbaReferenceKind, List<SbaReferenceCatalogEntry>>? = null

    fun search(
        kind: SbaReferenceKind,
        query: String,
        limit: Int = 100
    ): List<SbaReferenceCatalogEntry> {
        require(limit in 1..500) { "Reference search limit must be between 1 and 500" }
        val entries = cachedEntries ?: load().also { cachedEntries = it }
        val term = query.trim()
        if (term.isEmpty()) return entries.getValue(kind).take(limit)
        val normalized = term.lowercase()
        return entries.getValue(kind).asSequence()
            .filter { it.name.lowercase().contains(normalized) || it.id.toString().startsWith(term) }
            .take(limit)
            .toList()
    }

    fun refresh() {
        cachedEntries = null
    }

    private fun load(): Map<SbaReferenceKind, List<SbaReferenceCatalogEntry>> {
        check(serverCatalog.isFile) {
            "The server reference catalog is missing. Start or restart the realm server, then refresh. " +
                "If it remains missing, update the app and check the worldserver log for catalog errors."
        }
        require(serverCatalog.length() in 1..MAX_FILE_SIZE.toLong()) {
            "Server reference catalog has an invalid size"
        }
        val document = JSONObject(serverCatalog.readText(Charsets.UTF_8))
        require(document.getInt("schemaVersion") == SERVER_CATALOG_SCHEMA_VERSION) {
            "Server reference catalog uses an unsupported schema version"
        }
        return SbaReferenceKind.entries.associateWith { kind ->
            val entries = document.getJSONArray(kind.catalogKey)
            require(entries.length() <= MAX_RECORDS) {
                "Server ${kind.label.lowercase()} catalog has an invalid entry count"
            }
            val ids = HashSet<Int>(entries.length())
            List(entries.length()) { index ->
                val entry = entries.getJSONObject(index)
                val id = entry.getInt("id")
                val name = entry.getString("name")
                require(id > 0 && name.isNotBlank()) {
                    "Server ${kind.label.lowercase()} catalog has an invalid entry"
                }
                require(ids.add(id)) {
                    "Server ${kind.label.lowercase()} catalog contains duplicate ID $id"
                }
                SbaReferenceCatalogEntry(
                    id = id,
                    name = name,
                    spellId = entry.optInt("spellId", 0)
                )
            }.sortedWith(compareBy<SbaReferenceCatalogEntry> { it.name.lowercase() }.thenBy { it.id })
        }
    }

    private companion object {
        const val MAX_FILE_SIZE = 64 * 1024 * 1024
        const val MAX_RECORDS = 500_000
        const val SERVER_CATALOG_SCHEMA_VERSION = 1
    }
}
