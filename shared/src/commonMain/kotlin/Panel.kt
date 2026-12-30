package droidmony

import kotlin.math.roundToInt

/** The inverse of native/rotation.h. Android turns the window, not the panel or its touch axes. */
class Panel(private val width: Int, private val height: Int, w: Int, h: Int, val rotation: Int) {
    private val across = if (rotation % 2 == 0) width else height
    private val down = if (rotation % 2 == 0) height else width
    private val scale = minOf(w.toDouble() / across, h.toDouble() / down)
    private val left = (w - across * scale) / 2
    private val top = (h - down * scale) / 2
    val lastColumn get() = across - 1
    val lastRow get() = down - 1

    fun contains(x: Float, y: Float) = x >= left && y >= top && x < left + across * scale && y < top + down * scale
    fun column(x: Float) = ((x - left) / scale).roundToInt().coerceIn(0, across - 1)
    fun row(y: Float) = ((y - top) / scale).roundToInt().coerceIn(0, down - 1)
    fun x(x: Float, y: Float) = when (rotation) {
        1 -> width - 1 - row(y); 2 -> width - 1 - column(x); 3 -> row(y); else -> column(x)
    }
    fun y(x: Float, y: Float) = when (rotation) {
        1 -> column(x); 2 -> height - 1 - row(y); 3 -> height - 1 - column(x); else -> row(y)
    }

    companion object {
        /** OrientationEventListener counts clockwise, Display.getRotation() the other way. Ignore flat and diagonal readings. */
        fun posture(degrees: Int): Int {
            if (degrees !in 0..359 || degrees % 90 in 31..59) return -1
            return ((360 - degrees + 45) / 90) % 4
        }

        /** Physical PPI when Android reports plausible xdpi/ydpi, falling back to logical densityDpi. */
        fun physicalPpi(xdpi: Float, ydpi: Float, densityDpi: Int): Int {
            val valid = xdpi in 100f..800f && ydpi in 100f..800f && maxOf(xdpi, ydpi) / minOf(xdpi, ydpi) < 1.5f
            return if (valid) ((xdpi + ydpi) / 2f).roundToInt() else densityDpi.coerceIn(120, 640)
        }

        /** Default logical desktop height (dp) for HarmonyOS PC: 600 dp minimum on phones, ~160 dp/inch on tablets. The home screen of a tablet's HarmonyOS needs 800: with less its lowest icons lie under the dock. */
        fun pcBaseSize(shortPx: Int, ppi: Int, tablet: Boolean = false): Int {
            val phys = if (shortPx > 0 && ppi in 100..800) (shortPx * 160f / ppi).roundToInt() else 600
            return maxOf(if (tablet) 800 else 600, ((phys + 10) / 20) * 20)
        }

        /** The four desktop space choices (large text, usual/auto, wide, widest) scaled for this screen. */
        fun pcSizes(shortPx: Int, ppi: Int, tablet: Boolean = false): List<String> {
            val base = pcBaseSize(shortPx, ppi, tablet)
            fun step(m: Float) = (((base * m) + 10f) / 20f).toInt() * 20
            return listOf("${step(if (tablet) 0.9f else 0.8f)}", "auto", "${step(1.2f)}", "${step(1.4f)}")
        }

        /** Which of the four is marked: "usual" was kept as a number before it became "auto". */
        fun pcChoice(shortPx: Int, ppi: Int, setting: String, tablet: Boolean = false): String =
            if (setting !in pcSizes(shortPx, ppi, tablet) && setting.toIntOrNull() == pcBaseSize(shortPx, ppi, tablet)) "auto" else setting

        /** Resolve Settings.SIZE ("auto" or numeric dp height) to the <dpi> in display_manager_config.xml. */
        fun pcDpi(shortPx: Int, ppi: Int, setting: String, tablet: Boolean = false): Int {
            val size = setting.toIntOrNull()?.coerceAtLeast(300) ?: pcBaseSize(shortPx, ppi, tablet)
            return (shortPx * 160f / size).roundToInt().coerceIn(80, 640)
        }
    }
}
