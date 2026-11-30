package com.denartes.bygdoketernal.realm

import java.io.File
import java.nio.file.Files
import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
import org.junit.Test

class RealmSbaReferenceCatalogTest {
    @Test
    fun `search returns authoritative item glyph talent and set references`() {
        val directory = Files.createTempDirectory("sba-reference-catalog").toFile()
        try {
            val catalogFile = File(directory, "references.json")
            catalogFile.writeText(
                """{"schemaVersion":1,"items":[{"id":90001,"name":"Custom Item"}],"itemSets":[{"id":70001,"name":"Custom Set"}],"talents":[{"id":80001,"name":"Custom Talent"}],"glyphs":[{"id":60001,"name":"Custom Glyph","spellId":50001}]}"""
            )

            val catalog = RealmSbaReferenceCatalog(catalogFile)

            assertEquals(
                SbaReferenceCatalogEntry(90001, "Custom Item"),
                catalog.search(SbaReferenceKind.ITEM, "Custom", 10).single()
            )
            assertEquals(70001, catalog.search(SbaReferenceKind.ITEM_SET, "700", 10).single().id)
            assertEquals(80001, catalog.search(SbaReferenceKind.TALENT, "Custom", 10).single().id)
            assertEquals(
                SbaReferenceCatalogEntry(60001, "Custom Glyph", 50001),
                catalog.search(SbaReferenceKind.GLYPH, "Custom", 10).single()
            )
        } finally {
            directory.deleteRecursively()
        }
    }

    @Test
    fun `missing catalog can be refreshed after server startup`() {
        val directory = Files.createTempDirectory("sba-reference-catalog-startup").toFile()
        try {
            val catalogFile = File(directory, "references.json")
            val catalog = RealmSbaReferenceCatalog(catalogFile)
            assertTrue(runCatching { catalog.search(SbaReferenceKind.GLYPH, "", 5) }.isFailure)
            catalogFile.writeText(
                """{"schemaVersion":1,"items":[],"itemSets":[],"talents":[],"glyphs":[{"id":81005,"name":"Test Glyph","spellId":81003}]}"""
            )
            catalog.refresh()
            assertEquals(
                SbaReferenceCatalogEntry(81005, "Test Glyph", 81003),
                catalog.search(SbaReferenceKind.GLYPH, "Test", 5).single()
            )
        } finally {
            directory.deleteRecursively()
        }
    }

    @Test
    fun `missing and malformed server catalogs fail explicitly`() {
        val directory = Files.createTempDirectory("sba-reference-catalog-invalid").toFile()
        try {
            val catalogFile = File(directory, "references.json")
            assertTrue(runCatching {
                RealmSbaReferenceCatalog(catalogFile).search(SbaReferenceKind.ITEM, "", 5)
            }.isFailure)

            catalogFile.writeText(
                """{"schemaVersion":1,"items":[{"id":1,"name":"one"},{"id":1,"name":"duplicate"}],"itemSets":[],"talents":[],"glyphs":[]}"""
            )
            assertTrue(runCatching {
                RealmSbaReferenceCatalog(catalogFile).search(SbaReferenceKind.ITEM, "", 5)
            }.isFailure)
        } finally {
            directory.deleteRecursively()
        }
    }
}
