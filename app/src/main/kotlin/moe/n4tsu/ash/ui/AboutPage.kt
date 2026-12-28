package moe.n4tsu.ash.ui

import androidx.compose.foundation.layout.*
import androidx.compose.material3.*
import androidx.compose.runtime.*
import androidx.compose.ui.*
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.unit.dp
import moe.n4tsu.ash.*
import moe.n4tsu.ash.R
import droidmony.*
import kotlinx.coroutines.*
import java.text.DateFormat
import java.util.Date

/** Where a container comes from and what was done to it: its record (shared/.../Upgrade.kt). */
@Composable fun AboutPage(d: Device, back: () -> Unit) { val l = LocalLive.current; val c = LocalContext.current; val g = l.stage(d.id)
    val r by produceState<Settings?>(null, d.id, g) { value = withContext(Dispatchers.IO) { Record.read(Store.folder(c, d.id)) } }; val due by produceState(false, d.id, g) { value = withContext(Dispatchers.IO) { Installer.due(c, d) } }; val version by produceState("", d.id) { value = withContext(Dispatchers.IO) { Store.version(c, d) } }
    val unknown = t("Not recorded", "記録なし"); fun day(x: String) = x.toLongOrNull()?.let { DateFormat.getDateTimeInstance(DateFormat.MEDIUM, DateFormat.SHORT).format(Date(it)) }
    Page(t("About this container", "コンテナの情報"), back, d.name) { p -> Column(p) { val s = r ?: return@Column; fun or(k: String) = s[k].ifEmpty { unknown }
        val failed = s[Record.FAILED].split('|', limit = 3); val newer = Record.level(s) > Upgrade.LEVEL
        Group(t("State", "状態"), if (newer) t("Update Droidmony to start this container.", "Droidmonyを更新すると、このコンテナを起動できます。") else if (due) t("The next start upgrades the system files for the Droidmony installed now. Apps and data stay as they are.", "次に起動したとき、システムファイルを現在のDroidmonyに合わせて更新します。アプリとデータはそのまま残ります。") else null) {
            info(R.drawable.ic_check_circle, t("System files", "システムファイル"), if (newer) l.t("From a newer Droidmony", "新しいDroidmony用") else if (due) l.t("Upgrade waiting", "更新待ち") else l.t("Up to date", "最新"))
            info(R.drawable.ic_build, t("For Droidmony", "対応しているDroidmony"), or(Record.APP)); info(R.drawable.ic_account_tree, t("Format of the container", "コンテナの形式"), l.t("Version ${Record.level(s)}", "バージョン${Record.level(s)}")) }
        if (failed.size == 3) Group(t("Last upgrade", "前回の更新"), Installer.cause(failed[2], l.ja) + "\n" + Installer.plain(c, failed[2])) { info(R.drawable.ic_warning, t("Result", "結果"), l.t("Failed", "失敗")); info(R.drawable.ic_schedule, t("Time", "日時"), day(failed[0]) ?: unknown) }
        Group(t("Creation", "作成")) { info(R.drawable.ic_schedule, t("Created", "作成日時"), day(s[Record.MADE]) ?: unknown); info(R.drawable.ic_info, t("Droidmony at that time", "作成したときのDroidmony"), or(Record.MADE_APP))
            val from = s[Record.FROM].let { l.device(it)?.name ?: it }; info(R.drawable.ic_layers, t("Made by", "作成方法"), when (s[Record.WAY]) { "net" -> l.t("Download", "ダウンロード"); "file" -> l.t("Package file", "ファイルから"); "shared" -> l.t("System of “$from”", "「$from」のシステムを共有"); "copy" -> l.t("Copy of “$from”", "「$from」の複製"); else -> unknown })
            info(R.drawable.ic_phone_android, t("Android at that time", "作成したときのAndroid"), or(Record.ANDROID)); info(R.drawable.ic_memory, t("Its kernel", "作成したときのカーネル"), or(Record.KERNEL)) }
        Group(t("Firmware", "ファームウェア")) { info(R.drawable.ic_sell, t("Model", "機種"), s[Record.MODEL].ifEmpty { d.conf[Fleet.MODEL] }.ifEmpty { unknown }); info(R.drawable.ic_badge, t("Model numbers", "型番"), s[Record.CODES].replace(";", ", ").ifEmpty { unknown }); info(R.drawable.ic_info, "HarmonyOS", s[Record.VERSION].ifEmpty { version }.ifEmpty { unknown }); info(R.drawable.ic_description, t("Package", "パッケージ"), or(Record.PACKAGE)) }
        val e = Record.events(s).reversed(); Group(t("Upgrades", "更新履歴"), if (e.isEmpty()) t("There has been no upgrade since it was made.", "作成してから更新はありません。") else null) { for (x in e) info(R.drawable.ic_refresh, (if (x.from.isEmpty()) "" else x.from + " → ") + x.to, day("${x.at}") ?: "") }
    } } }
