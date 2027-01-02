package moe.n4tsu.ash

import android.content.Context
import android.os.Process
import java.io.File
import java.util.concurrent.Executors

/** Keeps Android's navigation gestures out of the way while a container runs, through Shizuku. */
object NavigationLock {
    private val worker = Executors.newSingleThreadExecutor { r -> Thread(r, "nav-gestures").apply { isDaemon = true } }
    private val guard = Any()
    private var wanted = false

    private fun file(c: Context) = File(c.filesDir, "devices/nav.lock")
    private fun snapshot(c: Context): String = Store.read(file(c)).lines().let { if (it.size < 2) "" else it.drop(1).joinToString("\n").trim() }

    @JvmStatic fun lock(c: Context) {
        val f = file(c)
        val old = snapshot(c)
        synchronized(guard) {
            if (wanted) return
            wanted = true
            if (old.isNotEmpty()) {
                val pid = Store.read(f).substringBefore('\n').trim().toIntOrNull()
                if (pid != Process.myPid()) Store.write(f, Process.myPid().toString() + "\n" + old)
                return
            }
        }
        worker.execute {
            val snap = (try { ShizukuBridge.withService { it.lockNavigationGestures() } } catch (_: Throwable) { null }).orEmpty()
            if (snap.isEmpty()) return@execute
            synchronized(guard) {
                if (wanted) try { Store.write(f, Process.myPid().toString() + "\n" + snap) } catch (_: Throwable) { }
                else try { ShizukuBridge.withBoundService { it.restoreNavigationGestures(snap) } } catch (_: Throwable) { }
            }
        }
    }

    @JvmStatic @JvmOverloads fun unlock(c: Context, fast: Boolean = false) {
        synchronized(guard) { wanted = false }
        val f = file(c)
        val snap = snapshot(c)
        if (snap.isEmpty()) {
            if (f.exists()) f.delete()
            return
        }
        if (fast) {
            val ok = (try { ShizukuBridge.withBoundService { it.restoreNavigationGestures(snap) } } catch (_: Throwable) { null }) == true
            if (ok) {
                synchronized(guard) { if (!wanted) f.delete() }
                return
            }
        }
        worker.execute {
            val ok = (try { ShizukuBridge.withService { it.restoreNavigationGestures(snap) } } catch (_: Throwable) { null }) == true
            if (ok) synchronized(guard) { if (!wanted) file(c).delete() }
        }
    }

    @JvmStatic fun recover(c: Context) {
        val f = file(c)
        val t = Store.read(f)
        if (t.isEmpty()) return
        val pid = t.substringBefore('\n').trim().toIntOrNull()
        if (pid != null && File("/proc/$pid").exists()) return
        unlock(c)
    }
}
