<img src="docs/icon.svg" width="96" alt="">

# Droidmony

[English](README.md)

arm64のAndroidスマホで、HarmonyOSを普通のアプリとして動かします。仮想マシン・root・ブートローダーのアンロックは不要です。HarmonyOS自身のプログラムがスマホのCPUで直接動き、Androidアプリでは使えないカーネル機能は小さなランタイムが肩代わりします。画面・タッチ・音・動画・カメラ・Wi-Fi・SIMは専用ドライバがAndroidへ橋渡しします。

**ファームウェアは含まれていません。** HUAWEI端末のアップデートファイルを自分で用意するか、アプリからHuaweiの配信サーバー経由でダウンロードします。

> 初期バージョンです。ほぼ1機種でしか使われていません。不具合は残っているので、消えて困るデータは入れないでください。

## 動くもの
Galaxy S26（Snapdragon、Adreno 840、Android 17）と、Pura 70 Pro+・MateBook ProのHarmonyOS 7.0で確認しています。

| | |
|---|---|
| ホーム画面、標準アプリ、テーマ、完全版のガラス表現 | 動作（最大120fps） |
| タッチ、キーボード、マウス、PC配列の画面キーボード | 動作（外付け機器は擬似入力でのみ確認） |
| 音、マイク、動画の再生と録画 | 動作 |
| Webページ、WebGL | 動作 |
| カメラ（超広角〜100倍、動画） | 動作。色はDroidmony独自の調整。ポートレート・夜景・プロモードは通常撮影になります |
| Wi-Fi、2枚のSIMの状態、時刻、電池 | Androidに連動 |
| 通話、SMS、Bluetooth、位置情報、NFC | 非対応 |
| HUAWEI ID | ログインとCloudは動作。**AppGalleryからのダウンロードは不可**（Huaweiが自社端末に入れる証明書が必要なため） |
| HAPパッケージ（未署名も可） | Droidmonyからインストール |
| HDR | 試験中（既定はオフ） |

Xiaomi 14 Ultraでは以前のバージョンで初期設定の最初の画面まで進みました。その先は試していません。

## アプリの機能
複数のコンテナ（スマホ版・PC版）をファイルまたはダウンロードから作成・管理できます。動作中の画面のライブ表示、パフォーマンス表示、ログ、rootシェル、ファイル、ネットワーク、型番・シリアル番号・パラメーターの編集、ファームウェア純正のリカバリーと初期化に対応しています。3本指で上から（横持ちは左から）スワイプすると、HarmonyOSの上にメニューが開きます。画面キーボードもここから出せます。

## 必要なもの
* Android 12以降、arm64、Qualcomm Adreno GPU（`/dev/kgsl-3d0`）
* コンテナ作成中の空き容量: スマホ版13GB、PC版21.5GB（作成後も約12〜13GBを使います）
* Androidにはアプリの子プロセス数の制限（"phantom process"、32個）があり、HarmonyOSは100個以上使います。確認した端末では制限が最初から無効でした。有効な端末では未確認です。

## ビルド
[docs/building.md](docs/building.md)（英語）を見てください。仕組みは [docs/how-it-works.md](docs/how-it-works.md)（英語）にあります。

## 安全性
* HarmonyOSはこのアプリの権限だけで動き、ほかのアプリには触れません。終了できるのも自分のプロセスだけです。
* セキュリティチップはソフトウェアで代用しています。アプリのファイルを読める人は鍵も読めます。証明書は独自CAの署名で、名前に「not a Huawei device」と明記しています。
* HarmonyOS内のファイル署名とSELinuxは、応答するだけで強制はしません。

## ライセンス
Apache License 2.0（[LICENSE](LICENSE)）。他者の成果物は [THIRD_PARTY.md](THIRD_PARTY.md) にまとめています。手法は [iDroid](https://github.com/tiann/iDroid) を参考にしましたが、コードは使っていません。アイコンのドロイドは、Googleが作成・公開したAndroidロボットを改変したもので、[クリエイティブ・コモンズ 表示3.0](https://creativecommons.org/licenses/by/3.0/)に従って使っています。

HarmonyOS、HUAWEI、Pura、MateBook、AppGalleryはHuaweiの商標です。本プロジェクトはHuaweiとは無関係です。ファームウェアをこのように使えるかどうかは、そのライセンスとお住まいの地域の法律によります。
