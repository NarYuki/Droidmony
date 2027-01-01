package moe.n4tsu.ash

import android.app.Activity
import android.content.pm.ActivityInfo
import android.content.res.Configuration
import android.graphics.Typeface
import android.graphics.drawable.GradientDrawable
import android.hardware.display.DisplayManager
import android.os.Bundle
import android.view.*
import android.widget.*
import androidx.core.view.WindowCompat
import droidmony.Trackpad
import kotlin.math.roundToInt

/** A separate phone task in Main's process. Leaving it keeps the desktop on the monitor. */
class DeskPad : Activity() {
    private var host: Main? = null
    private var monitorId = Display.INVALID_DISPLAY
    private val listener = object : DisplayManager.DisplayListener {
        override fun onDisplayAdded(id: Int) = Unit
        override fun onDisplayChanged(id: Int) = Unit
        override fun onDisplayRemoved(id: Int) { if (id == monitorId) finishAndRemoveTask() }
    }
    private lateinit var keyboard: Keys
    private lateinit var area: View
    private lateinit var name: TextView
    val typing get() = keyboard.shown

    private val pad = Trackpad(
        { dx, dy -> host?.padMove(dx, dy) },
        { steps -> host?.padScroll(steps) },
        { button, pressed -> host?.padButton(button, pressed) }
    )
    private val hold = Runnable { if (pad.hold()) area.performHapticFeedback(HapticFeedbackConstants.LONG_PRESS) }

    private val directions = listOf(
        R.string.auto to ActivityInfo.SCREEN_ORIENTATION_FULL_SENSOR,
        R.string.pad_landscape to ActivityInfo.SCREEN_ORIENTATION_SENSOR_LANDSCAPE,
        R.string.pad_portrait to ActivityInfo.SCREEN_ORIENTATION_SENSOR_PORTRAIT
    )

    private fun rotation(anchor: View) {
        PopupMenu(this, anchor).apply {
            directions.forEachIndexed { i, (label, orientation) ->
                menu.add(1, i, i, label).isChecked = requestedOrientation == orientation
            }
            menu.setGroupCheckable(1, true, true)
            setOnMenuItemClickListener {
                val orientation = directions[it.itemId].second
                getPreferences(MODE_PRIVATE).edit().putInt("orientation", orientation).apply()
                requestedOrientation = orientation
                true
            }
            show()
        }
    }

