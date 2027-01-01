package droidmony

import kotlin.test.*

class DesktopTest {
    @Test fun optIn() {
        val c = Settings("kind=pc")
        assertFalse(c.external)
        assertEquals("off", c[Settings.EXTERNAL])
        assertEquals("auto", c[Settings.EXTERNAL_HEIGHT])
        c[Settings.EXTERNAL] = "desktop"
        assertTrue(c.external)
        assertFalse(c.trackpad)
        c[Settings.EXTERNAL] = "pad"
        assertTrue(Settings(c.toString()).trackpad)
        assertFalse(Fleet.beside(Device("d1", c), "Copy").external)
        assertTrue(c.trackpad)
        for (kind in listOf("tablet", "phone")) {
            c[Settings.KIND] = kind
            assertFalse(c.external)
            assertFalse(c.trackpad)
        }
        c[Settings.KIND] = "pc"
        c[Settings.EXTERNAL] = "unknown"
        assertFalse(c.external)
    }

    @Test fun plugAndUnplug() {
        assertEquals(0, Desktop.target(false, 7, listOf(7)))
        assertEquals(7, Desktop.target(true, 0, listOf(7)))
        assertEquals(0, Desktop.target(true, 7, emptyList()))
        assertEquals(0, Desktop.target(true, 0, listOf(7, 8)))
        assertEquals(8, Desktop.target(true, 8, listOf(7, 8)))
    }

    @Test fun resolution() {
        assertEquals(3840 to 2160, Desktop.panel(3840, 2160, "auto"))
        assertEquals(1920 to 1080, Desktop.panel(3840, 2160, "1080"))
        assertEquals(2580 to 1080, Desktop.panel(3440, 1440, "1080"))
        assertEquals(1280 to 720, Desktop.panel(1280, 720, "2160"))
    }

    @Test fun bootBeforeHdmi() {
        val settings = Settings("kind=pc")
        val phone = 2670 to 1200
        val hdmi = 1920 to 1080
        fun boot(last: Pair<Int, Int>) = Desktop.bootPanel(settings, phone, false, last)
        assertEquals(phone, boot(hdmi))
        settings[Settings.EXTERNAL] = "pad"
        assertEquals(hdmi, boot(0 to 0))
        assertEquals(2560 to 1440, boot(2560 to 1440))
        assertEquals(hdmi, Desktop.bootPanel(settings, hdmi, true, 3440 to 1440))
        settings[Settings.EXTERNAL_HEIGHT] = "1080"
        assertEquals(hdmi, boot(3840 to 2160))
        assertEquals(hdmi, Desktop.bootPanel(settings, 3840 to 2160, true, hdmi))
        settings[Settings.EXTERNAL] = "off"
        assertEquals(phone, boot(hdmi))
        assertFalse(settings.has(Settings.EXTERNAL))
    }

    private val events = mutableListOf<String>()
    private val pad = Trackpad({ x, y -> events += "move $x $y" }, { events += "wheel $it" },
        { i, down -> events += "$i $down" })

    @Test fun taps() {
        pad.begin(12f, 23f); pad.update(1, 13f, 22f, 1800); pad.end()
        pad.begin(0f, 0f); pad.second(4f, 6f); pad.end()
        assertEquals(listOf("0 true", "0 false", "1 true", "1 false"), events)
    }

    @Test fun dragAndDisconnect() {
        pad.begin(0f, 0f)
        assertTrue(pad.hold())
        pad.update(1, 4f, -2f, 1800)
        pad.cancel(); pad.end()
        assertEquals(listOf("0 true", "move 12 -6", "0 false"), events)
    }

    @Test fun scrollWithoutClickOrJump() {
        pad.begin(0f, 0f); pad.second(20f, 48f)
        assertFalse(pad.hold())
        pad.update(2, 20f, 36f, 1800)
        pad.update(2, 20f, 0f, 1800)
        pad.update(1, 150f, 30f, 1800)
        pad.end()
        assertEquals(listOf("wheel -2"), events)
    }

    @Test fun movementCancelsHold() {
        pad.begin(0f, 0f); pad.update(1, 20f, 4f, 1200)
        assertFalse(pad.hold())
        pad.end()
        pad.begin(0f, 0f); pad.cancel(); pad.end()
        assertEquals(listOf("move 40 8"), events)
    }

    @Test fun rotationCancelsDragAndRestartsAtNewOrigin() {
        pad.begin(100f, 200f)
        assertTrue(pad.hold())
        pad.cancel()
        pad.update(1, 200f, 100f, 1920)
        pad.end()
        pad.begin(200f, 100f)
        pad.update(1, 205f, 100f, 1920)
        pad.end()
        assertEquals(listOf("0 true", "0 false", "move 16 0"), events)
    }
}
