package droidmony

import kotlin.test.*
import droidmony.Hotspot.Action.*

class HotspotTest {
    @Test fun onlyActiveSharingAcceptsClientCounts() {
        val h = Hotspot()
        assertNull(h.clientCount(1))
        h.observed(false)
        assertEquals(REQUEST, h.request(true, 10))
        assertNull(h.clientCount(1))
        h.observed(true)
        assertEquals("0\n", h.clientCount(0))
        assertEquals("1\n", h.clientCount(1))
        assertEquals("0\n", h.clientCount(0))
        h.observed(false)
        assertNull(h.clientCount(1))
    }

    @Test fun aggregateCountCannotOverflowAnonymousSlotsOrDriveTheSwitch() {
        val h = Hotspot()
        h.observed(false)
        assertEquals(REQUEST, h.request(true, 10))
        assertEquals("on=1 local 2\n", h.completed(true, true))
        assertNull(h.clientCount(-1))
        assertNull(h.clientCount(256))
        assertEquals("255\n", h.clientCount(255))
        assertNull(h.observed(true))
        assertEquals(REQUEST, h.request(false, 2000))
        assertEquals("on=0 local 3\n", h.completed(false, true))
        assertNull(h.clientCount(0))
    }

    @Test fun optInIsPerContainerAndIndependentOfSimSupport() {
        for (kind in listOf("phone", "tablet", "pc")) {
            val original = Device("first", Settings("kind=$kind\n"))
            assertFalse(Hotspot.requested(original.conf, 37))
            original.conf[Settings.HOTSPOT] = "1"
            val saved = Settings(original.conf.toString())
            assertTrue(Hotspot.requested(saved, 36))
            assertFalse(Hotspot.requested(saved, 35))
            val shared = Fleet.beside(original, "Second")
            assertFalse(Hotspot.requested(shared, 37))
            assertFalse(shared.has(Settings.HOTSPOT))
            shared[Settings.HOTSPOT] = "1"
            original.conf[Settings.HOTSPOT] = "0"
            assertTrue(Hotspot.requested(shared, 37))
            assertFalse(Hotspot.requested(original.conf, 37))
            assertFalse(Hotspot.requested(Fleet.beside(Device("second", shared), "Third"), 37))
        }
    }

    @Test fun changingContainersDoesNotCarryOverPendingCommands() {
        val first = Hotspot()
        val second = Hotspot()
        first.observed(false)
        assertEquals(REQUEST, first.request(true, 10))
        assertEquals(WAIT, second.request(false, 20))
        assertEquals("on=1 host 1\n", second.observed(true))
        assertEquals("on=1 local 2\n", first.completed(true, true))
        assertEquals(REQUEST, second.request(false, 30))
    }

    @Test fun waitForAndroidThenFollowWithoutEcho() {
        val h = Hotspot()
        assertEquals(WAIT, h.request(false, 20))
        assertEquals("on=1 host 1\n", h.observed(true))
        assertEquals(ALREADY, h.request(true, 10))
        assertNull(h.observed(true))
        assertEquals("on=0 host 2\n", h.observed(false))
        assertEquals(ALREADY, h.request(false, 20))
    }
    @Test fun onlyOneRequestAndOneAcknowledgement() {
        val h = Hotspot()
        h.observed(false)
        assertEquals(REQUEST, h.request(true, 10))
        assertEquals(WAIT, h.request(false, 20))
        assertEquals("on=1 local 2\n", h.observed(true))
        assertNull(h.completed(true, true))
        assertEquals(REQUEST, h.request(false, 20))
        assertEquals("on=0 local 3\n", h.completed(false, true))
        assertNull(h.observed(false))
    }
    @Test fun failuresReconcileAndLateRepliesCannotUndoAnExternalChange() {
        val h = Hotspot()
        h.observed(true)
        assertEquals(REQUEST, h.request(false, 20))
        assertEquals("on=1 host 2\n", h.completed(false, false))
        assertEquals(REQUEST, h.request(false, 20))
        h.observed(false)
        assertEquals("on=1 host 4\n", h.observed(true))
        assertNull(h.completed(false, true))
        assertEquals(ALREADY, h.request(true, 10))
    }
    @Test fun mirrorRollbackDoesNotStopTheHostOrLoop() {
        val h = Hotspot()
        h.observed(true)
        assertEquals(ALREADY, h.request(true, 100))
        assertEquals(RECONCILE, h.request(false, 240))
        assertEquals("on=1 host 2\n", h.retry())
        assertEquals(ALREADY, h.request(true, 1520))
        assertEquals(RECONCILE, h.request(false, 1900))
        assertNull(h.retry())
        assertEquals(REQUEST, h.request(false, 2650))
        assertEquals("on=0 local 3\n", h.completed(false, true))
    }
    @Test fun disabledByDefaultAndGuestMayUndoItsOwnStartImmediately() {
        assertFalse(Settings().on(Settings.HOTSPOT))
        val h = Hotspot()
        h.observed(false)
        assertEquals(REQUEST, h.request(true, 150))
        h.observed(true)
        assertEquals(REQUEST, h.request(false, 200))
    }
}
