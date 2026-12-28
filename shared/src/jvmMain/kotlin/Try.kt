package droidmony

import java.io.File

/** For the computer only: zip, image program (native/image.cc with a main), msh's archive, target folder. */
fun main(a: Array<String>) { val s = if (a[0].startsWith("http")) NetSource(a[0]) else FileSource(java.io.RandomAccessFile(a[0], "r").channel); val p = Firmware.look(s); println("${p.model} ${p.version} ${p.packed} ${p.size}"); if (a.size < 4) return
    val out = File(a[3]); val root = File(out, "root"); root.mkdirs(); val t = System.nanoTime(); fun at() = "%.1f s".format((System.nanoTime() - t) / 1e9)
    Firmware.unpack(s, p, out, {}) { n, f -> println("${at()} $n ${f.length()}"); if (n.startsWith("updater")) Firmware.ramdisk(f, File(out, "recovery").also { it.mkdirs() }) else { val r = ProcessBuilder(a[1], f.path, if (n == "system") "system" else "", if (n == "system") "" else "/$n", root.path, "/sys_prod/variant/region_comm/china/ai_model/llm").inheritIO().start().waitFor(); check(r == 0) }; f.delete() }
    println("${at()} ${Firmware.kind(root)}"); println(Firmware.adjust(root, Firmware.kind(root)) { java.util.zip.GZIPInputStream(File(a[2]).inputStream().buffered()) }); println(at()) }
