package moe.n4tsu.ash.ui

import android.Manifest
import android.net.Uri
import androidx.activity.compose.BackHandler
import androidx.activity.compose.rememberLauncherForActivityResult
import androidx.activity.result.contract.ActivityResultContracts
import androidx.compose.animation.*
import androidx.compose.foundation.layout.*
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.verticalScroll
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.*
import androidx.compose.runtime.*
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.ui.*
import androidx.compose.ui.graphics.drawscope.Stroke
import androidx.compose.ui.platform.*
import androidx.compose.ui.text.style.*
import androidx.compose.ui.unit.*
import moe.n4tsu.ash.*
import moe.n4tsu.ash.R
import moe.n4tsu.ash.Job
import droidmony.*
import kotlinx.coroutines.*

/** A new container, on pages of its own, one question on each: where its system comes from, which one, what it is called, and at last whether all is right. `from`: a container to copy. */
@Composable fun CreatePage(from: Device?, back: () -> Unit, made: (Job) -> Unit) {
    val l = LocalLive.current; val c = LocalContext.current; val home = androidx.activity.compose.LocalActivity.current as? Home; val scope = rememberCoroutineScope()
    var way by rememberSaveable { mutableStateOf(if (from != null) "share" else "net") }; var offer by rememberSaveable { mutableStateOf(Firmware.offers.first().id) }; var url by rememberSaveable { mutableStateOf("") }; var name by rememberSaveable { mutableStateOf("") }
    var src by rememberSaveable { mutableStateOf(from?.id ?: l.devices.firstOrNull()?.id ?: "") }; var data by rememberSaveable { mutableStateOf(from != null) }
    var file by remember { mutableStateOf<Firm?>(null) }; var wrong by remember { mutableStateOf<String?>(null) }; var reading by remember { mutableStateOf(false) }; var mobile by remember { mutableStateOf(false) }
    val choose = rememberLauncherForActivityResult(ActivityResultContracts.OpenDocument()) { u: Uri? -> if (u != null) { reading = true; wrong = null; file = null; scope.launch { try { file = withContext(Dispatchers.IO) { val f = Firm(Installer.name(c, u), uri = u); Firm(f.name, uri = u, pack = Firmware.look(f.source(c, { false }) { })) } } catch (e: Exception) { wrong = e.message ?: "$e" }; reading = false } } }
    val net = Firmware.offers.firstOrNull { it.id == offer }; val source = l.device(src)
    // what the choice comes to: the kind, a name to offer, the room it takes while it is made and afterwards; null: something is still missing
    val pc = when (way) { "net" -> net?.kind == "pc"; "file" -> file?.pack?.offer?.kind == "pc"; else -> source?.pc == true }
    val hint = when (way) { "net" -> net?.name ?: "HarmonyOS"; "file" -> file?.pack?.let { it.offer?.name ?: it.model.substringBefore(';') }?.ifEmpty { null } ?: "HarmonyOS"; else -> if (data) l.t("Copy of ${source?.name}", "${source?.name}のコピー") else source?.conf?.get(Fleet.MODEL)?.ifEmpty { null } ?: "HarmonyOS" }.let { h -> var n = h; var i = 2; while (l.devices.any { it.name == n }) n = "$h ${i++}"; n }
    val size by produceState(0L, way, src, data) { value = if (way == "share" && data) withContext(Dispatchers.IO) { Installer.size(c, java.io.File(Store.root(c, src), "data")) } else 0L }
    val room = if (way == "share") (size + (400L shl 20)) to (size + (100L shl 20)) else if (way == "net" && net == null) Firmware.room("pc") else if (way == "file" && file == null) null else Firmware.room(if (pc) "pc" else "phone")
    val enough = room == null || l.free == 0L || l.free > room.first; val ready = enough && when (way) { "net" -> net != null || NetSource.good(url); "file" -> file != null; else -> source != null && !(data && l.on(src)) }
    fun go() { val n = name.trim().ifEmpty { hint }; if (way != "share") home?.ask(Manifest.permission.POST_NOTIFICATIONS); made(when (way) { "net" -> Installer.install(c, Firm(n, url = net?.url ?: url), n, net?.kind ?: "phone", l.ja); "file" -> Installer.install(c, file!!, n, file!!.pack?.offer?.kind ?: "phone", l.ja); else -> Installer.create(c, source!!, n, data, l.ja) }) }
    if (mobile) Sure(t("Download over mobile data?", "モバイル通信でダウンロードしますか？"), t("About ${Meter.size(net?.size ?: 0)} will be used. Wi-Fi is the better way.", "約${net?.let { Meter.size(it.size) } ?: "7〜12 GB"}を通信します。Wi-Fiの利用をおすすめします。"), t("Download", "ダウンロード"), close = { mobile = false }) { go() }

    // one question at a time
    val steps = if (way == "share") listOf("way", "source", "contents", "name", "check") else listOf("way", way, "name", "check"); var step by rememberSaveable { mutableIntStateOf(if (from != null) 2 else 0) }; val at = steps[step.coerceIn(steps.indices)]
    val before = { if (step > 0) step-- else back() }; BackHandler(step > 0) { step-- }; val keyboard = LocalSoftwareKeyboardController.current
    val next = when (at) { "net" -> net != null || NetSource.good(url); "file" -> file != null; "source" -> source != null; "contents" -> !(data && l.on(src)); "check" -> ready; else -> true }
    fun forward() { keyboard?.hide(); if (at != "check") step++ else { val m = c.getSystemService(android.net.ConnectivityManager::class.java); if (way == "net" && m.isActiveNetworkMetered) mobile = true else go() } }
    val m = MaterialTheme.motionScheme; val slide = m.defaultSpatialSpec<IntOffset>(); val fade = m.defaultEffectsSpec<Float>(); val part by androidx.compose.animation.core.animateFloatAsState((step + 1f) / steps.size, WavyProgressIndicatorDefaults.ProgressAnimationSpec, label = "step")
    Column(Modifier.fillMaxSize().systemBarsPadding().imePadding(), horizontalAlignment = Alignment.CenterHorizontally) {
        Row(Modifier.fillMaxWidth().padding(12.dp, 8.dp), verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(16.dp)) { FilledTonalIconButton({ back() }, shapes = IconButtonDefaults.shapes()) { Sign(R.drawable.ic_close, t("Close", "閉じる")) }; LinearWavyProgressIndicator({ part }, Modifier.weight(1f)); Text("${step + 1} / ${steps.size}", Modifier.padding(end = 8.dp), style = MaterialTheme.typography.labelLargeEmphasized) }
        AnimatedContent(step to at, Modifier.weight(1f).fillMaxWidth(), transitionSpec = { val d = if (targetState.first >= initialState.first) 1 else -1; (slideInHorizontally(slide) { d * it / 3 } + fadeIn(fade)) togetherWith (slideOutHorizontally(slide) { -d * it / 3 } + fadeOut(fade)) }, contentKey = { it }, label = "step") { (_, w) ->
            @Composable fun ask(icon: Int, title: String, below: String, content: @Composable ColumnScope.() -> Unit) = Box(Modifier.fillMaxSize().verticalScroll(rememberScrollState()), Alignment.TopCenter) { Column(Modifier.widthIn(max = 560.dp).fillMaxWidth().padding(horizontal = 20.dp).padding(top = 16.dp, bottom = 24.dp), Arrangement.spacedBy(16.dp)) {
                Row(verticalAlignment = Alignment.CenterVertically) { Art(icon, 64.dp); Spacer(Modifier.width(16.dp)); Column(Modifier.weight(1f), Arrangement.spacedBy(2.dp)) { Text(title, style = MaterialTheme.typography.headlineSmallEmphasized); Text(below, style = MaterialTheme.typography.bodyMedium, color = MaterialTheme.colorScheme.onSurfaceVariant) } }; Spacer(Modifier.height(4.dp)); content() } }
            when (w) {
                "way" -> ask(R.drawable.ic_layers, t("Where does the system come from?", "入手方法を選ぶ"), t("A container is one HarmonyOS of its own.", "コンテナ1つが、独立した1台になります。")) { Group {
                    pick(R.drawable.ic_download, l.t("Download from HUAWEI", "HUAWEIからダウンロード"), l.t("The official package, from HUAWEI's server", "公式サーバーから直接取得します"), way == "net") { way = "net" }
                    pick(R.drawable.ic_upload_file, l.t("My own firmware", "自分のファームウェア"), l.t("A zip on this phone", "スマホに保存したzipを使います"), way == "file") { way = "file" }
                    if (l.devices.isNotEmpty()) pick(R.drawable.ic_content_copy, l.t("From a container", "今あるコンテナ"), l.t("Shares its system, or copies all of it", "システムの共有、または複製"), way == "share") { way = "share" } } }
                "net" -> ask(R.drawable.ic_download, t("Which HarmonyOS?", "機種を選ぶ"), t("A phone's fits this screen; a computer's has a desktop with windows.", "Puraは縦画面、MateBookは横画面です。")) {
                    Row(Modifier.height(IntrinsicSize.Max), Arrangement.spacedBy(12.dp)) { for (o in Firmware.offers) OfferCard(o, o.id == offer, Modifier.weight(1f).fillMaxHeight()) { offer = o.id } }
                    Group { pick(R.drawable.ic_lan, l.t("Another address", "別のURLを使う"), l.t("A full package on a HUAWEI server", "HUAWEIサーバーの完全版パッケージ"), net == null) { offer = "" } }
                    if (net == null) { val bad = url.isNotEmpty() && !NetSource.good(url); OutlinedTextField(url, { url = it.trim() }, Modifier.fillMaxWidth(), label = { Text("URL") }, placeholder = { Text("https://…/update_full_base.zip") }, isError = bad, supportingText = if (bad) { { Text(t("Only addresses of HUAWEI's servers (dbankcdn.com, hicloud.com, huawei.com)", "HUAWEIのサーバー（dbankcdn.com・hicloud.com・huawei.com）のURLだけ使えます")) } } else null, shape = MaterialTheme.shapes.large, maxLines = 4) } }
                "file" -> ask(R.drawable.ic_upload_file, t("Choose the zip", "zipを選ぶ"), t("The full package (update_full_base.zip). It stays as it is.", "完全版のパッケージ（update_full_base.zip）")) { val f = file
                    Card({ if (!reading) choose.launch(arrayOf("application/zip", "application/x-zip-compressed", "application/octet-stream")) }, Modifier.fillMaxWidth(), shape = RoundedCornerShape(36.dp), colors = if (f != null) CardDefaults.cardColors(MaterialTheme.colorScheme.primaryContainer, MaterialTheme.colorScheme.onPrimaryContainer) else CardDefaults.cardColors(MaterialTheme.colorScheme.surfaceBright)) { Box(Modifier.padding(24.dp)) { Head(if (reading) t("Reading…", "確認中…") else if (f != null) hint0(f.pack!!) else t("Tap to choose", "タップして選ぶ"), if (f != null) "${f.pack!!.offer?.version ?: f.pack.version} · ${Meter.size(f.pack.packed)}\n${f.name}" else "", { if (reading) Busy(64.dp) else if (f != null) Face(pc, true) else Art(R.drawable.ic_folder, 64.dp) }) } }
                    wrong?.let { Notice(R.drawable.ic_error, it, true) } }
                "source" -> ask(R.drawable.ic_layers, t("Which container?", "元のコンテナを選ぶ"), t("The new one uses its system files.", "選んだコンテナのシステムを使います。")) { Group { for (d in l.devices) { pick(if (d.pc) R.drawable.ic_laptop_mac else R.drawable.ic_phone_android, d.name, ("HarmonyOS " + d.conf[Fleet.VERSION]).trim(), d.id == src) { src = d.id } } } }
                "contents" -> ask(R.drawable.ic_content_copy, t("What shall be in it?", "中身を選ぶ"), t("From “${source?.name}”", "「${source?.name}」を元に作ります。")) { Group { pick(R.drawable.ic_add, l.t("Empty", "まっさら"), l.t("Starts with the setup guide", "初期設定から始めます"), !data) { data = false }; pick(R.drawable.ic_content_copy, l.t("With apps and data", "アプリとデータも複製"), l.t("As it is now, with its keys", "今の状態を鍵ごとコピーします"), data) { data = true } }
                    if (data && l.on(src)) Notice(R.drawable.ic_warning, t("Switch “${source?.name}” off first.", "先に「${source?.name}」を終了してください。"), true) }
                "name" -> ask(if (pc) R.drawable.ic_laptop_mac else R.drawable.ic_phone_android, t("What is it called?", "名前を付ける"), t("Can be changed at any time.", "あとからいつでも変えられます。")) { OutlinedTextField(name, { name = it.take(40) }, Modifier.fillMaxWidth(), placeholder = { Text(hint, style = MaterialTheme.typography.titleLarge) }, textStyle = MaterialTheme.typography.titleLarge, singleLine = true, shape = MaterialTheme.shapes.large, keyboardOptions = androidx.compose.foundation.text.KeyboardOptions(imeAction = androidx.compose.ui.text.input.ImeAction.Next), keyboardActions = androidx.compose.foundation.text.KeyboardActions { forward() }) }
                else -> ask(R.drawable.ic_check_circle, t("Create it like this?", "内容を確認"), if (way == "net") t("The download goes on with the screen off.", "ダウンロードは画面を消しても続きます。") else t("A moment, and it is there.", "進み具合は次の画面に出ます。")) {
                    Group { info(R.drawable.ic_sell, l.t("Name", "名前"), name.trim().ifEmpty { hint }); info(R.drawable.ic_layers, l.t("System", "システム"), when (way) { "net" -> net?.let { "${it.name}\n${it.version}" } ?: l.t("From an address", "指定したURL"); "file" -> file?.pack?.let { hint0(it) + "\n" + (it.offer?.version ?: it.version) } ?: ""; else -> source?.name ?: "" }); if (way == "net") info(R.drawable.ic_download, l.t("Download", "ダウンロード"), net?.let { Meter.size(it.size) } ?: "—"); if (way == "share") info(R.drawable.ic_content_copy, l.t("Contents", "中身"), if (data) l.t("With apps and data", "アプリとデータも複製") else l.t("Empty", "まっさら")) }
                    if (room != null) Room(room, l.free, enough) }
            } }
        val h = ButtonDefaults.MediumContainerHeight; Row(Modifier.widthIn(max = 560.dp).fillMaxWidth().padding(20.dp, 12.dp), Arrangement.spacedBy(8.dp)) {
            if (step > 0) FilledTonalButton({ before() }, shapes = ButtonDefaults.shapesFor(h), modifier = Modifier.heightIn(h), contentPadding = ButtonDefaults.contentPaddingFor(h)) { Text(t("Back", "戻る"), style = MaterialTheme.typography.titleMedium) }
            Button({ forward() }, shapes = ButtonDefaults.shapesFor(h), modifier = Modifier.weight(1f).heightIn(h), enabled = next) { if (at == "check" && enough) { Sign(if (way == "net") R.drawable.ic_download else R.drawable.ic_add); Spacer(Modifier.width(10.dp)) }; Text(if (at != "check") t("Next", "次へ") else if (!enough) t("Not enough space", "空き容量が足りません") else t("Create", "作成"), style = MaterialTheme.typography.titleMediumEmphasized) } }
    }
}
private fun hint0(p: Pack) = p.offer?.name ?: p.model.substringBefore(';').ifEmpty { "HarmonyOS" }
@Composable fun Notice(icon: Int, text: String, bad: Boolean = false) = Surface(Modifier.fillMaxWidth(), MaterialTheme.shapes.large, if (bad) MaterialTheme.colorScheme.errorContainer else MaterialTheme.colorScheme.secondaryContainer) { Row(Modifier.padding(16.dp, 12.dp), Arrangement.spacedBy(12.dp), Alignment.CenterVertically) { Sign(icon); Text(text, style = MaterialTheme.typography.bodyMedium) } }

