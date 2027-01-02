package droidmony

import java.nio.ByteBuffer
import java.nio.ByteOrder

/** Finds the icon of a package: module.json gives a number, resources.index (written by restool, in an older and a newer form) the file that belongs to it. */
internal object Face {
    /** The pictures of the icon from the lowest to the highest, mostly one; none if there is no icon or it cannot be read. `read` gives a file of the package. */
    fun of(module: Map<*, *>, read: (String) -> ByteArray?): List<ByteArray> = try {
        val m = module["module"] as? Map<*, *>; val a = (m?.get("abilities") as? List<*>)?.mapNotNull { it as? Map<*, *> }?.firstOrNull { it["name"] == m["mainElement"] }
        val id = listOf(a?.get("iconId"), (module["app"] as? Map<*, *>)?.get("iconId")).firstNotNullOfOrNull { it?.toString()?.toLongOrNull()?.takeIf { n -> n > 0 } }
        val b = if (id == null) null else read("resources.index")
        if (b == null) emptyList() else { val f = file(b, id!!)
            if (f == null) emptyList() else if (!f.endsWith(".json")) listOfNotNull(picture(f, read))
            else { val l = (Json.parse(picture(f, read)!!.decodeToString()) as Map<*, *>)["layered-image"] as Map<*, *>
                listOf("background", "foreground").mapNotNull { k -> (l[k] as? String)?.substringAfter(':', "")?.toLongOrNull()?.let { file(b, it) }?.let { picture(it, read) } } } }
    } catch (e: RuntimeException) { emptyList() } catch (e: java.io.IOException) { emptyList() }

    /** The index names a file after its module, the package does not. */
    private fun picture(f: String, read: (String) -> ByteArray?) = read(f) ?: read(f.substringAfter('/'))

    /** The file of a resource, for any device and language if there is one. */
    private fun file(bytes: ByteArray, id: Long): String? { val b = ByteBuffer.wrap(bytes).order(ByteOrder.LITTLE_ENDIAN); val newer = String(bytes, 0, 9) == "RestoolV2"
        fun tag(at: Int, s: String) = require(String(bytes, at, 4) == s) { s }
        fun n(at: Int) = b.getInt(at).also { require(it in 0..bytes.size) { "$at" } }
        fun word(at: Int): String { val l = b.getShort(at).toInt() and 0xffff; return String(bytes, at + 2, l).trimEnd('\u0000') }
        val found = ArrayList<Pair<Int, String>>(); var p = if (newer) 140 else 136; val marks = HashMap<Int, Int>()
        repeat(n(132)) { tag(p, "KEYS"); val first = n(p + 4); val keys = n(p + 8); p += 12 + 8 * keys
            if (newer) marks[first] = keys else { tag(first, "IDSS"); for (i in 0 until n(first + 4)) if (b.getInt(first + 8 + 8 * i).toLong() and 0xffffffff == id) found.add(keys to word(n(first + 12 + 8 * i) + 12)) } }
        if (newer) { tag(p, "IDSS"); val kinds = n(p + 8); p += 16
            repeat(kinds) { val c = n(p + 8); p += 12; repeat(c) { if (b.getInt(p).toLong() and 0xffffffff == id) { val d = n(p + 4); for (i in 0 until n(d + 8)) found.add((marks[n(d + 12 + 8 * i)] ?: 99) to word(n(d + 16 + 8 * i))) }; p += 12 + n(p + 8) } } }
        return found.minByOrNull { it.first }?.second }
}
