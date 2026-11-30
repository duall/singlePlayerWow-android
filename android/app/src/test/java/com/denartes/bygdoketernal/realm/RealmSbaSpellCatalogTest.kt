package com.denartes.bygdoketernal.realm

import java.io.File
import java.nio.ByteBuffer
import java.nio.ByteOrder
import java.nio.file.Files
import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
import org.junit.Test

class RealmSbaSpellCatalogTest {
    @Test
    fun `judgement ability search prioritizes castable spells and retains effect references`() {
        val directory = Files.createTempDirectory("sba-judgement-catalog").toFile()
        try {
            val serverCatalog = File(directory, "spells.json")
            serverCatalog.writeText(
                """{"schemaVersion":1,"spells":[
                    {"spellId":20185,"name":"Judgement of Light","rank":"Rank 1","rankChainId":20185,"iconId":1,"requiredLevel":30,"powerType":0,"manaCost":0,"cooldownMs":0,"passive":false,"selectable":true},
                    {"spellId":20271,"name":"Judgement of Light","rank":"","rankChainId":20271,"iconId":1,"requiredLevel":4,"powerType":0,"manaCost":0,"cooldownMs":10000,"passive":false,"selectable":true},
                    {"spellId":20186,"name":"Judgement of Wisdom","rank":"Rank 1","rankChainId":20186,"iconId":1,"requiredLevel":38,"powerType":0,"manaCost":0,"cooldownMs":0,"passive":false,"selectable":true},
                    {"spellId":53408,"name":"Judgement of Wisdom","rank":"","rankChainId":53408,"iconId":1,"requiredLevel":12,"powerType":0,"manaCost":0,"cooldownMs":10000,"passive":false,"selectable":true}
                ]}"""
            )
            val catalog = RealmSbaSpellCatalog(File(directory, "missing.dbc"), serverCatalog)
            assertEquals(listOf(20271, 20185), catalog.search("Judgement of Light", 10, selectableOnly = true, groupRanks = true).map { it.spellId })
            assertEquals(listOf(53408, 20186), catalog.search("Judgement of Wisdom", 10, selectableOnly = true, groupRanks = true).map { it.spellId })
            assertEquals(listOf(20185, 20271), catalog.search("Judgement of Light", 10).map { it.spellId })
            assertTrue(sbaJudgementEffectHint(20185)!!.contains("20271"))
            assertTrue(sbaJudgementEffectHint(20186)!!.contains("53408"))
            assertEquals(null, sbaJudgementEffectHint(20271))
        } finally {
            directory.deleteRecursively()
        }
    }

    @Test
    fun `offline rank groups use bundled server ranks and refresh when ranks change`() {
        val directory = Files.createTempDirectory("sba-offline-ranks").toFile()
        try {
            val dbc = File(directory, "Spell.dbc")
            val single = spellDbc()
            val recordSize = ByteBuffer.wrap(single).order(ByteOrder.LITTLE_ENDIAN).getInt(12)
            val combined = ByteBuffer.allocate(single.size + recordSize).order(ByteOrder.LITTLE_ENDIAN)
            combined.put(single, 0, 20 + recordSize)
            combined.put(single, 20, recordSize)
            combined.put(single, 20 + recordSize, single.size - 20 - recordSize)
            combined.putInt(4, 2)
            combined.putInt(20 + recordSize, 90002)
            dbc.writeBytes(combined.array())
            val ranks = File(directory, "spell_ranks.sql")
            ranks.writeText("INSERT INTO `spell_ranks` VALUES\n(90001,90001,1),\n(90001,90002,2);\n")
            val catalog = RealmSbaSpellCatalog(dbc, bundledRankSql = ranks)
            assertEquals(listOf(90001), catalog.search("", 10, groupRanks = true).map { it.spellId })
            assertEquals(listOf(90001, 90002), catalog.search("", 10, rankChainId = 90001).map { it.spellId })
            ranks.writeText("INSERT INTO `spell_ranks` VALUES\n(90001,90001,1),\n(90002,90002,1);\n")
            catalog.refresh()
            assertEquals(2, catalog.search("", 10, groupRanks = true).size)
            ranks.writeText("INSERT INTO `spell_ranks` VALUES\ninvalid\n")
            catalog.refresh()
            assertTrue(runCatching { catalog.search("", 10, groupRanks = true) }.isFailure)
        } finally {
            directory.deleteRecursively()
        }
    }

