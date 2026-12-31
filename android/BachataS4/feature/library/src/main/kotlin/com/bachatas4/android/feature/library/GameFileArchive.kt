package com.bachatas4.android.feature.library

import java.io.File
import java.io.IOException
import java.io.OutputStream
import java.nio.file.Files
import java.nio.file.LinkOption.NOFOLLOW_LINKS
import java.util.zip.ZipEntry
import java.util.zip.ZipOutputStream

/** A small diagnostic export. Never include saves, the install manifest, or bulk game data. */
internal object GameFileArchive {
    fun write(
        filesDir: File,
        relativePath: String,
        destination: OutputStream,
        onProgress: (Int, Int) -> Unit = { _, _ -> },
    ): Int {
        val games = File(filesDir, "games")
        val root = File(filesDir, relativePath)
        require(root.parentFile == games && !root.name.startsWith(".") &&
            !Files.isSymbolicLink(games.toPath()) && !Files.isSymbolicLink(root.toPath()) &&
            root.canonicalFile.parentFile == games.canonicalFile && root.isDirectory
        ) { "Game folder is unavailable." }

        val entries = sortedMapOf<String, File>()
        fun visit(dir: File, prefix: String) {
            val children = dir.listFiles() ?: throw IOException("Could not read the game folder.")
            for (child in children) {
                if (child.name.startsWith(".") || '\\' in child.name || Files.isSymbolicLink(child.toPath())) continue
                val name = prefix + child.name
                if (Files.isDirectory(child.toPath(), NOFOLLOW_LINKS)) {
                    visit(child, "$name/")
                } else if (name == "eboot.bin" || name == "sce_sys/param.sfo" ||
                    name.startsWith("sce_module/") || child.extension.equals("prx", true) ||
                    child.extension.equals("sprx", true)
                ) {
                    if (Files.isRegularFile(child.toPath(), NOFOLLOW_LINKS)) entries[name] = child
                }
            }
        }
        visit(root, "")
        for (name in listOf("eboot.bin", "sce_sys/param.sfo")) {
            if ((entries[name]?.length() ?: 0L) <= 0L) throw IOException("Missing or empty $name.")
        }
        ZipOutputStream(destination.buffered(128 * 1024)).use { zip ->
            zip.setLevel(1)
            val buffer = ByteArray(128 * 1024)
            var done = 0
            for ((name, file) in entries) {
                onProgress(done, entries.size)
                check(file.canonicalFile == File(root.canonicalFile, name)) {
                    "Game folder changed during export."
                }
                val size = file.length()
                zip.putNextEntry(ZipEntry(name))
                Files.newInputStream(file.toPath(), NOFOLLOW_LINKS).use { input ->
                    var bytes = 0L
                    while (true) {
                        val n = input.read(buffer)
                        if (n < 0) break
                        zip.write(buffer, 0, n)
                        bytes += n
                    }
                    if (bytes != size) throw IOException("File changed during export.")
                }
                zip.closeEntry()
                done++
            }
        }
        return entries.size
    }
}
