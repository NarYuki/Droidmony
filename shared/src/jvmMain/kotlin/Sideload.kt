package droidmony

import java.io.File
import java.io.IOException
import java.io.InputStream
import java.nio.file.Files
import java.util.zip.ZipInputStream

/** Candidates only. The same inspection and confirmation as for a picked document come next. */
object Sideload {
    fun packageName(name: String) = name.endsWith(".hap", true) || name.endsWith(".hsp", true) || name.endsWith(".app", true)

    /** A provider may omit the extension. Limit the work spent looking through an unrecognised archive. */
    fun packageArchive(input: InputStream): Boolean = ZipInputStream(input.buffered()).use { zip ->
        val buffer = ByteArray(8192)
        var remaining = 4 shl 20
        repeat(64) {
            val entry = zip.nextEntry ?: return false
            val name = entry.name.lowercase()
            if (!entry.isDirectory && (name == "module.json" || name == "config.json" || name.endsWith(".hap") || name.endsWith(".hsp"))) return true
            while (remaining > 0) {
                val n = zip.read(buffer, 0, minOf(remaining, buffer.size))
                if (n < 0) break
                remaining -= n
            }
            if (remaining == 0) return false
        }
        false
    }

    /** Look one folder deep. Different paths in HarmonyOS can lead to the same Downloads. */
    fun downloads(root: File): List<File> {
        val home = try { root.canonicalFile } catch (_: IOException) { return emptyList() }
        val found = linkedSetOf<File>()
        fun scan(dir: File, depth: Int) {
            val folder = try { dir.canonicalFile } catch (_: IOException) { return }
            if (folder == home || !folder.toPath().startsWith(home.toPath())) return
            for (f in folder.listFiles() ?: return) {
                if (f.name.startsWith(".") || f.name.startsWith("droidmony-") || Files.isSymbolicLink(f.toPath())) continue
                if (f.isFile && packageName(f.name)) found += f
                else if (depth > 0 && f.isDirectory) scan(f, depth - 1)
            }
        }
        for (path in listOf("storage/Users/currentUser/Download", "storage/media/100/local/files/Docs/Download",
            "data/service/el2/100/hmdfs/account/files/Docs/Download", "data/local/tmp")) scan(File(home, path), 1)
        return found.sortedByDescending { it.lastModified() }.take(20)
    }
}
