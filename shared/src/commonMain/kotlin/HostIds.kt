package droidmony

/** Match split firmware HDF host declarations to Droidmony's host entries. */
object HostIds {
    private val permitted = setOf(
        "power_host", "audio_host", "composer_host", "allocator_host",
        "pin_auth_host", "user_auth_host", "wifi_host", "wpa_host",
        "riladapter_host", "dcamera_host", "vibrator_host", "location_host"
    )
    private val allowedImport = Regex("^/chip_prod/etc/init(?:\\.hw)?/hdf_devhost/[A-Za-z0-9_-]+\\.cfg$")
    fun imports(root: String): List<String> {
        return try {
            val m = Json.parse(root) as? Map<*, *> ?: return emptyList()
            (m["import"] as? List<*>)?.mapNotNull { it as? String }
                ?.filter { allowedImport.matches(it) }?.distinct()?.take(128) ?: emptyList()
        } catch (_: Exception) { emptyList() }
    }

    fun rewrite(overlay: String, configurations: List<String>): String {
        val found = mutableMapOf<String, List<String>>()
        val conflict = mutableSetOf<String>()
        for (raw in configurations) {
            val map = try { Json.parse(raw) as? Map<*, *> } catch (_: Exception) { null } ?: continue
            for (v in (map["services"] as? List<*>) ?: emptyList<Any>()) {
                val row = v as? Map<*, *> ?: continue
                val name = row["name"] as? String ?: continue
                val parts = row["path"] as? List<*> ?: continue
                if (parts.any { it !is String }) continue
                val path = parts.filterIsInstance<String>()
                if (name !in permitted || path.size < 5 || path[0] != "/vendor/bin/hdf_devhost"
                    || path[1] != "-i" || path[2].toIntOrNull()?.let { it in 0..65535 } != true
                    || path[3] != "-n" || path[4] != name) continue
                val normalized = path.take(5)
                val old = found[name]
                if (old != null && old != normalized) conflict.add(name) else found[name] = normalized
            }
        }
        for (name in conflict) found.remove(name)
        if (found.isEmpty()) return overlay
        val root = try { Json.parse(overlay) as? Map<*, *> } catch (_: Exception) { null } ?: return overlay
        val services = root["services"] as? List<*> ?: return overlay
        var changed = false
        val updated = services.map { value ->
            val row = value as? Map<*, *> ?: return@map value
            val name = row["name"] as? String ?: return@map value
            val existing = row["path"] as? List<*> ?: return@map value
            val replacement = found[name] ?: return@map value
            if (existing.firstOrNull() != "/vendor/bin/hdf_devhost" || existing == replacement) return@map value
            changed = true
            val copy = LinkedHashMap<String, Any?>()
            for ((k,v) in row) if (k is String) copy[k]=v
            copy["path"]=replacement
            copy
        }
        if (!changed) return overlay
        val result = LinkedHashMap<String, Any?>()
        for ((k,v) in root) if (k is String) result[k]=v
        result["services"]=updated
        return Json.write(result)
    }
}
