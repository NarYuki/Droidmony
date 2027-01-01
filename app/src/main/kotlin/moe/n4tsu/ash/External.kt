package moe.n4tsu.ash

import android.app.ActivityManager
import android.app.ActivityOptions
import android.content.Context
import android.content.Intent
import android.content.pm.PackageManager
import android.hardware.display.DisplayManager
import android.os.Bundle
import android.util.Log
import android.view.Display
import android.view.WindowManager
import android.widget.Toast
import droidmony.Desktop
import droidmony.Settings

/** Main owns the single HarmonyOS panel. Move its task, never start a second runtime. */
object External {
    fun panel(main: Main, w: Int, h: Int, onMonitor: Boolean): Pair<Int, Int> {
        val s = main.conf
        val window = w to h
        if (!s.external || !supported(main)) return window
        // A monitor belongs to the host phone. Keep its size out of the container.
        val prefs = main.getSharedPreferences("monitor", Context.MODE_PRIVATE)
        val last = prefs.getInt("width", 0) to prefs.getInt("height", 0)
        if (onMonitor && window != last)
            prefs.edit().putInt("width", w).putInt("height", h).apply()
        return Desktop.bootPanel(s, window, onMonitor, last)
    }

    fun supported(c: Context) = c.packageManager.hasSystemFeature(PackageManager.FEATURE_ACTIVITIES_ON_SECONDARY_DISPLAYS)

    fun screens(c: Context): List<Display> {
        if (!supported(c)) return emptyList()
        val am = c.getSystemService(ActivityManager::class.java)
        val intent = Intent(c, Main::class.java)
        return c.getSystemService(DisplayManager::class.java)
            .getDisplays(DisplayManager.DISPLAY_CATEGORY_PRESENTATION).filter { d ->
                d.displayId != Display.DEFAULT_DISPLAY && d.isValid && d.flags and Display.FLAG_PRIVATE == 0 &&
                    try { am.isActivityStartAllowedOnDisplay(c, d.displayId, intent) }
                    catch (_: SecurityException) { false }
            }
    }

    private fun target(c: Context, current: Int, s: Settings): Int =
        Desktop.target(s.external, current, if (s.external) screens(c).map { it.displayId } else emptyList())

    fun options(id: Int): Bundle = ActivityOptions.makeBasic().setLaunchDisplayId(id).toBundle()
    private fun launch(c: Context, intent: Intent, id: Int): Boolean {
        try {
            c.startActivity(intent, options(id))
            return true
        } catch (e: RuntimeException) {
            if (e !is SecurityException && e !is IllegalArgumentException && e !is WindowManager.InvalidDisplayException) throw e
            Log.w("msh", "Cannot launch on display $id", e)
            Toast.makeText(c, R.string.external_failed, Toast.LENGTH_LONG).show()
            return false
        }
    }

    fun start(c: Context, intent: Intent, s: Settings) {
        if (s.external && !intent.getBooleanExtra("menu", false)) {
            val id = target(c, Display.DEFAULT_DISPLAY, s)
            if (id != Display.DEFAULT_DISPLAY && launch(c, intent, id)) return
        }
        c.startActivity(intent)
    }

    fun padIntent(c: Context, device: String) = Intent(c, DeskPad::class.java)
        .putExtra("device", device).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK)

    fun pad(c: Context, device: String) = launch(c, padIntent(c, device), Display.DEFAULT_DISPLAY)

    /** Called on the main thread, including after a configuration change or a missed hotplug. */
    class Route(private val main: Main) {
        private var requested = -1
        private var opened = -1
        private var enabled = false
        private val check = Runnable { update() }
        private val verify = Runnable {
            if (requested >= 0 && main.display?.displayId != requested && !main.isFinishing)
                Toast.makeText(main, R.string.external_failed, Toast.LENGTH_LONG).show()
            requested = -1
        }

        fun changed() {
            main.h.removeCallbacks(check)
            main.h.postDelayed(check, 200)
        }

        fun stop() {
            main.h.removeCallbacks(check)
            main.h.removeCallbacks(verify)
            requested = -1
        }

        private fun update() {
            if (!main.conf.pc || main.isFinishing || main.isDestroyed || main.inPip || !Main.inFront() ||
                Main.now !== main || main.menu || main.rec?.official == true) return
            if (!enabled && !main.conf.external) return
            enabled = main.conf.external
            val current = main.display?.displayId ?: return
            val next = target(main, current, main.conf)
            Running.external(main, current == next && next != Display.DEFAULT_DISPLAY)
            // A manually opened touchpad in desktop mode stays open through refresh-rate changes.
            if (current == Display.DEFAULT_DISPLAY || next != current || (opened >= 0 && !main.conf.trackpad)) {
                opened = -1
                main.controller?.finishAndRemoveTask()
            }
            if (next != current) {
                if (requested == next) return
                main.h.removeCallbacks(verify)
                val i = Intent(main, Main::class.java).putExtra("device", main.id).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK)
                requested = -1
                if (launch(main, i, next)) {
                    requested = next
                    main.h.postDelayed(verify, 1500)
                }
                return
            }
            requested = -1
            if (current != Display.DEFAULT_DISPLAY && main.conf.trackpad && current != opened &&
                main.answered.count == 0L && !main.refused && pad(main, main.id)) {
                opened = current
            }
        }
    }
}
