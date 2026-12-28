package moe.n4tsu.ash.ui

import android.content.res.Configuration
import android.view.*
import androidx.activity.compose.BackHandler
import androidx.compose.animation.*
import androidx.compose.animation.core.*
import androidx.compose.foundation.*
import androidx.compose.foundation.interaction.MutableInteractionSource
import androidx.compose.foundation.layout.*
import androidx.compose.foundation.shape.*
import androidx.compose.material3.*
import androidx.compose.runtime.*
import androidx.compose.ui.*
import androidx.compose.ui.geometry.*
import androidx.compose.ui.graphics.*
import androidx.compose.ui.graphics.drawscope.*
import androidx.compose.ui.platform.LocalConfiguration
import androidx.compose.ui.unit.*
import moe.n4tsu.ash.*
import moe.n4tsu.ash.R
import droidmony.*

/** Why three fingers did not open the menu: another number of them, begun too far from the edge, moved too little, or Android took them for a gesture of its own. */
private enum class Miss { NUMBER, PLACE, SHORT, ANDROID }

/** The gesture for the menu, tried out: the same judge as over HarmonyOS (droidmony.Swipe), on the whole window. */
class Practice(private val home: Home, private val done: () -> Unit) {
    var open by mutableStateOf(false); var knob by mutableStateOf<Knob?>(null); private var miss by mutableStateOf<Miss?>(null); private var most = 0; private var far = false
    private val swipe = Swipe(home.resources.displayMetrics.density)
    /** Every touch of the window comes by here first; true: it belongs to the gesture. */
    fun touch(e: MotionEvent): Boolean {
        if (open && !swipe.taken) return false
        val a = e.actionMasked; val n = e.pointerCount; val v = home.window.decorView; val wide = v.width > v.height; val x = FloatArray(n) { e.getX(it) }; val y = FloatArray(n) { e.getY(it) }; val end = a == MotionEvent.ACTION_UP || a == MotionEvent.ACTION_CANCEL
        if (a == MotionEvent.ACTION_DOWN) { most = 0; far = false }; most = maxOf(most, n); if (a == MotionEvent.ACTION_POINTER_DOWN && n == 3) far = if (wide) x.any { it >= v.width * .4f } else y.any { it >= v.height * .4f }
        val was = swipe.taken
        if (swipe.see(x, y, v.width, v.height, a != MotionEvent.ACTION_MOVE, end)) { v.performHapticFeedback(HapticFeedbackConstants.GESTURE_START); miss = null; open = true; done(); return true }
        if (end && !was && most > 1) miss = if (most != 3) Miss.NUMBER else if (a == MotionEvent.ACTION_CANCEL) Miss.ANDROID else if (far) Miss.PLACE else Miss.SHORT
        return was
    }
    @Composable fun hint(wide: Boolean): String? = when (miss) { null -> null
        Miss.NUMBER -> t("That was $most fingers. Swipe with three.", "指が${most}本でした。3本指でスワイプしてください。")
        Miss.PLACE -> if (wide) t("Begin further to the left.", "もっと画面の左側から始めてください。") else t("Begin further up on the screen.", "もっと画面の上側から始めてください。")
        Miss.SHORT -> if (wide) t("Swipe a little further, straight to the right.", "3本の指をそろえて、もう少し長く右へ動かしてください。") else t("Swipe a little further, straight down.", "3本の指をそろえて、もう少し長く下へ動かしてください。")
        Miss.ANDROID -> t("Android used the three fingers for a gesture of its own, such as a screenshot. Switch to the button on the screen below.", "スクリーンショットなど、Androidの3本指の操作が先に反応しました。下の「画面上のボタンで開く」をオンにすると、ボタンでメニューを開けます。") }
}
/** While `on`, the window's touches go to the practice first, or the button lies over the pages. */
@Composable fun rememberPractice(on: Boolean, way: String, done: () -> Unit): Practice? { val home = androidx.activity.compose.LocalActivity.current as? Home ?: return null; val now by rememberUpdatedState(done); val p = remember(home) { Practice(home) { now() } }
    DisposableEffect(on, way) { if (on && way != "button") home.first = p::touch; val k = if (on && way != "swipe") Knob(home) { p.open = true; now() } else null; k?.let { home.addContentView(it, it.layoutParams) }; p.knob = k; onDispose { home.first = null; p.knob = null; (k?.parent as? ViewGroup)?.removeView(k) } }
    LaunchedEffect(p.open, p.knob) { p.knob?.visibility = if (p.open) View.GONE else View.VISIBLE }; return p }