@Composable private fun OfferCard(o: Offer, on: Boolean, modifier: Modifier, pick: () -> Unit) { val m = MaterialTheme.motionScheme; val s = MaterialTheme.colorScheme
    val back by animateColorAsState(if (on) s.primaryContainer else s.surfaceBright, m.defaultEffectsSpec(), label = "offer"); val round by androidx.compose.animation.core.animateDpAsState(if (on) 40.dp else 24.dp, m.fastSpatialSpec(), label = "offer")
    Card(pick, modifier, shape = RoundedCornerShape(round.coerceAtLeast(0.dp)), colors = CardDefaults.cardColors(back, if (on) s.onPrimaryContainer else s.onSurface)) { Column(Modifier.padding(20.dp), Arrangement.spacedBy(16.dp)) {
        Row(Modifier.fillMaxWidth(), Arrangement.SpaceBetween) { Face(o.kind == "pc", on, 64.dp); RadioButton(on, null) }
        Column(verticalArrangement = Arrangement.spacedBy(2.dp)) { Text(o.name, style = MaterialTheme.typography.titleLargeEmphasized); Text(o.version, style = MaterialTheme.typography.bodyMedium); Text(Meter.size(o.size), style = MaterialTheme.typography.bodyMedium) } } } }

/** Free space, and what of it goes. */
@Composable private fun Room(room: Pair<Long, Long>, free: Long, enough: Boolean) = Surface(Modifier.fillMaxWidth(), RoundedCornerShape(28.dp), if (enough) MaterialTheme.colorScheme.surfaceBright else MaterialTheme.colorScheme.errorContainer) { Column(Modifier.padding(20.dp), Arrangement.spacedBy(12.dp)) {
    Row(verticalAlignment = Alignment.CenterVertically) { Sign(R.drawable.ic_storage); Spacer(Modifier.width(12.dp)); Text(if (enough) t("Space", "容量") else t("Not enough space", "空き容量が足りません"), Modifier.weight(1f), style = MaterialTheme.typography.titleMediumEmphasized); Text(t("${Meter.size(free)} free", "空き ${Meter.size(free)}"), style = MaterialTheme.typography.bodyMedium) }
    LinearProgressIndicator({ if (free <= 0) 0f else (room.first.toFloat() / free).coerceIn(0f, 1f) }, Modifier.fillMaxWidth().height(8.dp), if (enough) MaterialTheme.colorScheme.primary else MaterialTheme.colorScheme.error)
    Text(t("${Meter.size(room.first)} while it is made, about ${Meter.size(room.second)} afterwards", "作成中に ${Meter.size(room.first)}、完成後は約 ${Meter.size(room.second)} を使います"), style = MaterialTheme.typography.bodyMedium) } }

