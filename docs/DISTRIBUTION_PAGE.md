# 配布ページ・リリースノート用の文面(案)

InQ 端末ファームウェアの UF2 を配布するページ(kazetoki.net など)と、GitHub Releases のリリースノートに載せる文面です。
バージョンは **1.1.1** です(ファイル名の `<VERSION>` は `1.1.1` に読み替えてください)。

---

## InQ 端末ファームウェア v1.1.1

Seeed Studio XIAO nRF52840 **Plus** + WeAct 4.2インチ電子ペーパー(GDEY042T81 / SSD1683、400×300)用のファームウェアです。
InQ アプリ(Android)から Bluetooth で送ったタスク画像を、電子ペーパーに表示します。

### ダウンロード

| ファイル | 説明 |
|---|---|
| `InQ_v<VERSION>.uf2` | ファームウェア本体(書き込み用) |
| `InQ_v<VERSION>.uf2.sha256` | SHA-256 チェックサム |
| `InQ_v<VERSION>.buildinfo.txt` | ビルド条件の記録 |
| `InQ_v<VERSION>.build-commands.txt` | 実際に実行されたコンパイル/リンクのコマンド |
| `InQ_v<VERSION>_arduino-core-source.zip`(+ `.sha256`) | **LGPL 対象の Arduino コアのソース**(各ファイルは改変なし。ライセンス上の理由で1ファイルだけ除外。「ライセンス」の項を参照) |
| `InQ_v<VERSION>.zip` | 上記と、ライセンス文書一式をまとめたもの(`inq-firmware` の配布ZIP) |
| `SHA256SUMS` | 上のすべてのファイルの SHA-256 チェックサム一覧 |

- v1.1.1 の変更点: **初期画面(InQ のロゴと Google Play への QR コード)の追加のみ**(書き込み後の最初の起動で1回表示。詳細は [CHANGELOG.md](../CHANGELOG.md))。画像の InQ のロゴは MIT License の対象外です([assets/NOTICE.md](../assets/NOTICE.md))。
- 対応ボード: **XIAO nRF52840 Plus のみ**(他のボードでは動作を確認していません)。
- 書き込み前提: ボードのブートローダーと SoftDevice S140 7.3.0(出荷時のもの)。**ブートローダーやSoftDevice は書き換えません**。
- 書き込み方法: [FLASHING.md](FLASHING.md)(リセットボタンの2回押しで `XIAO-BOOT` ドライブを出し、UF2 をコピー)。
- **専用のハードウェアは販売していません。** このファームウェアは無料で、無保証です。BLE の認証機能はありません(近くにいる人が接続できます)。
- InQ は、Nordic Semiconductor、Arm、Seeed Studio、WeAct Studio、Adafruit Industries の製品ではなく、これらの会社の承認を受けたものでもありません。

### ライセンス

- **InQ 端末ファームウェア自身: MIT License**。Copyright (c) 2026 kazetoki。公式サイト: https://kazetoki.net/ 。ソースコード: このリポジトリ(公開リポジトリ)
- このファームウェアには、次の第三者ソフトウェアが含まれます。それぞれのライセンスに従います(全文は `third_party_licenses/`、一覧は `THIRD_PARTY_LICENSES.md`)。

> **LGPL-2.1 の通知(Arduino コア)**: このファームウェアは、**GNU Lesser General Public License v2.1(またはそれ以降)**の下で配布されている
> **Seeed nRF52 Boards 1.1.13 の Arduino コア**(Arduino LLC、Sandeep Mistry、Adafruit Industries ほか)を使用しており、
> このライブラリとその使用は、同ライセンスの対象です。ライセンス全文は `third_party_licenses/LGPL-2.1_Seeed-nRF52-core_Arduino.txt` にあります。
> コアのソース(各ファイルは改変なし)は、このファームウェアと同じ場所にある `InQ_v<VERSION>_arduino-core-source.zip` から入手できます。
> ライセンス表示が特殊な1ファイル(`bootloader_util.c`。InQ のバイナリには含まれません)だけは、この ZIP に含めていません。必要な場合は、公式のボードパッケージ(Seeed nRF52 Boards 1.1.13)に含まれています(詳細: `DEPENDENCIES.md`)。
> コアを改変してファームウェアを作り直す方法は、[LGPL_RELINKING.md](LGPL_RELINKING.md) を参照してください。

