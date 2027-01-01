package droidmony

import kotlin.math.abs
import kotlin.math.roundToInt

object Desktop {
    /** Never pick between several displays. Keep the current one if it is still connected. */
    fun target(enabled: Boolean, current: Int, candidates: List<Int>): Int {
        if (!enabled) return 0
        if (current in candidates) return current
        return candidates.singleOrNull() ?: 0
    }

    // The guest keeps one mode until shutdown. If started before plugging in, reserve
    // the last monitor's mode instead of the phone's unusually wide aspect ratio.
    fun bootPanel(settings: Settings, window: Pair<Int, Int>, onMonitor: Boolean, last: Pair<Int, Int>): Pair<Int, Int> {
        if (!settings.external) return window
        val (w, h) = when {
            onMonitor -> window
            last.first > 0 && last.second > 0 -> last
            else -> 1920 to 1080
        }
        return panel(w, h, settings[Settings.EXTERNAL_HEIGHT])
    }

    /** Limit the guest panel at boot, without upscaling or changing the physical display mode. */
    fun panel(w: Int, h: Int, limit: String): Pair<Int, Int> {
        val max = when (limit) { "1080" -> 1080; "1440" -> 1440; "2160" -> 2160; else -> h }
        if (h <= max) return w to h
        return (w.toDouble() * max / h / 2).roundToInt() * 2 to max
    }
}

/** Relative pointer motion in dp. A second finger changes to scrolling until all fingers lift. */
class Trackpad(private val move: (Int, Int) -> Unit, private val wheel: (Int) -> Unit,
               private val button: (Int, Boolean) -> Unit) {
    private var x = 0f
    private var y = 0f
    private var startX = 0f
    private var startY = 0f
    private var rx = 0f
    private var ry = 0f
    private var fingers = 0
    private var moved = false
    private var dragging = false

    fun begin(px: Float, py: Float) {
        cancel()
        fingers = 1
        origin(px, py)
    }

    fun second(px: Float, py: Float) {
        if (fingers != 1 || dragging || moved) { cancel(); return }
        fingers = 2
        origin(px, py)
    }

    private fun origin(px: Float, py: Float) {
        startX = px; startY = py; x = px; y = py
        rx = 0f; ry = 0f; moved = false
    }

    fun update(count: Int, px: Float, py: Float, panelWidth: Int) {
        if (count != fingers || fingers == 0) return
        if (!moved && !dragging && abs(px - startX) < 4 && abs(py - startY) < 4) return
        moved = true
        if (count == 2) {
            ry += (py - y) / 24
            val steps = ry.toInt()
            if (steps != 0) { wheel(steps); ry -= steps }
        } else {
            val gain = (panelWidth / 600f).coerceIn(2f, 6f)
            rx += (px - x) * gain; ry += (py - y) * gain
            val dx = rx.roundToInt(); val dy = ry.roundToInt()
            if (dx != 0 || dy != 0) { move(dx, dy); rx -= dx; ry -= dy }
        }
        x = px; y = py
    }

    fun hold(): Boolean {
        if (fingers != 1 || moved || dragging) return false
        dragging = true
        button(0, true)
        return true
    }

    fun end() {
        if (!moved && !dragging && fingers > 0) {
            button(fingers - 1, true)
            button(fingers - 1, false)
        }
        cancel()
    }

    fun cancel() {
        if (dragging) button(0, false)
        dragging = false; fingers = 0
    }
}
