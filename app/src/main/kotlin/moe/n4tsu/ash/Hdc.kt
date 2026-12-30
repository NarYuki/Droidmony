package moe.n4tsu.ash

import android.content.Context
import android.net.ConnectivityManager
import android.net.NetworkCapabilities
import droidmony.HdcConfig
import droidmony.Settings
import java.io.File
import java.net.Inet4Address
import java.net.NetworkInterface

/** Wireless debugging (hdcd over TCP) inside a container. */
object Hdc {
    const val DEFAULT_PORT = HdcConfig.DEFAULT_PORT
    const val MIN_PORT = HdcConfig.MIN_PORT
    const val MAX_PORT = HdcConfig.MAX_PORT

    enum class Outcome { OK, NEED_RESTART, FAILED }
    data class Answer(val outcome: Outcome, val detail: String = "")
    data class LiveState(val mode: String?, val port: Int?, val dev: Boolean?, val running: Boolean)

    @JvmStatic fun port(s: Settings): Int = HdcConfig.port(s)
    fun validPort(v: String): Boolean = HdcConfig.validPort(v)

    /** Reads the live wireless-debugging state from a running container in a single shell call. */
    fun read(c: Context, id: String): LiveState? {
        val r = Store.shell(
            c,
            id,
            "echo mode=${'$'}(param get persist.hdc.mode.tcp); echo port=${'$'}(param get persist.hdc.port); echo dev=${'$'}(param get const.security.developermode.state)",
            8,
        )
        if (r.code != 0 && r.text.isBlank()) return null
        val st = HdcConfig.parseState(r.text)
        return LiveState(st.mode, st.port, st.dev, running(id))
    }

    fun devFile(c: Context, id: String) = File(Store.root(c, id), ".fake/proc/dsmm/developer")
    @JvmStatic fun devOn(c: Context, id: String) = "=true" in Store.read(devFile(c, id))
    @JvmStatic fun enableDev(c: Context, id: String) {
        val f = devFile(c, id)
        f.parentFile?.mkdirs()
        Store.write(f, "const.security.developermode.state=true\n")
    }

    /** True while an hdcd process belonging to container `id` is alive. */
    fun running(id: String): Boolean {
        val suffix = "/$id/root"
        for (p in File("/proc").list() ?: return false) {
            if (!p[0].isDigit()) continue
            val w = try { File("/proc/$p/cmdline").readText() } catch (_: Exception) { continue }
            if (!w.startsWith("msh\u0000")) continue
            val parts = w.split('\u0000')
            if (parts.getOrNull(1)?.endsWith(suffix) == true && parts.getOrNull(2)?.endsWith("/hdcd") == true) return true
        }
        return false
    }

    /** Best IPv4 address for connecting to hdcd (prefers active Wi-Fi/LAN, then hotspot/USB-tether/LAN interfaces, never cellular/VPN). */
    fun address(c: Context, id: String): String {
        try {
            val cm = c.getSystemService(ConnectivityManager::class.java)
            val n = cm?.activeNetwork
            val caps = n?.let { cm.getNetworkCapabilities(it) }
            val lp = n?.let { cm.getLinkProperties(it) }
            if (lp != null && caps != null && (caps.hasTransport(NetworkCapabilities.TRANSPORT_WIFI) || caps.hasTransport(NetworkCapabilities.TRANSPORT_ETHERNET))) {
                lp.linkAddresses.mapNotNull { it.address as? Inet4Address }
                    .firstOrNull { !it.isLoopbackAddress && !it.isLinkLocalAddress }
                    ?.hostAddress?.let { return it }
            }
        } catch (_: Exception) { }
        try {
            val candidates = ArrayList<Pair<String, String>>()
            val ifaces = NetworkInterface.getNetworkInterfaces()
            while (ifaces != null && ifaces.hasMoreElements()) {
                val ni = ifaces.nextElement()
                if (!ni.isUp || ni.isLoopback) continue
                val addrs = ni.inetAddresses
                while (addrs.hasMoreElements()) {
                    val a = addrs.nextElement()
                    if (a is Inet4Address && !a.isLoopbackAddress && !a.isLinkLocalAddress && a.isSiteLocalAddress) {
                        a.hostAddress?.let { candidates += ni.name to it }
                    }
                }
            }
            HdcConfig.pickAddress(candidates)?.let { return it }
        } catch (_: Exception) { }
        return HdcConfig.parseNetAddress(Store.read(File(Store.folder(c, id), "run/net"))) ?: "127.0.0.1"
    }

    /** Applies the configured state on boot; when disabled, clears a stale `enable` state if present. */
    @JvmStatic fun sync(c: Context, id: String, on: Boolean, port: Int = DEFAULT_PORT): Answer {
        if (on) return apply(c, id, true, port)
        val st = read(c, id) ?: return Answer(Outcome.OK, "unreadable")
        return if (st.mode == "enable" || st.running) apply(c, id, false, port) else Answer(Outcome.OK, "already off")
    }

    /** Turns hdcd TCP mode on or off inside a running container. */
    @JvmStatic fun apply(c: Context, id: String, on: Boolean, port: Int = DEFAULT_PORT): Answer {
        val safePort = if (port in MIN_PORT..MAX_PORT) port else DEFAULT_PORT
        return if (on) {
            val dev = Store.shell(c, id, "param get const.security.developermode.state", 8)
            if (dev.text.trim() != "true") {
                enableDev(c, id)
                return Answer(Outcome.NEED_RESTART, dev.text)
            }
            val cmd = "param set persist.hdc.port $safePort && param set persist.hdc.mode.usb disable && param set persist.hdc.mode.tcp disable && param set persist.hdc.mode.tcp enable"
            val r = Store.shell(c, id, cmd, 12)
            if (r.code != 0) return Answer(Outcome.FAILED, r.text)
            for (i in 0 until 8) {
                if (running(id)) return Answer(Outcome.OK, "running")
                try { Thread.sleep(200) } catch (_: InterruptedException) { break }
            }
            Answer(Outcome.OK, r.text)
        } else {
            val r = Store.shell(c, id, "param set persist.hdc.mode.usb disable; param set persist.hdc.mode.tcp disable", 10)
            if (r.code == 0) Answer(Outcome.OK, r.text) else Answer(Outcome.FAILED, r.text)
        }
    }
}