> **Nordic Semiconductor のソフトウェア**: このファームウェアには、Nordic Semiconductor ASA の SoftDevice S140 の API ヘッダ(5条項BSDライセンス)と
> nrfx(BSD-3-Clause)に由来するコードが含まれます。Nordic の名前を、このソフトウェアから派生した製品の宣伝に使うことはできません。
> これらは Nordic 製のIC(nRF52840)でのみ使用できます。MIT のソースを他のICへ流用する場合は、リンクするライブラリの条件を確認してください。

> **University of California, Berkeley の謝辞**: This product includes software developed by the University of California, Berkeley and its contributors.
> (このファームウェアにリンクされる C ライブラリ newlib の一部のファイル `ctype_.c`、`strtol.c`、`strtoul.c` は、UC Berkeley の著作物です。
> UC Berkeley は1999年に、広告での謝辞表示の義務を取り消していますが、ここに謝辞を記載します。)

その他に含まれるもの: Adafruit Bluefruit nRF52 Libraries(MIT / BSD-3-Clause)、Adafruit TinyUSB(MIT)、FreeRTOS Kernel(MIT)、littlefs(BSD-3-Clause)、
Arm CMSIS(Apache-2.0)、newlib / libgloss(BSD系の許諾)、libgcc / libstdc++(GPL-3.0 + GCC Runtime Library Exception 3.1)。

**v1.1.0 以降、Arm CryptoCell CC310 のライブラリは含まれません**(BLE のペアリング認証を使わないため、ビルド時に除外しています)。

### ファームウェアの更新(v1.1.0 以降)

- USB接続中に外部ボタンを**10秒間**長押しすると、ケースを開けずに UF2 書き込みモード(`XIAO-BOOT`)へ移行できます(手順は利用者向けガイドの3-2)。電池駆動中や、画像の受信中は反応しません。
- UF2 書き込みモードに移行した後は、**UF2 ファイルを書き込んでから** USB ケーブルを取り外してください。
- UF2 を書き込まずに USB ケーブルを取り外すと、**バッテリーによって書き込みモードが維持され、赤色の LED が点滅し続ける**ことがあります(接続を待っている状態で、故障ではありません)。
- その場合は、USB ケーブルを**つなぎ直し**、**同じバージョンの UF2 を書き込む**と、通常モードへ復帰できます(ケースを開ける必要はありません)。
- **書き込みモードのまま長時間放置しないでください**(通常の待機より多くの電力を使い、バッテリーを消耗します)。
- これはブートローダー(UF2 Bootloader 0.9.2-29-g6a9a6a3)の既存の動作で、本プロジェクトはブートローダーを変更していません。

### 改変して再ビルドしたい方へ

ソースと手順を公開しています。[DEVELOPER_GUIDE.md](DEVELOPER_GUIDE.md)、[LGPL_RELINKING.md](LGPL_RELINKING.md)、[DEPENDENCIES.md](../DEPENDENCIES.md)。

### 確認済みの内容と、未確認の内容

**実機で確認した内容**(XIAO nRF52840 Plus を使った端末2台。Android の InQ アプリとの組み合わせ)

- UF2 の(再)書き込み、アプリへの端末登録
- タスクの送信と電子ペーパーの表示更新(連続して送信した場合を含む)
- USB 接続中と、バッテリー駆動中のそれぞれでの送信
- 約30秒の受信待機後のスリープ、ボタンによるスリープからの復帰
- 2台の端末の登録と使い分け
- 外部ボタンの10秒長押しによる `XIAO-BOOT` への移行と、再書き込み
- 書き込みを中止した場合の、UF2 の再書き込みによる復帰
- ボタンに触れていないときに、意図せず `XIAO-BOOT` へ移行しないこと
- 上記のほか、日常での実用的な利用で、問題は見つかっていません(確認した期間・回数は限られます)

**未確認の内容・保証できない内容**

- 消費電流とバッテリーの持続時間は**測定していません**(保証できません)。電池の安全性も、電池の仕様と取り扱いに依存し、保証できません
- iOS(iPhone)は未確認です(InQ アプリは Android 向けです)
- XIAO nRF52840(通常版)、Sense / Sense Plus、他のボード、他のサイズの電子ペーパーは未確認です
- OS ごとの書き込みの確認状況は限られています(手順は Windows / macOS 向けです。Linux は手動でのマウントが必要な場合があります)
- 充電中・充電完了後・Bluetooth 待機中の長時間の放置は、確認が限られています
- ライセンス: 弁護士などの専門家による確認は行っていません([THIRD_PARTY_LICENSES.md](../THIRD_PARTY_LICENSES.md) の「残る確認事項」)
