<p align="center"><img src="docs/header.svg" alt="Droidmony" width="880"></p>

<p align="center"><b>English</b> | <a href="README.ja.md">日本語</a></p>

Droidmony runs HarmonyOS as an ordinary Android app. HarmonyOS' own programs run directly on the phone's processor, and Droidmony connects them to its screen, sound, cameras and network.

> [!IMPORTANT]
> **Only Snapdragon phones are supported for now.** MediaTek, Exynos, Tensor and Kirin do not work, because the graphics driver is for Adreno GPUs.

> [!WARNING]
> This is an early version. Do not keep anything in it that you cannot afford to lose.

## Features

- Several HarmonyOS containers side by side, each made from a HUAWEI update package
- GPU acceleration at up to 120 fps, with HarmonyOS' glass effects
- Sound, microphone, video, cameras and network
- Installing HAP packages, unsigned ones included
- On-screen PC keyboard, performance overlay, logs, root shell and recovery

## Requirements

- Snapdragon phone (arm64, Adreno GPU)
- Android 12 or later
- 13 to 22 GB of free storage

| Phone | Status |
|---|---|
| Galaxy S26 (Snapdragon, Adreno 840) | Works |
| Xiaomi 14 Ultra (Snapdragon 8 Gen 3) | Started up to the setup guide; not tested further |

| HarmonyOS | Version |
|---|---|
| Pura 70 Pro+ | 7.0.0.107 |
| MateBook Pro | 7.0.0.105 |

## Getting started

There is no ready-made APK yet: [build it](docs/building.md) and install it. Then create a container in the app, from an update package you have or by letting the app download one. No firmware is included in this repository.

Swipe down with three fingers to open Droidmony's menu over HarmonyOS. In landscape, swipe in from the left.

## Not working

- Downloads from AppGallery
- Calls, SMS, Bluetooth, location and NFC
- HUAWEI's own camera processing (XMAGE), portrait and night mode

## Documentation

- [Building](docs/building.md)
- [How it works](docs/how-it-works.md)

## License

[Apache License 2.0](LICENSE). Third-party work is listed in [THIRD_PARTY.md](THIRD_PARTY.md). The approach was inspired by [iDroid](https://github.com/tiann/iDroid); no code is shared.

Droidmony is not affiliated with Huawei or Google. HarmonyOS and HUAWEI are trademarks of Huawei. The Android robot is reproduced or modified from work created and shared by Google and used according to terms described in the [Creative Commons 3.0 Attribution License](https://creativecommons.org/licenses/by/3.0/).
