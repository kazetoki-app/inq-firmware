# サードパーティーのライセンス情報

InQ 端末ファームウェア(`InQ_v*.uf2`)に含まれる/ビルドに使われる外部ソフトウェアの一覧です。
ライセンス全文は [third_party_licenses/](third_party_licenses/) にあります。
本ファームウェア自身(`xiao_epaper_ble/` ほか)のソースは **MIT License**([LICENSE](LICENSE))です。

> ⚠ **このファイルは調査結果の整理であり、法的助言ではありません。** ライセンスの解釈(「条件を満たせる」「矛盾しない」など)は私見で、
> 確定ではありません。**弁護士などの専門家による確認は行っていません**。未解決・未確認の事項は「4. 残る確認事項」にまとめています。

調査方法: UF2と同じビルドの `.elf` に対する `arm-none-eabi-nm`(実際にリンクされたシンボルの有無)、リンクマップ(リンクされたアーカイブのメンバー)、
各パッケージ内のライセンス表記の読み取り。**「リンクされる/されない」は実際のビルドで確認した内容**です。

## 0. v1.0.0 からの変更(GxEPD2の除去)

v1.0.0(GPL-3.0)は GxEPD2(GPL-3.0)と Adafruit GFX をリンクしていました。v1.1.0 以降は**自前の最小ドライバ**に置き換え、
GxEPD2 / Adafruit GFX / Adafruit BusIO / Wire は**ソースにも、ビルドにも、最終バイナリにも含まれません**(5章で検証結果)。
これにより、**ファームウェアにGPL-3.0のコードは残っていません**(libgcc は「GPL-3.0 + ランタイム例外」で、1の表に記載)。

また、**v1.1.0 以降は Arm CryptoCell CC310 のライブラリ(`libnrf_cc310`)と Adafruit nRFCrypto も、ビルドにも最終バイナリにも含まれません**
(InQ は BLE の認証を使わないため。方法は [DEVELOPER_GUIDE.md](docs/DEVELOPER_GUIDE.md)、確認結果は5章)。
これにより、LGPL-2.1 と CC310 の「リバースエンジニアリング禁止」の条件が衝突し得るという懸念(以前の試作版で未解決だった事項)は生じなくなりました。

## 1. UF2(バイナリ)に含まれるもの

