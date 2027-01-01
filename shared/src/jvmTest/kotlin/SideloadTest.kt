package droidmony

import java.io.ByteArrayOutputStream
import java.io.File
import java.nio.file.Files
import java.util.zip.ZipEntry
import java.util.zip.ZipOutputStream
import kotlin.test.*

class SideloadTest {
    @Test fun candidates() {
        fun archive(vararg names: String, size: Int = 0) = ByteArrayOutputStream().also { out ->
            ZipOutputStream(out).use { zip -> names.forEachIndexed { i, name ->
                zip.putNextEntry(ZipEntry(name))
                if (i == 0) zip.write(ByteArray(size))
                zip.closeEntry()
            } }
        }.toByteArray().inputStream()
        listOf("a.HAP", "b.hsp", "c.App").forEach { assertTrue(Sideload.packageName(it)) }
        assertFalse(Sideload.packageName("a.hap.tmp"))
        assertTrue(Sideload.packageArchive(archive("image", "module.json")))
        assertTrue(Sideload.packageArchive(archive("base/a.HSP")))
        assertFalse(Sideload.packageArchive(archive("module.json/", "nested/config.json")))
        assertFalse(Sideload.packageArchive(archive("large", "config.json", size = 4 shl 20)))
        assertFalse(Sideload.packageArchive(archive(*(List(64) { "image$it" } + "a.hap").toTypedArray())))
    }

    @Test fun downloads() {
        val temp = Files.createTempDirectory("sideload").toFile()
        try {
            val root = File(temp, "root")
            val docs = File(root, "storage/Users/currentUser/Download").apply { mkdirs() }
            fun add(name: String) = File(docs, name).apply { parentFile.mkdirs(); createNewFile() }
            add("one.HAP"); add("sub/two.app"); add("sub/deeper/three.hsp")
            add(".hidden.hap"); add("droidmony-123/staging.hap"); add("other.zip")
            val outside = File(temp, "other").apply { mkdir() }
            File(outside, "foreign.hsp").createNewFile()
            val tmp = File(root, "data/local/tmp").apply { parentFile.mkdirs() }
            Files.createSymbolicLink(tmp.toPath(), outside.toPath())
            Files.createSymbolicLink(File(docs, "link.app").toPath(), File(outside, "foreign.hsp").toPath())
            val alias = File(root, "storage/media/100/local/files/Docs/Download").apply { parentFile.mkdirs() }
            Files.createSymbolicLink(alias.toPath(), docs.toPath())
            assertEquals(listOf("one.HAP", "two.app"), Sideload.downloads(root).map { it.name }.sorted())
            repeat(25) { add("$it.hsp") }
            assertEquals(20, Sideload.downloads(root).size)
        } finally { Files.walk(temp.toPath()).use { paths -> paths.sorted(Comparator.reverseOrder()).forEach { Files.deleteIfExists(it) } } }
    }
}
