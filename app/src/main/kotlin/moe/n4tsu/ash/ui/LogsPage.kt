package moe.n4tsu.ash.ui

import android.content.*
import androidx.activity.compose.rememberLauncherForActivityResult
import androidx.activity.result.contract.ActivityResultContracts
import androidx.compose.foundation.*
import androidx.compose.foundation.layout.*
import androidx.compose.foundation.lazy.*
import androidx.compose.foundation.text.selection.SelectionContainer
import androidx.compose.material3.*
import androidx.compose.runtime.*
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.ui.*
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.text.*
import androidx.compose.ui.text.font.*
import androidx.compose.ui.unit.*
import moe.n4tsu.ash.*
import moe.n4tsu.ash.R
import droidmony.*
import droidmony.State
import kotlinx.coroutines.*
import java.io.*

private const val MOST = 5000
private class Source(val key: String, val en: String, val ja: String, val file: ((File) -> File)? = null)
private val sources = listOf(Source("hilog", "HarmonyOS", "HarmonyOS"), Source("kmsg", "Kernel", "カーネル", { File(it, "run/kmsg") }), Source("init", "init", "init", { File(it, "run/init.log") }), Source("runtime", "Runtime", "ランタイム", { File(it, "run/rt.log") }), Source("app", "Droidmony", "Droidmony"), Source("crash", "Crashes", "クラッシュ"))