@Composable fun PracticePage(p: Practice?, tried: Boolean, way: String, set: (String) -> Unit) { val wide = LocalConfiguration.current.orientation == Configuration.ORIENTATION_LANDSCAPE; val l = LocalLive.current; val swipe = way != "button"; val hint = if (tried || !swipe) null else p?.hint(wide)
    // on its side the page shows little more than its head: there the hint takes the place of the explanation
    Question(R.drawable.ic_menu, if (swipe) t("Open the menu with three fingers", "3本指でメニューを開く") else t("Open the menu with the button", "ボタンでメニューを開く"), if (wide && hint != null) hint else if (swipe) t("While HarmonyOS runs, this gesture opens the menu with the keyboard, the lock and the power switch. Upright you swipe down from the top, sideways from the left to the right.", "HarmonyOSの動作中に、キーボード、ロック、終了などのメニューを開く操作です。縦向きでは上から下へ、横向きでは左から右へスワイプします。") else t("While HarmonyOS runs, this button opens the menu with the keyboard, the lock and the power switch. Drag it anywhere on the screen.", "HarmonyOSの動作中に、キーボード、ロック、終了などのメニューを開くボタンです。指で好きな場所に動かせます。")) {
        Standing(tried, t("Done", "できました"), t("Try it now", "試してみましょう"), if (tried) (if (swipe) t("The same swipe opens the menu while HarmonyOS runs.", "HarmonyOSの動作中も、同じ操作でメニューが開きます。") else t("The same button is there while HarmonyOS runs.", "HarmonyOSの動作中も、同じボタンでメニューが開きます。")) else if (!swipe) t("Tap the round button on the screen.", "画面に出ている丸いボタンを押してください。") else if (wide) t("Put three fingers on the left part of the screen and swipe to the right.", "画面の左側に3本の指を置いて、右へスワイプしてください。") else t("Put three fingers on the upper part of the screen and swipe down.", "画面の上側に3本の指を置いて、下へスワイプしてください。"), R.drawable.ic_menu)
        if (!wide && hint != null) Notice(R.drawable.ic_info, hint)
        if (swipe) Fingers(wide)
        Group(t("Does the gesture get in the way?", "ジェスチャーが干渉しますか？"), t("If three fingers already do something else in Android, such as a screenshot, use a button on the screen. It can be changed later in the settings.", "Androidの3本指スクリーンショットなどと重なる場合は、画面上のボタンに切り替えられます。あとから設定でも変えられます。")) {
            switch(R.drawable.ic_menu, l.t("Use a button on the screen", "画面上のボタンで開く"), null, way != "swipe") { set(if (it) "button" else "swipe") } } } }
