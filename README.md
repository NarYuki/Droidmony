<p align="center">
  <img src="docs/header.svg" alt="Droidmony" width="880">
</p>

<p align="center">
  An app that runs HarmonyOS on Android phones, without root or a virtual machine.
</p>

<p align="center">
  <a href="#getting-started">Getting started</a> ·
  <a href="#how-it-works">How it works</a> ·
  <a href="docs/building.md">Build</a> ·
  <a href="README.ja.md">日本語</a>
</p>

---

Droidmony starts HUAWEI's own HarmonyOS 7 on your Android phone. Its programs run directly on the phone's CPU, and Droidmony's runtime takes the kernel's place. Besides the HarmonyOS of the Pura 70 Pro+, it also runs the desktop one of the MateBook Pro.

> **Work in progress.** Expect rough edges. Only Snapdragon phones are supported for now.

## What it can do

- **Several containers.** Keep the phone's and the desktop's HarmonyOS side by side, each with its own apps and data.
- **GPU graphics.** The interface, its glass effects and WebGL are drawn by the phone's GPU, on 120 Hz screens too.
- **Sound and cameras.** HarmonyOS uses the phone's speaker, microphone and cameras.
- **In step with your phone.** Network, SIM status, battery, clock and time zone follow Android.
- **Install `.hap` apps.** Unsigned ones too: Droidmony signs them on the phone.
- **Change what is inside.** Edit the model and serial number, open a root shell, read the logs, or start HUAWEI's own recovery.
- **Three-finger menu.** Swipe down for the on-screen PC keyboard, the performance overlay and power options. A button on the screen can open it too.

## How it works

Each HarmonyOS process is an ordinary Linux process inside the app. What Android's kernel lacks, and the system calls an app may not make, are handled by Droidmony's runtime.

Graphics go to the phone's GPU through Mesa's Turnip driver, with a layer added for HarmonyOS. Drivers of Droidmony's own connect the display, touch, sound, video, cameras, Wi-Fi and SIM to Android.

More in [docs/how-it-works.md](docs/how-it-works.md).

## Getting started

1. [Build the APK](docs/building.md) and install it.
2. Open Droidmony and lift the limits on battery and processes in its setup. HarmonyOS runs more than 100 processes.
3. Create a container. The app downloads the firmware from HUAWEI's server (7 GB, or 12 GB for the desktop), or takes an update package you already have.
4. Start it, and go through the setup guide.

Android 12 and Linux 4.19 or newer are needed. Making a container needs 13 GB of free storage, or 22 GB for the desktop.

## Known issues

- AppGallery cannot download apps, because it only trusts HUAWEI's own hardware. Signing in with a HUAWEI ID works.
- No calls, SMS, Bluetooth, location or NFC.

## Taking part

Faults, requests and reports on phones are welcome as [issues](https://github.com/NarYuki/Droidmony/issues/new/choose), questions in the [discussions](https://github.com/NarYuki/Droidmony/discussions). [CONTRIBUTING.md](CONTRIBUTING.md) says how, also for pull requests. Please report security problems [in private](SECURITY.md).

## Legal

Droidmony is an independent project, not affiliated with or endorsed by Huawei or Google. HarmonyOS, HUAWEI, Pura, MateBook and AppGallery are trademarks of Huawei; Android is a trademark of Google LLC. This repository contains no HUAWEI firmware.

The Android robot is reproduced or modified from work created and shared by Google and used according to terms described in the [Creative Commons 3.0 Attribution License](https://creativecommons.org/licenses/by/3.0/).

## License

[AGPL-3.0](LICENSE). Other people's work stays under its own license: [THIRD_PARTY.md](THIRD_PARTY.md).

## Acknowledgements

Droidmony was inspired by [iDroid](https://github.com/tiann/iDroid). Our heartfelt thanks to its authors.