| コンポーネント | バージョン | ライセンス | 全文 |
|---|---|---|---|
| InQ 端末ファームウェア(`xiao_epaper_ble/`。電子ペーパードライバを含む。初期画面の画像データを除く) | 1.1.1 | **MIT** | [LICENSE](LICENSE) |
| 初期画面の画像(`assets/InQ_startup_final.png` と、それを埋め込んだ `welcome_image.cpp` の配列の中身。InQ のロゴを含む) | - | **MIT の対象外**(kazetoki が権利を留保) | [assets/NOTICE.md](assets/NOTICE.md) |
| Seeed nRF52 Boards(Adafruit nRF52 Arduinoコア)のArduinoコア部分(`Print`、`WString`、`main`、`wiring*`、`delay`、`itoa` 等と `SPI`。リンクされる13ファイル) | 1.1.13 | **LGPL-2.1以上** | [LGPL-2.1_…txt](third_party_licenses/LGPL-2.1_Seeed-nRF52-core_Arduino.txt) |
| Adafruit Bluefruit nRF52 Libraries(BLE)と、コア内の Adafruit製ユーティリティ(`AdaCallback`、`adafruit_fifo`、`rtos`、`utilities`) | 0.21.0 | MIT(ライブラリのLICENSE)/ **BSD-3-Clause**(各ソースファイル冒頭の表示。多数) | [MIT_Adafruit-Bluefruit52Lib.txt](third_party_licenses/MIT_Adafruit-Bluefruit52Lib.txt)、[BSD-3-Clause_Adafruit-Industries.txt](third_party_licenses/BSD-3-Clause_Adafruit-Industries.txt) |
| Adafruit TinyUSB Library(USB CDCシリアル) | コア同梱 | MIT | [MIT_Adafruit-TinyUSB.txt](third_party_licenses/MIT_Adafruit-TinyUSB.txt) |
| FreeRTOS Kernel | V10.0.1 | MIT | [MIT_FreeRTOS-Kernel-V10.0.1.txt](third_party_licenses/MIT_FreeRTOS-Kernel-V10.0.1.txt) |
| nrfx(Nordicのペリフェラルドライバ) | コア同梱 | BSD-3-Clause(Nordic) | [BSD-3-Clause_Nordic-nrfx.txt](third_party_licenses/BSD-3-Clause_Nordic-nrfx.txt) |
| nrfx/mdk(`system_nrf52840.c`、スタートアップ) | コア同梱 | Apache-2.0(ARM、Nordic改変) | [Apache-2.0_…txt](third_party_licenses/Apache-2.0_ARM-CMSIS-and-nrfx-mdk.txt) |
| littlefs(InternalFS。ファイルシステム) | コア同梱 | BSD-3-Clause(Arm) | [BSD-3-Clause_Arm-littlefs.txt](third_party_licenses/BSD-3-Clause_Arm-littlefs.txt) |
| **newlib-nano**(`libc_nano.a`の83メンバー)と **libgloss**(`libnosys.a`の8メンバー) | newlib 3.1.0(Arm GNU Toolchain 9-2019-q4) | BSD系・寛容な許諾(多数の著作権者) | [newlib-and-libgloss_licenses.txt](third_party_licenses/newlib-and-libgloss_licenses.txt)、[newlib-3.1.0_additional-notices.txt](third_party_licenses/newlib-3.1.0_additional-notices.txt) |
| **libgcc**(15メンバー)、**libstdc++-nano**(1メンバー) | gcc 9.2.1 | **GPL-3.0 + GCC Runtime Library Exception 3.1** | [GPL-3.0-with-GCC-…txt](third_party_licenses/GPL-3.0-with-GCC-Runtime-Library-Exception_libgcc-libstdcxx.txt) |
| **Nordic S140 SoftDevice APIヘッダ**(`nrf_sdm.h`、`ble*.h` 等。SVC呼び出しの定義。55シンボル) | 7.3.0 API | **Nordic独自の5条項BSD** | [Nordic-5-clause_…txt](third_party_licenses/Nordic-5-clause_SoftDevice-API-headers.txt) |

newlib / libgcc の著作権表示は、Arm GNU Toolchain 9-2019-q4 の配布物の `share/doc/gcc-arm-none-eabi/license.txt` から**そのまま**抜き出して同梱しました
(上の2つの `.txt`。抜き出した行範囲は各ファイルの冒頭に記載)。リンクされたメンバー数は、v1.1.0 の配布用UF2と同じビルドのリンクマップ(「Archive member included」の一意なメンバー)から数えた値です。
**リンクされるArduinoコアのメンバー(`core.a`)は28個、うち LGPL-2.1以上のソースは12ファイル(+ `SPI.cpp`)** です([docs/LGPL_RELINKING.md](docs/LGPL_RELINKING.md))。

## 2. UF2に含まれない(ビルド/書き込みにのみ関係する)もの

| コンポーネント | 扱い |
|---|---|
| Nordic **SoftDevice S140 7.3.0** 本体(バイナリ) | UF2には**含まれない**。ボードに書き込み済みのブートローダー領域側にあるもの。本プロジェクトは再配布しない |
| Adafruit nRF52 **ブートローダー**(UF2 Bootloader) | UF2には**含まれない**。変更もしない |
| CMSIS-DSP、SEGGER SystemView | リンク入力に挙がるが、最終バイナリには**含まれない**(`nm`で確認) |
| Arm GNU Toolchain、arduino-cli、Arduino IDE | ビルドツール。配布物には含まれない |
| SSD1683データシート、WeAct のサンプル、Zephyr の ssd16xx ドライバ | **参考資料のみ**。コードは複製しておらず、ビルドにも配布物にも含まれない([docs/EPAPER_DRIVER.md](docs/EPAPER_DRIVER.md) の4章) |
| GxEPD2、Adafruit GFX、Adafruit BusIO | **使用しない**。ソース・ビルド・最終バイナリのいずれにも無い(5章) |
| **Arm CryptoCell CC310**(`libnrf_cc310_0.9.13-no-interrupts.a`)、Adafruit nRFCrypto | **使用しない**(v1.1.0 以降)。ビルド時に除外し、最終バイナリに無い(5章)。v1.0.0 には含まれていた |

