package moe.n4tsu.ash.ui

import androidx.compose.animation.*
import androidx.compose.foundation.layout.*
import androidx.compose.foundation.lazy.grid.*
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.*
import androidx.compose.runtime.*
import androidx.compose.ui.*
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import moe.n4tsu.ash.*
import moe.n4tsu.ash.R
import moe.n4tsu.ash.Job
import droidmony.*
import droidmony.State
import kotlinx.coroutines.*

/** Starting, showing, stopping, with the question it takes when another one runs. */
class Power(private val l: Live, private val scope: CoroutineScope) { var ask by mutableStateOf<Pair<String, Boolean>?>(null)
    fun start(id: String, menu: Boolean = false) { if (l.other(id) != null) ask = id to menu else l.start(id, menu) }
    fun go() { val (id, m) = ask ?: return; ask = null; scope.launch { l.instead(id, m) } } }
@Composable fun rememberPower(): Power { val l = LocalLive.current; val s = rememberCoroutineScope(); val p = remember { Power(l, s) }
    p.ask?.let { (id, _) -> val o = l.other(id); Sure(t("Switch to “${l.device(id)?.name}”?", "「${l.device(id)?.name}」に切り替えますか？"), t("${o?.name} is running. It will be switched off in order first; one HarmonyOS runs at a time.", "「${o?.name}」が動作中です。同時に動かせるのは1つなので、先に正規の手順で終了します。"), t("Switch", "切り替える"), close = { p.ask = null }) { p.go() } }; return p }

/** The first tab: every container as a card, what is being made above them. */
@Composable fun ContainersPage(open: (String) -> Unit) {
    val l = LocalLive.current; val power = rememberPower(); val state = rememberLazyGridState(); val n = l.devices.count { l.on(it.id) }; val jobs = Installer.jobs.filter { !it.done }
    Page(t("Containers", "コンテナ"), null, if (l.devices.isEmpty()) null else if (n > 0) t("$n of ${l.devices.size} running", "${l.devices.size}個中${n}個が動作中") else t("${l.devices.size} containers", "${l.devices.size}個・すべて停止中"), large = true,
        fab = { if (l.devices.isNotEmpty() || jobs.isNotEmpty()) SmallExtendedFloatingActionButton({ Text(t("Create", "作成")) }, { Sign(R.drawable.ic_add) }, { open("new") }, expanded = remember { derivedStateOf { state.firstVisibleItemIndex == 0 } }.value) }) { p ->
        LazyVerticalGrid(GridCells.Adaptive(340.dp), Modifier.fillMaxSize(), state, PaddingValues(16.dp, p.calculateTopPadding() + 8.dp, 16.dp, p.calculateBottomPadding() + 112.dp), verticalArrangement = Arrangement.spacedBy(12.dp), horizontalArrangement = Arrangement.spacedBy(12.dp)) {
            items(jobs, { "job${it.number}" }, { GridItemSpan(maxLineSpan) }) { j -> JobCard(j, Modifier.animateItem()) { open("job/${j.number}") } }
            if (l.known && l.devices.isEmpty() && jobs.isEmpty()) item(span = { GridItemSpan(maxLineSpan) }) { Nothing(R.drawable.ic_phone_android, t("No container yet", "コンテナがまだありません"), t("One container is one HarmonyOS, with apps and data of its own.", "コンテナ1つが、アプリもデータも独立した1台のHarmonyOSになります。")) { val h = ButtonDefaults.MediumContainerHeight; Button({ open("new") }, modifier = Modifier.padding(top = 12.dp).heightIn(h), shapes = ButtonDefaults.shapesFor(h), contentPadding = ButtonDefaults.contentPaddingFor(h)) { Sign(R.drawable.ic_add); Spacer(Modifier.width(8.dp)); Text(t("Create the first one", "最初のコンテナを作成")) } } }
            items(l.devices, { it.id }) { DeviceCard(it, power, Modifier.animateItem()) { open("device/${it.id}") } }
        }
    }
}

@Composable private fun DeviceCard(d: Device, power: Power, modifier: Modifier, open: () -> Unit) {
    val l = LocalLive.current; val c = LocalContext.current; val g = l.stage(d.id); val on = g != Stage.OFF; val m = l.states[d.id]?.meter; val version by produceState("", d.id, d.conf) { value = withContext(Dispatchers.IO) { Store.version(c, d) } }
    val back by animateColorAsState(if (on) MaterialTheme.colorScheme.primaryContainer else MaterialTheme.colorScheme.surfaceBright, MaterialTheme.motionScheme.slowEffectsSpec(), label = "card"); val fore = if (on) MaterialTheme.colorScheme.onPrimaryContainer else MaterialTheme.colorScheme.onSurface
    Card(open, modifier.fillMaxWidth(), shape = RoundedCornerShape(36.dp), colors = CardDefaults.cardColors(back, fore)) { Column(Modifier.padding(24.dp), Arrangement.spacedBy(20.dp)) {
        Head(d.name, listOf(l.t(g.en, g.ja), version).filter { it.isNotEmpty() }.joinToString(" · "), { Shot(d, on) })
        AnimatedVisibility(g.busy || g == Stage.STOPPING) { StageBar(g) }
        AnimatedVisibility(g == Stage.READY && m != null) { Row(Modifier.fillMaxWidth()) { Measure(t("Frame rate", "フレーム"), "${m?.fps?.toInt() ?: 0} FPS"); Measure("CPU", "${m?.cpu?.toInt() ?: 0}%"); Measure(t("Memory", "メモリ"), Meter.size(m?.memory ?: 0)) } }
        PowerButtons(d, power)
    } }
}
@Composable private fun RowScope.Measure(name: String, value: String) = Column(Modifier.weight(1f)) { Text(value, style = MaterialTheme.typography.titleMediumEmphasized); Text(name, style = MaterialTheme.typography.labelMedium, color = LocalContentColor.current.copy(alpha = .8f)) }
@Composable fun StageBar(g: Stage) { if (g == Stage.STOPPING) LinearWavyProgressIndicator(Modifier.fillMaxWidth()) else { val p by androidx.compose.animation.core.animateFloatAsState(g.part, WavyProgressIndicatorDefaults.ProgressAnimationSpec, label = "start"); LinearWavyProgressIndicator({ p }, Modifier.fillMaxWidth()) } }