    @Test
    fun `grouped search returns one selectable entry per authoritative rank chain`() {
        val directory = Files.createTempDirectory("sba-spell-rank-groups").toFile()
        try {
            val serverCatalog = File(directory, "spells.json")
            serverCatalog.writeText(
                """{"schemaVersion":1,"spells":[
                    {"spellId":10,"name":"Strike","rank":"Rank 1","rankChainId":10,"iconId":1,"requiredLevel":1,"powerType":0,"manaCost":0,"cooldownMs":0,"passive":false,"selectable":true},
                    {"spellId":11,"name":"Strike","rank":"Rank 2","rankChainId":10,"iconId":1,"requiredLevel":10,"powerType":0,"manaCost":0,"cooldownMs":0,"passive":false,"selectable":true},
                    {"spellId":20,"name":"Sweep","rank":"","rankChainId":20,"iconId":2,"requiredLevel":1,"powerType":0,"manaCost":0,"cooldownMs":0,"passive":false,"selectable":true}
                ]}"""
            )
            val catalog = RealmSbaSpellCatalog(File(directory, "missing.dbc"), serverCatalog)
            assertEquals(listOf(10, 20), catalog.search("", 10, selectableOnly = true, groupRanks = true).map { it.spellId })
            assertEquals(listOf(10, 11), catalog.search("Strike", 10, rankChainId = 10).map { it.spellId })
        } finally {
            directory.deleteRecursively()
        }
    }

    @Test
    fun `search reads spell name rank and icon from WDBC data`() {
        val directory = Files.createTempDirectory("sba-spell-catalog").toFile()
        try {
            val spellDbc = File(directory, "Spell.dbc")
            spellDbc.writeBytes(spellDbc())

            val catalog = RealmSbaSpellCatalog(spellDbc)
            val result = catalog.search("Test", 10).single()

            assertEquals(90001, result.spellId)
            assertEquals("Test Spell", result.name)
            assertEquals("Rank 1", result.rank)
            assertEquals("A test tooltip description.", result.description)
            assertEquals(77, result.iconId)
            assertEquals(1, result.powerType)
            assertTrue(catalog.search("900", 10).any { it.spellId == 90001 })
            assertEquals(90001, catalog.search("Rank 1", 10).single().spellId)
            assertEquals(90001, catalog.search("tooltip description", 10).single().spellId)
            assertEquals(10, result.spellFamilyId)
            assertTrue(catalog.hasSpellFamilyData)
            assertEquals(0, catalog.search("Test", 10, spellFamilyId = 3).size)
            assertTrue(!catalog.hasAuthoritativeServerData)
        } finally {
            directory.deleteRecursively()
        }
    }

    @Test
    fun `unsupported and truncated DBC files fail explicitly`() {
        val directory = Files.createTempDirectory("sba-spell-catalog-invalid").toFile()
        try {
            val spellDbc = File(directory, "Spell.dbc")
            spellDbc.writeBytes(ByteArray(20))
            assertTrue(runCatching { RealmSbaSpellCatalog(spellDbc).search("", 5) }.isFailure)
        } finally {
            directory.deleteRecursively()
        }
    }

    @Test
    fun `refresh reloads spell data from the current DBC file`() {
        val directory = Files.createTempDirectory("sba-spell-catalog-refresh").toFile()
        try {
            val spellDbc = File(directory, "Spell.dbc")
            spellDbc.writeBytes(spellDbc())
            val catalog = RealmSbaSpellCatalog(spellDbc)
            assertEquals("Test Spell", catalog.search("Test", 10).single().name)

            spellDbc.writeBytes(spellDbc(nameValue = "Updated Spell"))
            catalog.refresh()

            assertEquals("Updated Spell", catalog.search("Updated", 10).single().name)
        } finally {
            directory.deleteRecursively()
        }
    }

