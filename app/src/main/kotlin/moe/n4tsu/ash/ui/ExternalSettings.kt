package moe.n4tsu.ash.ui

import android.hardware.display.DisplayManager
import android.os.Handler
import android.os.Looper
import androidx.compose.runtime.*
import androidx.compose.ui.platform.LocalContext
import droidmony.Device
import droidmony.Settings
import moe.n4tsu.ash.External
import moe.n4tsu.ash.R

@Composable internal fun ExternalSettings(d: Device, set: (String, String) -> Unit) {
    val c = LocalContext.current
    val live = LocalLive.current
    val supported = remember(c) { External.supported(c) }
    var screens by remember(c) { mutableStateOf(External.screens(c)) }
    DisposableEffect(c) {
        val manager = c.getSystemService(DisplayManager::class.java)
        val listener = object : DisplayManager.DisplayListener {
            override fun onDisplayAdded(id: Int) { screens = External.screens(c) }
            override fun onDisplayRemoved(id: Int) { screens = External.screens(c) }
            override fun onDisplayChanged(id: Int) { screens = External.screens(c) }
        }
        manager.registerDisplayListener(listener, Handler(Looper.getMainLooper()))
        screens = External.screens(c)
        onDispose { manager.unregisterDisplayListener(listener) }
    }
    val status = when {
        !supported -> t(R.string.external_unavailable)
        screens.isEmpty() -> t(R.string.external_waiting)
        screens.size > 1 -> t(R.string.external_multiple)
        else -> screens.first().name
    }
    Group(t(R.string.external_title), if (supported) t(R.string.external_note) else null) {
        choice(R.drawable.ic_laptop_mac, status, listOf("off" to t(R.string.off),
            "desktop" to t(R.string.external_desktop), "pad" to t(R.string.external_pad)),
            d.conf[Settings.EXTERNAL], enabled = supported) { set(Settings.EXTERNAL, it) }
        if (supported && d.conf.external) {
            val limits = listOf("1080", "1440", "2160").map { it to t(R.string.external_lines, it) }
            choice(R.drawable.ic_fullscreen, t(R.string.external_height), listOf("auto" to t(R.string.auto)) + limits,
                d.conf[Settings.EXTERNAL_HEIGHT]) { set(Settings.EXTERNAL_HEIGHT, it) }
            if (live.on(d.id) && screens.isNotEmpty())
                tap(R.drawable.ic_keyboard, t(R.string.external_open_pad)) { External.pad(c, d.id) }
        }
    }
}
