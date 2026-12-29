package droidmony

import kotlin.test.*

class HostIdsTest {
    private val overlay = """{"services":[{"name":"wifi_host","path":["/vendor/bin/hdf_devhost","-i","14","-n","wifi_host"],"uid":"wifi_host"},{"name":"wpa_host","path":["/vendor/bin/hdf_devhost","-i","15","-n","wpa_host"]}]}"""
    private fun service(id: String) = """{"services":[{"name":"wifi_host","path":["/vendor/bin/hdf_devhost","-i","$id","-n","wifi_host"]}]}"""
    @Test fun importsRejectTraversal() {
        val root = """{"import":["/chip_prod/etc/init/hdf_devhost/wifi_host.cfg","/chip_prod/etc/init.hw/hdf_devhost/ril_host.cfg","/chip_prod/etc/init/hdf_devhost/../evil.cfg"]}"""
        assertEquals(listOf("/chip_prod/etc/init/hdf_devhost/wifi_host.cfg", "/chip_prod/etc/init.hw/hdf_devhost/ril_host.cfg"), HostIds.imports(root))
    }
    @Test fun mapsOnlyKnownValidHosts() {
        val result = HostIds.rewrite(overlay, listOf(service("37")))
        assertTrue(result.contains("\"37\""))
        assertTrue(result.contains("\"15\""))
        assertTrue(result.contains("\"uid\": \"wifi_host\""))
        assertEquals(overlay, HostIds.rewrite(overlay, listOf(service("37"), service("38"))))
        assertEquals(overlay, HostIds.rewrite(overlay, listOf(service("-1"), "{}")))
    }
    @Test fun mapsP80UltraHostsAndNormalizesExtraArgs() {
        val p80Overlay = """{"jobs":[{"name":"pre-init","cmds":["export PATH /bin"]}],"services":[{"name":"composer_host","path":["/vendor/bin/hdf_devhost","-i","8","-n","composer_host"],"importance":-10},{"name":"allocator_host","path":["/vendor/bin/hdf_devhost","-i","9","-n","allocator_host"]},{"name":"riladapter_host","path":["/vendor/bin/hdf_devhost","-i","10","-n","riladapter_host"],"uid":"radio"},{"name":"vibrator_host","path":["/vendor/bin/hdf_devhost","-i","13","-n","vibrator_host"]},{"name":"location_host","ondemand":true,"path":["/vendor/bin/hdf_devhost","-i","17","-n","location_host"]},{"name":"wifi_host","path":["/vendor/bin/hdf_devhost","-i","14","-n","wifi_host"]},{"name":"wpa_host","path":["/vendor/bin/hdf_devhost","-i","15","-n","wpa_host"],"ondemand":true},{"name":"dcamera_host","path":["/vendor/bin/hdf_devhost","-i","19","-n","dcamera_host"]}]}"""
        val p80Fw = """{"services":[{"name":"composer_host","path":["/vendor/bin/hdf_devhost","-i","9","-n","composer_host","-p","-8","-s","2"]},{"name":"allocator_host","path":["/vendor/bin/hdf_devhost","-i","10","-n","allocator_host"]},{"name":"riladapter_host","path":["/vendor/bin/hdf_devhost","-i","11","-n","riladapter_host"]},{"name":"vibrator_host","path":["/vendor/bin/hdf_devhost","-i","14","-n","vibrator_host"]},{"name":"location_host","ondemand":true,"path":["/vendor/bin/hdf_devhost","-i","18","-n","location_host"]},{"name":"wifi_host","path":["/vendor/bin/hdf_devhost","-i","15","-n","wifi_host"]},{"name":"wpa_host","path":["/vendor/bin/hdf_devhost","-i","16","-n","wpa_host"]},{"name":"dcamera_host","path":["/vendor/bin/hdf_devhost","-i","40","-n","dcamera_host"]}]}"""
        val out = HostIds.rewrite(p80Overlay, listOf(p80Fw))
        val parsed = Json.parse(out) as Map<*, *>
        val svcs = (parsed["services"] as List<*>).associate { val m = it as Map<*, *>; m["name"] as String to m }
        assertEquals(listOf("/vendor/bin/hdf_devhost", "-i", "9", "-n", "composer_host"), svcs["composer_host"]!!["path"])
        assertEquals("-10", svcs["composer_host"]!!["importance"].toString())
        assertEquals(listOf("/vendor/bin/hdf_devhost", "-i", "10", "-n", "allocator_host"), svcs["allocator_host"]!!["path"])
        assertEquals(listOf("/vendor/bin/hdf_devhost", "-i", "11", "-n", "riladapter_host"), svcs["riladapter_host"]!!["path"])
        assertEquals("radio", svcs["riladapter_host"]!!["uid"])
        assertEquals(listOf("/vendor/bin/hdf_devhost", "-i", "14", "-n", "vibrator_host"), svcs["vibrator_host"]!!["path"])
        assertEquals(listOf("/vendor/bin/hdf_devhost", "-i", "18", "-n", "location_host"), svcs["location_host"]!!["path"])
        assertEquals(true, svcs["location_host"]!!["ondemand"])
        assertEquals(listOf("/vendor/bin/hdf_devhost", "-i", "15", "-n", "wifi_host"), svcs["wifi_host"]!!["path"])
        assertEquals(listOf("/vendor/bin/hdf_devhost", "-i", "16", "-n", "wpa_host"), svcs["wpa_host"]!!["path"])
        assertEquals(true, svcs["wpa_host"]!!["ondemand"])
        assertEquals(listOf("/vendor/bin/hdf_devhost", "-i", "40", "-n", "dcamera_host"), svcs["dcamera_host"]!!["path"])
        assertTrue(parsed["jobs"] is List<*>)
    }
    @Test fun mapsSplitLocationHost() {
        val ov = """{"services":[{"name":"location_host","ondemand":true,"path":["/vendor/bin/hdf_devhost","-i","17","-n","location_host"]}]}"""
        val locCfg = """{"services":[{"name":"location_host","ondemand":true,"path":["/vendor/bin/hdf_devhost","-i","20","-n","location_host"]}]}"""
        val out = HostIds.rewrite(ov, listOf("""{"import":["/chip_prod/etc/init/hdf_devhost/location_host.cfg"]}""", locCfg))
        val parsed = Json.parse(out) as Map<*, *>
        val svcs = (parsed["services"] as List<*>).associate { val m = it as Map<*, *>; m["name"] as String to m }
        assertEquals(listOf("/vendor/bin/hdf_devhost", "-i", "20", "-n", "location_host"), svcs["location_host"]!!["path"])
    }
}