/** Three fingers on a small phone, over and over, and the menu that follows them. */
@Composable private fun Fingers(wide: Boolean) { val s = MaterialTheme.colorScheme; val at by rememberInfiniteTransition(label = "fingers").animateFloat(0f, 1f, infiniteRepeatable(tween(2600, easing = LinearEasing)), label = "at")
    Box(Modifier.fillMaxWidth().padding(vertical = 4.dp), Alignment.Center) { Canvas(if (wide) Modifier.size(168.dp, 92.dp) else Modifier.size(92.dp, 168.dp)) {
        val r = CornerRadius(16.dp.toPx()); val move = FastOutSlowInEasing.transform(((at - .12f) / .4f).coerceIn(0f, 1f)); val menu = FastOutSlowInEasing.transform(((at - .34f) / .22f).coerceIn(0f, 1f)); val seen = (at / .1f).coerceAtMost(1f) * ((.64f - at) / .1f).coerceIn(0f, 1f); val rest = ((1f - at) / .08f).coerceAtMost(1f)
        val body = Path().apply { addRoundRect(androidx.compose.ui.geometry.RoundRect(Rect(Offset.Zero, size), r)) }; drawPath(body, s.surfaceBright)
        clipPath(body) { val long = (if (wide) size.width else size.height) * .5f; val out = (menu - 1) * long; drawRoundRect(s.primaryContainer, if (wide) Offset(out - r.x, 0f) else Offset(0f, out - r.y), if (wide) Size(long + r.x, size.height) else Size(size.width, long + r.y), r, alpha = rest) }
        drawPath(body, s.outlineVariant, style = Stroke(2.dp.toPx()))
        for (i in -1..1) { val along = .14f + .5f * move; val across = .5f + i * .2f; val c = if (wide) Offset(size.width * along, size.height * across) else Offset(size.width * across, size.height * (along + if (i == 0) -.03f else 0f)); drawCircle(s.primary, 7.dp.toPx(), c, seen) }
    } } }
/** The menu as it comes over HarmonyOS, with nothing behind its buttons yet. */
@Composable fun PracticeMenu(p: Practice) { val wide = LocalConfiguration.current.orientation == Configuration.ORIENTATION_LANDSCAPE; val m = MaterialTheme.motionScheme; val close = { p.open = false }; BackHandler(p.open) { close() }
    val dim by animateFloatAsState(if (p.open) .32f else 0f, m.defaultEffectsSpec(), label = "dim"); if (dim > 0f) Box(Modifier.fillMaxSize().background(Color.Black.copy(alpha = dim)).then(if (p.open) Modifier.clickable(remember { MutableInteractionSource() }, null) { close() } else Modifier))
    Box(Modifier.fillMaxSize()) { AnimatedVisibility(p.open, Modifier.align(if (wide) Alignment.CenterStart else Alignment.TopCenter), enter = if (wide) slideInHorizontally(m.defaultSpatialSpec()) { -it } else slideInVertically(m.defaultSpatialSpec()) { -it }, exit = if (wide) slideOutHorizontally(m.fastEffectsSpec()) { -it } else slideOutVertically(m.fastEffectsSpec()) { -it }) {
        Surface(if (wide) Modifier.fillMaxHeight().width(400.dp) else Modifier.fillMaxWidth().widthIn(max = 560.dp), if (wide) RoundedCornerShape(topEnd = 36.dp, bottomEnd = 36.dp) else RoundedCornerShape(bottomStart = 36.dp, bottomEnd = 36.dp), MaterialTheme.colorScheme.surfaceContainer) {
            Column(Modifier.verticalScroll(rememberScrollState()).safeDrawingPadding().padding(20.dp), Arrangement.spacedBy(20.dp)) {
                Head(t("The menu is open", "メニューが開きました"), t("These buttons work while HarmonyOS runs.", "ボタンはHarmonyOSの動作中に使えます。"), { Logo(64.dp) })
                Row(Modifier.fillMaxWidth(), Arrangement.SpaceBetween) { Quick(R.drawable.ic_arrow_back, t("Back", "戻る")); Quick(R.drawable.ic_lock, t("Lock", "ロック")); Quick(R.drawable.ic_keyboard, t("Keyboard", "キーボード")); Quick(R.drawable.ic_speed, t("Meter", "計測")); Quick(R.drawable.ic_visibility, t("Stay on", "常時点灯")) }
                val h = ButtonDefaults.MediumContainerHeight; Row { Onward(t("Close", "閉じる"), h) { close() } } } } } } }
