<p align="center">
  <img src="docs/header.svg" alt="Droidmony" width="880">
</p>

<p align="center">
  本物のHarmonyOSを、普通のAndroidアプリの中で。<br>
  書き換えなし。rootなし。仮想マシンなし。
</p>

<p align="center">
  <a href="#はじめかた">はじめかた</a> ·
  <a href="#仕組み">仕組み</a> ·
  <a href="docs/building.md">ビルド</a> ·
  <a href="README.md">English</a>
</p>

---

Droidmonyは、HUAWEI純正のHarmonyOS 7をAndroidスマホで起動します。ホーム画面もアプリも、そのまま動きます。プログラムはスマホのarm64 CPUで直接動き、HarmonyOSのカーネルの役目は小さなランタイムが引き受けます。Pura 70 Pro+のHarmonyOSに加えて、MateBook ProのデスクトップHarmonyOSも動きます。

> **開発中です。** まだ粗いところがあります。現状ではSnapdragon搭載スマホのみ対応しています。

## できること

- **普通のアプリ。** Android本体にもデータにも手を加えません。アンインストールすれば、すべて消えます。
- **ネイティブの速さ。** 命令の変換なしで、HarmonyOSがCPU上で直接動きます。
- **本物のGPU描画、最大120fps。** 画面もガラス表現もWebGLも、Vulkan経由でスマホのGPUが描きます。
- **スマホもデスクトップも。** 複数のコンテナを並べて、システム・アプリ・データを別々に持てます。
- **音、マイク、カメラ。** 超広角から100倍ズームまで、写真も動画も撮れます。
- **スマホと連動。** ネットワーク、SIMの状態、電池、時計、タイムゾーンはAndroidに合わせて変わります。
- **`.hap` をインストール。** 未署名でも、Droidmonyがスマホ上で署名して入れます。
- **自由にいじれる。** 型番やシリアル番号の変更、rootシェル、ログ、HUAWEI純正のリカバリーまで使えます。
- **どこでもメニュー。** 3本指で上からスワイプすると、PC配列のキーボード、パフォーマンス表示、電源メニューが出ます。

## 仕組み

AndroidスマホもHUAWEIの端末も、同じarm64です。だから、置き換えるのはカーネルだけで済みます。

- **ランタイムがカーネルを演じる。** Androidが許さないシステムコールや、HarmonyOSが違う動きを期待するものには、アプリの中で答えます。binder、マウント、ユーザー、デバイス、ネットワークなどです。
- **本物のプロセス。** HarmonyOSのプロセスは、1つずつがアプリのサンドボックス内のLinuxプロセスです。
- **HarmonyOSの描画をスマホのGPUで。** MesaのTurnipドライバに、HUAWEIのGPUにしかない機能を補う層を重ねています。
- **Androidと話すドライバ。** 画面、タッチ、音、動画、カメラ、Wi-Fi、SIMは、Android側の機能につなぎます。

詳しくは [docs/how-it-works.md](docs/how-it-works.md)（英語）へ。

## はじめかた

1. [APKをビルド](docs/building.md)してインストールします。
2. Androidの開発者向けオプションで **子プロセスの制限を無効化** をオンにします。HarmonyOSは100個以上のプロセスを使います。
3. Droidmonyを開いてコンテナを作ります。ファームウェアはアプリがHUAWEIのサーバーからダウンロードします（7GB、デスクトップは12GB）。手持ちのアップデートファイルも使えます。
4. 起動して、初期設定を進めます。

コンテナの作成には13GB、デスクトップは22GBの空き容量が必要です。

## 既知の問題

- AppGalleryからはアプリをダウンロードできません。HUAWEIの実機しか信用しない仕組みのためです。HUAWEI IDのログインはできます。
- 通話、SMS、Bluetooth、位置情報、NFCは使えません。

## 権利表記

Droidmonyは独立したプロジェクトで、HuaweiおよびGoogleとは提携も承認もありません。HarmonyOS、HUAWEI、Pura、MateBook、AppGalleryはHuaweiの商標、AndroidはGoogle LLCの商標です。このリポジトリにHUAWEIのファームウェアは含まれていません。

アイコンのドロイドは、Googleが作成・公開したAndroidロボットを改変したもので、[クリエイティブ・コモンズ 表示3.0](https://creativecommons.org/licenses/by/3.0/)に従って使っています。

## ライセンス

[Apache License 2.0](LICENSE)。他の人の成果物はそれぞれのライセンスに従います（[THIRD_PARTY.md](THIRD_PARTY.md)）。[iDroid](https://github.com/tiann/iDroid)に着想を得ましたが、コードは使っていません。
