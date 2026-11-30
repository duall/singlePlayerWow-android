package com.denartes.bygdoketernal.realm

import java.io.ByteArrayInputStream
import java.io.ByteArrayOutputStream
import java.io.File
import java.nio.file.Files
import java.util.zip.ZipEntry
import java.util.zip.ZipOutputStream
import org.junit.Assert.assertArrayEquals
import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
import org.junit.Test

class RealmSbaIconPackTest {
    private val png = byteArrayOf(-119, 80, 78, 71, 13, 10, 26, 10, 1)

    @Test
    fun `imports named icons and preserves existing pack on failure`() {
        val directory = Files.createTempDirectory("sba-icons").toFile()
        try {
            val archive = File(directory, "icons.zip")
            val validated = mutableListOf<String>()
            val pack = RealmSbaIconPack(archive) { _, name -> validated.add(name) }
            val original = zip("77.png" to png, "123.png" to png)
            assertEquals(2, pack.import(ByteArrayInputStream(original)))
            assertEquals(listOf("77.png", "123.png"), validated)
            assertTrue(pack.installed)
            for (bad in listOf(
                zip("../77.png" to png),
                zip("0.png" to png),
                zip("77.png" to byteArrayOf(1, 2, 3)),
                zip("77.png" to (png + ByteArray(512 * 1024))),
                zip()
            )) {
                assertTrue(runCatching { pack.import(ByteArrayInputStream(bad)) }.isFailure)
                assertArrayEquals(original, archive.readBytes())
            }
            assertEquals(listOf("icons.zip"), directory.listFiles()!!.map { it.name })
        } finally {
            directory.deleteRecursively()
        }
    }

    @Test
    fun `validation failures do not replace the previous icon pack`() {
        val directory = Files.createTempDirectory("sba-icons-validation").toFile()
        try {
            val archive = File(directory, "icons.zip")
            archive.writeText("previous pack")
            val pack = RealmSbaIconPack(archive) { _, _ -> throw IllegalArgumentException("Invalid PNG") }
            assertTrue(runCatching { pack.import(ByteArrayInputStream(zip("1.png" to png))) }.isFailure)
            assertEquals("previous pack", archive.readText())
        } finally {
            directory.deleteRecursively()
        }
    }

    private fun zip(vararg files: Pair<String, ByteArray>): ByteArray {
        val output = ByteArrayOutputStream()
        ZipOutputStream(output).use { zip ->
            files.forEach { (name, data) ->
                zip.putNextEntry(ZipEntry(name))
                zip.write(data)
                zip.closeEntry()
            }
        }
        return output.toByteArray()
    }
}
