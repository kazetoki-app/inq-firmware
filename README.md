# InQ 端末ファームウェア

**InQ**(イン・キュー)は、スマートフォンのタスク管理アプリと、**電子ペーパーの専用端末**を組み合わせたシステムです。
このリポジトリは、専用端末(**Seeed Studio XIAO nRF52840 Plus** + 4.2インチ電子ペーパー)で動く**ファームウェア**です。
Bluetooth(BLE)でスマートフォンのInQアプリから画像を受け取り、電子ペーパーに表示します。

- 端末は、Bluetooth通信・画像の受信・電子ペーパーの書き換え・省電力管理に専念します。
- 機能の追加は、できるだけアプリ側で行います。**通常、ファームウェアの更新は必要ありません**。
- Bluetooth経由の更新(OTA)はありません。更新するときは、USBでUF2ファイルを書き込みます。

## 書き込み方(かんたん)

プログラミングの知識や、Arduino IDEのような開発環境は**不要**です。

1. [`dist/InQ_v1.1.1.uf2`](dist/)(または公式サイト・GitHub の Releases)からUF2ファイルをダウンロードする。
2. XIAO nRF52840 Plus をパソコンにUSB接続し、**リセットボタンを2回素早く押す**。
3. 表示された `XIAO-BOOT` ドライブに、UF2ファイルをコピーする。
4. 自動で再起動したら完了。
5. 電子ペーパーを接続した状態で起動すると、**初期画面**(InQ のロゴと、Google Play のアプリのページへの QR コード)が表示されます(v1.1.1 以降。下の「初期画面」)。

