# 依存関係(ビルドに必要なもの)

配布用UF2は、下表の**正確なバージョン**で再現できます(同じソースから、バイト単位で同一のUF2が得られることを確認済み)。
LGPL-2.1(Arduinoコア)の「ソース提供・再リンク可能」の条件を満たすため、これらの入手先と検証値を記録します。
`build_uf2.sh` は、ボードパッケージのバージョンが違うと中止します。

**このファームウェアは、Arduinoのユーザーライブラリを一切使いません**(ボードパッケージ同梱のライブラリだけ)。
旧版(v1.0.0)が使っていた GxEPD2 / Adafruit GFX / Adafruit BusIO は不要になりました。
`build_uf2.sh` は、空のライブラリフォルダを指定してビルドします(手元に入っているライブラリが紛れ込まないようにするため)。

## ボードパッケージ(Arduino IDE 2 のボードマネージャ、または arduino-cli)

追加のボードマネージャURL: `https://files.seeedstudio.com/arduino/package_seeeduino_boards_index.json`

| 名前 | バージョン | 入手先 | 検証値 |
|---|---|---|---|
| **Seeed nRF52 Boards**(`Seeeduino:nrf52`) | **1.1.13** | https://files.seeedstudio.com/arduino/core/nRF52/Seeed_nRF52_Boards-1.1.13.tar.bz2 | SHA-256 `5243bd456e8b7a3328725e17e6c6efc9712662f5aa27b7dc807911aeb0e93071`(インデックスの値と、実際にダウンロードされたファイルで一致を確認) |
| ソースリポジトリ(コアの上流) | — | https://github.com/Seeed-Studio/Adafruit_nRF52_Arduino | |
| arm-none-eabi-gcc(自動で導入) | 9-2019q4 (gcc 9.2.1) | https://github.com/adafruit/arduino-board-index/releases/download/build-tools/gcc-arm-none-eabi-9-2019-q4-major-mac.tar.bz2(macOS) | MD5 `241b64f0578db2cf146034fc5bcee3d4`(確認済み) |
| CMSIS(自動で導入) | 5.7.0 | https://files.seeedstudio.com/arduino/tools/res/CMSIS/CMSIS_5-5.7.0.tar.gz | SHA-256 `253523d485c30bd7f0d7f307536aaa843e6e37af2a819c525c12e81173f1a09c`(確認済み) |

ボードは **Seeed XIAO nRF52840 Plus**(FQBN `Seeeduino:nrf52:xiaonRF52840Plus`)、SoftDevice は S140 7.3.0(既定)。

## ライブラリ(Arduino ライブラリマネージャ)

**なし。** 外部ライブラリはインストール不要です。

(Bluefruit、TinyUSB、LittleFS、InternalFileSystem、SPI などは、上の **Seeed nRF52 Boards** に同梱されているものを使います。
コアに同梱の Adafruit nRFCrypto(Arm CryptoCell CC310 のバイナリを含む)は、v1.1.0 以降は**ビルドに使いません**。)

## ビルドツール

| 名前 | バージョン |
|---|---|
| arduino-cli(Arduino IDE 2同梱でも可) | 1.6.0 |
| Python 3 | 3.x(UF2変換に使用) |

## Arduinoコア(LGPL-2.1)のソースの提供について

このファームウェアは、LGPL-2.1(以上)のArduinoコアを静的にリンクします。利用者がコアを改変して再ビルドできるよう、
**コアのソースを、UF2を配布する場所(GitHub の Releases)から入手できる**ようにします(最終判断は未了。`THIRD_PARTY_LICENSES.md` の4章)。

- **同じ場所に置くもの**: `InQ_v<VERSION>_arduino-core-source.zip`(+ `.sha256`)。コア(Seeed nRF52 Boards 1.1.13)のうち、
  このファームウェアのビルドに使う `cores/`、`variants/`、`boards.txt`、`platform.txt`、`tools/uf2conv/`、使用する5つのライブラリのソースを、
  **各ファイルを改変せずに**抜き出したもの。`MANIFEST.sha256`(ファイルごとの SHA-256)と `CORE_FINGERPRINT`(**除外前の**全体の指紋)を含みます。
  Nordic SoftDevice 入りのブートローダー(`bootloader/`)や、他のボード用のバイナリ入りライブラリなど、別のライセンスの成果物は**含めません**。
- **この ZIP から除外している1ファイル**: `libraries/Bluefruit52Lib/src/utility/bootloader_util.c`
  (SHA-256 `869099f61a942c7d806bc2b6e5b3cb4348e879286ba7cfa431470e14ff92a1df`)。
  - **理由**: 冒頭に Nordic の旧形式のライセンス表示(「STANDARD SOFTWARE LICENSE AGREEMENT」「non-transferable」)があり、ソースの再配布を認める文言が確認できないため。
    InQ のビルドには**不要**で、最終バイナリにも含まれません(除外しても UF2 は同一)。詳しくは `THIRD_PARTY_LICENSES.md` の4-6。
  - **必要な場合の入手先**(公式のボードパッケージ「Seeed nRF52 Boards 1.1.13」に、このファイルが含まれています):
    - アーカイブ: https://files.seeedstudio.com/arduino/core/nRF52/Seeed_nRF52_Boards-1.1.13.tar.bz2
    - バージョン: 1.1.13 / SHA-256 `5243bd456e8b7a3328725e17e6c6efc9712662f5aa27b7dc807911aeb0e93071`(アーカイブ全体。上の表と同じ)
    - 公式のボードパッケージをインストールすれば、このファイルもインストールされます(ボードマネージャでの導入、または上の URL のアーカイブの展開)。
    - 除外の記録: ZIP 内の `EXCLUDED_FROM_THIS_ARCHIVE.txt`。
- **公式の入手先**: 上の表の公式アーカイブと SHA-256(第三者のサイトなので、同じ場所の ZIP を主、これを副とします)。
- コンパイルオプションとリンカ設定: コアの `platform.txt` / `boards.txt`、`build_uf2.sh`、ビルドの出力 `InQ_v<VERSION>.build-commands.txt`。
- `build_uf2.sh` は、ビルドに使ったコアの指紋を `firmware/CORE_FINGERPRINT` と比べ、**公式の無改変か、改変されたコアか**を `buildinfo.txt` に記録します
  (インストール済みの**公式のコア全体**との比較です。このファイルを削除すると、コアは「改変」と判定されます)。

コアを改変して再ビルドする手順は [docs/LGPL_RELINKING.md](docs/LGPL_RELINKING.md) にあります(macOS・Windows・Linux の各データフォルダの場所を含みます)。

ARM CryptoCell のライブラリは、v1.1.0 以降は**ビルドに含まれません**(`build_support/inq_no_cryptocell.h` で除外)。
