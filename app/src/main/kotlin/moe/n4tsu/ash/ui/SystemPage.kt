package moe.n4tsu.ash.ui

import android.Manifest
import androidx.compose.foundation.layout.*
import androidx.compose.material3.*
import androidx.compose.runtime.*
import androidx.compose.ui.*
import androidx.compose.ui.platform.*
import androidx.compose.ui.unit.dp
import moe.n4tsu.ash.*
import moe.n4tsu.ash.R
import droidmony.*
import droidmony.State
import kotlinx.coroutines.*
import java.io.File

@Composable fun SystemPage(d: Device, back: () -> Unit, open: (String) -> Unit) { val l = LocalLive.current; val c = LocalContext.current; val home = androidx.activity.compose.LocalActivity.current as? Home; val power = rememberPower(); val base = remember(d.id) { Store.folder(c, d.id) }; val set = { k: String, v: String -> l.set(d.id, k, v) }; val s = d.conf; fun yes(k: String) = { v: Boolean -> set(k, if (v) "1" else "0") }
    val original = remember(d.id, s["device.model"]) { Store.firmware(base, s) }; val dev = File(base, "root/.fake/proc/dsmm/developer"); var developer by remember(d.id) { mutableStateOf("=true" in Store.read(dev)) }; var ask by remember { mutableStateOf<String?>(null) }; var zones by remember { mutableStateOf(false) }
    if (ask == "serial") Sure(t("New serial number?", "シリアル番号を作り直しますか？"), t("HarmonyOS makes its device number from it. Apps may take this for another device, and a signed-in HUAWEI ID may ask again.", "HarmonyOSはここから端末IDを作ります。アプリからは別の機種に見え、HUAWEI IDの再確認が必要になることがあります。"), t("Make a new one", "作り直す"), true, { ask = null }) { set(Identity.SERIAL, Identity.serial()) }
    if (zones) Zones(s[Settings.ZONE], { zones = false }) { zones = false; set(Settings.ZONE, it) }
    Page(t("System", "システム編集"), back, d.name) { p -> Column(p) {
        if (l.on(d.id)) Surface(Modifier.fillMaxWidth(), MaterialTheme.shapes.large, MaterialTheme.colorScheme.secondaryContainer) { Row(Modifier.padding(16.dp, 12.dp), Arrangement.spacedBy(12.dp)) { Sign(R.drawable.ic_info); Text(t("HarmonyOS is running. Identity, display and parameters count from the next start.", "HarmonyOSの動作中です。機種情報・画面・パラメーターは次回の起動から反映されます。"), style = MaterialTheme.typography.bodyMedium) } }
        Group(t("Identity", "機種情報"), t("Empty: as in the firmware.", "空にするとファームウェアの値に戻ります。")) {
            for (f in Identity.fields) if (f.key != Identity.SERIAL) edit(when (f.key) { "device.name" -> R.drawable.ic_sell; "device.model" -> R.drawable.ic_phone_android; "device.hardware" -> R.drawable.ic_memory; else -> R.drawable.ic_badge }, l.t(f.en, f.ja), s[f.key], Identity.original(original, f.key), check = { if (Identity.wrong(f.key, it.trim())) l.t("Not possible here", "使えない文字があるか、長すぎます") else null }) { set(f.key, it) }
            val f = Identity.field(Identity.SERIAL)!!; edit(R.drawable.ic_key, l.t(f.en, f.ja), s[f.key], "", check = { if (it.isBlank() || Identity.wrong(f.key, it.trim())) l.t("6 to 32 capitals and digits", "英大文字と数字で6〜32文字") else null }) { set(f.key, it) }
            tap(R.drawable.ic_refresh, t("Make a new serial number", "シリアル番号を作り直す")) { ask = "serial" } }
        Group(t("Display", "画面")) {
            if (d.pc) { choice(R.drawable.ic_laptop_mac, t("Size of the desktop", "デスクトップの広さ"), listOf("480" to l.t("Large text", "文字を大きく"), "600" to l.t("Usual", "標準"), "720" to l.t("Wide", "広く"), "840" to l.t("Widest", "最も広く")), s[Settings.SIZE]) { set(Settings.SIZE, it) }
                switch(R.drawable.ic_fullscreen, t("Full screen", "フルスクリーン"), t("Also beside the camera", "カメラ穴の部分も使います"), s.on(Settings.FULL), set = yes(Settings.FULL)) }
            choice(R.drawable.ic_layers, t("Glass", "ガラス表現"), listOf("0" to l.t("Full", "完全版"), "1" to l.t("Less", "控えめ"), "2" to l.t("Least", "軽量"), "firmware" to l.t("As the model", "機種の標準")), s[Settings.GLASS]) { set(Settings.GLASS, it) }
            if (android.os.Build.VERSION.SDK_INT >= 34) switch(R.drawable.ic_contrast, t("HDR", "HDR"), t("Bright parts of photos and films shine (on trial)", "写真・動画の明るい部分を本来の輝きで表示（試験中）"), s.on(Settings.HDR), set = yes(Settings.HDR))
            switch(R.drawable.ic_visibility, t("Keep the screen on", "画面を消灯しない"), null, s.on(Settings.AWAKE), set = yes(Settings.AWAKE)) }
        Group(t("Devices", "カメラ・マイク・音量")) {
            switch(R.drawable.ic_camera, t("Camera", "カメラ"), null, s.on(Settings.CAMERA)) { set(Settings.CAMERA, if (it) "1" else "0"); if (it) home?.ask(Manifest.permission.CAMERA) }
            if (s.on(Settings.CAMERA)) { choice(R.drawable.ic_palette, t("Colours", "色味"), Look.all.map { it.id to l.t(it.en, it.ja) }, s[Settings.LOOK]) { set(Settings.LOOK, it) }
                row { sh -> var v by remember { mutableFloatStateOf(s.number(Settings.STRENGTH, 100).toFloat()) }; SegmentedListItem(sh, colors = ListItemDefaults.segmentedColors(containerColor = MaterialTheme.colorScheme.surfaceBright), leadingContent = { Sign(R.drawable.ic_contrast) }, supportingContent = { Slider(v, { v = it }, onValueChangeFinished = { set(Settings.STRENGTH, "${v.toInt()}") }, valueRange = 0f..100f) }, trailingContent = { Text("${v.toInt()}%") }) { Text(t("Strength", "強さ")) } } }
            switch(R.drawable.ic_mic, t("Microphone", "マイク"), null, s.on(Settings.MIC)) { set(Settings.MIC, if (it) "1" else "0"); if (it) home?.ask(Manifest.permission.RECORD_AUDIO) }
            switch(R.drawable.ic_volume_up, t("Volume keys for HarmonyOS", "音量キーをHarmonyOSに渡す"), t("Its volume is its own, within Android's", "Androidの音量の範囲内で、独立した音量になります"), s.on(Settings.VOLUME), set = yes(Settings.VOLUME)) }
        Group(t("Time", "時刻")) { tap(R.drawable.ic_schedule, t("Time zone", "タイムゾーン"), s[Settings.ZONE].ifEmpty { t("As Android's: ", "Androidと同じ: ") + java.util.TimeZone.getDefault().id }) { zones = true } }
        Group(t("Deeper", "詳細")) {
            tap(R.drawable.ic_tune, t("Parameters", "システムパラメーター"), "const.*, persist.* …") { open("para") }
            tap(R.drawable.ic_folder, t("System files", "システムファイル"), t("The original of a changed file is kept", "変更したファイルの原本は残ります")) { open("files") }
            switch(R.drawable.ic_bug_report, t("Developer mode", "開発者モード"), t("From the next start", "次回の起動から"), developer, enabled = !l.on(d.id)) { on -> dev.parentFile?.mkdirs(); Store.write(dev, "const.security.developermode.state=$on\n"); developer = on } }
        Group(t("Recovery", "リカバリー"), t("HUAWEI's own recovery: restart, factory reset.", "HUAWEI純正のリカバリーが開きます。再起動や初期化はそこで行います。")) { tap(R.drawable.ic_build, t("Start into recovery", "リカバリーで起動"), enabled = !l.on(d.id)) { power.start(d.id, true) } }
    } } }