## 3. 配布時にしなければならないこと(確認できた範囲)

1. **MIT(InQ自身)**: 著作権表示と許諾表示(`LICENSE`)をソースに残す。
2. **LGPL-2.1(Arduinoコア。静的リンクされた組み込みファームウェア)**: 著作権表示とライセンス全文の同梱だけでは**足りません**。LGPL-2.1の6条により、次も必要です。
   (a) 「このライブラリが使われており、LGPLの対象であること」を、配布物のコピーごとに**目立つ形で通知**する(本文書とREADME、UF2の配布ページに記載)。
   (b) ライセンス全文を付ける(`third_party_licenses/LGPL-2.1_…txt`)。
   (c) 利用者が**ライブラリを改変して再リンクできる**ようにする: 本ファームウェアの完全なソース(MIT)、ビルド手順(`build_uf2.sh`、`DEPENDENCIES.md`、[docs/LGPL_RELINKING.md](docs/LGPL_RELINKING.md))、
       **コアのソース(各ファイルは改変なし。ライセンス上の理由で1ファイルだけ除外。`InQ_v<VERSION>_arduino-core-source.zip`)を、UF2を配布する場所と同じ場所(Releases)から**入手できるようにする(6条d)。
       公式アーカイブの入手先とSHA-256は `DEPENDENCIES.md`。
   (d) 配布条件が、利用者自身の使用のための改変と、その改変のデバッグのためのリバースエンジニアリングを**許す**こと(InQの条件はMITで許している)。
   → v1.1.0 では CC310 を含まないため、「CC310の条件との関係」の問題は生じません(4-0)。
3. **MIT / BSD / Apache-2.0**: 著作権表示とライセンス文の同梱(`third_party_licenses/` と、UF2を配布するページからのリンク)。
4. **newlib(BSD系)**: バイナリ配布では、著作権表示・条件・免責を、配布物に付属する文書で再現する(`third_party_licenses/newlib-and-libgloss_licenses.txt`)。
5. **libgcc / libstdc++(GPL-3.0 + GCC Runtime Library Exception 3.1)**: この例外により、これらをリンクした出力(UF2)を、
   GPLでない条件で配布できる(「Eligible Compilation Process」=GCCでコンパイル、GPL非互換のプラグインを使わない、が条件)。
   ライセンス文の同梱(`third_party_licenses/GPL-3.0-with-GCC-…txt`)。
6. **Nordic APIヘッダ(5条項)**: (a) バイナリ配布では、著作権表示と条件・免責を付属文書で再現
   (条項2。ただし「Nordic製ICに組み込まれた製品またはその更新」としての配布は再現不要)、(b) Nordicの名前を宣伝に使わない、
   (c) **Nordic製ICでのみ使用**(本ファームウェアはnRF52840専用)、(d) バイナリ形式で提供されるソフトウェアのリバースエンジニアリング等の禁止
   (ヘッダ由来のSVCスタブはごく小さい)。
7. 依存関係の入手元と検証値は [DEPENDENCIES.md](DEPENDENCIES.md)。

## 4. 残る確認事項

### 4-0. LGPL-2.1 と CryptoCell CC310 の条件の関係(v1.1.0 では解消)

