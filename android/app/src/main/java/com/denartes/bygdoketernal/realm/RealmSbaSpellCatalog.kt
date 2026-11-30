package com.denartes.bygdoketernal.realm

import java.io.File
import java.nio.ByteBuffer
import java.nio.ByteOrder
import org.json.JSONObject

data class SbaSpellCatalogEntry(
    val spellId: Int,
    val name: String,
    val rank: String,
    val description: String = "",
    val iconId: Int,
    val rankChainId: Int = spellId,
    val spellFamilyId: Int = 0,
    val requiredLevel: Int = 0,
    val powerType: Int = 0,
    val manaCost: Int = 0,
    val cooldownMs: Int = 0,
    val passive: Boolean = false,
    val selectable: Boolean = true,
    val classMask: Int = 0
) {
    val displayName: String
        get() = if (rank.isBlank()) name else "$name ($rank)"
}

internal fun sbaJudgementEffectHint(spellId: Int): String? = when (spellId) {
    20185 -> "Judgement of Light effect, not the player-cast ability. Choose Judgement of Light (20271)."
    20186 -> "Judgement of Wisdom effect, not the player-cast ability. Choose Judgement of Wisdom (53408)."
    else -> null
}

class RealmSbaSpellCatalog(
    private val spellDbc: File,
    private val serverCatalog: File? = null,
    private val bundledRankSql: File? = null,
    private val bundledClassSkillsSql: File? = null
) {
    private val classSpells = RealmSbaClassSpells(requireNotNull(spellDbc.absoluteFile.parentFile), bundledClassSkillsSql)
    val hasClassSkillData: Boolean get() = classSpells.available
    val hasAuthoritativeServerData: Boolean
        get() = serverCatalog?.isFile == true

    @Volatile
    private var clientHasSpellFamilyData = false
    val hasSpellFamilyData: Boolean
        get() = hasAuthoritativeServerData || clientHasSpellFamilyData

    val hasRankChainData: Boolean
        get() = hasAuthoritativeServerData || bundledRankSql?.isFile == true

    @Volatile
    private var cachedEntries: List<SbaSpellCatalogEntry>? = null

    fun search(
        query: String,
        limit: Int = 100,
        selectableOnly: Boolean = false,
        rankChainId: Int? = null,
        spellFamilyId: Int? = null,
        powerType: Int? = null,
        hasCooldown: Boolean? = null,
        groupRanks: Boolean = false,
        classId: Int? = null
    ): List<SbaSpellCatalogEntry> {
        require(limit in 1..500) { "Spell search limit must be between 1 and 500" }
        require(classId == null || classId in 1..11) { "Invalid playable class ID" }
        require(classId == null || hasClassSkillData) { "Class skill data is unavailable; start realm setup or select All classes" }
        val entries = entries()
        val term = query.trim()
        val filtered = entries.asSequence()
            .filter { !selectableOnly || it.selectable }
            .filter { rankChainId == null || it.rankChainId == rankChainId }
            .filter { classId == null || it.classMask and (1 shl (classId - 1)) != 0 }
            .filter { spellFamilyId == null || it.spellFamilyId == 0 || it.spellFamilyId == spellFamilyId }
            .filter { powerType == null || it.powerType == powerType }
            .filter { hasCooldown == null || (it.cooldownMs > 0) == hasCooldown }
        val normalized = term.lowercase()
        val matching = filtered
            .filter {
                term.isEmpty() ||
                    it.name.lowercase().contains(normalized) ||
                    it.rank.lowercase().contains(normalized) ||
                    it.description.lowercase().contains(normalized) ||
                    it.spellId.toString().startsWith(term)
            }
        val ordered = if (selectableOnly && groupRanks && rankChainId == null) {
            matching.sortedBy { sbaJudgementEffectHint(it.spellId) != null }
        } else matching
        return (if (groupRanks && hasRankChainData) ordered.distinctBy { it.rankChainId } else ordered)
            .take(limit).toList()
    }

    @Synchronized
    fun refresh() {
        cachedEntries = null
    }

    fun findById(spellId: Int): SbaSpellCatalogEntry? {
        require(spellId > 0) { "Spell ID must be positive" }
        return entries().firstOrNull { it.spellId == spellId }
    }

    private fun entries(): List<SbaSpellCatalogEntry> = cachedEntries ?: synchronized(this) {
        cachedEntries ?: load().also { cachedEntries = it }
    }

    private fun load(): List<SbaSpellCatalogEntry> {
        val entries = if (serverCatalog?.isFile == true) {
            val descriptions = if (spellDbc.isFile) loadClientDescriptions() else emptyMap()
            loadServerCatalog(serverCatalog).map { spell ->
                spell.copy(description = descriptions[spell.spellId].orEmpty())
            }
        } else {
            check(spellDbc.isFile) { "Spell.dbc is missing. Load the realm client data before editing rotations." }
            loadClientCatalog()
        }
        if (!hasClassSkillData) return entries
        val masks = classSpells.load()
        val chains = HashMap<Int, Int>()
        entries.forEach { entry ->
            val mask = masks[entry.spellId] ?: 0
            chains[entry.rankChainId] = (chains[entry.rankChainId] ?: 0) or mask
        }
        return entries.map { it.copy(classMask = chains[it.rankChainId] ?: 0) }
    }

    private fun loadClientCatalog(): List<SbaSpellCatalogEntry> {
        val dbc = readClientDbc()
        clientHasSpellFamilyData = dbc.fieldCount > SPELL_FAMILY_FIELD
        val ranks = bundledRankSql?.takeIf { it.isFile }?.let(::loadBundledRanks).orEmpty()
        val result = ArrayList<SbaSpellCatalogEntry>(dbc.recordCount)
        repeat(dbc.recordCount) { index ->
            val row = dbc.recordsStart + index * dbc.recordSize
            val spellId = dbc.buffer.getInt(row)
            val iconId = dbc.buffer.getInt(row + SPELL_ICON_FIELD * Integer.BYTES)
            val nameOffset = dbc.buffer.getInt(row + SPELL_NAME_FIELD * Integer.BYTES)
            val rankOffset = dbc.buffer.getInt(row + SPELL_RANK_FIELD * Integer.BYTES)
            val descriptionOffset = dbc.descriptionOffset(row)
            if (spellId > 0) {
                val name = readString(dbc.bytes, dbc.stringsStart, dbc.stringBlockSize, nameOffset)
                if (name.isNotBlank()) {
                    result += SbaSpellCatalogEntry(
                        spellId = spellId,
                        name = name,
                        rank = readString(dbc.bytes, dbc.stringsStart, dbc.stringBlockSize, rankOffset),
                        description = readString(dbc.bytes, dbc.stringsStart, dbc.stringBlockSize, descriptionOffset),
                        iconId = iconId,
                        rankChainId = ranks[spellId] ?: spellId,
                        spellFamilyId = if (clientHasSpellFamilyData) dbc.buffer.getInt(row + SPELL_FAMILY_FIELD * Integer.BYTES) else 0,
                        powerType = dbc.buffer.getInt(row + SPELL_POWER_TYPE_FIELD * Integer.BYTES),
                        selectable = true
                    )
                }
            }
        }
        return result.sortedWith(compareBy<SbaSpellCatalogEntry> { it.name.lowercase() }.thenBy { it.spellId })
    }

    private fun loadBundledRanks(file: File): Map<Int, Int> {
        require(file.length() in 1..MAX_FILE_SIZE.toLong()) { "Bundled spell ranks have an invalid size" }
        val result = HashMap<Int, Int>()
        var inValues = false
        file.forEachLine { line ->
            val text = line.trim()
            if (text.startsWith("INSERT INTO `spell_ranks` VALUES")) {
                inValues = true
            } else if (inValues) {
                val match = RANK_ROW.matchEntire(text)
                    ?: throw IllegalArgumentException("Invalid bundled spell rank row")
                val first = match.groupValues[1].toIntOrNull()
                val spell = match.groupValues[2].toIntOrNull()
                val rank = match.groupValues[3].toIntOrNull()
                require(first != null && first > 0 && spell != null && spell > 0 && rank != null && rank > 0) {
                    "Invalid bundled spell rank values"
                }
                require(result.put(spell, first) == null) { "Duplicate spell ID in bundled ranks: $spell" }
                if (match.groupValues[4] == ";") inValues = false
            }
        }
        require(!inValues && result.isNotEmpty()) { "Bundled spell ranks are incomplete" }
        return result
    }

    private fun loadClientDescriptions(): Map<Int, String> {
        val dbc = readClientDbc()
        if (dbc.fieldCount <= SPELL_DESCRIPTION_FIELD) return emptyMap()
        val result = HashMap<Int, String>(dbc.recordCount)
        repeat(dbc.recordCount) { index ->
            val row = dbc.recordsStart + index * dbc.recordSize
            val spellId = dbc.buffer.getInt(row)
            if (spellId > 0) {
                val description = readString(
                    dbc.bytes, dbc.stringsStart, dbc.stringBlockSize, dbc.descriptionOffset(row)
                )
                if (description.isNotBlank()) result[spellId] = description
            }
        }
        return result
    }

    private fun readClientDbc(): ClientDbc {
        val bytes = spellDbc.readBytes()
        require(bytes.size in HEADER_SIZE..MAX_FILE_SIZE) { "Spell.dbc has an invalid size" }
        val buffer = ByteBuffer.wrap(bytes).order(ByteOrder.LITTLE_ENDIAN)
        val magic = ByteArray(4)
        buffer.get(magic)
        require(String(magic, Charsets.US_ASCII) == "WDBC") { "Unsupported Spell.dbc format" }
        val recordCount = buffer.int
        val fieldCount = buffer.int
        val recordSize = buffer.int
        val stringBlockSize = buffer.int
        require(recordCount in 1..MAX_RECORDS) { "Spell.dbc has an invalid record count" }
        require(fieldCount > SPELL_POWER_TYPE_FIELD && fieldCount > SPELL_NAME_FIELD &&
            fieldCount > SPELL_ICON_FIELD && fieldCount > SPELL_RANK_FIELD) {
            "Spell.dbc does not contain the expected 3.3.5a spell fields"
        }
        require(recordSize >= fieldCount * Integer.BYTES) { "Spell.dbc has an invalid record size" }
        require(stringBlockSize >= 0) { "Spell.dbc has an invalid string block size" }
        val recordsStart = HEADER_SIZE
        val stringsStart = recordsStart.toLong() + recordCount.toLong() * recordSize
        require(stringsStart + stringBlockSize == bytes.size.toLong()) { "Spell.dbc record and string data are truncated" }
        return ClientDbc(
            bytes = bytes,
            buffer = buffer,
            recordCount = recordCount,
            fieldCount = fieldCount,
            recordSize = recordSize,
            recordsStart = recordsStart,
            stringsStart = stringsStart.toInt(),
            stringBlockSize = stringBlockSize
        )
    }

    private data class ClientDbc(
        val bytes: ByteArray,
        val buffer: ByteBuffer,
        val recordCount: Int,
        val fieldCount: Int,
        val recordSize: Int,
        val recordsStart: Int,
        val stringsStart: Int,
        val stringBlockSize: Int
    ) {
        fun descriptionOffset(row: Int): Int =
            if (fieldCount > SPELL_DESCRIPTION_FIELD) buffer.getInt(row + SPELL_DESCRIPTION_FIELD * Integer.BYTES) else 0
    }

    private fun loadServerCatalog(file: File): List<SbaSpellCatalogEntry> {
        require(file.length() in 1..MAX_FILE_SIZE.toLong()) { "Server spell catalog has an invalid size" }
        val document = JSONObject(file.readText(Charsets.UTF_8))
        require(document.getInt("schemaVersion") == SERVER_CATALOG_SCHEMA_VERSION) {
            "Server spell catalog uses an unsupported schema version"
        }
        val spells = document.getJSONArray("spells")
        require(spells.length() in 1..MAX_RECORDS) { "Server spell catalog has an invalid spell count" }
        val result = ArrayList<SbaSpellCatalogEntry>(spells.length())
        val ids = HashSet<Int>(spells.length())
        repeat(spells.length()) { index ->
            val spell = spells.getJSONObject(index)
            val spellId = spell.getInt("spellId")
            val name = spell.getString("name")
            require(spellId > 0 && name.isNotBlank()) { "Server spell catalog has an invalid spell entry" }
            require(ids.add(spellId)) { "Server spell catalog contains duplicate spell ID $spellId" }
            result += SbaSpellCatalogEntry(
                spellId = spellId,
                name = name,
                rank = spell.optString("rank"),
                description = spell.optString("description"),
                iconId = spell.getInt("iconId"),
                rankChainId = spell.optInt("rankChainId", spellId),
                spellFamilyId = spell.optInt("spellFamilyId", 0),
                requiredLevel = spell.getInt("requiredLevel"),
                powerType = spell.getInt("powerType"),
                manaCost = spell.getInt("manaCost"),
                cooldownMs = spell.getInt("cooldownMs"),
                passive = spell.getBoolean("passive"),
                selectable = spell.optBoolean("selectable", true)
            )
        }
        return result.sortedWith(compareBy<SbaSpellCatalogEntry> { it.name.lowercase() }.thenBy { it.spellId })
    }

    private fun readString(bytes: ByteArray, blockStart: Int, blockSize: Int, offset: Int): String {
        if (offset !in 0 until blockSize) return ""
        val start = blockStart + offset
        var end = start
        while (end < blockStart + blockSize && bytes[end].toInt() != 0) end++
        require(end < blockStart + blockSize) { "Spell.dbc contains an unterminated string" }
        return String(bytes, start, end - start, Charsets.UTF_8)
    }

    companion object {
        private const val HEADER_SIZE = 20
        private const val MAX_FILE_SIZE = 128 * 1024 * 1024
        private const val MAX_RECORDS = 500_000
        private const val SERVER_CATALOG_SCHEMA_VERSION = 1
        private const val SPELL_ICON_FIELD = 133
        private const val SPELL_NAME_FIELD = 136
        private const val SPELL_POWER_TYPE_FIELD = 41
        private const val SPELL_RANK_FIELD = 153
        private const val SPELL_DESCRIPTION_FIELD = 170
        private const val SPELL_FAMILY_FIELD = 208
        private val RANK_ROW = Regex("""\((\d+),\s*(\d+),\s*(\d+)\)([,;])""")
    }
}