@Composable private fun Zones(now: String, close: () -> Unit, set: (String) -> Unit) { val l = LocalLive.current; var find by remember { mutableStateOf("") }; val ids = remember { java.util.TimeZone.getAvailableIDs().filter { '/' in it && !it.startsWith("Etc/") && !it.startsWith("SystemV/") }.sorted() }; val s = ids.filter { it.replace('_', ' ').contains(find.trim(), true) }
    ModalBottomSheet(close, sheetState = rememberModalBottomSheetState(true)) { Column(Modifier.padding(horizontal = 16.dp), Arrangement.spacedBy(12.dp)) { OutlinedTextField(find, { find = it }, Modifier.fillMaxWidth(), placeholder = { Text(t("Search", "検索")) }, leadingIcon = { Sign(R.drawable.ic_search) }, singleLine = true, shape = MaterialTheme.shapes.extraLarge)
        androidx.compose.foundation.lazy.LazyColumn(Modifier.fillMaxWidth().heightIn(max = 520.dp)) { item { ListItem(selected = now.isEmpty(), onClick = { set("") }, colors = ListItemDefaults.colors(containerColor = androidx.compose.ui.graphics.Color.Transparent)) { Text(l.t("As Android's", "Androidと同じ")) } }; items(s.size, { s[it] }) { i -> ListItem(selected = s[i] == now, onClick = { set(s[i]) }, colors = ListItemDefaults.colors(containerColor = androidx.compose.ui.graphics.Color.Transparent)) { Text(s[i]) } } } } } }

