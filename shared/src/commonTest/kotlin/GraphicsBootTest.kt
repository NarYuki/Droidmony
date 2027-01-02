package droidmony

import kotlin.test.Test
import kotlin.test.assertEquals

class GraphicsBootTest {
    private val fallback = "persist.rosen.disableddgr.enabled=1\n"

    @Test fun matchesHardwareEvenWhenSocOnlySaysKirin() {
        assertEquals(fallback, Graphics.bootParameters(true, true, "kirin9000E", "kirin", ""))
        assertEquals(fallback, Graphics.bootParameters(true, true, "unknown", " Kirin 9000E ", ""))
    }

    @Test fun leavesOtherGpusAndFirmwareAlone() {
        val params = "sample.key=2\r\n"
        for (chip in listOf("kirin990", "kirin9000", "kirin9000s", "kirin9000e2", "kirin", "unknown")) {
            assertEquals(params, Graphics.bootParameters(true, true, chip, chip, params))
        }
        assertEquals(params, Graphics.bootParameters(true, false, "kirin9000E", "kirin", params))
        assertEquals(params, Graphics.bootParameters(false, true, "kirin9000E", "kirin", params))
    }

    @Test fun respectsExplicitRendererAndOptOut() {
        for (setting in listOf("persist.rosen.disableddgr.enabled = 0", "persist.sys.graphic.GpuApitype=2", "persist.sys.graphic.GpuApitype=1")) {
            val params = "other.key=abc\n  $setting\r\n"
            assertEquals(params, Graphics.bootParameters(true, true, "kirin9000E", "kirin", params))
        }
    }

    @Test fun preservesCommentsAndNeverDuplicatesFallback() {
        val params = "# persist.rosen.disableddgr.enabled=0\r\nother.key=a=b"
        val result = Graphics.bootParameters(true, true, "kirin9000E", "kirin", params)
        assertEquals(fallback + params, result)
        assertEquals(result, Graphics.bootParameters(true, true, "kirin9000E", "kirin", result))
    }

    @Test fun rewritesGpuApiOnKirin9000Phone() {
        val firmware = "sample.key=2\r\npersist.sys.graphic.GpuApitype=2\r\nother.key=abc"
        val fixed = "sample.key=2\r\npersist.sys.graphic.GpuApitype=1\r\nother.key=abc"
        assertEquals(fixed, Graphics.fixPhoneGpuApi(firmware, false, true, "kirin9000", ""))
        assertEquals(fixed, Graphics.fixPhoneGpuApi(firmware, false, true, " Kirin9000 ", ""))
        assertEquals(fixed, Graphics.fixPhoneGpuApi(firmware, false, true, "kirin9000", "other.key=abc"))
        assertEquals(fixed, Graphics.fixPhoneGpuApi(fixed, false, true, "kirin9000", ""))
    }

    @Test fun leavesOtherDevicesAndExplicitRendererAlone() {
        val firmware = "persist.sys.graphic.GpuApitype=2\n"
        for (chip in listOf("kirin990", "kirin9000E", "kirin9000s", "kirin", "unknown")) {
            assertEquals(firmware, Graphics.fixPhoneGpuApi(firmware, false, true, chip, ""))
        }
        assertEquals(firmware, Graphics.fixPhoneGpuApi(firmware, false, false, "kirin9000", ""))
        assertEquals(firmware, Graphics.fixPhoneGpuApi(firmware, true, true, "kirin9000", ""))
        for (setting in listOf("persist.rosen.disableddgr.enabled = 0", "persist.sys.graphic.GpuApitype=2", "persist.sys.graphic.GpuApitype=1")) {
            assertEquals(firmware, Graphics.fixPhoneGpuApi(firmware, false, true, "kirin9000", "  $setting\r\n"))
        }
        assertEquals("persist.sys.graphic.GpuApitype=20\n", Graphics.fixPhoneGpuApi("persist.sys.graphic.GpuApitype=20\n", false, true, "kirin9000", ""))
    }
}