- LGPL-2.1の6条は、「利用者自身の使用のための改変と、そのデバッグのためのリバースエンジニアリング」を許す条件で配布することを求め、
  さらに「この要件が、OSに通常付属しない他の独自ライブラリのライセンス制限と矛盾する場合は、両者を一緒に使った実行ファイルを配布できない」と定めています。
- CC310のライセンスは、「法律が明示的に認める範囲を除き、リバースエンジニアリング・逆コンパイル・逆アセンブルを許さない」としていました。
  v1.0.0 や、CC310 を含めてビルドした場合は、UF2にCC310のオブジェクトコードが静的リンクされていたため、**両者が矛盾すると解釈される可能性がありました**(未解決だった事項)。
- **v1.1.0 では CC310 をビルドから除外した**ため、この問題は生じません(確認した事実: 最終バイナリに CC310 のコード・シンボル・文字列が無い。5章)。
  なお、以前の未解決事項は、法的な結論が出たのではなく、**問題の原因となる部分を取り除いたもの**です。

> v1.0.0で問題だった「**GPL-3.0のGxEPD2と、CC310・Nordicの追加制限が両立しない可能性**」は、**GPL-3.0のコードがファームウェアから無くなったことで解消した**と考えています
> (私見)。GPL-3.0の「追加の制限を課してはならない」という規定は、GPLのコードを含む作品を配布するときのものだからです。
> 一方、以下は**条件を守って再配布できる見込みがあるものの、確認が完了していない**事項です。

### 4-1. CryptoCell CC310 を除外したことによる影響

- 除外の方法: ビルド時に全ての翻訳単位の先頭で `NRF_CRYPTOCELL` を未定義にする(`build_support/inq_no_cryptocell.h`)。**Arduinoコアやライブラリのソースは変更していません**。
- 失われる機能: BLE の **LESC(LE Secure Connections。楕円曲線の鍵交換を使うペアリング)**。InQ は BLE の認証・ペアリングを使わない(`SECMODE_OPEN`)ので、
  通信仕様には影響しません。ただし、**ペアリングを要求する環境(iOS 等)での動作は確認していません**(InQ の対象は Android アプリ)。
- InQ のコードは暗号・乱数のライブラリを使っていません(SoftDevice は自前の乱数源を持ちます)。実機での基本動作(通信・表示)は確認しましたが、**ペアリングを要求する環境での動作は確認していません**。

### 4-2. Nordic SoftDevice APIヘッダ(5条項)

- コアが `s140_nrf52_7.3.0_API` のヘッダを使い、`sd_*` 等のSVC呼び出しのスタブがバイナリに入る(56シンボル)。
- 条件は3章6。**「Nordic製ICでのみ使用」**は、本ファームウェアの用途(nRF52840専用)と矛盾しませんが、**MITのコードを他のICへ流用する人に対して、この制限が及ぶ**ことは
  配布ページに書いておくとよいです(ソースのMITとは別に、UF2/ヘッダの条件)。
- 条項5(バイナリ形式のソフトウェアのリバースエンジニアリング等の禁止)は、Nordic がバイナリで提供するSoftDevice本体に対するもので、UF2には含まれません。
  ただし、ヘッダに由来するSVC呼び出しのスタブ(55シンボル)がUF2に入っており、これを「バイナリ形式のソフトウェア」と読むなら、LGPLの「デバッグのためのリバースエンジニアリング」との関係が
  生じ得ます(法的解釈。私見では、ごく小さく、問題になる可能性は低いと考えますが、**確認していません**)。

### 4-3. 電子ペーパードライバの出自

- 自前の最小ドライバは、データシートの手順に沿って書いたもので、GxEPD2のコードは複製していません。
  ただし、**実装前にGxEPD2のドライバを読んでいます**(完全なクリーンルームではありません)。詳しくは [docs/EPAPER_DRIVER.md](docs/EPAPER_DRIVER.md) の5章。
  心配な場合は、GxEPD2を読んでいない第三者による再実装、または弁護士等への確認を検討してください。