@Composable fun PowerButtons(d: Device, power: Power, recovery: Boolean = false) {
    val l = LocalLive.current; val g = l.stage(d.id); val scope = rememberCoroutineScope(); var force by remember { mutableStateOf(false) }; val h = ButtonDefaults.MediumContainerHeight
    if (force) Sure(t("Force it to stop?", "強制終了しますか？"), t("What has not been saved is lost.", "保存されていない内容は失われます。"), t("Force stop", "強制終了"), true, { force = false }) { scope.launch { l.force(d.id) } }
    Row(horizontalArrangement = Arrangement.spacedBy(8.dp), verticalAlignment = Alignment.CenterVertically) {
        if (g == Stage.OFF) { Button({ power.start(d.id) }, shapes = ButtonDefaults.shapesFor(h), modifier = Modifier.weight(1f).heightIn(h), contentPadding = ButtonDefaults.contentPaddingFor(h)) { Sign(R.drawable.ic_play_arrow, modifier = Modifier.size(ButtonDefaults.iconSizeFor(h))); Spacer(Modifier.width(ButtonDefaults.iconSpacingFor(h))); Text(t("Start", "起動")) }
            if (recovery) FilledTonalButton({ power.start(d.id, true) }, shapes = ButtonDefaults.shapesFor(h), modifier = Modifier.heightIn(h), contentPadding = ButtonDefaults.contentPaddingFor(h)) { Sign(R.drawable.ic_build, modifier = Modifier.size(ButtonDefaults.iconSizeFor(h))); Spacer(Modifier.width(ButtonDefaults.iconSpacingFor(h))); Text(t("Recovery", "リカバリー")) } }
        else { Button({ l.show(d.id) }, shapes = ButtonDefaults.shapesFor(h), enabled = g != Stage.STOPPING, modifier = Modifier.weight(1f).heightIn(h), contentPadding = ButtonDefaults.contentPaddingFor(h)) { Sign(R.drawable.ic_open_in_full, modifier = Modifier.size(ButtonDefaults.iconSizeFor(h))); Spacer(Modifier.width(ButtonDefaults.iconSpacingFor(h))); Text(t("Show", "表示")) }
            FilledTonalButton({ if (g == Stage.STOPPING) force = true else l.stop(d.id) }, shapes = ButtonDefaults.shapesFor(h), modifier = Modifier.heightIn(h), contentPadding = ButtonDefaults.contentPaddingFor(h)) { Sign(R.drawable.ic_power_settings_new, modifier = Modifier.size(ButtonDefaults.iconSizeFor(h))); Spacer(Modifier.width(ButtonDefaults.iconSpacingFor(h))); Text(if (g == Stage.STOPPING) t("Force", "強制終了") else t("Off", "終了")) } }
    }
}

@Composable fun jobLine(j: Job): String = if (j.error == "stopped") t("Stopped", "中止しました") else j.error ?: if (j.done) t("Done", "完了しました") else j.steps.getOrElse(j.step) { "" }
@Composable fun JobCard(j: Job, modifier: Modifier = Modifier, open: (() -> Unit)? = null) { val s = MaterialTheme.colorScheme; val back = if (j.error != null) s.errorContainer else s.primaryContainer; val fore = if (j.error != null) s.onErrorContainer else s.onPrimaryContainer
    Card({ open?.invoke() }, modifier.fillMaxWidth(), enabled = open != null, shape = RoundedCornerShape(36.dp), colors = CardDefaults.cardColors(back, fore, back, fore)) { Column(Modifier.padding(24.dp), Arrangement.spacedBy(16.dp)) {
        Head(j.title, listOfNotNull(if (j.running && j.waiting) t("Waiting for the network", "通信の回復を待っています") else jobLine(j), jobLeft(j)).joinToString(" · "), { if (j.running) Ring(j.whole, 64.dp) else Sign(if (j.error != null) R.drawable.ic_error else R.drawable.ic_check_circle, modifier = Modifier.size(48.dp)) }) { if (!j.running) IconButton({ Installer.jobs.remove(j) }, shapes = IconButtonDefaults.shapes()) { Sign(R.drawable.ic_close, t("Close", "閉じる")) } }
    } } }
@Composable fun jobLeft(j: Job): String? = j.left?.takeIf { j.running && !j.waiting }?.let { if (it < 60) t("under a minute left", "残り1分以内") else t("about ${(it + 59) / 60} min left", "残り約${(it + 59) / 60}分") }
