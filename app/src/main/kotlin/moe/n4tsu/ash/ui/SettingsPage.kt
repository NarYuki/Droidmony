package moe.n4tsu.ash.ui

import androidx.compose.foundation.layout.*
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.*
import androidx.compose.runtime.*
import androidx.compose.ui.*
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.unit.dp
import moe.n4tsu.ash.*
import moe.n4tsu.ash.R
import droidmony.*
import kotlinx.coroutines.*

/** The second tab: what belongs to Droidmony and not to one container. */
@Composable fun SettingsPage(open: (String) -> Unit) { val c = LocalContext.current; val l = LocalLive.current; var s by remember { mutableStateOf(Store.app(c)) }; val home = androidx.activity.compose.LocalActivity.current as? Home; val g = rememberLeave(); val v = remember { c.packageManager.getPackageInfo(c.packageName, 0).versionName ?: "" }
    val sizes by produceState(emptyMap<String, Long>(), l.devices.map { it.id }) { val m = LinkedHashMap<String, Long>(); for (d in l.devices) { m[d.id] = withContext(Dispatchers.IO) { Installer.size(c, Store.folder(c, d.id)) }; value = LinkedHashMap(m) } }
    val own = remember { Limits.maker(c) }; val yes = allowed(true); val no = allowed(false)
    Page(t("Settings", "設定"), null, large = true) { p -> Column(p) {
        Surface(Modifier.fillMaxWidth(), RoundedCornerShape(36.dp), MaterialTheme.colorScheme.primaryContainer) { Box(Modifier.padding(24.dp)) { Head("Droidmony", t("Version $v", "バージョン $v"), { Logo(64.dp) }) } }
        Group(t("Start", "起動")) { switch(R.drawable.ic_play_arrow, t("Start the last container with the app", "アプリを開いたら前回のコンテナを起動"), null, s.on(Settings.AUTOSTART)) { Store.app(c, Settings.AUTOSTART, if (it) "1" else "0"); s = Store.app(c) } }
        Group(t("Menu over HarmonyOS", "HarmonyOSの画面で開くメニュー"), t("If three fingers already do something else in Android, choose the button. It can be dragged anywhere on the screen.", "Androidの3本指スクリーンショットなどと干渉する場合は、ボタンを選んでください。ボタンは指で好きな場所に動かせます。")) {
            choice(R.drawable.ic_menu, t("Open it with", "メニューの開き方"), listOf("swipe" to l.t("3 fingers", "3本指"), "button" to l.t("Button", "ボタン"), "both" to l.t("Both", "両方")), s[Settings.MENU]) { Store.app(c, Settings.MENU, it); s = Store.app(c) } }
        Group(t("Storage", "ストレージ")) { for (d in l.devices) info(if (d.pc) R.drawable.ic_laptop_mac else R.drawable.ic_phone_android, d.name, sizes[d.id]?.let { Meter.size(it) } ?: "…"); info(R.drawable.ic_storage, l.t("Free in Android", "Androidの空き容量"), Meter.size(l.free)) }
        Group(t("Android's permissions", "Androidの権限"), t("Location is only for the name of the Wi-Fi network: Android tells it to no app without.", "位置情報は、Wi-Fiの名前を知るためだけに使います。Androidの決まりで、これがないと名前を取得できません。")) {
            tap(R.drawable.ic_battery_full, l.t("Battery limit", "電池の制限"), if (g.battery) l.t("No limit", "制限なし") else l.t("Limited: HarmonyOS can stop with the screen off", "制限あり。画面を消すとHarmonyOSが止まることがあります")) { Limits.openBattery(c) }
            if (own != null) maker(l) { Limits.openMaker(c) }
            tap(R.drawable.ic_account_tree, l.t("Limit on processes", "プロセス数の制限"), if (g.processes) l.t("No limit", "制限なし") else l.t("Limited: HarmonyOS can end halfway", "制限あり。HarmonyOSが途中で終了することがあります")) { open("processes") }
            tap(R.drawable.ic_notifications, l.t("Notifications", "通知"), if (g.note) yes else no) { if (g.note) Limits.details(c) else askNotes(home) }; tap(R.drawable.ic_camera, l.t("Camera and microphone", "カメラとマイク"), if (g.media) yes else no) { if (g.media) Limits.details(c) else askMedia(home) }
            tap(R.drawable.ic_wifi, l.t("Name of the Wi-Fi", "Wi-Fiの名前"), if (g.wifi) yes else no) { if (g.wifi) Limits.details(c) else askWifi(home) }; tap(R.drawable.ic_settings, l.t("All in Android's settings", "Androidの設定で見る")) { Limits.details(c) } }
        Group(t("About Droidmony", "Droidmonyについて"), t("Runs HarmonyOS' own programs as ordinary processes of an Android app: no virtual machine, no root. The firmware is HUAWEI's and not part of the app. Not made or endorsed by HUAWEI.", "HarmonyOS本来のプログラムを、Androidアプリの普通のプロセスとして動かします。仮想マシンもAndroidのroot化も使いません。ファームウェアはHUAWEIのもので、アプリには含まれません。HUAWEIが作成・承認したアプリではありません。")) {
            tap(R.drawable.ic_license, l.t("Licenses", "ライセンス"), "AGPL-3.0") { open("licenses") }
            tap(R.drawable.ic_restart_alt, l.t("Go through the setup again", "初回セットアップをもう一度")) { open("setup") } }
    } } }
