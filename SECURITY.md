# Security

[日本語](#セキュリティ)

**Reporting.** Please use [Report a vulnerability](https://github.com/NarYuki/Droidmony/security/advisories/new) on GitHub, which only the maintainer can read, and not a public issue. Useful are the version, the steps, and what an attacker gains. You will be told whether it is accepted, and when the fix is out you are named in the advisory unless you do not want that. Please keep it to yourself until then, or for 90 days at most.

**Versions.** Only the newest release gets fixes.

**What counts**
- An app of HarmonyOS, a HAP or an update package reaches something of Android that Droidmony itself may not reach, or changes Droidmony's own files.
- Another Android app reads or changes a container or Droidmony's settings.
- Someone in the network gets Droidmony to take a changed firmware or package.
- The build or the release can be tampered with.

**What does not**
- Root inside a container. It is offered on purpose and has only the rights of an ordinary Android app.
- Faults of HarmonyOS itself: they belong to Huawei.

**What to know before using it**
- All containers and all their processes run with the rights of the one app Droidmony. HarmonyOS' own permissions and SELinux do not protect them from each other. Install nothing in a container that you would not trust with everything in it.
- The security chip is software. Its keys lie in the app's files, protected by Android's sandbox, not by hardware.

**Is an APK genuine?** Releases are signed with the certificate whose SHA-256 is

```
BA:FE:00:34:11:29:CB:9E:5A:88:29:D2:92:98:B9:EA:DC:49:93:22:EF:5C:E5:31:9B:37:C3:40:6A:CB:4F:2B
```

`apksigner verify --print-certs droidmony-VERSION.apk` shows it. `gh attestation verify droidmony-VERSION.apk --repo NarYuki/Droidmony` says from which commit GitHub built the file.

---

# セキュリティ

**報告のしかた。** 公開のissueではなく、GitHubの[Report a vulnerability](https://github.com/NarYuki/Droidmony/security/advisories/new)から送ってください。読めるのは管理者だけです。バージョン、再現手順、悪用されると何が起きるかを書いてもらえると助かります。受け付けるかどうかを返信し、修正を公開するときは、希望がなければお名前を載せます。修正の公開まで、長くても90日間は、内容を公開しないでください。

**対象のバージョン。** 修正するのは最新のリリースだけです。

**脆弱性として扱うもの**
- HarmonyOSのアプリ、HAP、アップデートパッケージが、Droidmonyに許されていないAndroidの機能やデータに届く。または、Droidmony自身のファイルを書き換えられる。
- ほかのAndroidアプリが、コンテナやDroidmonyの設定を読んだり変えたりできる。
- 通信経路にいる人が、改ざんしたファームウェアやパッケージをDroidmonyに渡せる。
- ビルドやリリースを改ざんできる。

**扱わないもの**
- コンテナの中のroot権限。意図して用意した機能で、普通のAndroidアプリと同じ権限しかありません。
- HarmonyOS自体の脆弱性。Huaweiに報告してください。

**使う前に知っておいてほしいこと**
- すべてのコンテナとそのプロセスは、Droidmonyという1つのアプリの権限で動きます。HarmonyOSの権限管理やSELinuxでは、コンテナやアプリをお互いから守れません。信用できないアプリをコンテナに入れないでください。
- セキュリティチップはソフトウェアで再現しています。鍵はアプリのファイルとして保存され、ハードウェアではなくAndroidのサンドボックスで守られます。

**APKが本物か確かめるには。** リリースは、上に書いたSHA-256の証明書で署名しています。`apksigner verify --print-certs` で確認できます。`gh attestation verify` を使うと、GitHubがどのコミットからビルドしたかも分かります。
