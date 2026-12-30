package droidmony

/** Platform-independent rules for wireless debugging (hdcd over TCP). */
object HdcConfig {
    const val DEFAULT_PORT = 8710
    const val MIN_PORT = 1024
    const val MAX_PORT = 65535

    private val lanPrefixes = listOf("wlan", "swlan", "ap", "softap", "eth", "rndis", "usb", "ncm")
    private val skipPrefixes = listOf("rmnet", "ccmni", "pdp", "tun", "ppp", "dummy", "v4-")

    data class ParsedState(val mode: String?, val port: Int?, val dev: Boolean?)

    fun port(s: Settings): Int = s[Settings.HDC_PORT].toIntOrNull()?.takeIf { it in MIN_PORT..MAX_PORT } ?: DEFAULT_PORT
    fun validPort(v: String): Boolean = v.isBlank() || v.trim().toIntOrNull()?.let { it in MIN_PORT..MAX_PORT } == true

    /** Parses `mode=...`, `port=...`, and `dev=...` lines returned by `param get`, ignoring error output. */
    fun parseState(text: String): ParsedState {
        var mode: String? = null
        var port: Int? = null
        var dev: Boolean? = null
        for (line in text.lines()) {
            val k = line.substringBefore('=', "")
            val v = line.substringAfter('=', "").trim()
            when (k) {
                "mode" -> if (v == "enable" || v == "disable") mode = v
                "port" -> port = v.toIntOrNull()?.takeIf { it in MIN_PORT..MAX_PORT }
                "dev" -> if (v == "true" || v == "false") dev = v == "true"
            }
        }
        return ParsedState(mode, port, dev)
    }

    /** Picks the best LAN/hotspot IPv4 from `(interfaceName, ipv4)` candidates, skipping cellular/VPN interfaces. */
    fun pickAddress(candidates: List<Pair<String, String>>): String? {
        var fallback: String? = null
        for ((rawName, ip) in candidates) {
            val name = rawName.lowercase()
            if (skipPrefixes.any { name.startsWith(it) }) continue
            if (lanPrefixes.any { name.startsWith(it) }) return ip
            if (fallback == null) fallback = ip
        }
        return fallback
    }

    /** Extracts a usable IPv4 from `run/net` only when connected over Ethernet (`1`) or Wi-Fi (`2`). */
    fun parseNetAddress(netText: String): String? {
        val parts = netText.trim().split(' ')
        if (parts.size < 5 || parts[4] !in listOf("1", "2")) return null
        val num = parts[0].toLongOrNull() ?: return null
        val ip = (0..3).joinToString(".") { "${(num shr (8 * it)) and 255}" }
        return if (ip == "192.0.0.2" || ip == "0.0.0.0") null else ip
    }
}
