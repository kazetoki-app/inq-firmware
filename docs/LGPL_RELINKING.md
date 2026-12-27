# LGPL対象部分の改変と、ファームウェアの再生成(再リンク)

InQ 端末ファームウェアは、**Seeed nRF52 Boards 1.1.13 の Arduino コア(LGPL-2.1 以上)を静的にリンク**しています。
LGPL-2.1 は、利用者が「ライブラリを改変し、それを組み込んだ実行ファイルを作り直す(再リンク)」ことができることを求めます。
この文書は、その方法と、確認した内容をまとめたものです。

> English summary: InQ firmware statically links the Seeed nRF52 Boards 1.1.13 Arduino core (LGPL-2.1-or-later). You can modify the core
> and regenerate the UF2: install the core, edit the files (the unmodified sources are in `InQ_v<VERSION>_arduino-core-source.zip` next to the UF2; one file, `bootloader_util.c`, is deliberately omitted from that ZIP because of its license notice, is not part of the InQ binary, and is included in the official board package),
> then run `firmware/build_uf2.sh`. `buildinfo.txt` records whether the core was unmodified. Tested on macOS with arduino-cli 1.6.0.

## 1. LGPL の対象は何か

| 項目 | 内容 |
|---|---|
| ライブラリ | Seeed nRF52 Boards **1.1.13**(Adafruit nRF52 Arduino コアの派生)。コア全体の [LICENSE](../third_party_licenses/LGPL-2.1_Seeed-nRF52-core_Arduino.txt) は **LGPL-2.1 以上**(Arduino LLC、Sandeep Mistry、Adafruit Industries) |
| 実際にリンクされる LGPL のソース(13ファイル) | `cores/nRF5/` の `Print.cpp`、`WString.cpp`、`abi.cpp`、`delay.c`、`avr/dtostrf.c`、`hooks.c`、`itoa.c`、`main.cpp`、`new.cpp`、`wiring.c`、`wiring_analog_nRF52.c`、`wiring_digital.c`、および `libraries/SPI/SPI.cpp` |
| LGPL ではないもの(同じコアに同梱) | FreeRTOS(MIT)、nrfx(BSD-3-Clause)、CMSIS/MDK(Apache-2.0)、Adafruit のライブラリ(MIT / BSD-3-Clause)、TinyUSB(MIT)、littlefs(BSD-3-Clause)。ファイルごとの表示に従います([THIRD_PARTY_LICENSES.md](../THIRD_PARTY_LICENSES.md)) |
| 方針 | コア全体が LGPL-2.1 以上と表示されているため、**コアのソースは、LGPL対象のファイルだけでなく、ビルドに使うものを一式**提供します(各ファイルは改変なし。**ライセンス表示が特殊な1ファイル `bootloader_util.c` だけは除外**。下の「2-1」) |

## 2. 改変して再生成する手順

必要なもの: macOS(確認済み。Windows・Linux は未確認。手順は同じ)、Arduino IDE 2 または arduino-cli(1.6.0 で確認)、Python 3、bash(Windows は Git Bash または WSL)。手順の詳細は [DEPENDENCIES.md](../DEPENDENCIES.md)。

1. **コアをインストール**する(ボードマネージャで「Seeed nRF52 Boards」1.1.13。コンパイラもここで入ります)。
2. **ソースを入手**する: UF2 と同じ場所(GitHub Releases)の `InQ_v<VERSION>_arduino-core-source.zip`(コアのソースを**改変せずに**抜き出したもの。
   `MANIFEST.sha256` でファイルごとの SHA-256 を確認できます)。公式アーカイブ(`DEPENDENCIES.md` の URL と SHA-256)からでも同じものが得られます。
