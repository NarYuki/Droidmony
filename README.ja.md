<p align="center"><img src="docs/header.svg" alt="Droidmony" width="880"></p>

<p align="center"><a href="README.md">English</a> | <b>日本語</b></p>

Droidmonyは、HarmonyOSを普通のAndroidアプリとして動かします。HarmonyOSのプログラムはスマホのCPUで直接動き、画面・音・カメラ・ネットワークはDroidmonyがつなぎます。仮想マシンもrootも不要です。

> [!IMPORTANT]
> **現状ではSnapdragon搭載スマホのみ対応しています。** グラフィックスドライバがAdreno GPU専用のため、MediaTek・Exynos・Tensor・Kirinでは動きません。

> [!WARNING]
> 初期バージョンです。消えて困るデータは入れないでください。

## 主な機能

- HUAWEIのアップデートファイルから、複数のHarmonyOSコンテナを作成・管理
- GPUによる描画（最大120fps）と、HarmonyOSのガラス表現
- 音、マイク、動画、カメラ、ネットワーク
- HAPのインストール（未署名も可）
- PC配列の画面キーボード、パフォーマンス表示、ログ、rootシェル、リカバリー

## 必要なもの

- Snapdragon搭載スマホ（arm64、Adreno GPU）
- Android 12以降
- 13〜22GBの空き容量

| スマホ | 状況 |
|---|---|
| Galaxy S26（Snapdragon、Adreno 840） | 動作 |
| Xiaomi 14 Ultra（Snapdragon 8 Gen 3） | 初期設定の画面まで起動。その先は未確認 |

| HarmonyOS | バージョン |
|---|---|
| Pura 70 Pro+ | 7.0.0.107 |
| MateBook Pro | 7.0.0.105 |

## はじめかた

APKはまだ配布していないので、[ビルド](docs/building.md)してインストールしてください。あとはアプリでコンテナを作成します。アップデートファイルは、手持ちのものを選ぶか、アプリからダウンロードできます。このリポジトリにファームウェアは含まれていません。

3本指で上からスワイプすると、HarmonyOSの上にDroidmonyのメニューが開きます。横持ちでは左からスワイプします。

## 動かないもの

- AppGalleryからのダウンロード
- 通話、SMS、Bluetooth、位置情報、NFC
- HUAWEI独自のカメラ処理（XMAGE）、ポートレート、夜景モード

## ドキュメント

- [ビルド方法](docs/building.md)（英語）
- [仕組み](docs/how-it-works.md)（英語）

## ライセンス

[Apache License 2.0](LICENSE)。他者の成果物は[THIRD_PARTY.md](THIRD_PARTY.md)にまとめています。手法は[iDroid](https://github.com/tiann/iDroid)を参考にしましたが、コードは使っていません。

Droidmonyは、HuaweiおよびGoogleとは関係ありません。HarmonyOSとHUAWEIはHuaweiの商標です。アイコンのドロイドは、Googleが作成・公開したAndroidロボットを改変したもので、[クリエイティブ・コモンズ 表示3.0](https://creativecommons.org/licenses/by/3.0/)に従って使っています。