> **配布ファイルの入手先**: 公式サイト(https://kazetoki.net/ )と、GitHub の Releases に、UF2(`InQ_v1.1.1.uf2`)、SHA-256、ビルド情報、ライセンス文書一式、
> LGPL 対象のコアのソース(`InQ_v1.1.1_arduino-core-source.zip`。ライセンス上の理由で1ファイルだけ除外しています)を同じ場所で配布しています。UF2だけを取得した場合も、
> ソースコードとライセンスは、この README の「ライセンス」の項から、同じ Releases で入手できます。

**ケースを組み立てた後の更新**(v1.1.0 以降): USBをつないだ状態で、外部ボタンを**10秒間長押し**すると、リセットボタンを2回押したときと同じ `XIAO-BOOT`(UF2書き込みモード)になります(ケースを開ける必要はありません)。手順と注意は [利用者向けガイド](docs/USER_GUIDE.md) の3-2を見てください。

- **UF2書き込みモードに入ったら、UF2ファイルを書き込んでから**、USBケーブルを取り外してください。
- UF2を書き込まずにUSBケーブルを取り外すと、**バッテリーによって書き込みモードが維持される**ことがあります(赤色のLEDが点滅し続けます)。
- その場合は、USBケーブルを再接続し、**同じバージョンのUF2を書き込む**と通常モードへ復帰できます。
- 書き込みモードのまま**長時間放置しないでください**(通常の待機より多くの電力を使い、バッテリーを消耗します)。

詳しい手順(Windows / macOS)、確認方法、困ったときの対処は **[利用者向けガイド](docs/USER_GUIDE.md)** を見てください。

## 対応ハードウェア

| 項目 | 内容 |
|---|---|
| マイコンボード | **Seeed Studio XIAO nRF52840 Plus** のみ |
| 電子ペーパー | WeAct Studio 4.2インチ(400×300、GDEY042T81) |
| その他 | 起床ボタン(タクトスイッチ)、リチウムポリマー電池(任意) |

配線は **[HARDWARE.md](docs/HARDWARE.md)** にあります。通常版のXIAO nRF52840、Sense、他のボードでは動作確認していません。

## 初期画面(v1.1.1 以降)

ファームウェアを書き込んだあとの最初の起動で、電子ペーパーに **初期画面**(InQ のロゴ、キャッチコピー、Google Play のアプリのページへの QR コード)を1回だけ表示します。

- 書き込み後に、電子ペーパーを接続して起動すると表示されます。電子ペーパーを接続する前に書き込んだ場合は、その時点では表示されず、接続したあとの起動(電池・USBのつなぎ直し、またはスリープ中のボタン)で表示されます。
- UF2 を書き込み直したときも表示されます(同じバージョンの再書き込みも同じです)。
- 通常のスリープ・復帰・再起動では、現在の表示がそのまま残ります。
- アプリからタスク画像を送ると、通常のタスク画面に切り替わります。
- 初期画面の画像(`assets/InQ_startup_final.png`)と、埋め込み用データへの変換スクリプト(`tools/png_to_welcome.py`)も、このリポジトリに入っています。
  **画像に含まれる InQ のロゴ・キャッチコピーは MIT License の対象外です**(下の「ライセンス」、[assets/NOTICE.md](assets/NOTICE.md))。

## 既知の制約・注意事項

- **Bluetooth に認証機能がありません。** 待機中(ボタンを押してから約30秒)は、近くの第三者が表示を書き換えられる可能性があります(下の「セキュリティに関する注意」)。
- 対応ボードは **XIAO nRF52840 Plus のみ**です。通常版・Sense・他のボード・他のサイズの電子ペーパーは未確認です。
- **電池の持続時間や安全性は保証できません。** 消費電流は測定していません。電池の取り扱いは、電池の説明書に従ってください。
- 更新は USB(UF2)のみです(Bluetooth 経由の更新はありません)。外部ボタン長押しでの移行は、ファームウェアが正常に動いているときだけ使えます。
- UF2書き込みモードで USB を取り外すと、書き込みモードが維持されることがあります(上記)。ブートローダーはこのプロジェクトでは変更していません。
- 対応する InQ アプリ(Android)が必要です。**v1.1.0 は Bluetooth の識別子(UUID)を変更したため、v1.0.0 など古いファームウェア・古いアプリとは互いに見つけられません**([FLASHING.md](docs/FLASHING.md) の5章)。

## 更新履歴

[CHANGELOG.md](CHANGELOG.md) を見てください。

## ドキュメント

| ドキュメント | 対象 |
|---|---|
| [利用者向けガイド](docs/USER_GUIDE.md) | ファームウェアを書き込みたい人(初心者向け) |
| [対応ハードウェアと配線](docs/HARDWARE.md) | 端末を組み立てる人 |
| [開発者向けガイド](docs/DEVELOPER_GUIDE.md) | ビルド、UF2の作り方、通信仕様、ライセンス上の注意 |
| [電子ペーパードライバ](docs/EPAPER_DRIVER.md) | 電子ペーパー駆動の仕様、参考資料、未確認事項 |
| [書き込み手順と動作条件](docs/FLASHING.md) | UF2の書き込み、必要なブートローダー/SoftDevice、更新時の注意 |
| [部品一覧](docs/PARTS.md) | 端末を自作するための部品 |
| [Bluetooth通信仕様](docs/BLE_PROTOCOL.md) | UUID、コマンド、画像形式(アプリ・端末の実装者向け) |
| [DEPENDENCIES.md](DEPENDENCIES.md) | ビルドに必要なボードパッケージ・ライブラリ(バージョン、入手先) |
| [LGPL対象部分の改変と再生成](docs/LGPL_RELINKING.md) | LGPL のライブラリ(Arduinoコア)を改変して再リンクする手順 |
| [CHANGELOG.md](CHANGELOG.md) | 更新履歴 |

## ソースからビルドする

```bash
./build_uf2.sh                  # データシート標準の更新方式(既定)
EPD_PROFILE=1 ./build_uf2.sh    # 従来(GxEPD2版)互換の更新方式(-baseline が付く)
```

`dist/` に `InQ_v<バージョン>.uf2`、SHA-256、ビルド情報が作られます(同じソースから、毎回同じUF2ができます)。
Arduinoのユーザーライブラリは不要です(GxEPD2などは使いません)。
ホスト(PC)での電子ペーパードライバのテストは `test/host/run.sh`(C++コンパイラだけで動きます)。
必要なツールとバージョンは [DEPENDENCIES.md](DEPENDENCIES.md) と [開発者向けガイド](docs/DEVELOPER_GUIDE.md) を参照してください。

## セキュリティに関する注意

このファームウェアのBluetoothには**認証機能がありません**。端末がBluetooth待機中(LEDが青くゆっくり点滅している間。ボタンを押してから約30秒)は、
近くにいる第三者が表示を書き換えられる可能性があります。詳しくは[利用者向けガイド](docs/USER_GUIDE.md)の「注意事項」を見てください。

## ライセンス

- このファームウェア自身のソースコード(`xiao_epaper_ble/` ほか)は **MIT License** です。全文は [LICENSE](LICENSE) にあります。
  Copyright (c) 2026 kazetoki
- ビルドされたUF2には、サードパーティー製のソフトウェア(Arduinoコア、Bluefruit、TinyUSB、FreeRTOS、newlib 等)も含まれます。
  それらは各自のライセンスのままです(MITではありません)。
- **LGPL-2.1の通知**: このファームウェアは、**LGPL-2.1(以上)のライブラリ(Arduinoコア。Print、WString、wiring、SPI 等)を静的にリンクして**います。
  そのライブラリとその使用は LGPL-2.1 の対象です(全文: [third_party_licenses/](third_party_licenses/))。ソースとビルド手順は、このリポジトリと
  [DEPENDENCIES.md](DEPENDENCIES.md)(コアの入手先と SHA-256)にあります。コアのソース(各ファイルは改変なし。1ファイルだけ除外 → [DEPENDENCIES.md](DEPENDENCIES.md))は、UF2と同じ場所(Releases)の
  `InQ_v<VERSION>_arduino-core-source.zip` から入手できます。利用者は、ライブラリを改変して再ビルドできます([LGPL対象部分の改変と再生成](docs/LGPL_RELINKING.md)、[開発者向けガイド](docs/DEVELOPER_GUIDE.md))。
- **Arm CryptoCell について**: v1.1.0 以降のUF2には、Arm CryptoCell CC310 のライブラリは**含まれません**(BLEの認証を使わないため、ビルド時に除外しています)。
- **Nordic ヘッダの条件**: Nordic の SoftDevice API ヘッダは、Nordic の IC でのみ使用できます。詳しくは [THIRD_PARTY_LICENSES.md](THIRD_PARTY_LICENSES.md)。
- 使用しているサードパーティーのソフトウェアのライセンスは [THIRD_PARTY_LICENSES.md](THIRD_PARTY_LICENSES.md)
  と [third_party_licenses/](third_party_licenses/) にあります。
- InQ Androidアプリは、このリポジトリには含まれません(別のプログラムで、非公開です)。
- **商用利用・改変・再配布は、上記のライセンス条件の範囲で認めます。** 独自の利用制限は追加していません。
- **「InQ」の名称、ロゴ、公式キャラクターなどに関する権利は、このファームウェアの MIT License の対象に含まれません。** ソースコードの利用・改変・再配布は
  MIT License のとおり自由ですが、これらの名称・ロゴ・キャラクターを、許諾なく自分の製品やサービスの名称・表示として使うことは認めていません。
  初期画面の画像(`assets/InQ_startup_final.png`)と、それを埋め込んだデータ(`xiao_epaper_ble/welcome_image.cpp` の配列の中身)も、InQ のロゴを含むため、この対象外です([assets/NOTICE.md](assets/NOTICE.md))。

「Seeed」「XIAO」は Seeed Technology Co., Ltd. の、「Nordic」「nRF52」は Nordic Semiconductor ASA の名称です。
このプロジェクトは、これらの会社とは関係がありません。

## 免責

このファームウェアは、無保証で提供されます。配線の間違い、ショート、電池の取り扱いなどによる故障・事故について、作者は責任を負えません。

## 連絡先

kazetoki の公式サイト: https://kazetoki.net/
