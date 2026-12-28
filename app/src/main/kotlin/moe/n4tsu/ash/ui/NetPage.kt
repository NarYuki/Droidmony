package moe.n4tsu.ash.ui

import android.content.Context
import android.net.*
import androidx.compose.foundation.layout.*
import androidx.compose.material3.*
import androidx.compose.runtime.*
import androidx.compose.ui.*
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.unit.dp
import moe.n4tsu.ash.*
import moe.n4tsu.ash.R
import droidmony.*
import droidmony.State
import kotlinx.coroutines.*
import java.net.*

private class Result(val name: String, val value: String?, val ok: Boolean)

@Composable fun NetPage(d: Device, back: () -> Unit) { val l = LocalLive.current; val c = LocalContext.current; val on = l.on(d.id)
    val told by produceState<Map<String, String>>(emptyMap(), d.id, on) { while (true) { value = withContext(Dispatchers.IO) { told(c, d.id) }; delay(2000) } }
    Page(t("Network", "ネットワーク"), back, d.name) { p -> Column(p) {
        Group(t("What HarmonyOS sees", "HarmonyOSから見た状態"), if (on) null else t("From the last start; it is refreshed while HarmonyOS runs.", "前回起動時の内容です。HarmonyOSの動作中に更新されます。")) {
            info(R.drawable.ic_lan, t("Connection", "接続"), listOf(t("None", "なし"), t("Cable", "有線"), "Wi-Fi", t("Mobile", "モバイル")).getOrElse(told["kind"]?.toIntOrNull() ?: 0) { "?" }); told["ssid"]?.let { info(R.drawable.ic_wifi, "Wi-Fi", it) }
            for (k in 0..1) told["sim$k"]?.let { info(R.drawable.ic_signal_cellular_alt, if (d.pc) "SIM ${k + 1}" else "SIM ${k + 1}", it) }; told["address"]?.let { info(R.drawable.ic_dns, t("Address", "アドレス"), it) } }
        val note = t("These change what HarmonyOS displays and believes; the data keeps going through Android's own connection. Auto takes Android's values.", "変わるのはHarmonyOS側の認識と表示です。実際の通信はAndroidの回線を通ります。「自動」はAndroidと同じ値です。")
        Group(t("Connection", "接続の種類"), note) { choice(R.drawable.ic_lan, t("Show as", "HarmonyOSでの表示"), (if (d.pc) Link.modes - "mobile" else Link.modes).map { it to if (it == "auto") l.t("Auto", "自動") else modeName(it) }, d.conf[Settings.NET]) { l.set(d.id, Settings.NET, it) }
            edit(R.drawable.ic_wifi, t("Wi-Fi name", "Wi-Fiの名前"), d.conf[Settings.WIFI], l.t("As Android's", "Androidと同じ"), check = { if (Link.fits(it, true)) null else l.t("32 bytes at most", "長すぎます（32バイトまで）") }) { l.set(d.id, Settings.WIFI, it) } }
        Text(t("A new Wi-Fi name counts from the next start.", "Wi-Fiの名前は次回の起動から反映されます。"), Modifier.padding(horizontal = 8.dp), style = MaterialTheme.typography.bodySmall, color = MaterialTheme.colorScheme.onSurfaceVariant)
        if (!d.pc) for (k in 0..1) Group("SIM ${k + 1}") {
            edit(R.drawable.ic_sell, t("Network name", "ネットワーク名"), d.conf["sim.$k.name"], l.t("As Android's", "Androidと同じ"), check = { if (Link.fits(it, false)) null else l.t("Too long", "長すぎます") }) { l.set(d.id, "sim.$k.name", it) }
            choice(R.drawable.ic_network_check, t("Kind", "回線の種類"), listOf("" to l.t("Auto", "自動")) + Link.kinds.map { it.first to it.second.substringBefore(" (") }, d.conf["sim.$k.type"]) { l.set(d.id, "sim.$k.type", it) }
            choice(R.drawable.ic_signal_cellular_alt, t("Signal", "電波の強さ"), listOf("" to l.t("Auto", "自動")) + (0..5).map { "$it" to "$it" }, d.conf["sim.$k.level"]) { l.set(d.id, "sim.$k.level", it) } }
        val changed = d.conf.keys.filter { it.startsWith("net.") || it.startsWith("sim.") }
        if (changed.isNotEmpty()) FilledTonalButton({ changed.forEach { l.set(d.id, it, "") }; if (Settings.NET in changed) l.set(d.id, Settings.NET, "auto") }, shapes = ButtonDefaults.shapes()) { Sign(R.drawable.ic_restart_alt); Spacer(Modifier.width(8.dp)); Text(t("Back to Android's values", "すべてAndroidと同じに戻す")) }
        Tests(d)
    } } }

/** The files Net.java makes for HarmonyOS, read back. */
private fun told(c: Context, id: String): Map<String, String> { val m = HashMap<String, String>(); val r = Store.folder(c, id); val n = Store.read(java.io.File(r, "run/net")).trim().split(' ')
    if (n.size >= 5) { m["kind"] = n[4]; n[0].toLongOrNull()?.let { a -> if (n[4] != "0") m["address"] = (0..3).joinToString(".") { "${(a shr (8 * it)) and 255}" } } }
    val lines = { f: String -> Settings(Store.read(java.io.File(r, "root/dev/msh/$f"))) }
    lines("wifi")["ssid"].let { if (it.isNotEmpty()) m["ssid"] = it }
    for (k in 0..1) { val s = lines(if (k == 0) "sim" else "sim1"); if (s["sim"].isNotEmpty()) m["sim$k"] = listOf(s["netname"].ifEmpty { s["simname"] }, Link.kinds.firstOrNull { it.first == s["type"] }?.second ?: "").filter { it.isNotEmpty() }.joinToString(" · ").ifEmpty { "SIM" } }; return m }

