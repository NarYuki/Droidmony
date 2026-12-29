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
    }
}
