<p align="center">
  <img src="docs/header.svg" alt="Droidmony" width="880">
</p>

<p align="center">
  Run the real HarmonyOS on Android, inside an ordinary app.<br>
  No flashing. No root. No virtual machine.
</p>

<p align="center">
  <a href="#getting-started">Getting started</a> ·
  <a href="#how-it-works">How it works</a> ·
  <a href="docs/building.md">Build</a> ·
  <a href="README.ja.md">日本語</a>
</p>

---

Droidmony boots HUAWEI's own HarmonyOS 7 firmware on your Android phone, up to the home screen and its apps. The code runs natively on the phone's arm64 CPU, and a small runtime stands in for the HarmonyOS kernel. It runs the HarmonyOS of the Pura 70 Pro+, and the desktop one of the MateBook Pro too.

> **Work in progress.** Expect rough edges. Only Snapdragon phones are supported for now.

## What it can do

- **Ordinary app.** Your Android system and its data stay untouched. Uninstall the app and everything is gone.
- **Native speed.** HarmonyOS runs directly on the CPU, with no instruction translation.
- **Real GPU graphics, up to 120 FPS.** The interface, its glass effects and WebGL are drawn by the phone's own GPU through Vulkan.
- **Phone or desktop.** Keep several containers side by side, each with its own system, apps and data.
- **Sound, microphone and cameras.** From ultra-wide to 100x zoom, photos and video.
- **In step with your phone.** Network, SIM status, battery, clock and time zone follow Android.
- **Install `.hap` apps.** Unsigned ones too: Droidmony signs them on the phone.
- **Full control.** Change the model and serial number, open a root shell, read the logs, or start HUAWEI's own recovery.
- **A menu over everything.** Swipe down with three fingers for the on-screen PC keyboard, the performance overlay and power options.

## How it works

Android phones and HUAWEI's devices share the arm64 architecture, so only the kernel has to be replaced.

- **The runtime plays the kernel.** System calls that Android does not allow, or that HarmonyOS expects to behave differently, are answered inside the app: binder, mounts, users, devices, network.
- **Real processes.** Every HarmonyOS process is a Linux process in the app's sandbox.
- **HarmonyOS' graphics on your GPU.** Mesa's Turnip driver, with a layer that adds what HarmonyOS expects from HUAWEI's GPU.
- **Drivers that talk to Android.** Display, touch, sound, video, camera, Wi-Fi and SIM are handed to Android's own services.

More in [docs/how-it-works.md](docs/how-it-works.md).

## Getting started

1. [Build the APK](docs/building.md) and install it.
2. In Android's Developer options, turn on **Disable child process restrictions**. HarmonyOS runs more than 100 processes.
3. Open Droidmony and create a container. The app downloads the firmware from HUAWEI's server (7 GB, or 12 GB for the desktop), or takes an update package you already have.
4. Start it, and go through the setup guide.

Making a container needs 13 GB of free storage, or 22 GB for the desktop.

## Known issues

- AppGallery cannot download apps, because it only trusts HUAWEI's own hardware. Signing in with a HUAWEI ID works.
- No calls, SMS, Bluetooth, location or NFC.

## Legal

Droidmony is an independent project, not affiliated with or endorsed by Huawei or Google. HarmonyOS, HUAWEI, Pura, MateBook and AppGallery are trademarks of Huawei; Android is a trademark of Google LLC. This repository contains no HUAWEI firmware.

The Android robot is reproduced or modified from work created and shared by Google and used according to terms described in the [Creative Commons 3.0 Attribution License](https://creativecommons.org/licenses/by/3.0/).

## License

[Apache License 2.0](LICENSE). Other people's work stays under its own license: [THIRD_PARTY.md](THIRD_PARTY.md). Inspired by [iDroid](https://github.com/tiann/iDroid), without using its code.
