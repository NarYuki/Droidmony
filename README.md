<img src="docs/icon.svg" width="96" alt="">

# Droidmony

[日本語](README.ja.md)

Runs HarmonyOS as an ordinary app on an arm64 Android phone: no virtual machine, no root, no unlocked boot loader. HarmonyOS' own programs run directly on the phone's processor; a small runtime plays the parts of the kernel that an Android app may not use, and drivers of its own hand screen, touch, sound, video, camera, Wi-Fi and SIM over to Android.

**No firmware is contained here.** You bring the update package of a HUAWEI device, or let the app load it from Huawei's update server.

> Early version. It has been used on one phone model; expect rough edges, and do not keep anything in it that you cannot lose.

## What works
Tried on a Galaxy S26 (Snapdragon, Adreno 840, Android 17) with HarmonyOS 7.0 of the Pura 70 Pro+ and of the MateBook Pro:

| | |
|---|---|
| Home screen, system apps, themes, full glass | yes, up to 120 pictures a second |
| Touch, keyboard, mouse, a computer's keyboard on the screen | yes (outside devices: tried with made-up input only) |
| Sound, microphone, video decoding and encoding | yes |
| Web pages, WebGL | yes |
| Camera: ultra wide to 100x, films | yes, with Droidmony's own colours; portrait, night and pro mode take ordinary photos |
| Wi-Fi, state of both SIMs, time, battery | follow Android |
| Calls, SMS, Bluetooth, location, NFC | no |
| HUAWEI ID | signing in and Cloud worked; **downloads from AppGallery do not**: they need a certificate that Huawei puts into its own devices |
| HAP packages, also unsigned ones | installed from Droidmony |
| HDR | on trial, switched off at first |

On a Xiaomi 14 Ultra an earlier version reached the first page of the setup guide; nothing beyond that was tried.

## The app
Several containers side by side (phone and computer editions), made from a file or a download; live picture of the running one; performance overlay; logs; root shell; files; network view; model, serial number, parameters; recovery and factory reset with the firmware's own program. Three fingers from the top (from the left when the phone lies on its side) open a menu over HarmonyOS, with the on-screen keyboard in it.

## Needs
* Android 12 or later on arm64, with a Qualcomm Adreno GPU (`/dev/kgsl-3d0`)
* free storage while a container is made: 13 GB (phone) or 21.5 GB (computer), and 12 to 13 GB of it stay in use
* Android limits an app's child processes ("phantom processes", 32) and HarmonyOS has more than 100. On the test phone this limit was already off; with it on Droidmony is untested.

## Build
[docs/building.md](docs/building.md). In short: `sh tools/sysroot.sh`, `sh drivers/mesa/mesa.sh`, `sh chip/build.sh`, `sh build.sh all`.

## Where things are
| Folder | What |
|---|---|
| `app/` | the Android app: pages (Compose, Material 3 Expressive), the screen HarmonyOS runs in, recovery |
| `shared/` | what the app decides, without Android: firmware, containers, identity, HAP signing, logs, keyboard; with tests |
| `native/` | Android's side of screen, sound, video, camera, terminal; reader of firmware images |
| `runtime/` | the kernel's parts: system calls, binder, paths, users, devices, network |
| `drivers/` | HarmonyOS' side of the hardware, and the patch for Mesa |
| `protocol/` | what `native/` and `drivers/` say to each other |
| `chip/` | the security chip as software |
| `overlay/` | files laid over a firmware's |
| `docs/` | [how it works](docs/how-it-works.md), [building](docs/building.md) |

## Safety
* HarmonyOS runs with the rights of this one app. It cannot reach other apps, and it can end only its own processes.
* The security chip is software: whoever can read the app's files can read its keys. Its certificates are signed by a CA of its own that says "not a Huawei device" in every name.
* File signatures and SELinux are answered, not enforced, inside HarmonyOS.

## Licence
Apache License 2.0, see [LICENSE](LICENSE); parts of others: [THIRD_PARTY.md](THIRD_PARTY.md). The method follows [iDroid](https://github.com/tiann/iDroid); none of its code is used. The Android robot is reproduced or modified from work created and shared by Google and used according to terms described in the [Creative Commons 3.0 Attribution License](https://creativecommons.org/licenses/by/3.0/).

HarmonyOS, HUAWEI, Pura, MateBook and AppGallery are trademarks of Huawei. This project has no connection with Huawei. Whether you may use a firmware this way depends on its licence and the law where you live.