- パネル固有の仕様書を入手できていません([docs/EPAPER_DRIVER.md](docs/EPAPER_DRIVER.md) の7章)。既定のプロファイル2はデータシートとベンダーサンプルの値だけを使います。
  任意のプロファイル1(従来互換)の `0x1A=0x6E` は、メーカーの推奨を確認できていません。いずれも**ライセンスではなく、駆動条件の確認事項**です。

### 4-4. その他

- ソース個別ファイルのSPDXヘッダは、`xiao_epaper_ble/` の主要ファイルに付けました(MIT)。
- InQ自身の著作権表示は「Copyright (c) 2026 kazetoki」に統一した(LICENSE、ソースのヘッダ、README)。第三者の著作権表示・ライセンス原文は変更していない。
- LGPL-2.1: 利用者が改変したコアで再リンクできることは、ソースと手順の提供で満たす方針です(上記3章2)。
  **準備案**: コアのソース(各ファイルは改変なし)を `InQ_v<VERSION>_arduino-core-source.zip` として、UF2と同じ場所(Releases)に置く。ブートローダー(SoftDevice入り)など、
  別のライセンスのバイナリと、**`bootloader_util.c`(4-6)は含めない**。実験(別の環境での再ビルド、LGPL対象ファイルの改変)の結果は [docs/LGPL_RELINKING.md](docs/LGPL_RELINKING.md) の5章。
  **この方法で条件を満たすかの最終判断(法的解釈)は、専門家の確認を受けてください。**
- **著作権表示の追加**: Adafruit製ソース(BSD-3、2018〜2019)、newlibの一部(Linaro、CodeSourcery)は、
  元のソースにある許諾文を `third_party_licenses/` に原文のまま追加しました(新規ファイル。既存のファイルは変更していない)。
- **newlibの旧UCB条項**: newlib 3.1.0 の `ctype_.c`・`strtol.c`・`strtoul.c` は「広告に謝辞を表示する」条項を含む旧形式のUCBライセンスですが、
  UC Berkeleyは1999年にこの条項を取り消しています(原文は `newlib-3.1.0_additional-notices.txt`)。**InQは広告でこれらの機能に言及していない**ので問題ないと考えています。

### 4-6. Nordic の旧「標準ソフトウェアライセンス」表示を持つ1ファイル(コアのソースZIPから除外)

- コアのソース(`libraries/Bluefruit52Lib/src/utility/bootloader_util.c`、SHA-256 `869099f61a942c7d806bc2b6e5b3cb4348e879286ba7cfa431470e14ff92a1df`)の冒頭には、「Copyright (c) 2013 Nordic Semiconductor」と、
  **「NORDIC SEMICONDUCTOR STANDARD SOFTWARE LICENSE AGREEMENT」「Licensees are granted free, non-transferable use of the information」「このヘッダを削除してはならない」** という旧形式の表示があります
  (ほかのファイルが持つ BSD / MIT / LGPL の表示とは異なります)。参照されている契約の本文は、公開資料から入手できていません。
- **InQ のビルドには不要で、最終バイナリにも含まれません**。Arduino のビルドはライブラリのソースを全部コンパイルしますが、このファイルの関数 `bootloader_util_app_start()` を呼ぶのは
  OTA DFU サービス(`BLEDfu.cpp`)だけで、InQ はそれを使わないため、リンク時(`--gc-sections`)に破棄されます(UF2とELFに、関数名・コード・表示の文字列がないことを確認)。
- **この表示は、ソースの再配布を認める文言を含まないため、InQ は、このファイルを配布しません**(**コアのソースZIPから除外**しています)。
  除外しても、UF2 は**バイト単位で同一**で(確認済み)、LGPL対象ファイルの改変・再リンクも可能です([docs/LGPL_RELINKING.md](docs/LGPL_RELINKING.md))。
  除外したファイルの名前と SHA-256 は、ZIP内の `EXCLUDED_FROM_THIS_ARCHIVE.txt` に記録しています。
