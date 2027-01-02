package droidmony

/** The renderer and driver settings to apply before HarmonyOS starts. */
object Graphics {
    private const val DISABLE_DDGR = "persist.rosen.disableddgr.enabled"
    private const val GPU_API = "persist.sys.graphic.GpuApitype"
    private val GPU_API_2 = Regex("(?m)^(${Regex.escape(GPU_API)}=)2([ \\t]*\\r?)$")

    /** On the Kirin 9000E's Mali-G78, DDGR leaves holes in glyphs and icons.
     * MateBook sets GpuApitype before msh.para is read. Use the firmware's
     * Vulkan fallback switch instead, unless the user chose a renderer. */
    fun bootParameters(pc: Boolean, mali: Boolean, hardware: String, soc: String, custom: String): String {
        if (!pc || !mali) return custom
        // On the WGRR-W19, SOC_MODEL is just "kirin" but HARDWARE is "kirin9000E".
        fun kirin9000e(name: String) = name.trim().replace(" ", "").equals("kirin9000e", ignoreCase = true)
        if (!kirin9000e(hardware) && !kirin9000e(soc)) return custom
        if (Params.parse(custom).any { (key, _) -> key == DISABLE_DDGR || key == GPU_API }) return custom
        return "$DISABLE_DDGR=1\n$custom"
    }

    /** On Huawei P50 Pro (JAD-AL50, Kirin 9000 / Mali-G78), the HarmonyOS 7
     * firmware's hw_defaults.para sets GpuApitype=2 and parts of the UI render
     * corrupted. It is read before msh.para, so rewrite the firmware copies to 1.
     * A renderer or GpuApitype chosen in the container parameters is kept. */
    fun fixPhoneGpuApi(content: String, pc: Boolean, mali: Boolean, hardware: String, custom: String): String {
        if (pc || !mali || !hardware.trim().equals("kirin9000", ignoreCase = true)) return content
        if (Params.parse(custom).any { (key, _) -> key == DISABLE_DDGR || key == GPU_API }) return content
        return content.replace(GPU_API_2) { "${it.groupValues[1]}1${it.groupValues[2]}" }
    }

    /** On Tensor G3 and G4 (Mali-G715, kbase 1.38) only the first stream in a group runs.
     * Give each subqueue its own group or vkCreateDevice times out on the second one. */
    fun separate(soc: String) = soc == "Tensor G3" || soc == "Tensor G4"

    /** `apart`: the user wants a group for each subqueue on another Mali as well. */
    fun environment(soc: String, mali: Boolean, apart: Boolean = false, adrenoHint: () -> Int): Map<String, String> = when {
        mali && (apart || separate(soc)) -> mapOf("PANVK_KBASE_TILER_IR" to "0")
        adrenoHint() == 1 -> mapOf("FD_DEV_FEATURES" to "enable_tp_ubwc_flag_hint=1")
        else -> emptyMap()
    }
}