3. **ファイルを改変**し、インストール済みのコアの**同じ相対パス**に置きます。
   - macOS: `~/Library/Arduino15/packages/Seeeduino/hardware/nrf52/1.1.13/`
   - Windows: `%LOCALAPPDATA%\Arduino15\packages\Seeeduino\hardware\nrf52\1.1.13\`(Git Bash では `$LOCALAPPDATA/Arduino15/packages/Seeeduino/hardware/nrf52/1.1.13/`)
   - Linux: `~/.arduino15/packages/Seeeduino/hardware/nrf52/1.1.13/`
   - 実際の場所は `arduino-cli config get directories.data` で分かります。
   - 例: `cores/nRF5/Print.cpp` を編集して、`…/1.1.13/cores/nRF5/Print.cpp` に上書き。
4. **ビルド**: `firmware/` で `./build_uf2.sh`(改変したコアで再コンパイル・再リンクされ、`dist/InQ_v<VERSION>.uf2` ができます)。
   - 改変したコアでのビルドは、「注意: Arduinoコアの内容が公式の無改変版と一致しません」と表示され、
     `dist/InQ_v<VERSION>.buildinfo.txt` の `core sources` に **MODIFIED** と記録されます。公式配布物として公開しないでください。
5. **書き込み**: [FLASHING.md](FLASHING.md)(ブートローダーを2回リセットで起動し、UF2 をコピー)。

### 2-0. ZIP だけではビルドできません(公式のボードパッケージが必要)

ZIP は、**ソースだけ**を抜き出したものです。コンパイラ、`adafruit-nrfutil`(ビルドの最後に呼ばれる、DFU用の補助ツール。UF2には関係しないバイナリ)などの**実行ファイルは、公式のボードパッケージ(手順1)に入っています**。
手順1でボードパッケージをインストールしたうえで、ZIP の中のファイルを、インストール済みコアの同じ相対パスへ重ねてください(手順3)。ZIP のソースだけでコアを組み立てて、補助ツール(`tools/adafruit-nrfutil`)だけを公式パッケージから戻した構成でも、
無改変でUF2が同一になり、LGPL対象ファイルの改変で1バイトだけ変わることを確認しています(下の E4)。

### 2-1. ZIP に含めていない1ファイル

- `libraries/Bluefruit52Lib/src/utility/bootloader_util.c`(SHA-256 `869099f61a942c7d806bc2b6e5b3cb4348e879286ba7cfa431470e14ff92a1df`)は、**ソースZIPに含めていません**。
  冒頭に Nordic の旧形式のライセンス表示があり、ソースの再配布を認める文言が確認できないためです。**InQ のバイナリには含まれず**(OTA DFU サービスだけが使う関数。InQ は使わない)、
  **このファイルがなくてもビルドは成功し、UF2 は同一**です。除外の記録は、ZIP内の `EXCLUDED_FROM_THIS_ARCHIVE.txt`。
- 公式のボードパッケージ(手順1でインストールするもの)には、このファイルが含まれているので、**通常は何もする必要はありません**。
  公式アーカイブ(`https://files.seeedstudio.com/arduino/core/nRF52/Seeed_nRF52_Boards-1.1.13.tar.bz2`、SHA-256 `5243bd456e8b7a3328725e17e6c6efc9712662f5aa27b7dc807911aeb0e93071`)でも入手できます(詳細: [DEPENDENCIES.md](../DEPENDENCIES.md))。
- `build_uf2.sh` は、**インストール済みの公式のコア全体**の指紋と比べます。このファイルを削除したコアは「改変」(MODIFIED)と記録されますが、UF2 の内容は変わりません。

元に戻すには、ボードマネージャでコアを再インストールします(`MANIFEST.sha256` と比べて、無改変であることを確認できます)。

## 3. コンパイルオプションとリンカ設定の入手場所

| 内容 | 場所 |
|---|---|
| コンパイル/リンクのレシピ(`-mcpu=cortex-m4`、`-Ofast`、`-Wl,--gc-sections` など) | コアの `platform.txt`、`boards.txt`(ソースのZIPに含まれます) |
| リンカスクリプト(`nrf52840_s140_v7.ld`) | コアの `cores/nRF5/linker/`(同上) |
| InQ が追加するオプション(`-DINQ_EPD_PROFILE`、`-include build_support/inq_no_cryptocell.h`、`-ffile-prefix-map`) | `firmware/build_uf2.sh` |
| **実際に実行されたコマンド**(パスは記号に置換) | ビルドの出力 `dist/InQ_v<VERSION>.build-commands.txt`(Releases にも添付) |
| ツールチェーン(arm-none-eabi-gcc 9-2019q4)の入手先と検証値 | [DEPENDENCIES.md](../DEPENDENCIES.md)(コンパイラは、LGPL 6条の「OS の主要な構成要素として通常配布されるもの」にあたるものとして、同梱しません) |

