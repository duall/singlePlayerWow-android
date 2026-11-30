package com.denartes.bygdoketernal.realm

import java.io.File
import java.nio.ByteBuffer
import java.nio.ByteOrder
import java.nio.file.Files
import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
import org.junit.Test

class RealmSbaClassSpellsTest {
    @Test
    fun `class skills combine ownership and ability restrictions without leaking non class skills`() {
        val directory = Files.createTempDirectory("sba-class-spells").toFile()
        try {
            writeDbc(File(directory, "SkillLine.dbc"), 2, listOf(
                intArrayOf(100, 7), intArrayOf(200, 7), intArrayOf(300, 11)
            ))
            writeDbc(File(directory, "SkillRaceClassInfo.dbc"), 4, listOf(
                intArrayOf(1, 100, 0, 3), intArrayOf(2, 200, 0, 0),
                intArrayOf(3, 300, 0, 2)
            ))
            writeDbc(File(directory, "SkillLineAbility.dbc"), 7, listOf(
                intArrayOf(1, 100, 10, 0, 0, 0, 0),
                intArrayOf(2, 100, 11, 0, 2, 0, 0),
                intArrayOf(3, 100, 12, 0, 1, 0, 1),
                intArrayOf(4, 200, 13, 0, 0, 0, 0),
                intArrayOf(5, 300, 14, 0, 2, 0, 0),
                intArrayOf(6, 100, 15, 0, 4, 0, 0)
            ))
            val base = File(directory, "playercreateinfo_skills.sql")
            base.writeText("(0,2,200,0,'class skill'),\n(0,0,300,0,'profession');\n")
            val catalog = RealmSbaClassSpells(directory, base)
            assertTrue(catalog.available)
            assertEquals(mapOf(10 to 3, 11 to 2, 13 to 2), catalog.load())
            File(directory, "SkillLineAbility.dbc").writeBytes(ByteArray(20))
            assertTrue(runCatching { catalog.load() }.isFailure)
        } finally {
            directory.deleteRecursively()
        }
    }

    @Test
    fun `spell catalogue filters by mapped class and propagates rank ownership`() {
        val directory = Files.createTempDirectory("sba-class-filter").toFile()
        try {
            writeDbc(File(directory, "SkillLine.dbc"), 2, listOf(intArrayOf(100, 7)))
            writeDbc(File(directory, "SkillRaceClassInfo.dbc"), 4, listOf(intArrayOf(1, 100, 0, 2)))
            writeDbc(File(directory, "SkillLineAbility.dbc"), 7, listOf(intArrayOf(1, 100, 10, 0, 0, 0, 0)))
            val server = File(directory, "spells.json")
            server.writeText("""{"schemaVersion":1,"spells":[
                {"spellId":10,"name":"Strike","rank":"Rank 1","rankChainId":10,"spellFamilyId":0,"iconId":1,"requiredLevel":1,"powerType":0,"manaCost":0,"cooldownMs":0,"passive":false,"selectable":true},
                {"spellId":11,"name":"Strike","rank":"Rank 2","rankChainId":10,"spellFamilyId":0,"iconId":1,"requiredLevel":5,"powerType":0,"manaCost":0,"cooldownMs":0,"passive":false,"selectable":true},
                {"spellId":20,"name":"Nonplayer","rank":"","rankChainId":20,"spellFamilyId":0,"iconId":2,"requiredLevel":1,"powerType":0,"manaCost":0,"cooldownMs":0,"passive":false,"selectable":true}
            ]}""")
            val catalog = RealmSbaSpellCatalog(File(directory, "missing.dbc"), server)
            assertEquals(listOf(10, 11), catalog.search("", 10, classId = 2).map { it.spellId })
            assertEquals(listOf(10), catalog.search("", 10, groupRanks = true, classId = 2).map { it.spellId })
            assertTrue(catalog.search("", 10, classId = 1).isEmpty())
            assertEquals(3, catalog.search("", 10).size)
        } finally {
            directory.deleteRecursively()
        }
    }

    private fun writeDbc(file: File, fields: Int, rows: List<IntArray>) {
        val data = ByteBuffer.allocate(20 + fields * 4 * rows.size + 1).order(ByteOrder.LITTLE_ENDIAN)
        data.put("WDBC".toByteArray(Charsets.US_ASCII))
        data.putInt(rows.size)
        data.putInt(fields)
        data.putInt(fields * 4)
        data.putInt(1)
        rows.forEach { row -> row.forEach(data::putInt) }
        data.put(0)
        file.writeBytes(data.array())
    }
}
