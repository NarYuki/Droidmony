package droidmony

/** Android owns the radio. Guest requests are not state changes until confirmed by Android. */
class Hotspot {
    companion object {
        const val MIN_SDK = 36
        // Personal hotspot control does not depend on a guest SIM or its display orientation.
        fun requested(conf: Settings, sdk: Int) = sdk >= MIN_SDK && conf.on(Settings.HOTSPOT)
    }

    enum class Action { WAIT, ALREADY, REQUEST, RECONCILE }
    private var active: Boolean? = null
    private var pending: Boolean? = null
    private var serial = 0

    // On some firmware a failed AP startup sends REMOVE immediately after
    // ENABLE. Never let that tear down a hotspot Android just started.
    private var mirroringUntil = 0L
    private var retried = false

    val sharing: Boolean get() = active == true

    /** Only the aggregate count reaches the guest. Anonymous station slots use one byte. */
    fun clientCount(count: Int): String? =
        if (sharing && count in 0..255) "$count\n" else null

    fun request(enable: Boolean, now: Long): Action {
        if (active == null || pending != null) return Action.WAIT
        if (active == enable) {
            if (enable) mirroringUntil = now + 1000
            return Action.ALREADY
        }
        if (!enable && now < mirroringUntil) return Action.RECONCILE
        pending = enable
        return Action.REQUEST
    }

    /** A single retry per Android transition. Do not loop if the guest keeps failing. */
    fun retry(): String? {
        if (retried || active != true) return null
        retried = true
        return snapshot(false)
    }

    fun observed(enabled: Boolean): String? {
        if (active == enabled) return null
        active = enabled
        mirroringUntil = 0
        retried = false
        val echo = pending == enabled
        if (echo) pending = null
        return snapshot(echo)
    }

    /** The service also waits for a real interface callback. It may beat the app callback. */
    fun completed(enable: Boolean, success: Boolean): String? {
        if (pending != enable) return null
        pending = null
        if (success) active = enable
        return snapshot(success)
    }

    private fun snapshot(echo: Boolean): String {
        serial++
        return "on=" + (if (active == true) "1" else "0") + " " + (if (echo) "local" else "host") + " " + serial + "\n"
    }
}
