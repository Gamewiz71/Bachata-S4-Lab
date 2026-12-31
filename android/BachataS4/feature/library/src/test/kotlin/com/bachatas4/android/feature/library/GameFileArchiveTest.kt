package com.bachatas4.android.feature.library

import java.io.ByteArrayInputStream
import java.io.ByteArrayOutputStream
import java.io.File
import java.io.IOException
import java.io.OutputStream
import java.nio.file.Files
import java.util.zip.ZipInputStream
import org.junit.Assert.*
import org.junit.Rule
import org.junit.Test
import org.junit.rules.TemporaryFolder

class GameFileArchiveTest {
    @get:Rule val temp = TemporaryFolder()
    private val path = "games/TEST00001"

    private fun put(name: String): File = File(temp.root, "$path/$name").apply {
        parentFile!!.mkdirs()
        writeText(name)
    }

    @Test fun exportsOnlySelectedFilesAndPreservesBytes() {
        val expected = listOf("eboot.bin", "sce_sys/param.sfo", "sce_module/p/libc.prx",
            "sce_module/other.dat", "plugin.SPRX", "lib/test.prx")
        expected.forEach { put(it) }
        val outside = put("../TEST00002/other.prx")
        put("data/main.pak")
        put("sce_sys/icon0.png")
        put("saves/slot.sav")
        Files.createSymbolicLink(File(temp.root, "$path/link.prx").toPath(), outside.toPath())
        Files.createSymbolicLink(File(temp.root, "$path/sce_module/link").toPath(), outside.parentFile!!.toPath())
        val output = ByteArrayOutputStream()
        val progress = mutableListOf<Int>()
        assertEquals(expected.size, GameFileArchive.write(temp.root, path, output) { n, _ -> progress.add(n) })
        assertEquals(expected.indices.toList(), progress)
        val names = mutableListOf<String>()
        ZipInputStream(ByteArrayInputStream(output.toByteArray())).use { zip ->
            while (true) {
                val entry = zip.nextEntry ?: break
                names.add(entry.name)
                assertEquals(entry.name, String(zip.readBytes()))
            }
        }
        assertEquals(expected.sorted(), names)
        expected.forEach { assertEquals(it, File(temp.root, "$path/$it").readText()) }
    }

    @Test fun rejectsTraversalAndLinkedRoots() {
        put("eboot.bin")
        put("sce_sys/param.sfo")
        Files.createSymbolicLink(File(temp.root, "games/link").toPath(), File(temp.root, path).toPath())
        for (bad in listOf("games/../games/TEST00001", "games/link", "games/..", "not-games")) {
            val result = runCatching { GameFileArchive.write(temp.root, bad, ByteArrayOutputStream()) }
            assertTrue(result.exceptionOrNull() is IllegalArgumentException)
        }
    }

    @Test fun failsOnMissingOrEmptyRequiredFile() {
        put("eboot.bin")
        repeat(2) {
            assertTrue(runCatching { GameFileArchive.write(temp.root, path, ByteArrayOutputStream()) }.exceptionOrNull() is IOException)
            put("sce_sys/param.sfo").writeText("")
        }
    }

    @Test fun destinationFailureLeavesInstallationUntouched() {
        val original = put("eboot.bin")
        put("sce_sys/param.sfo")
        val broken = object : OutputStream() {
            override fun write(value: Int) { throw IOException("No space") }
        }
        assertTrue(runCatching { GameFileArchive.write(temp.root, path, broken) }.exceptionOrNull() is IOException)
        assertEquals("eboot.bin", original.readText())
    }
}