/** A container on its way: how far, how fast, which step. */
@Composable fun JobPage(j: Job, back: () -> Unit, open: (String) -> Unit) { val l = LocalLive.current; val power = rememberPower(); var stop by remember { mutableStateOf(false) }; val s = MaterialTheme.colorScheme; val bad = j.error != null; val h = ButtonDefaults.MediumContainerHeight; val scope = rememberCoroutineScope()
    if (stop) Sure(t("Stop?", "作成を中止しますか？"), t("What has been made so far is deleted.", "ここまでの内容は削除されます。"), t("Stop", "中止する"), true, { stop = false }) { j.stop = true }
    LaunchedEffect(j.done) { if (j.done) l.look() }
    Page(j.title, back, if (j.big) t("Creating the container", "コンテナの作成") else null) { p -> Column(p) {
        val fore = if (bad) s.onErrorContainer else s.onPrimaryContainer
        Surface(Modifier.fillMaxWidth(), RoundedCornerShape(36.dp), if (bad) s.errorContainer else s.primaryContainer) { Column(Modifier.padding(24.dp).fillMaxWidth(), Arrangement.spacedBy(20.dp)) {
            if (j.running) Row(verticalAlignment = Alignment.CenterVertically) { Ring(j.whole, 112.dp); Spacer(Modifier.width(24.dp)); Column(Modifier.weight(1f), Arrangement.spacedBy(4.dp)) { Text(if (j.waiting) t("Waiting for the network", "通信の回復を待っています") else jobLeft(j) ?: jobLine(j), style = MaterialTheme.typography.headlineSmallEmphasized); if (j.speed > 0) Text("${Meter.size(j.speed)}/s", style = MaterialTheme.typography.bodyLarge) } }
            else Head(if (j.done) t("Ready", "作成しました") else if (j.error == "stopped") t("Stopped", "中止しました") else t("Could not be created", "作成できませんでした"), if (j.error == "stopped") "" else j.error ?: t("Can be started now", "すぐに起動できます"), { if (bad) Sign(R.drawable.ic_error, modifier = Modifier.size(48.dp)) else Face(j.pc, true) })
            if (j.running) StepList(j.steps, j.step) { if (it == j.step) j.detail.ifEmpty { null } else null }
            Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) { val d = j.device?.let { l.device(it) }
                if (j.running) FilledTonalButton({ stop = true }, modifier = Modifier.weight(1f).heightIn(h), enabled = !j.stop, shapes = ButtonDefaults.shapesFor(h)) { Sign(R.drawable.ic_close); Spacer(Modifier.width(8.dp)); Text(if (j.stop) t("Stopping…", "中止しています…") else t("Stop", "中止")) }
                else if (j.done && d != null) { Button({ power.start(d.id) }, modifier = Modifier.weight(1f).heightIn(h), shapes = ButtonDefaults.shapesFor(h)) { Sign(R.drawable.ic_play_arrow); Spacer(Modifier.width(8.dp)); Text(t("Start", "起動")) }; FilledTonalButton({ open("device/${d.id}") }, modifier = Modifier.heightIn(h), shapes = ButtonDefaults.shapesFor(h)) { Text(t("Open", "詳細")) } }
                else { j.again?.takeIf { bad }?.let { a -> Button({ Installer.jobs.remove(j); val n = a(); open("job/${n.number}") }, modifier = Modifier.weight(1f).heightIn(h), shapes = ButtonDefaults.shapesFor(h)) { Sign(R.drawable.ic_refresh); Spacer(Modifier.width(8.dp)); Text(t("Try again", "もう一度")) } }; FilledTonalButton({ Installer.jobs.remove(j); back() }, modifier = Modifier.heightIn(h), shapes = ButtonDefaults.shapesFor(h)) { Text(t("Close", "閉じる")) } } }
        } }
        if (j.running && j.big) Notice(R.drawable.ic_info, t("Goes on with the screen off or in another app. A notification shows how far it is.", "画面を消したり、ほかのアプリを使ったりしていても続きます。進み具合は通知でも見られます。"))
        if (j.log.isNotEmpty()) Group(t("Log", "ログ")) { for (x in j.log.takeLast(20)) info(null, x, "") }
    } } }
