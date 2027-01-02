import droidmony.WifiScan
import droidmony.WifiScanCache
import kotlin.test.*

class WifiScanCacheTest {
    private val alias = "ExD029F87E"
    private val masked = WifiScan.parseCmdScanLine("00:11:22:**:**:55 5745 -50 3.5 $alias   [ESS]")!!
    private val other = WifiScan.Ap("Cafe", "10:11:22:33:44:55", 2412, -60, 0, 4)
    private val cache = WifiScanCache()

    @Test fun maskedRadiosShareOneConnection() {
        val second = WifiScan.parseCmdScanLine("22:33:44:**:**:55 2462 -59 4.0 $alias   [ESS]")!!
        assertNull(cache.connected("Example", 0))
        assertEquals(WifiScan.formatScan(listOf(other)), cache.scan(WifiScan.formatScan(listOf(masked, second, other))))
        assertEquals("", cache.scan(WifiScan.formatScan(listOf(masked))))
        assertTrue(cache.hasData)
    }

    @Test fun nameArrivesAfterScan() {
        val scan = WifiScan.formatScan(listOf(masked, other))
        assertEquals(scan, cache.scan(scan))
        assertEquals(scan, cache.connected(WifiScan.UNKNOWN, 0))
        assertEquals(WifiScan.formatScan(listOf(other)), cache.connected("Example", 0))
        assertNull(cache.connected("Example", 0))
        assertEquals(scan, cache.connected("Other", 0))
        assertEquals("", cache.scan(""))
        assertFalse(cache.hasData)
        assertNull(cache.connected("Example", 0))
    }

    @Test fun preserveUnrelatedNetworks() {
        cache.connected("Example", 0)
        for (ap in listOf(masked.copy(bssid = other.bssid), masked.copy(bssid = "02:6d:73:00:00:01"),
                masked.copy(sec = 2), masked.copy(ssid = "ExD029F87F"), masked.copy(ssid = "Example"))) {
            val scan = WifiScan.formatScan(listOf(ap))
            assertEquals(scan, cache.scan(scan))
        }
        val sameName = WifiScan.formatScan(listOf(masked.copy(bssid = other.bssid)))
        assertEquals(sameName, cache.scan(sameName + WifiScan.formatScan(listOf(masked))))
    }
}