@Composable private fun Tests(d: Device) { val l = LocalLive.current; val c = LocalContext.current; val scope = rememberCoroutineScope(); val out = remember { mutableStateListOf<Result>() }; var now by remember { mutableStateOf<String?>(null) }; var job by remember { mutableStateOf<kotlinx.coroutines.Job?>(null) }; val inside = l.answers(d.id)
    Group(t("Test", "テスト"), t("The speed test loads about 25 MB from speed.cloudflare.com and sends 5 MB.", "速度の測定では speed.cloudflare.com と約25MBを受信、5MBを送信します。")) {
        for (r in out) row { s -> SegmentedListItem(s, colors = ListItemDefaults.segmentedColors(containerColor = MaterialTheme.colorScheme.surfaceBright), leadingContent = { Sign(if (r.ok) R.drawable.ic_check_circle else R.drawable.ic_error, tint = if (r.ok) MaterialTheme.colorScheme.primary else MaterialTheme.colorScheme.error) }, trailingContent = { Text(r.value ?: "", style = MaterialTheme.typography.bodyMediumEmphasized) }) { Text(r.name) } }
        now?.let { x -> row { s -> SegmentedListItem(s, colors = ListItemDefaults.segmentedColors(containerColor = MaterialTheme.colorScheme.surfaceBright), leadingContent = { Busy(28.dp, LocalContentColor.current) }) { Text(x) } } }
        row { s -> SegmentedListItem(s, colors = ListItemDefaults.segmentedColors(containerColor = MaterialTheme.colorScheme.surfaceBright)) { FlowRow(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
            fun go(work: suspend () -> Unit) { job?.cancel(); out.clear(); job = scope.launch { try { work() } finally { now = null } } }
            suspend fun step(name: String, f: () -> String) { now = name; val r = withContext(Dispatchers.IO) { try { Result(name, f(), true) } catch (e: Exception) { Result(name, (e.message ?: "$e").take(60), false) } }; out += r }
            Button({ go { step(l.t("Name lookup", "名前解決")) { time { InetAddress.getAllByName("www.huawei.com") } }; step(l.t("Delay", "応答時間")) { val ms = (1..4).map { val n = System.nanoTime(); Socket().use { it.connect(InetSocketAddress("one.one.one.one", 443), 4000) }; (System.nanoTime() - n) / 1e6 }; "${"%.0f".format(ms.min())} ms" }
                step(l.t("Internet", "インターネット")) { val u = URL("https://connectivitycheck.gstatic.com/generate_204").openConnection() as HttpURLConnection; u.connectTimeout = 5000; u.readTimeout = 5000; try { if (u.responseCode == 204) "OK" else throw java.io.IOException("HTTP ${u.responseCode}") } finally { u.disconnect() } }
                if (inside) { step(l.t("From inside HarmonyOS", "HarmonyOSの中から")) { val a = Store.shell(c, d.id, "ping -c 3 -W 4 one.one.one.one", 20); Regex("= [\\d.]+/([\\d.]+)/").find(a.text)?.let { "${it.groupValues[1]} ms" } ?: throw java.io.IOException(a.text.lines().lastOrNull { it.isNotBlank() } ?: "?") } } } }, shapes = ButtonDefaults.shapes(), enabled = now == null) { Text(t("Connection", "接続を確認")) }
            FilledTonalButton({ go { step(l.t("Download", "ダウンロード")) { load(false) }; step(l.t("Upload", "アップロード")) { load(true) } } }, shapes = ButtonDefaults.shapes(), enabled = now == null) { Text(t("Speed", "速度を測る")) } } } }
    } }
private fun time(f: () -> Unit): String { val n = System.nanoTime(); f(); return "${(System.nanoTime() - n) / 1000000} ms" }
/** Megabits a second, over at most ten seconds. */
private fun load(up: Boolean): String { val u = URL(if (up) "https://speed.cloudflare.com/__up" else "https://speed.cloudflare.com/__down?bytes=25000000").openConnection() as HttpURLConnection; u.connectTimeout = 6000; u.readTimeout = 10000; val b = ByteArray(1 shl 16); var n = 0L
    try { val t0: Long; if (up) { u.requestMethod = "POST"; u.doOutput = true; u.setFixedLengthStreamingMode(5000000); val o = u.outputStream; t0 = System.nanoTime(); while (n < 5000000) { val k = minOf(b.size.toLong(), 5000000 - n).toInt(); o.write(b, 0, k); n += k }; o.close(); if (u.responseCode != 200) throw java.io.IOException("HTTP ${u.responseCode}") } else { if (u.responseCode != 200) throw java.io.IOException("HTTP ${u.responseCode}"); val i = u.inputStream; t0 = System.nanoTime(); while (true) { val k = i.read(b); if (k < 0 || System.nanoTime() - t0 > 10_000_000_000) break; n += k } }
        return "${"%.0f".format(n * 8e3 / (System.nanoTime() - t0))} Mbps" } finally { u.disconnect() } }
