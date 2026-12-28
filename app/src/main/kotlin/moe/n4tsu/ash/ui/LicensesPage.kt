package moe.n4tsu.ash.ui

import android.content.Context
import androidx.compose.foundation.layout.*
import androidx.compose.foundation.lazy.*
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.text.selection.SelectionContainer
import androidx.compose.material3.*
import androidx.compose.runtime.*
import androidx.compose.ui.*
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.unit.dp
import moe.n4tsu.ash.R
import droidmony.*
import kotlinx.coroutines.*

private const val SOURCE = "https://github.com/NarYuki/Droidmony"
private fun text(c: Context, f: String) = c.assets.open("licenses/$f").use { it.readBytes().decodeToString() }
private var read: List<Parts>? = null
private fun parts(c: Context) = read ?: Licences.read(text(c, "list.txt")).also { read = it }
private fun droidmony(ja: Boolean) = Part("Droidmony", "", "AGPL-3.0", "NarYuki", SOURCE, "agpl-3.0.txt", "", "").let { if (ja) it.copy(ja = OWN_JA) else it.copy(en = OWN) }
private const val OWN = "Droidmony is open source software, released under the GNU Affero General Public License v3.0. You may use, change and share it under the terms of that license. It comes without any warranty."
private const val OWN_JA = "Droidmonyは、GNU Affero General Public License v3.0のもとで公開しているオープンソースソフトウェアです。ライセンスの条件に従って、自由に使用、改変、再配布できます。動作についての保証はありません。"
private fun web(c: Context, url: String) { try { c.startActivity(android.content.Intent(android.content.Intent.ACTION_VIEW, android.net.Uri.parse(url))) } catch (_: android.content.ActivityNotFoundException) {} }

/** Droidmony's own licence, and everything in it that others made. */
@Composable fun LicensesPage(back: () -> Unit, open: (String) -> Unit) { val c = LocalContext.current; val l = LocalLive.current; val s = MaterialTheme.colorScheme; val all = remember { parts(c) }
    Page(t("Licenses", "ライセンス"), back) { p -> Column(p) {
        Surface(Modifier.fillMaxWidth(), RoundedCornerShape(36.dp), s.primaryContainer) { Column(Modifier.padding(24.dp), Arrangement.spacedBy(20.dp)) {
            Head("Droidmony", "AGPL-3.0 · © 2026 NarYuki", { Art(R.drawable.ic_license, 64.dp, true) }); Text(t(OWN, OWN_JA), style = MaterialTheme.typography.bodyMedium)
            val h = ButtonDefaults.MediumContainerHeight; Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                Button({ open("license/own") }, modifier = Modifier.weight(1f).heightIn(h), shapes = ButtonDefaults.shapesFor(h)) { Text(t("Read it", "全文"), maxLines = 1) }; FilledTonalButton({ web(c, SOURCE) }, modifier = Modifier.weight(1f).heightIn(h), shapes = ButtonDefaults.shapesFor(h)) { Text(t("Source code", "ソースコード"), maxLines = 1) } } } }
        all.forEachIndexed { g, x -> Group(t(x.en, x.ja)) { x.list.forEachIndexed { i, q -> tap(null, q.name, listOf(q.version, q.licence).filter { it.isNotEmpty() }.joinToString(" · "), end = { Sign(R.drawable.ic_expand_more, null, Modifier.turned(), s.onSurfaceVariant) }) { open("license/$g-$i") } } } }
    } } }

/** One of them: whose it is, where it comes from, and the whole text of its licence. */
@Composable fun LicensePage(which: String, back: () -> Unit) { val c = LocalContext.current; val l = LocalLive.current; val s = MaterialTheme.colorScheme
    val q = remember(which) { if (which == "own") droidmony(l.ja) else which.split('-').let { n -> parts(c).getOrNull(n[0].toIntOrNull() ?: -1)?.list?.getOrNull(n.getOrNull(1)?.toIntOrNull() ?: -1) } } ?: return
    val body by produceState(emptyList<String>(), q.file) { value = withContext(Dispatchers.IO) { Licences.flow(text(c, q.file)) } }
    Page(q.name, back, listOf(q.version, q.licence).filter { it.isNotEmpty() }.joinToString(" · ")) { p -> SelectionContainer { LazyColumn(Modifier.fillMaxSize(), contentPadding = PaddingValues(16.dp, p.calculateTopPadding() + 8.dp, 16.dp, p.calculateBottomPadding() + 24.dp), horizontalAlignment = Alignment.CenterHorizontally) {
        item { Column(Modifier.widthIn(max = 720.dp).padding(bottom = 20.dp), Arrangement.spacedBy(20.dp)) { val about = t(q.en, q.ja); if (about.isNotEmpty()) Text(about, Modifier.padding(horizontal = 8.dp), style = MaterialTheme.typography.bodyLarge)
            Group { tap(R.drawable.ic_open_in_new, q.url.removePrefix("https://"), "© " + q.holder) { web(c, q.url) } } } }
        items(body) { x -> Text(x, Modifier.widthIn(max = 720.dp).fillMaxWidth().padding(horizontal = 8.dp).padding(bottom = 12.dp), s.onSurfaceVariant, style = MaterialTheme.typography.bodySmall) } } } } }