@Composable fun ParametersPage(d: Device, back: () -> Unit) { val l = LocalLive.current; val c = LocalContext.current; val scope = rememberCoroutineScope(); val up = l.answers(d.id); val file = Store.parameters(c, d.id); var mine by remember { mutableStateOf(Params.parse(Store.read(file))) }; var all by remember { mutableStateOf<List<Pair<String, String>>?>(null) }; var find by remember { mutableStateOf("") }; var edit by remember { mutableStateOf<Pair<String, String>?>(null) }; val bar = remember { SnackbarHostState() }
    LaunchedEffect(up, mine) { all = if (up) withContext(Dispatchers.IO) { Params.parse(Store.shell(c, d.id, "param get", 20).text) } else null }
    fun put(k: String, v: String?) { mine = mine.filter { it.first != k } + if (v == null) emptyList() else listOf(k to v); Store.write(file, mine.joinToString("") { "${it.first}=${it.second}\n" }); if (v != null && up) scope.launch { val r = withContext(Dispatchers.IO) { Store.shell(c, d.id, "param set ${Store.quote(k)} ${Store.quote(v)}", 8).text }; bar.showSnackbar(if ("success" in r) l.t("Set now, and at each start", "今すぐ反映し、次回以降も使います") else l.t("Counts from the next start", "次回の起動から反映されます")) } }
    edit?.let { (k0, v0) -> var k by remember { mutableStateOf(k0) }; var v by remember { mutableStateOf(v0) }; val ok = Params.valid(k.trim(), v)
        AlertDialog({ edit = null }, { Button({ put(k.trim(), v.trim()); edit = null }, shapes = ButtonDefaults.shapes(), enabled = ok) { Text("OK") } }, dismissButton = { TextButton({ edit = null }, shapes = ButtonDefaults.shapes()) { Text(t("Cancel", "キャンセル")) } }, title = { Text(t("Parameter", "パラメーター")) }, text = { Column(verticalArrangement = Arrangement.spacedBy(12.dp)) { OutlinedTextField(k, { k = it }, label = { Text(t("Name", "名前")) }, singleLine = true, readOnly = k0.isNotEmpty(), shape = MaterialTheme.shapes.large); OutlinedTextField(v, { v = it }, label = { Text(t("Value", "値")) }, shape = MaterialTheme.shapes.large) } }) }
    Page(t("Parameters", "システムパラメーター"), back, d.name, bottom = { SnackbarHost(bar, Modifier.navigationBarsPadding()) }, fab = { ExtendedFloatingActionButton({ Text(t("Add", "追加")) }, { Sign(R.drawable.ic_add) }, { edit = "" to "" }) }) { p ->
        val colors = ListItemDefaults.segmentedColors(containerColor = MaterialTheme.colorScheme.surfaceBright); val a = all?.filter { (k, v) -> find.isBlank() || k.contains(find.trim(), true) || v.contains(find.trim(), true) } ?: emptyList()
        androidx.compose.foundation.lazy.LazyColumn(Modifier.fillMaxSize(), contentPadding = PaddingValues(16.dp, p.calculateTopPadding() + 8.dp, 16.dp, p.calculateBottomPadding() + 96.dp), verticalArrangement = Arrangement.spacedBy(ListItemDefaults.SegmentedGap)) {
            item { Text(t("Changed by you", "変更したパラメーター"), Modifier.padding(8.dp), MaterialTheme.colorScheme.primary, style = MaterialTheme.typography.titleSmallEmphasized) }
            if (mine.isEmpty()) item { Text(t("None", "ありません"), Modifier.padding(horizontal = 8.dp), color = MaterialTheme.colorScheme.onSurfaceVariant) }
            items(mine.size, { "m" + mine[it].first }) { i -> val (k, v) = mine[i]; SegmentedListItem({ edit = k to v }, ListItemDefaults.segmentedShapes(i, mine.size), colors = colors, supportingContent = { Text(v) }, trailingContent = { IconButton({ put(k, null) }, shapes = IconButtonDefaults.shapes()) { Sign(R.drawable.ic_restart_alt, t("Back to the original", "元に戻す")) } }) { Text(k) } }
            item { Column(Modifier.padding(top = 20.dp, bottom = 8.dp), Arrangement.spacedBy(8.dp)) { Text(t("All", "すべて"), Modifier.padding(horizontal = 8.dp), MaterialTheme.colorScheme.primary, style = MaterialTheme.typography.titleSmallEmphasized); if (up) OutlinedTextField(find, { find = it }, Modifier.fillMaxWidth(), placeholder = { Text(t("Search", "検索")) }, leadingIcon = { Sign(R.drawable.ic_search) }, singleLine = true, shape = MaterialTheme.shapes.extraLarge) else Text(t("Listed while HarmonyOS runs.", "HarmonyOSの動作中に一覧が出ます。"), Modifier.padding(horizontal = 8.dp), color = MaterialTheme.colorScheme.onSurfaceVariant) } }
            if (up && all == null) item { Busy(36.dp) }
            items(a.size, { "a$it" + a[it].first }) { i -> val (k, v) = a[i]; SegmentedListItem({ edit = k to v }, ListItemDefaults.segmentedShapes(i, a.size), colors = colors, supportingContent = { Text(v.ifEmpty { "—" }) }) { Text(k) } } } } }
