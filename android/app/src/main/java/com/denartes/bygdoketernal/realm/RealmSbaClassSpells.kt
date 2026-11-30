package com.denartes.bygdoketernal.realm

import java.io.File
import java.nio.ByteBuffer
import java.nio.ByteOrder

internal class RealmSbaClassSpells(private val directory: File, private val baseSkills: File?) {
    val available: Boolean get() = listOf("SkillLine.dbc", "SkillRaceClassInfo.dbc", "SkillLineAbility.dbc")
        .all { File(directory, it).isFile }

    fun load(): Map<Int, Int> {
        check(available) { "Class skill data is missing; install compatible client data" }
        val classSkills = HashSet<Int>()
        read("SkillLine.dbc", 2) { row ->
            if (row[1] == CLASS_SKILL_CATEGORY) classSkills.add(row[0])
        }
        val skillMasks = HashMap<Int, Int>()
        read("SkillRaceClassInfo.dbc", 4) { row ->
            val skill = row[1]
            val classMask = row[3]
            if (skill in classSkills && classMask != 0) {
                skillMasks[skill] = (skillMasks[skill] ?: 0) or classMask
            }
        }
        baseSkills?.takeIf { it.isFile }?.let { file ->
            require(file.length() in 1..MAX_BYTES) { "Bundled class skills have an invalid size" }
            file.forEachLine { line ->
                val match = BASE_SKILL_ROW.matchEntire(line.trim()) ?: return@forEachLine
                val mask = match.groupValues[1].toIntOrNull()
                    ?: throw IllegalArgumentException("Invalid bundled class mask")
                val skill = match.groupValues[2].toIntOrNull()
                    ?: throw IllegalArgumentException("Invalid bundled skill ID")
                if (skill in classSkills && mask != 0)
                    skillMasks[skill] = (skillMasks[skill] ?: 0) or mask
            }
        }
        val result = HashMap<Int, Int>()
        read("SkillLineAbility.dbc", 7) { row ->
            val skill = row[1]
            val spell = row[2]
            if (skill in classSkills && spell > 0) {
                val skillMask = skillMasks[skill] ?: 0
                val abilityMask = row[4]
                val mask = when {
                    skillMask == 0 -> abilityMask
                    abilityMask == 0 -> skillMask
                    else -> skillMask and abilityMask
                } and row[6].inv()
                if (mask != 0) result[spell] = (result[spell] ?: 0) or mask
            }
        }
        require(result.isNotEmpty()) { "Class skill data contains no usable class abilities" }
        return result
    }

    private fun read(name: String, minimumFields: Int, consume: (IntArray) -> Unit) {
        val file = File(directory, name)
        require(file.length() in 20..MAX_BYTES) { "$name has an invalid size" }
        val bytes = file.readBytes()
        val buffer = ByteBuffer.wrap(bytes).order(ByteOrder.LITTLE_ENDIAN)
        val magic = ByteArray(4)
        buffer.get(magic)
        require(magic.contentEquals("WDBC".toByteArray(Charsets.US_ASCII))) { "$name has an unsupported format" }
        val count = buffer.int
        val fields = buffer.int
        val size = buffer.int
        val stringSize = buffer.int
        require(count in 1..MAX_RECORDS && fields in minimumFields..1000 && size >= fields * 4 && stringSize >= 0 &&
            20L + count.toLong() * size + stringSize == bytes.size.toLong()) { "$name is truncated or malformed" }
        repeat(count) { index ->
            val start = 20 + index * size
            consume(IntArray(minimumFields) { field -> buffer.getInt(start + field * 4) })
        }
    }

    private companion object {
        const val CLASS_SKILL_CATEGORY = 7
        const val MAX_RECORDS = 500_000
        const val MAX_BYTES = 128L * 1024 * 1024
        val BASE_SKILL_ROW = Regex("""\(\d+,(\d+),(\d+),\d+,.+\)[,;]""")
    }
}
