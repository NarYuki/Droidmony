package moe.n4tsu.ash

import android.content.Context
import android.os.FileObserver
import android.system.Os
import droidmony.*
import java.io.File
import java.io.IOException
import java.util.concurrent.Executors

/**
 * Apps straight from a computer, with one switch. HarmonyOS' own debugging service (hdcd) hands what "hdc install" and DevEco Studio send to "bm install", which it looks for in /usr/local/bin first; that folder
 * is empty in the firmware, so a small script of ours goes there. It lets the real bm try the package as it is. Only if HarmonyOS does not accept the signature, it leaves a note in /dev/msh/hdc; Droidmony signs the
 * package for debugging on this one container, and bm is asked again. Whether a computer may connect at all stays HarmonyOS' own question ("Trust this device?").
 */
object Computer {
    const val PORT = 8710
    private const val DIR = "dev/msh/hdc"; private const val TMP = "/data/local/tmp/"
    private val script = """
        #!/bin/sh
        # Droidmony (Computer.kt): what a computer sends with hdc is installed as it is; if HarmonyOS does not accept the signature, Droidmony signs it and it is tried once more
        B=/system/bin/bm; D=/$DIR
        [ "${'$'}1" = install ] && [ -d ${'$'}D ] || exec ${'$'}B "${'$'}@"
        A=${'$'}(${'$'}B "${'$'}@" 2>&1); R=${'$'}?
        case "${'$'}A" in
          *successfully*) echo "${'$'}A"; exit ${'$'}R;;
          *956825[7-9]*|*956826[0-5]*|*956832[0-9]*|*9568404*|*9568420*|*9568423*) ;;
          *) echo "${'$'}A"; exit ${'$'}R;;
        esac
        N=${'$'}D/${'$'}${'$'}; for a in "${'$'}@"; do echo "${'$'}a"; done > ${'$'}N.new && mv ${'$'}N.new ${'$'}N.ask
        i=0; while [ ! -e ${'$'}N.done ] && [ ${'$'}i -lt 1200 ]; do sleep 0.1; i=${'$'}((i+1)); done
        S=${'$'}(cat ${'$'}N.done 2>/dev/null); rm -f ${'$'}N.ask ${'$'}N.done
        [ "${'$'}S" = ok ] && exec ${'$'}B "${'$'}@"
        echo "${'$'}A"; echo "Droidmony: ${'$'}S"; exit 1
    """.trimIndent() + "\n"
    private val worker = Executors.newSingleThreadExecutor { Thread(it, "msh-hdc").apply { isDaemon = true } }
    private var eye: FileObserver? = null; private var on = false

    /** Before HarmonyOS starts, and when the switch is moved. Developer mode counts from the next start: without it there is no hdcd. */
    @JvmStatic fun prepare(c: Context, id: String, conf: Settings) { val root = Store.root(c, id); val notes = File(root, DIR); Main.wipe(notes); notes.delete(); if (!conf.on(Settings.HDC)) return
        val bm = File(root, "system/usr/local/bin/bm"); if (Store.read(bm) != script) { bm.parentFile!!.mkdirs(); val n = File(bm.path + ".new"); n.writeText(script); Os.chmod(n.path, 493); if (!n.renameTo(bm)) throw IOException("$bm") }
        if (!notes.mkdirs() && !notes.isDirectory) throw IOException("$notes"); Os.chmod(notes.path, 511); val dev = File(root, ".fake/proc/dsmm/developer"); if ("=true" !in Store.read(dev)) { dev.parentFile!!.mkdirs(); Store.write(dev, "const.security.developermode.state=true\n") } }

    /** Asked again and again while HarmonyOS runs: starts and ends the service as the switch says. HarmonyOS remembers wireless debugging over a restart but does not start it again, so it is always switched off and on. */
    @JvmStatic fun follow(c: Context, id: String, conf: Settings) { val want = conf.on(Settings.HDC); if (want == on) return; on = want; eye?.stopWatching(); eye = null
        try { prepare(c, id, conf) } catch (e: Exception) { android.util.Log.w("msh", "hdc", e); return }
        if (want) { val dir = File(Store.root(c, id), DIR); eye = object : FileObserver(dir, MOVED_TO) { override fun onEvent(event: Int, path: String?) { if (path != null && path.endsWith(".ask")) worker.execute { answer(c, id, File(dir, path)) } } }.also { it.startWatching() } }
        worker.execute { val r = Store.shell(c, id, "param set persist.hdc.mode.tcp disable; " + if (want) "sleep 1; param set persist.hdc.port $PORT; param set persist.hdc.mode.tcp enable" else "true"); android.util.Log.i("msh", "hdc ${if (want) "on" else "off"}: ${r.code}") } }
    /** HarmonyOS has ended: the next one is a new one. */
    @JvmStatic fun forget() { eye?.stopWatching(); eye = null; on = false }

    private fun answer(c: Context, id: String, ask: File) { val r = try { sign(c, id, Store.read(ask).lines()); "ok" } catch (e: Exception) { android.util.Log.w("msh", "hdc", e); (e.message ?: "$e").lines().first() }
        try { val t = File(ask.path.removeSuffix(".ask") + ".tmp"); t.writeText(r); t.renameTo(File(ask.path.removeSuffix(".ask") + ".done")) } catch (e: IOException) { android.util.Log.w("msh", "hdc", e) } }

    /** `words`: what bm was called with. DevEco Studio names its folder without the first stroke (data/local/tmp/...). */
    private fun sign(c: Context, id: String, words: List<String>) { val say = Store.say(c); val root = Store.root(c, id); val home = File(root, TMP).canonicalFile
        val files = words.map { "/" + it.trimStart('/') }.filter { it.startsWith(TMP) }.map { File(root, it).canonicalFile }.filter { it.startsWith(home) && it != home }.flatMap { if (it.isDirectory) it.listFiles()!!.toList() else listOf(it) }.filter { it.isFile && (it.name.endsWith(".hap", true) || it.name.endsWith(".hsp", true)) }.sortedBy { it.name }
        if (files.isEmpty()) throw IOException(say(R.string.no_hap_inside)); if (Store.conf(c, id).on(Settings.KEEP_SIG) && files.all { Signer.signed(it) }) throw IOException(say(R.string.original_signature_kept_failed))
        val udid = Regex("[0-9A-Fa-f]{64}").find(Store.shell(c, id, "bm get -u").text)?.value ?: throw IOException("bm get -u"); Installer.sign(c, id, files, udid) }
}
