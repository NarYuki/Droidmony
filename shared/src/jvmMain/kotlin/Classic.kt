package droidmony

import java.security.SecureRandom

/**
 * HarmonyOS' connection to a classic device: headphones, a keyboard, a mouse. Android pairs with the device and uses it; no app can take its place there.
 * So HarmonyOS gets the pairing (Core Specification, volume 2 part F 4.2), a device without services of its own, and the sound and the keys through the phone.
 */
internal class Classic(val handle: Int, val address: String, private val radio: Radio, private val event: (Int, ByteArray) -> Unit, private val send: (Int, ByteArray) -> Unit) {
    private val raw = Hci.raw(address); private var asked = false; private var rest = ByteArray(0); private var channels = HashMap<Int, Int>()
    private fun told(code: Int, f: Bytes.() -> Unit) = event(code, Bytes().apply(f).done())
    private fun known(status: Int) = told(0x06) { u8(status).u16(handle) }

    /** HarmonyOS wants to be sure of the device: with the key of an earlier pairing, else by a new one. */
    fun prove() = event(0x17, raw)
    fun key(has: Boolean) { if (!has) event(0x31, raw) else known(if (radio.bonded(address)) 0 else 6) }
    fun abilities(wish: Int) { told(0x32) { raw(raw).of(3, 0, wish) }; told(0x33) { raw(raw).of(0, 0, 0, 0) } } // it has neither screen nor keys: nothing to compare here, Android asks where needed
    fun agreed(yes: Boolean) { asked = true; if (!yes) paired(false) else if (radio.bonded(address)) paired(true) else radio.pair(address, true) }
    /** Android is done. */
    fun paired(ok: Boolean) { if (!asked) return; asked = false; told(0x36) { u8(if (ok) 0 else 5).raw(raw) }; if (ok) told(0x18) { raw(raw).raw(ByteArray(16).also { SecureRandom().nextBytes(it) }).u8(4) }; known(if (ok) 0 else 5) }

    // ---- data: volume 3 part A and B ----
    fun data(first: Boolean, b: ByteArray) { rest = if (first) b else rest + b; if (rest.size < 4 || rest.size < 4 + rest.u16(0)) return
        val p = rest.copyOfRange(4, 4 + rest.u16(0)); val channel = rest.u16(2); rest = ByteArray(0); if (channel == 1) signals(p) else channels[channel]?.let { services(it, p) } }
    private fun signal(code: Int, id: Int, vararg v: Int) = send(1, Bytes().of(code, id).u16(2 * v.size).apply { v.forEach { u16(it) } }.done())
    private fun signals(p: ByteArray) { var i = 0; while (i + 4 <= p.size) { val id = p.u8(i + 1); val at = i + 4; val n = p.u16(i + 2); when (p.u8(i)) {
        2 -> { val its = p.u16(at + 2); if (p.u16(at) != 1) signal(3, id, 0, its, 2, 0) else { val ours = 0x40 + channels.size; channels[ours] = its; signal(3, id, ours, its, 0, 0); signal(4, 1, its, 0) } } // only its list of services can be asked
        4 -> channels[p.u16(at)]?.let { signal(5, id, it, 0, 0) }
        6 -> { channels[p.u16(at)] = 0; signal(7, id, p.u16(at), p.u16(at + 2)) }
        8 -> signal(9, id)
        10 -> if (p.u16(at) == 2) signal(11, id, 2, 0, 0, 0) else signal(11, id, p.u16(at), 1) }; i = at + n } }
    /** The list of services is empty. */
    private fun services(its: Int, p: ByteArray) { if (its == 0) return; val a = when (p.u8(0)) { 2 -> bytes(3, p.u8(1), p.u8(2), 0, 5, 0, 0, 0, 0, 0); 6 -> bytes(7, p.u8(1), p.u8(2), 0, 5, 0, 2, 0x35, 0, 0); else -> bytes(1, p.u8(1), p.u8(2), 0, 2, 0, 2) }; send(its, a) }
}
