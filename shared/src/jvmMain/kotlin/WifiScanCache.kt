package droidmony

import java.security.MessageDigest

/** Keep the last scan so a connection update can also correct an earlier scan. */
class WifiScanCache {
    private var raw = ""
    private var current = ""
    private var security = -1
    val hasData get() = raw.isNotEmpty()

    fun scan(text: String): String {
        raw = text
        return visible()
    }

    fun connected(ssid: String, sec: Int): String? {
        if (current == ssid && security == sec) return null
        current = ssid
        security = sec
        return if (hasData) visible() else null
    }

    private fun visible(): String {
        // On Honor, cmd wifi can mask both the name and the address. Only compare
        // the current connection, which the driver already puts first in the list.
        if (current.length <= 2 || current == WifiScan.UNKNOWN || "02:6d:73:" !in raw) return raw
        val digest = MessageDigest.getInstance("SHA-256").digest(current.encodeToByteArray())
        val alias = current.take(2) + digest.toHexString(0, 4, HexFormat.UpperCase)
        if (alias == current || "\t$alias\n" !in raw) return raw
        return raw.lineSequence().filterNot { row ->
            if (!row.endsWith("\t$alias")) return@filterNot false
            val fields = row.split('\t')
            if (fields.size != 6 || fields[3].toIntOrNull() != security) return@filterNot false
            val freq = fields[1].toIntOrNull() ?: return@filterNot false
            fields[0] == WifiScan.syntheticBssid(alias, freq)
        }.joinToString("\n")
    }
}
