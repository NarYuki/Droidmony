package droidmony

/**
 * Android phones that Droidmony knows by what Android says they are (`Build.MODEL`, `Build.DEVICE`), so that a container of a firmware made for another phone still
 * knows the two screens of a phone that folds and what HarmonyOS should tell about the machine.
 * The screens are upright: outer (folded) and inner (unfolded), as pixels.
 */
object Devices {
    class Profile(val keys: List<String>, val name: String, val model: String, val brand: String, val maker: String, val outerW: Int, val outerH: Int, val innerW: Int, val innerH: Int)

    private val known = listOf(
        // Huawei Mate Xs 2 (PAL-AL00, outward folding, one panel: 1176 x 2480 folded, 2200 x 2480 unfolded)
        Profile(listOf("PAL-AL00", "HWPAL"), "HUAWEI Mate Xs 2", "PAL-AL00", "HUAWEI", "HUAWEI", 1176, 2480, 2200, 2480),
    )

    /** The profile of an Android device given as "MODEL,DEVICE" (or a single value); null if it is not one this app knows. */
    fun of(device: String): Profile? {
        val names = device.split(',').map { it.trim() }.filter { it.isNotEmpty() }
        if (names.isEmpty()) return null
        return known.firstOrNull { p -> p.keys.any { k -> names.any { it.equals(k, ignoreCase = true) } } }
    }

    /** Defaults of the identity fields ([Identity.fields]) for this Android device; empty if unknown. */
    fun identity(device: String): Map<String, String> {
        val p = of(device) ?: return emptyMap()
        return mapOf("device.name" to p.name, "device.model" to p.model, "device.brand" to p.brand, "device.maker" to p.maker)
    }

    /** outer width, outer height, inner width, inner height; null if unknown. */
    fun screens(device: String): IntArray? {
        val p = of(device) ?: return null
        return intArrayOf(p.outerW, p.outerH, p.innerW, p.innerH)
    }
}
