package moe.n4tsu.ash.ui

import androidx.activity.compose.rememberLauncherForActivityResult
import androidx.activity.result.contract.ActivityResultContracts
import androidx.compose.foundation.layout.*
import androidx.compose.material3.*
import androidx.compose.runtime.*
import androidx.compose.ui.*
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.unit.dp
import moe.n4tsu.ash.*
import moe.n4tsu.ash.R
import moe.n4tsu.ash.Job
import droidmony.*
import droidmony.State
import kotlinx.coroutines.*

@Composable fun AppsPage(d: Device, back: () -> Unit) { val l = LocalLive.current; val c = LocalContext.current; val scope = rememberCoroutineScope(); val up = l.answers(d.id); var apps by remember { mutableStateOf<List<Installer.App>?>(null) }; var wrong by remember { mutableStateOf("") }; var again by remember { mutableIntStateOf(0) }; var find by remember { mutableStateOf("") }; var all by remember { mutableStateOf(false) }
    val done = Installer.jobs.count { it.device == d.id && it.done }; var say by remember { mutableStateOf<String?>(null) }; var gone by remember { mutableStateOf<String?>(null) }; val bar = remember { SnackbarHostState() }
    LaunchedEffect(up, again, done) { if (up) { val r = withContext(Dispatchers.IO) { Installer.apps(c, d.id) }; apps = r.first; wrong = r.second } else apps = null }; LaunchedEffect(say) { say?.let { bar.showSnackbar(it); say = null } }
    val pick = rememberLauncherForActivityResult(ActivityResultContracts.OpenMultipleDocuments()) { if (it.isNotEmpty()) Installer.hap(c, d.id, it, l.ja) }
    gone?.let { b -> Sure(t("Uninstall?", "アンインストールしますか？"), b, t("Uninstall", "アンインストール"), true, { gone = null }) { scope.launch { say = withContext(Dispatchers.IO) { Installer.uninstall(c, d.id, b) }.lines().lastOrNull(); again++ } } }
    Page(t("Apps", "アプリ"), back, d.name, actions = { if (up) IconButton({ apps = null; again++ }, shapes = IconButtonDefaults.shapes()) { Sign(R.drawable.ic_refresh, t("Refresh", "更新")) } }, bottom = { SnackbarHost(bar, Modifier.navigationBarsPadding()) },
        fab = { if (up) ExtendedFloatingActionButton({ Text(t("Install HAP", "HAPをインストール")) }, { Sign(R.drawable.ic_upload_file) }, { pick.launch(arrayOf("*/*")) }) }) { p -> Column(p) {
        for (j in Installer.jobs.filter { it.device == d.id }) key(System.identityHashCode(j)) { JobCard(j) }
        val a = apps
        if (!up) Nothing(R.drawable.ic_apps, t("HarmonyOS is not running", "HarmonyOSが動いていません"), t("Its own bundle manager installs the apps, so it has to run.", "アプリの導入はHarmonyOS自身の仕組みで行うので、起動が必要です。")) { val power = rememberPower(); Button({ power.start(d.id) }, shapes = ButtonDefaults.shapes()) { Text(t("Start", "起動")) } }
        else if (a == null) Box(Modifier.fillMaxWidth().padding(48.dp), Alignment.Center) { Busy(36.dp) } else if (a.isEmpty()) Nothing(R.drawable.ic_error, t("No list", "一覧を取得できません"), wrong)
        else { OutlinedTextField(find, { find = it }, Modifier.fillMaxWidth(), placeholder = { Text(t("Search", "検索")) }, leadingIcon = { Sign(R.drawable.ic_search) }, singleLine = true, shape = MaterialTheme.shapes.extraLarge)
            val system = { b: String -> b.startsWith("com.ohos.") || b.startsWith("com.huawei.") || b.startsWith("ohos.") }; Choice(listOf(false to t("Added", "追加したもの"), true to t("All", "すべて")), all) { all = it }
            val s = a.filter { (all || !system(it.bundle)) && it.bundle.contains(find.trim(), true) }
            if (s.isEmpty()) Text(t("None", "ありません"), Modifier.padding(8.dp), color = MaterialTheme.colorScheme.onSurfaceVariant)
            Group { for (x in s) row { sh -> SegmentedListItem({ scope.launch { val r = withContext(Dispatchers.IO) { Installer.open(c, d.id, x.bundle) }; if ("successfully" in r) l.show(d.id) else say = r.take(200) } }, sh, colors = ListItemDefaults.segmentedColors(containerColor = MaterialTheme.colorScheme.surfaceBright), leadingContent = { Sign(R.drawable.ic_apps) }, trailingContent = { IconButton({ gone = x.bundle }, shapes = IconButtonDefaults.shapes()) { Sign(R.drawable.ic_delete, t("Uninstall", "アンインストール")) } }) { Text(x.bundle) } } } }
        Text(t("Packages without a signature work too: Droidmony signs them on this phone before they go in.", "未署名のHAPもそのまま入れられます。入れる前に、この端末の中でDroidmonyが署名します。"), Modifier.padding(horizontal = 8.dp), style = MaterialTheme.typography.bodySmall, color = MaterialTheme.colorScheme.onSurfaceVariant); Spacer(Modifier.height(72.dp))
    } } }