    override fun onCreate(state: Bundle?) {
        super.onCreate(state)
        requestedOrientation = getPreferences(MODE_PRIVATE).getInt("orientation", ActivityInfo.SCREEN_ORIENTATION_FULL_SENSOR)
        val density = resources.displayMetrics.density
        fun dp(n: Int) = (n * density).roundToInt()
        val base = getColor(android.R.color.system_neutral1_900)
        val ink = getColor(android.R.color.system_neutral1_50)
        val accent = getColor(android.R.color.system_accent1_200)
        val onAccent = getColor(android.R.color.system_accent1_900)
        fun shape(color: Int, radius: Int) = GradientDrawable().apply {
            setColor(color); cornerRadius = dp(radius).toFloat()
        }
        val frame = FrameLayout(this).apply {
            setBackgroundColor(base)
            setOnApplyWindowInsetsListener { v, insets ->
                val edge = insets.getInsets(WindowInsets.Type.systemBars() or WindowInsets.Type.displayCutout())
                v.setPadding(edge.left, edge.top, edge.right, edge.bottom)
                insets
            }
        }
        WindowCompat.setDecorFitsSystemWindows(window, false)
        val column = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            setPadding(dp(14), dp(8), dp(14), dp(12))
        }
        frame.addView(column, FrameLayout.LayoutParams(-1, -1))
        val bar = LinearLayout(this).apply { gravity = Gravity.CENTER_VERTICAL }
        name = TextView(this).apply {
            textSize = 17f; setTextColor(ink); setTypeface(typeface, Typeface.BOLD)
            maxLines = 2; ellipsize = android.text.TextUtils.TruncateAt.END
            setPadding(dp(8), 0, dp(6), 0)
        }
        bar.addView(name, LinearLayout.LayoutParams(0, -2, 1f))
        fun action(label: Int, filled: Boolean = false, click: (View) -> Unit) = Button(this).apply {
            setText(label); isAllCaps = false; textSize = 15f
            setTextColor(if (filled) onAccent else accent)
            setPadding(dp(12), 0, dp(12), 0)
            minWidth = dp(48); minimumWidth = dp(48)
            val color = if (filled) accent else base
            background = android.graphics.drawable.RippleDrawable(
                android.content.res.ColorStateList.valueOf(0x40777777), shape(color, 24), null)
            setOnClickListener(click)
        }
        bar.addView(action(R.string.pad_rotate, click = ::rotation))
        bar.addView(action(R.string.keyboard) {
            keyboard.show(!typing)
            host?.devices()
        })
        bar.addView(action(R.string.close) { finishAndRemoveTask() })
        column.addView(bar, LinearLayout.LayoutParams(-1, dp(56)))
        area = TextView(this).apply {
            gravity = Gravity.CENTER
            background = shape(getColor(android.R.color.system_neutral1_800), 26)
            setTextColor(getColor(android.R.color.system_neutral2_200))
            setText(R.string.external_help)
            textSize = 15f; setLineSpacing(dp(5).toFloat(), 1f)
            setPadding(dp(14), 0, dp(14), 0)
            setOnTouchListener { _, event -> gesture(event) }
        }
        column.addView(area, LinearLayout.LayoutParams(-1, 0, 1f))
        val clicks = LinearLayout(this).apply { layoutDirection = View.LAYOUT_DIRECTION_LTR }
        listOf(R.string.external_left, R.string.external_right).forEachIndexed { index, label ->
            val key = action(label, true) { host?.let { it.padButton(index, true); it.padButton(index, false) } }
            clicks.addView(key, LinearLayout.LayoutParams(0, -1, 1f).apply { if (index == 1) leftMargin = dp(8) })
        }
        column.addView(clicks, LinearLayout.LayoutParams(-1, dp(54)).apply { topMargin = dp(8) })
        keyboard = Keys(this, Store.say(this)) { code, down -> host?.typed(code, down) }
        frame.addView(keyboard, FrameLayout.LayoutParams(-1, -1))
        setContentView(frame)
    }

    override fun onStart() {
        super.onStart()
        val main = Main.now
        val display = main?.display
        if (main == null || main.isFinishing || main.id != intent.getStringExtra("device") ||
            !main.conf.external || display == null || !display.isValid || display.displayId == Display.DEFAULT_DISPLAY) {
            Toast.makeText(this, R.string.external_inactive, Toast.LENGTH_SHORT).show()
            finishAndRemoveTask()
            return
        }
        name.text = getString(R.string.external_size, display.name, Main.panelW, Main.panelH)
        monitorId = display.displayId
        getSystemService(DisplayManager::class.java).registerDisplayListener(listener, null)
        host = main
        main.controller = this
        main.devices()
    }

    private fun gesture(e: MotionEvent): Boolean {
        val d = resources.displayMetrics.density
        val count = e.pointerCount
        val x = (if (count == 2) (e.x + e.getX(1)) / 2 else e.x) / d
        val y = (if (count == 2) (e.y + e.getY(1)) / 2 else e.y) / d
        when (e.actionMasked) {
            MotionEvent.ACTION_DOWN -> {
                pad.begin(x, y)
                area.postDelayed(hold, ViewConfiguration.getLongPressTimeout().toLong())
            }
            MotionEvent.ACTION_POINTER_DOWN -> {
                area.removeCallbacks(hold)
                if (count == 2) pad.second(x, y) else pad.cancel()
            }
            MotionEvent.ACTION_MOVE -> pad.update(count, x, y, Main.panelW)
            MotionEvent.ACTION_UP -> { area.removeCallbacks(hold); pad.end() }
            MotionEvent.ACTION_CANCEL -> { area.removeCallbacks(hold); pad.cancel() }
        }
        return true
    }

    override fun dispatchKeyEvent(event: KeyEvent): Boolean {
        if (event.device?.isExternal == true && event.keyCode != KeyEvent.KEYCODE_BACK &&
            event.keyCode != KeyEvent.KEYCODE_HOME && event.keyCode != KeyEvent.KEYCODE_POWER &&
            host?.dispatchKeyEvent(event) == true) return true
        return super.dispatchKeyEvent(event)
    }

    private fun releaseInput() {
        area.removeCallbacks(hold)
        pad.cancel()
        keyboard.letGo()
        host?.release()
    }

    override fun onConfigurationChanged(newConfig: Configuration) {
        super.onConfigurationChanged(newConfig)
        if (!::area.isInitialized || !::keyboard.isInitialized) return
        releaseInput()
        window.decorView.requestApplyInsets()
        keyboard.requestLayout()
    }

    override fun onPause() {
        releaseInput()
        super.onPause()
    }

    override fun onStop() {
        getSystemService(DisplayManager::class.java).unregisterDisplayListener(listener)
        host?.let { if (it.controller === this) { it.controller = null; it.devices() } }
        host = null
        super.onStop()
    }
}
