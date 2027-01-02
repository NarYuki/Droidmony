package moe.n4tsu.ash

import android.nfc.cardemulation.HostApduService
import android.os.Bundle

/**
 * Android's card emulation as a proxy: a reader taps this phone, Android gives the APDUs to this service,
 * they travel through the made-up NFC controller to HarmonyOS' HCE service, and its answer goes back the same way.
 */
class NfcHce : HostApduService() {
    override fun processCommandApdu(commandApdu: ByteArray?, extras: Bundle?): ByteArray = Nfc.hce(commandApdu ?: ByteArray(0)) ?: SW
    override fun onDeactivated(reason: Int) { Nfc.hceGone() }

    companion object {
        /** ISO 7816 "file not found": nothing in HarmonyOS answered this AID (or Droidmony's NFC is not running). */
        private val SW = byteArrayOf(0x6A.toByte(), 0x82.toByte())
    }
}
