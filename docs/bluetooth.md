# Bluetooth, and a way to it

State 2026-12-29. Bluetooth is not part of a container: the list of what is not supported yet names it next to NFC, location and the motion sensors. This page says where it is missing, what the firmware asks of a driver, and how it could be brought in without root and without touching HUAWEI's firmware.

## Where it is missing

A container starts the driver manager for sound, the screen, the allocator, the security chip, Wi-Fi, the modem and the cameras (`overlay/vendor_etc/init.msh.cfg`). There is no bluetooth host among them, and nothing in `drivers/build.sh` builds one. So HarmonyOS' bluetooth service starts, asks its driver manager for a controller, and gets nothing; the switch stays where it is.

Wi-Fi was bridged by taking the place of the vendor's own pieces: `libwifi_hal_hw.z.so` and `libwpa.z.so` are ours, and they tell HarmonyOS about the one network Android is already on. A container does not own the radio; it repeats what Android says. Bluetooth cannot be done that way, because a bluetooth stack does not ask "which device are you on" — it drives a controller itself.

## What the firmware asks of a driver

On the Pura 70 Pro+ the chain is short. The bluetooth service (`/system/bin/sa_main /system/profile/bluetooth_service.json`) speaks to a controller through the HCI interface, which an HDF device host publishes with a driver of its own. Below the interface there is one vendor library that does the hardware: it opens a character device of the handset's own combo chip and does nothing else — no control calls, no sockets, no firmware loading. Everything above it, from HCI packets up to RFCOMM, belongs to HarmonyOS and needs no work.

So the whole of Bluetooth hangs on one thing a container does not have: a byte stream that carries HCI packets, in both directions, as if a controller were behind it. Note that a wish for bluetooth is not a wish for a radio. What is missing is a controller to talk to; which radio serves it is a separate question.

## A way to it

Three pieces, each useful on its own:

| Piece | What it does | Needs |
|---|---|---|
| HCI packets | A controller in reach of an ordinary app | A USB bluetooth adapter, through `UsbManager` |
| The stream into a container | A socket at `dev/msh/bt` in the container's folder, served by the app | Nothing of the runtime; `dev/msh` is already written to from the app |
| The vendor library | Ours instead of the firmware's: it connects to that socket and hands the stream up | The names and the call order the firmware's interface actually uses |

The vendor library is the only HarmonyOS-side file to write, and it is small. The interface it must fill is a table of a size and three calls; the calls it is given in this firmware are few, and each can be read off what the interface library does with it.

A USB adapter is the point worth arguing. Android gives an app no access to the controller its own stack drives, and the calls an app may make stop at GATT — no ACL, therefore no L2CAP and no RFCOMM, and HiCar and every other handset link begins with an insecure RFCOMM connection. A dongle is a controller of its own, so it neither fights Android's stack nor needs any privilege.

## What could go wrong first

- **The kernel may hold the dongle.** If `btusb` is bound to the adapter, an app cannot claim its interface, and Android offers no way to detach it. This decides the whole approach and can be tried in an afternoon: reset the controller and see whether its answer comes back.
- **Some adapters do not speak HCI over USB.** Old CSR parts use a private protocol instead; the architecture would stay, the transport would not.
- **HiCar's authentication is a separate wall.** Even with a controller, an app's links are only as good as the certificates behind them; this page does not claim that part.

## How it would arrive

One subject at a time, and nothing merged that was not tried on a phone:

1. An adapter's HCI answers an app. (No change to Droidmony.)
2. The stream reaches a container, and the bluetooth switch can be moved.
3. The container sees an adapter, and an advertising phone shows up in a scan.
4. An insecure RFCOMM connection to a head unit answers.

Steps 1 and 2 are the whole risk. Steps 3 and 4 are work.

## Not tried on a phone

Nothing on this page has been run on a phone yet: no adapter was at hand, and the container has no bluetooth host to test against.
