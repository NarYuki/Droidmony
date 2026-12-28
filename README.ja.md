<p align="center"><img src="docs/header.svg" alt="Droidmony" width="880"></p>

[English](README.md)

Droidmonyは、Androidスマートフォン上でHUAWEIのHarmonyOS 7を動かすAndroidアプリです。root化、ファームウェアの書き換え、仮想マシンはいずれも不要です。まだ開発初期の段階です。

## できること

- Pura 70 Pro+（スマートフォン向けUI）とMateBook Pro（デスクトップ向けUI）の2種類のファームウェアに対応しています。システム・アプリ・データを分けたコンテナを複数入れられます。
- HarmonyOS向けに拡張したMesaのTurnip Vulkanドライバー経由で端末のGPUを使い、HarmonyOSのガラスエフェクトも描画します。
- 音声、マイク、動画再生、カメラ、ネットワークはAndroid経由で動作し、バッテリー、時刻、タイムゾーン、SIMの状態もAndroid側を引き継ぎます。
- アプリ内からHAPパッケージをインストールできます。未署名のものは端末上で署名されます。
- コンテナごとにモデル名とシリアル番号の変更、HarmonyOS内のrootシェルの起動、ログの確認、HUAWEI独自のリカバリーの起動ができます。
- 3本指で下にスワイプ（横画面では左からスワイプ）するとHarmonyOSの上にDroidmonyのメニューが開き、オンスクリーンPCキーボード、パフォーマンスオーバーレイ、電源操作を使えます。

## 試し方

グラフィックドライバーがAdreno GPU向けのため、現在はAndroid 12以降のSnapdragon搭載端末でのみ動作します。配布用のAPKはまだないため、自分でビルドする必要があります。手順は[docs/building.md](docs/building.md)（英語）を参照してください。

HarmonyOSは100以上のプロセスを使うため、Androidの「開発者向けオプション」で子プロセス数の制限をオフにしておく必要があります。

コンテナ作成時には、HUAWEIのサーバーからファームウェアをダウンロードする（スマートフォン向け7 GB、デスクトップ向け12 GB）か、手元のアップデートパッケージを読み込みます。空きストレージはスマートフォン向けで13 GB、デスクトップ向けで22 GB必要です。なお、このリポジトリにHUAWEIのファームウェアは含まれていません。

## まだ動かないもの

- AppGalleryからのダウンロード（HUAWEI端末だけが持つ証明書が必要なためです。HUAWEI IDへのサインインは動作します）
- 通話、SMS、Bluetooth、位置情報、NFC

## 仕組み

HarmonyOSのプログラムは端末のarm64 CPU上で直接動きます。Androidがアプリに許可しないシステムコールや、HarmonyOS向けに別の応答が必要なシステムコールを、Droidmonyのランタイムが代わりに処理しています。技術的な詳細は[docs/how-it-works.md](docs/how-it-works.md)（英語）を参照してください。

## ライセンス

[Apache License 2.0](LICENSE)のもとで公開しています。第三者の著作物については[THIRD_PARTY.md](THIRD_PARTY.md)に記載しています。着想は[iDroid](https://github.com/tiann/iDroid)から得ていますが、そのコードは使用していません。HuaweiおよびGoogleとは無関係であり、記載された製品名は各所有者の商標です。

アイコンのドロイドは、Googleが作成・公開したAndroidロボットを改変したもので、[クリエイティブ・コモンズ 表示3.0](https://creativecommons.org/licenses/by/3.0/)に従って使っています。