- **必要な場合の入手先**: 公式のボードパッケージ「Seeed nRF52 Boards 1.1.13」(ボードマネージャで入る。上の `libraries/Bluefruit52Lib/src/utility/bootloader_util.c` に、そのまま含まれています)。
  公式アーカイブ: https://files.seeedstudio.com/arduino/core/nRF52/Seeed_nRF52_Boards-1.1.13.tar.bz2(SHA-256 `5243bd456e8b7a3328725e17e6c6efc9712662f5aa27b7dc807911aeb0e93071`)。上流: https://github.com/Seeed-Studio/Adafruit_nRF52_Arduino 、https://github.com/adafruit/Adafruit_nRF52_Arduino 。
  公式アーカイブの中の当該ファイルの SHA-256 は、上の値と一致します。
- 残る不確実性(法的解釈): 上流(Adafruit、Seeed)や Arduino のボードマネージャがこのファイルを配布していること自体、Nordic の許諾を得ているかは、InQ では確認できません。
  InQ は、この1ファイルを自分では再配布しない、という対応にとどめています。

### 4-7. CodeSourcery のリンカスクリプト

- コアの `cores/nRF5/linker/nrf52_common.ld`(`nrf52840_s140_v7.ld` から読み込まれ、**ビルドのリンクで使われる**)には、**CodeSourcery, Inc.**(Copyright (c) 2007〜2010)の許諾文があります:
  著作権表示を保ち、**この表示を配布物に原文のまま含める**ことを条件に、使用・複製・改変・配布が認められます(原文: [third_party_licenses/CodeSourcery_linker-scripts.txt](third_party_licenses/CodeSourcery_linker-scripts.txt))。
  ほかに、同じ許諾文を持つ `nordic/nrfx/mdk/` の `nrf_common.ld`、`nrf51_common.ld`、`nrf52_common.ld` が、コアのソースZIPに含まれます(InQ のビルドでは使いません)。
- リンカスクリプトは、メモリ配置の指示で、その内容はUF2に**コードとしては含まれません**。許諾文は、ここと上の原文ファイル、コアのソースZIP内の各ファイルで、原文のまま提供しています。

## 4-5. 著作権者の一覧(リンクされる/取り込まれるソースの表示から)

MIT / BSD / Apache の表示のため、著作権者の表記を以下に列記します(ファイルにより年や表記が異なります)。

- Adafruit Industries(2016〜2021。Bluefruit、LittleFS、InternalFileSystem、コアの一部)
- hathach / Ha Thach(tinyusb.org)(2016〜2021。TinyUSB、Bluefruit、`verify.h`)
- Reinhard Panhuber(2020。TinyUSB の `tusb_fifo.c`、`audio.h`)
- Nordic Semiconductor ASA(2015〜2020。nrfx、SoftDevice APIヘッダ)
- ARM Limited / Arm Ltd(2009〜2018。CMSISの起動コード・mdk、littlefs 2017、newlib の一部)
- Amazon.com, Inc. or its affiliates(2017。FreeRTOS Kernel V10.0.1)
- Arduino LLC / Arduino LCC、Sandeep Mistry、Hernando Barragan、David A. Mellis、Adrian McEwen、Paul Stoffregen(LGPL-2.1。Arduinoコア)
- CodeSourcery, Inc.(2007〜2010。リンカスクリプト): [CodeSourcery_linker-scripts.txt](third_party_licenses/CodeSourcery_linker-scripts.txt)
- newlib / libgloss の著作権者(Red Hat、UC Berkeley、AT&T、Lucent、Sun Microsystems、Linaro、CodeSourcery ほか): [newlib-and-libgloss_licenses.txt](third_party_licenses/newlib-and-libgloss_licenses.txt)
- Free Software Foundation(libgcc、libstdc++): GPL-3.0 + GCC Runtime Library Exception

## 5. GxEPD2 の完全な除去(検証結果)