@Composable fun LogsPage(d: Device, back: () -> Unit) { val l = LocalLive.current; val c = LocalContext.current; val scope = rememberCoroutineScope(); val base = remember(d.id) { Store.folder(c, d.id) }
    var key by rememberSaveable { mutableStateOf("hilog") }; var least by rememberSaveable { mutableStateOf(Level.DEBUG) }; var find by rememberSaveable { mutableStateOf("") }; var paused by remember { mutableStateOf(false) }; var menu by remember { mutableStateOf(false) }; var sure by remember { mutableStateOf(false) }
    val lines = remember(key) { mutableStateListOf<LogLine>() }; val src = sources.first { it.key == key }; val list = rememberLazyListState(); val up = l.answers(d.id); val hold by rememberUpdatedState(paused); var crash by remember { mutableStateOf<File?>(null) }; val crashes = remember { mutableStateListOf<File>() }; var round by remember { mutableIntStateOf(0) }
    LaunchedEffect(key, up, round) { if (key == "crash") { crashes.clear(); crashes.addAll(withContext(Dispatchers.IO) { File(base, "root/data/log/faultlog/faultlogger").listFiles()?.sortedByDescending { it.lastModified() }?.take(200) ?: emptyList() }); return@LaunchedEffect }
        // lines are gathered by a thread and handed over a few times a second: hilog can write thousands
        val got = java.util.concurrent.ConcurrentLinkedQueue<LogLine>(); val stop = java.util.concurrent.atomic.AtomicBoolean(); var p: java.lang.Process? = null
        val t = Thread({ try { val f = src.file?.invoke(base)
            if (f != null) follow(f, stop) { got += LogLine.parse(it) } else { if (key == "hilog" && !up) return@Thread; val q = if (key == "hilog") Store.process(c, d.id, "hilog -T 0 2>/dev/null || hilog") else ProcessBuilder("/system/bin/logcat", "-v", "threadtime", "-T", "2000").redirectErrorStream(true).start(); p = q; q.inputStream.bufferedReader().useLines { s -> for (x in s) { if (stop.get()) break; if (x.isNotEmpty()) got += LogLine.parse(x); if (got.size > MOST) got.poll() } } } } catch (e: IOException) { } }, "log").apply { isDaemon = true; start() }
        try { while (true) { if (!hold) { val n = ArrayList<LogLine>(); while (true) n += got.poll() ?: break; if (n.isNotEmpty()) { lines.addAll(n); if (lines.size > MOST) lines.removeRange(0, lines.size - MOST) } }; delay(250) } } finally { stop.set(true); p?.destroy(); t.interrupt() } }
    val shown = remember { derivedStateOf { if (least == Level.DEBUG && find.isBlank()) lines.toList() else lines.filter { it.matches(least, find) } } }.value
    var end by remember(key) { mutableStateOf(true) }; LaunchedEffect(list.isScrollInProgress) { if (!list.isScrollInProgress) end = !list.canScrollForward }; LaunchedEffect(shown.size, shown.lastOrNull()) { if (end && shown.isNotEmpty()) list.scrollToItem(shown.size - 1) }
    val text = { shown.joinToString("\n") { it.text } }
    val save = rememberLauncherForActivityResult(ActivityResultContracts.CreateDocument("text/plain")) { u -> if (u != null) { val x = crash?.let { Store.read(it) } ?: text(); scope.launch(Dispatchers.IO) { try { c.contentResolver.openOutputStream(u, "wt")?.use { it.write(x.toByteArray()) } } catch (e: IOException) { } } } }
    if (sure) Sure(l.t("Clear the log “${src.en}”?", "「${src.ja}」のログを消去しますか？"), t("This cannot be undone.", "元に戻せません。"), t("Clear", "消去"), true, { sure = false }) { scope.launch { withContext(Dispatchers.IO) { when (key) { "hilog" -> if (up) Store.shell(c, d.id, "hilog -r"); "app" -> try { ProcessBuilder("/system/bin/logcat", "-c").start().waitFor() } catch (e: IOException) { }; "crash" -> crashes.forEach { it.delete() }; else -> try { FileOutputStream(src.file!!(base)).close() } catch (e: IOException) { } } }; lines.clear(); round++ } }
    crash?.let { f -> val body by produceState("", f) { value = withContext(Dispatchers.IO) { try { f.inputStream().use { String(it.readNBytes(400000)) } } catch (e: IOException) { "$e" } } }
        ModalBottomSheet({ crash = null }, sheetState = rememberModalBottomSheetState(true)) { Column(Modifier.padding(horizontal = 16.dp)) { Row(verticalAlignment = Alignment.CenterVertically) { Text(f.name, Modifier.weight(1f), style = MaterialTheme.typography.titleMediumEmphasized); IconButton({ copy(c, body) }, shapes = IconButtonDefaults.shapes()) { Sign(R.drawable.ic_content_copy, t("Copy", "コピー")) }; IconButton({ save.launch(f.name) }, shapes = IconButtonDefaults.shapes()) { Sign(R.drawable.ic_save, t("Save", "保存")) } }
            SelectionContainer { LazyColumn(Modifier.fillMaxWidth()) { items(body.lines()) { Text(it, style = mono) } } } } } }
    Page(t("Logs", "ログ"), back, d.name, actions = {
        if (key != "crash") FilledTonalIconToggleButton(paused, { paused = it }, shapes = IconButtonDefaults.toggleableShapes()) { Sign(if (paused) R.drawable.ic_play_arrow else R.drawable.ic_pause, if (paused) t("Go on", "再開") else t("Pause", "一時停止")) }
        IconButton({ menu = true }, shapes = IconButtonDefaults.shapes()) { Sign(R.drawable.ic_more_vert, t("More", "その他")) }
        DropdownMenu(menu, { menu = false }, shape = MaterialTheme.shapes.large) { if (key != "crash") { DropdownMenuItem({ Text(t("Copy", "コピー")) }, { menu = false; copy(c, text().takeLast(200000)) }, leadingIcon = { Sign(R.drawable.ic_content_copy) }); DropdownMenuItem({ Text(t("Save as a file", "ファイルに保存")) }, { menu = false; crash = null; save.launch("${d.id}-$key.log") }, leadingIcon = { Sign(R.drawable.ic_save) }) }; DropdownMenuItem({ Text(t("Clear", "消去")) }, { menu = false; sure = true }, leadingIcon = { Sign(R.drawable.ic_delete) }) }
    }) { p -> Column(Modifier.fillMaxSize().padding(top = p.calculateTopPadding()).imePadding()) {
        Row(Modifier.horizontalScroll(rememberScrollState()).padding(horizontal = 16.dp), Arrangement.spacedBy(8.dp)) { for (s in sources) FilterChip(s.key == key, { key = s.key }, { Text(l.t(s.en, s.ja)) }) }
        if (key != "crash") { OutlinedTextField(find, { find = it }, Modifier.fillMaxWidth().padding(horizontal = 16.dp), placeholder = { Text(t("Filter", "絞り込み")) }, leadingIcon = { Sign(R.drawable.ic_filter_list) }, trailingIcon = if (find.isEmpty()) null else { { IconButton({ find = "" }) { Sign(R.drawable.ic_close, t("Empty", "消す")) } } }, singleLine = true, shape = MaterialTheme.shapes.extraLarge)
            Row(Modifier.horizontalScroll(rememberScrollState()).padding(16.dp, 8.dp)) { Choice(listOf(Level.DEBUG to t("All", "すべて"), Level.INFO to t("Info", "情報"), Level.WARN to t("Warnings", "警告"), Level.ERROR to t("Errors", "エラー")), least) { least = it } } }
        Surface(Modifier.weight(1f).fillMaxWidth(), MaterialTheme.shapes.extraLarge.copy(bottomStart = androidx.compose.foundation.shape.CornerSize(0), bottomEnd = androidx.compose.foundation.shape.CornerSize(0)), MaterialTheme.colorScheme.surfaceContainerLowest) { val pad = PaddingValues(12.dp, 12.dp, 12.dp, p.calculateBottomPadding() + 12.dp)
            if (key == "crash") { if (crashes.isEmpty()) Nothing(R.drawable.ic_bug_report, t("No crash reports", "クラッシュの記録はありません"), "") else LazyColumn(contentPadding = pad) { items(crashes, { it.name }) { f -> ListItem({ crash = f }, supportingContent = { Text(java.text.DateFormat.getDateTimeInstance().format(f.lastModified()) + " · " + Meter.size(f.length())) }, leadingContent = { Sign(R.drawable.ic_bug_report) }, colors = ListItemDefaults.colors(containerColor = androidx.compose.ui.graphics.Color.Transparent)) { Text(f.name) } } } }
            else if (shown.isEmpty()) Nothing(R.drawable.ic_description, if (key == "hilog" && !up) t("HarmonyOS is not running", "HarmonyOSが動いていません") else t("The log is empty", "ログはまだありません"), if (key == "hilog" && !up) t("The other logs keep the last start.", "ほかのログには前回の起動分が残っています。") else "")
            else SelectionContainer { LazyColumn(state = list, contentPadding = pad) { items(shown.size) { Line(shown[it]) } } } }
    } } }