    @Test
    fun `search prefers server catalog data and exposes authoritative spell metadata`() {
        val directory = Files.createTempDirectory("sba-server-spell-catalog").toFile()
        try {
            val spellDbc = File(directory, "Spell.dbc")
            spellDbc.writeBytes(spellDbc(nameValue = "Client Spell", spellId = 90002))
            val serverCatalog = File(directory, "catalog/spells.json")
            requireNotNull(serverCatalog.parentFile).mkdirs()
            serverCatalog.writeText(
                """{"schemaVersion":1,"spells":[{"spellId":90002,"name":"Custom Server Spell","rank":"Rank 2","rankChainId":90001,"spellFamilyId":10,"iconId":88,"requiredLevel":40,"powerType":0,"manaCost":25,"cooldownMs":1500,"passive":false,"selectable":true},{"spellId":90003,"name":"Internal Spell","rank":"","rankChainId":90001,"spellFamilyId":10,"iconId":89,"requiredLevel":0,"powerType":1,"manaCost":0,"cooldownMs":0,"passive":true,"selectable":false},{"spellId":90004,"name":"Generic Spell","rank":"","rankChainId":90004,"spellFamilyId":0,"iconId":90,"requiredLevel":0,"powerType":0,"manaCost":0,"cooldownMs":0,"passive":false,"selectable":true}]}"""
            )

            val catalog = RealmSbaSpellCatalog(spellDbc, serverCatalog)
            assertTrue(catalog.hasAuthoritativeServerData)
            val result = catalog.search("Custom", 10).single()

            assertEquals(90002, result.spellId)
            assertEquals("Custom Server Spell", result.name)
            assertEquals("Rank 2", result.rank)
            assertEquals("A test tooltip description.", result.description)
            assertEquals(90001, result.rankChainId)
            assertEquals(10, result.spellFamilyId)
            assertEquals(88, result.iconId)
            assertEquals(40, result.requiredLevel)
            assertEquals(25, result.manaCost)
            assertEquals(1500, result.cooldownMs)
            assertTrue(!result.passive)
            assertEquals(listOf(90002, 90004), catalog.search("", 10, selectableOnly = true).map { it.spellId })
            assertEquals(listOf(90002, 90003), catalog.search("", 10, rankChainId = 90001).map { it.spellId })
            assertEquals(listOf(90002, 90004, 90003), catalog.search("", 10, spellFamilyId = 10).map { it.spellId })
            assertEquals(listOf(90002, 90004), catalog.search("", 10, spellFamilyId = 10, powerType = 0).map { it.spellId })
            assertEquals(listOf(90002), catalog.search("", 10, hasCooldown = true).map { it.spellId })
            assertEquals(listOf(90004, 90003), catalog.search("", 10, hasCooldown = false).map { it.spellId })
            assertEquals(90001, catalog.findById(90002)?.rankChainId)
        } finally {
            directory.deleteRecursively()
        }
    }

    @Test
    fun `invalid authoritative server catalog fails rather than falling back to client DBC`() {
        val directory = Files.createTempDirectory("sba-server-spell-catalog-invalid").toFile()
        try {
            val spellDbc = File(directory, "Spell.dbc")
            spellDbc.writeBytes(spellDbc())
            val serverCatalog = File(directory, "spells.json")
            serverCatalog.writeText("""{"schemaVersion":1,"spells":[]}""")

            assertTrue(runCatching { RealmSbaSpellCatalog(spellDbc, serverCatalog).search("", 5) }.isFailure)
        } finally {
            directory.deleteRecursively()
        }
    }

    private fun spellDbc(nameValue: String = "Test Spell", spellId: Int = 90001): ByteArray {
        val name = "$nameValue\u0000"
        val rank = "Rank 1\u0000"
        val description = "A test tooltip description.\u0000"
        val strings = "\u0000$name$rank$description".toByteArray(Charsets.UTF_8)
        val fieldCount = 209
        val recordSize = fieldCount * Int.SIZE_BYTES
        val data = ByteBuffer.allocate(20 + recordSize + strings.size).order(ByteOrder.LITTLE_ENDIAN)
        data.put("WDBC".toByteArray(Charsets.US_ASCII))
        data.putInt(1)
        data.putInt(fieldCount)
        data.putInt(recordSize)
        data.putInt(strings.size)
        val recordStart = data.position()
        repeat(fieldCount) { data.putInt(0) }
        data.putInt(recordStart, spellId)
        data.putInt(recordStart + 41 * Int.SIZE_BYTES, 1)
        data.putInt(recordStart + 208 * Int.SIZE_BYTES, 10)
        data.putInt(recordStart + 133 * Int.SIZE_BYTES, 77)
        data.putInt(recordStart + 136 * Int.SIZE_BYTES, 1)
        val rankOffset = 1 + name.toByteArray(Charsets.UTF_8).size
        data.putInt(recordStart + 153 * Int.SIZE_BYTES, rankOffset)
        data.putInt(recordStart + 170 * Int.SIZE_BYTES, rankOffset + rank.toByteArray(Charsets.UTF_8).size)
        data.position(recordStart + recordSize)
        data.put(strings)
        return data.array()
    }
}
