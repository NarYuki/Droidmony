package moe.n4tsu.ash

import android.app.Activity
import android.app.ActivityManager
import android.app.Application
import android.os.Bundle
import android.os.Handler
import android.os.Looper
import android.os.SystemClock
import android.util.Log
import droidmony.Settings

/**
 * Applies the in-app Screen pinning switch to Droidmony's own HarmonyOS screen (Main) through Android's
 * user-confirmed lock task. Kept outside Main.java so the whole pinning behaviour lives in one place.
 */
object ScreenPin : Application.ActivityLifecycleCallbacks {
    private val h = Handler(Looper.getMainLooper())
    private var screen: Main? = null
    private var awaiting = false
    private var wasLocked = false
    private var askedAt = 0L

    fun install(app: Application) {
        app.registerActivityLifecycleCallbacks(this) // Main lives in the default process; :home only has Home/Menu
    }

    private fun wanted(a: Activity): Boolean = try { Store.app(a).on(Settings.SCREEN_PIN) } catch (e: Exception) { false }

    private fun write(a: Activity, on: Boolean) {
        try { Store.app(a, Settings.SCREEN_PIN, if (on) "1" else "0") }
        catch (e: Exception) { Log.w("msh", "screen pin state", e) }
    }

    private fun locked(a: Activity): Boolean {
        val am = a.getSystemService(ActivityManager::class.java) ?: return false
        return am.lockTaskModeState != ActivityManager.LOCK_TASK_MODE_NONE
    }

    private fun again(ms: Long) {
        h.removeCallbacks(poll)
        h.postDelayed(poll, ms)
    }

    private fun start(a: Main) {
        if (a.isFinishing || a.isDestroyed || a.isInPictureInPictureMode) return
        try {
            awaiting = true
            askedAt = SystemClock.uptimeMillis()
            a.startLockTask()
        } catch (e: Exception) {
            awaiting = false
            Log.w("msh", "screen pin", e)
            write(a, false)
        }
    }

    private fun stop(a: Main) {
        try { a.stopLockTask() } catch (e: Exception) { Log.w("msh", "screen pin", e) }
    }

    private val poll = object : Runnable {
        override fun run() {
            val a = screen ?: return
            if (a.isFinishing || a.isDestroyed) { screen = null; return }
            val isLocked = locked(a)
            var want = wanted(a)
            if (isLocked) {
                awaiting = false
                wasLocked = true
                if (!want) stop(a)
            } else if (wasLocked) {
                // The user left pinning with Android's own gesture: respect that and turn the switch off.
                wasLocked = false
                if (want) { write(a, false); want = false }
                awaiting = false
            }
            if (want && !isLocked) {
                if (awaiting) {
                    if (a.hasWindowFocus() && SystemClock.uptimeMillis() - askedAt >= 3000) {
                        awaiting = false
                        write(a, false) // Android's confirmation was dismissed without pinning
                    } else { again(400); return }
                } else if (a.hasWindowFocus() && !a.isInPictureInPictureMode) start(a)
            } else if (!want) awaiting = false
            again(1000)
        }
    }

    override fun onActivityResumed(activity: Activity) {
        if (activity !is Main) return
        screen = activity
        awaiting = false
        wasLocked = locked(activity)
        again(350)
    }

    override fun onActivityPaused(activity: Activity) {
        if (activity === screen) h.removeCallbacks(poll)
    }

    override fun onActivityDestroyed(activity: Activity) {
        if (activity === screen) { h.removeCallbacks(poll); screen = null; awaiting = false; wasLocked = false }
    }

    override fun onActivityCreated(activity: Activity, savedInstanceState: Bundle?) {}
    override fun onActivityStarted(activity: Activity) {}
    override fun onActivityStopped(activity: Activity) {}
    override fun onActivitySaveInstanceState(activity: Activity, outState: Bundle) {}
}