## 4. オブジェクトファイルは必要か

- **InQ のソースは MIT で、ソースのまま提供**しています。LGPL-2.1 の6条(a)は、「ライブラリを使う作品」を「オブジェクトコード**および/または**ソースコード」で提供すればよいとしています。
  そのため、InQ のオブジェクトファイル(`.o`)の別配布は**不要**と考えています(法的解釈。弁護士の確認はしていません)。
- 利用者は、ソースからすべてのオブジェクトを作り直せます(上の手順)。

## 5. 確認した内容(2026-12-14〜12-19、macOS、arduino-cli 1.6.0)

実験は、実際のコアには触れず、Arduino のデータフォルダを複製した**実験用環境**で行いました(正式なファームウェアには反映していません)。

| 実験 | 結果 |
|---|---|
| E0: 無改変のコア、別のデータフォルダ、別のソースの場所(公開予定のツリーのコピー)でビルド | UF2 が**バイト単位で同一**(v1.1.0 は SHA-256 `16d14427…`。2026-12-19 に、公開ZIPの展開物でも再確認)。`buildinfo` は「core sources: unmodified」 |
| E1: ZIP から取り出した LGPL 対象の2ファイル(`Print.cpp`、`wiring.c`)を改変してコアに戻し、`build_uf2.sh` で再生成 | 成功。**UF2 が変わり**(+40バイト)、改変した文字列を含む。シンボルの差は、追加した変数と `init()` の大きさのみ。ビルド後の検査(GxEPD2・CC310 が含まれないこと)も通った。`buildinfo` は「MODIFIED」 |
| 参考: 改変した変数がどこからも参照されない場合 | リンカ(`--gc-sections`)がその変数を捨てるため、UF2 は変わらない(コンパイル自体は行われる)。改変の効果を確認するときは、参照される関数を変える |
| E2(2026-12-19): 上の E0 の環境で、`bootloader_util.c` を**削除**してビルド | 成功。UF2 は**正式版とバイト単位で同一**(SHA-256 `16d14427…`)。`buildinfo` は「core sources: MODIFIED」(コアの指紋が変わるため) |
| E3: E2 の状態で、ZIP から取り出した `wiring.c`(`DFU_MAGIC_UF2_RESET` の `0x57`→`0x58`)を改変して再ビルド | 成功。E2 との差は**1バイトのみ**(`0x57→0x58`)。LGPL対象ファイルを改変して再リンクできることを、除外後の構成で再確認 |

| E4(2026-12-19): **最終版の ZIP**から展開した公開ツリーで、インストール済みコアの「ZIP に含まれないファイルをすべて削除」(コアのソースは ZIP の 810 ファイルだけ。`bootloader_util.c` なし。補助ツール `tools/adafruit-nrfutil` だけ公式パッケージから戻す)してビルド | 成功。UF2 は**正式版とバイト単位で同一**(`16d14427…`)。さらに ZIP の `wiring.c`(`0x57`→`0x58`)を改変して再ビルドすると、**1バイトのみ**変わる。ZIP の提供範囲に、ビルドに必要なソースの不足がないことの確認 |

macOS 以外(Windows、Linux)は確認していません(確認でき次第、この表に追記します)。

## 6. 注意

- この文書は法的助言ではありません。LGPL の条件を満たしているかどうかの最終的な判断は、専門家の確認を受けてください。
- InQ のファームウェアには **ARM CryptoCell CC310 のライブラリは含まれません**(v1.1.0 以降)。CC310 の「リバースエンジニアリング禁止」が、LGPL の「デバッグのためのリバースエンジニアリングを許す」条件と
  衝突し得るという懸念は、CryptoCell を除外したことで生じません([THIRD_PARTY_LICENSES.md](../THIRD_PARTY_LICENSES.md) の4章)。
