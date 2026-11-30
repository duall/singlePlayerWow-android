package com.denartes.bygdoketernal.realm

import android.graphics.Bitmap
import android.graphics.BitmapFactory
import java.io.ByteArrayOutputStream
import java.io.File
import java.io.InputStream
import java.nio.file.Files
import java.nio.file.StandardCopyOption
import java.util.zip.ZipFile

class RealmSbaIconPack internal constructor(
    private val archive: File,
    private val validateImage: (ByteArray, String) -> Unit
) {
    constructor(archive: File) : this(archive, { bytes, name -> decode(bytes, name).recycle() })
    val installed: Boolean get() = archive.isFile

    fun import(input: InputStream): Int {
        check(archive.parentFile?.isDirectory == true || archive.parentFile?.mkdirs() == true) {
            "Could not create icon pack directory"
        }
        val temporary = File.createTempFile("icons-", ".zip", archive.parentFile)
        try {
            temporary.outputStream().use { output ->
                val buffer = ByteArray(8192)
                var total = 0L
                while (true) {
                    val count = input.read(buffer)
                    if (count < 0) break
                    total += count
                    require(total <= MAX_ARCHIVE_BYTES) { "Icon pack exceeds 64 MiB" }
                    output.write(buffer, 0, count)
                }
                output.fd.sync()
            }
            val count = validate(temporary)
            Files.move(temporary.toPath(), archive.toPath(), StandardCopyOption.ATOMIC_MOVE, StandardCopyOption.REPLACE_EXISTING)
            return count
        } finally {
            temporary.delete()
        }
    }

    fun find(iconId: Int): Bitmap? {
        if (iconId <= 0 || !installed) return null
        return ZipFile(archive).use { zip ->
            val entry = zip.getEntry("$iconId.png") ?: return@use null
            decode(zip.getInputStream(entry).use { readIcon(it) }, entry.name)
        }
    }

    private fun validate(file: File): Int = ZipFile(file).use { zip ->
        val names = HashSet<String>()
        val entries = zip.entries()
        var count = 0
        var total = 0L
        while (entries.hasMoreElements()) {
            val entry = entries.nextElement()
            require(!entry.isDirectory && ICON_NAME.matches(entry.name)) {
                "Icon pack entries must be named with a positive icon ID, for example 77.png"
            }
            require(names.add(entry.name)) { "Duplicate icon ${entry.name}" }
            require(++count <= MAX_ICONS) { "Icon pack contains too many icons" }
            val bytes = zip.getInputStream(entry).use { readIcon(it) }
            total += bytes.size
            require(total <= MAX_UNCOMPRESSED_BYTES) { "Uncompressed icon pack exceeds 128 MiB" }
            require(bytes.size >= PNG_SIGNATURE.size && bytes.copyOfRange(0, PNG_SIGNATURE.size).contentEquals(PNG_SIGNATURE)) {
                "${entry.name} is not a PNG image"
            }
            validateImage(bytes, entry.name)
        }
        require(count > 0) { "Icon pack is empty" }
        count
    }

    private fun readIcon(input: InputStream): ByteArray {
        val output = ByteArrayOutputStream()
        val buffer = ByteArray(8192)
        while (true) {
            val count = input.read(buffer)
            if (count < 0) break
            require(output.size() + count <= MAX_ICON_BYTES) { "An icon exceeds 512 KiB" }
            output.write(buffer, 0, count)
        }
        return output.toByteArray()
    }

    companion object {
        private fun decode(bytes: ByteArray, name: String): Bitmap {
            require(bytes.size >= PNG_SIGNATURE.size && bytes.copyOfRange(0, PNG_SIGNATURE.size).contentEquals(PNG_SIGNATURE)) {
                "$name is not a PNG image"
            }
            val options = BitmapFactory.Options().apply { inJustDecodeBounds = true }
            BitmapFactory.decodeByteArray(bytes, 0, bytes.size, options)
            require(options.outWidth in 1..512 && options.outHeight in 1..512) {
                "$name has invalid dimensions (maximum 512 by 512)"
            }
            return requireNotNull(BitmapFactory.decodeByteArray(bytes, 0, bytes.size)) { "$name is not a readable PNG" }
        }

        private val ICON_NAME = Regex("[1-9][0-9]{0,9}\\.png")
        private val PNG_SIGNATURE = byteArrayOf(-119, 80, 78, 71, 13, 10, 26, 10)
        private const val MAX_ARCHIVE_BYTES = 64L * 1024 * 1024
        private const val MAX_UNCOMPRESSED_BYTES = 128L * 1024 * 1024
        private const val MAX_ICON_BYTES = 512 * 1024
        private const val MAX_ICONS = 10000
    }
}
