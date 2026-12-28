<p align="center"><img src="docs/header.svg" alt="Droidmony" width="880"></p>

[日本語](README.ja.md)

Droidmony is an Android app that runs HUAWEI's HarmonyOS 7 on an Android phone with no root, flashing, or virtual machine. It is in early development and only supports Snapdragon phones (Adreno GPUs) on Android 12 or later.

## What works

- Two firmwares: Pura 70 Pro+ (phone interface) and MateBook Pro (desktop interface), with multiple containers each keeping its own system, apps, and data.
- Graphics via Mesa's Turnip Vulkan driver, extended for HarmonyOS, including glass effects.
- Sound, microphone, video playback, cameras, and network through Android; battery, time, time zone, and SIM status follow Android.
- HAP package installation from the app, signing unsigned packages on the phone.
- Per container: change model name and serial number, open a root shell, read logs, start HUAWEI's recovery.
- Three-finger swipe down (from the left in landscape) opens Droidmony's menu: on-screen PC keyboard, performance overlay, power.

## How to try it

There is no APK download yet; build it following [docs/building.md](docs/building.md). The repository contains no HUAWEI firmware.

Disable Android's child process limit in Developer options (HarmonyOS uses over 100 processes). Creating a container downloads firmware from HUAWEI's server (7 GB phone, 12 GB desktop) or uses an update package you have. Free storage needed: 13 GB (22 GB desktop).

## What does not work yet

- AppGallery downloads (requires a certificate only HUAWEI devices have; HUAWEI ID sign-in works).
- Calls, SMS, Bluetooth, location, NFC.

## How it works

HarmonyOS programs run directly on the phone's arm64 CPU. Droidmony's runtime answers the system calls that Android refuses to apps or that HarmonyOS needs answered differently. Technical details are in [docs/how-it-works.md](docs/how-it-works.md).

## Licence

Licensed under the [Apache License 2.0](LICENSE). Other people's work is listed in [THIRD_PARTY.md](THIRD_PARTY.md). The idea comes from [iDroid](https://github.com/tiann/iDroid); its code is not used. Not affiliated with Huawei or Google; product names are trademarks of their owners.

The Android robot is reproduced or modified from work created and shared by Google and used according to terms described in the [Creative Commons 3.0 Attribution License](https://creativecommons.org/licenses/by/3.0/).
