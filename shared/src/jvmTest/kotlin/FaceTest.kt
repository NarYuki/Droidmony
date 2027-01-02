package droidmony

import java.io.File
import java.util.zip.ZipFile
import kotlin.test.*

class FaceTest {
    private fun root() = generateSequence(File("").absoluteFile) { it.parentFile }.first { File(it, "tools/inside.zip").isFile }

    /** Droidmony Tools is a package with the newer index. */
    @Test fun icon() = ZipFile(File(root(), "tools/inside.zip")).use { z -> fun read(n: String) = z.getEntry(n)?.let { e -> z.getInputStream(e).use { it.readBytes() } }
        val m = Json.parse(read("module.json")!!.decodeToString()) as Map<*, *>; assertContentEquals(read("resources/base/media/app_icon.png"), Face.of(m, ::read).single())
        assertEquals(0, Face.of(m) { null }.size); assertEquals(0, Face.of(m) { n -> read(n)?.copyOf(300) }.size); assertEquals(0, Face.of(mapOf("app" to mapOf("iconId" to 5)), ::read).size) }
}