| 検証 | 結果 |
|---|---|
| ソースに GxEPD2 / Adafruit_GFX / Adafruit_BusIO の `#include` がない | 確認(`build_uf2.sh` が自動検査) |
| 空のライブラリフォルダ(ユーザーライブラリ無し)でビルドできる | 確認(GxEPD2が無くても通る=依存していない) |
| 最終ELFのシンボル(`nm`)に GxEPD2 / Adafruit_GFX / Wire が無い | 確認(従来版: GxEPD2 51、GFX 23、Wire 10 / 新版: すべて 0) |
| 最終ELFの文字列に GxEPD2 / Adafruit_GFX が無い | 確認(`build_uf2.sh` が自動検査) |
| ビルドされたオブジェクト(`.o`)に GxEPD2 / GFX / BusIO が無い | 確認(リンクされるライブラリは Bluefruit、LittleFS、TinyUSB、InternalFS、SPIのみ) |
| GxEPD2由来のコードの複製がない | 実装は新規に書いたもの。ただし実装前にGxEPD2を読んだ点は4-3 |

### 外部ボタン長押しによる更新モード移行(v1.1.0 で追加)

- 追加したのは InQ 自身のコード(`button_debounce.h`、`dfu_hold.h`、`power_manager.cpp`、`.ino`。**MIT**)と、**もともとリンクされているArduinoコアの `wiring.c`(LGPL-2.1以上)内の関数 `enterUf2Dfu()` の呼び出し**だけです。
- **新しい第三者のライブラリ・ファイルは追加していません。** リンクされるアーカイブメンバー(`core.a` の28個ほか)・Nordic APIヘッダ由来のスタブ(`sd_*`、55)・LGPL対象のファイルの集合は、この機能を追加する前と同じです(確認済み)。
- ブートローダー(Adafruit nRF52 Bootloader / Seeed版。UF2に含まれない)の動作に依存しますが、その配布物は含めていません。

### CryptoCell CC310 の除外(v1.1.0。`build_uf2.sh` が毎回自動検査)

| 検証 | 結果 |
|---|---|
| 最終ELFのシンボル(`nm`)に `cc310`、`nRFCrypto`、`CRYS_`、`SaSi_`、LESC 関連が無い | 確認(CC310 を含めてビルドした場合: 58 シンボル / v1.1.0: 0) |
| 最終ELFの文字列、UF2の中身に `cc310`、`CryptoCell`、`SaSi`、`CRYS_`、`nRFCrypto` が無い | 確認(0件) |
| ビルドされたオブジェクトに nRFCrypto が無い。リンクマップに CC310 / nRFCrypto が無い | 確認 |
| ビルドに使われたライブラリ一覧(arduino-cli)に Adafruit nRFCrypto が無い | 確認 |
| リンクマップの差(CC310 を含めた場合→除外した場合): 取り除かれたのは **CC310 のアーカイブメンバーと Adafruit nRFCrypto のオブジェクト(計44)のみ**。CC310・LESC と無関係なオブジェクトの追加・削除は 0 | 確認 |
| 残る `CRYPTOCELL_IRQHandler` の名前 | nRF52840 の割り込みベクタの名前(コアのスタートアップコード)で、`Default_Handler` への弱い別名。CC310 のコードではない。CC310 は起動されない(`NRF_CRYPTOCELL` の有効化なし) |

## 6. 結論

- **GPL-3.0のGxEPD2は完全に除去**され、InQ自身のコードを MIT で公開する障害は無くなったと考えています(私見)。
- CryptoCell CC310 は v1.1.0 で**ビルドから除外**しました。Nordic APIヘッダは、**GPLとの衝突という問題は解消**しましたが、その再配布条件(3章6)を守る必要があり、
  配布ページでの明示が必要です。**Nordicへの確認、または弁護士等の確認は行っていません**。
- LGPL-2.1 のソース提供(コアのソースの置き場所)は、準備案を作成した段階で、**最終判断は未了**です(4-4)。
- 上記のとおり、**法的な解釈に不確実性が残る事項があります**。「問題ない」と断定するものではありません。
