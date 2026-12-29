import droidmony.Firmware
import droidmony.Settings
import java.io.File
import java.nio.file.Files
import kotlin.test.Test
import kotlin.test.assertEquals
import kotlin.test.assertFalse
import kotlin.test.assertTrue

class WatchTest {
    private fun firmware(type: String): File {
        val root = Files.createTempDirectory("watch").toFile(); val p = File(root, "sys_prod/etc/param"); p.mkdirs()
        File(p, "a.para").writeText("const.product.name=x\nconst.product.devicetype=$type\n"); return root
    }

    @Test fun kinds() {
        assertEquals("watch", Firmware.kind(firmware("wearable")))
        assertEquals("watch", Firmware.kind(firmware("watch")))
        assertEquals("pc", Firmware.kind(firmware("2in1")))
        assertEquals("phone", Firmware.kind(firmware("phone")))
        assertEquals("phone", Firmware.kind(Files.createTempDirectory("none").toFile()))
    }

    @Test fun settings() {
        val s = Settings("kind=watch\n"); assertTrue(s.watch); assertFalse(s.pc); assertEquals("466", s[Settings.WATCH_SIZE])
        assertFalse(Settings().watch)
    }

    @Test fun offer() {
        val o = Firmware.offers.first { it.kind == "watch" }
        assertTrue("NIZ-AL00CN" in o.model.split(';')); assertEquals(2, o.extras.size)
        assertTrue(o.extras.any { "preload" in it } && o.extras.any { "cust" in it })
        assertTrue(Firmware.room("watch").first < Firmware.room("phone").first)
    }
}