private val mono = TextStyle(fontFamily = FontFamily.Monospace, fontSize = 11.sp, lineHeight = 15.sp)
@Composable private fun Line(x: LogLine) { val s = MaterialTheme.colorScheme; val k = when (x.level) { Level.ERROR, Level.FATAL -> s.error; Level.WARN -> s.primary; Level.INFO -> s.onSurface; Level.DEBUG -> s.onSurfaceVariant }
    Text(buildAnnotatedString { if (x.time.isNotEmpty()) withStyle(SpanStyle(s.outline)) { append(x.time); append(' ') }; if (x.tag.isNotEmpty()) withStyle(SpanStyle(s.primary, fontWeight = FontWeight.Medium)) { append(x.tag); append(' ') }; append(x.body) }, color = k, style = mono) }
fun copy(c: Context, s: String) = c.getSystemService(ClipboardManager::class.java).setPrimaryClip(ClipData.newPlainText("Droidmony", s))

/** The end of a file, and what is added to it; from the start again when it was emptied. */
private fun follow(f: File, stop: java.util.concurrent.atomic.AtomicBoolean, line: (String) -> Unit) { var at = maxOf(0L, f.length() - 400000); val rest = ByteArrayOutputStream(); val b = ByteArray(65536)
    while (!stop.get()) { val n = f.length(); if (n < at) { at = 0; rest.reset() }; if (n > at) RandomAccessFile(f, "r").use { r -> r.seek(at); while (!stop.get()) { val k = r.read(b); if (k <= 0) break; at += k; var from = 0; for (i in 0 until k) if (b[i] == 10.toByte()) { rest.write(b, from, i - from); val s = rest.toString("UTF-8").trimEnd(); rest.reset(); from = i + 1; if (s.isNotEmpty()) line(s) }; rest.write(b, from, k - from) } }; try { Thread.sleep(500) } catch (e: InterruptedException) { return } } }
