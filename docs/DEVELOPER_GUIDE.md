# InQ 端末ファームウェア 開発者ガイド

利用者向けの書き込み手順は [USER_GUIDE.md](USER_GUIDE.md)、配線は [HARDWARE.md](HARDWARE.md)、
ライセンスは [../THIRD_PARTY_LICENSES.md](../THIRD_PARTY_LICENSES.md) を参照。

## 1. 構成と対応ハードウェア

| 項目 | 内容 |
|---|---|
| マイコン | Nordic nRF52840(Seeed Studio **XIAO nRF52840 Plus**) |
| 開発環境 | Arduino(スケッチ: [xiao_epaper_ble/](../xiao_epaper_ble/))、ボードパッケージ **Seeed nRF52 Boards 1.1.13**(FQBN `Seeeduino:nrf52:xiaonRF52840Plus`) |
| BLE | Adafruit Bluefruit nRF52 ライブラリ(ボードパッケージ同梱)+ Nordic SoftDevice S140 7.3.0 |
| 電子ペーパー | WeAct Studio 4.2インチ 400×300(GDEY042T81、SSD1683。自前の最小ドライバ) |
| 配線 | [HARDWARE.md](HARDWARE.md) |
| 動作確認済みボード | XIAO nRF52840 **Plus** のみ。通常版・Senseは未確認 |

ファームウェアの機能・状態機械・電源管理の詳細は [xiao_epaper_ble/README.md](../xiao_epaper_ble/README.md)(開発時の記録。日本語)。

## 2. ビルド方法

### 2.1 配布用UF2の生成(推奨)

```bash
./build_uf2.sh            # VERSION ファイルのバージョン(現在 1.1.1)で生成
./build_uf2.sh 1.0.1      # バージョン指定
EPD_PROFILE=1 ./build_uf2.sh   # 電子ペーパーの更新方式を従来互換(高速フル更新)にする。ファイル名に -baseline が付く
```

`EPD_PROFILE` の意味は [EPAPER_DRIVER.md](EPAPER_DRIVER.md)(2=データシート標準・既定、1=従来互換)。

出力は `dist/`:

- `InQ_v<VERSION>[-baseline].uf2` … 配布するファイル
- `InQ_v<VERSION>[-baseline].uf2.sha256` … チェックサム
- `InQ_v<VERSION>[-baseline].buildinfo.txt` … コミット、**ソースのハッシュ**、ツールのバージョン、更新方式、BLEプロトコルバージョン、コアが公式の無改変か(`core sources`)
- `InQ_v<VERSION>[-baseline].build-commands.txt` … 実際に実行されたコンパイル/リンクのコマンド(パスは記号に置換)

スクリプトの動作:

1. `arduino-cli` を探す(PATH、またはArduino IDE 2同梱のもの)。
2. ソースが GxEPD2 / Adafruit GFX / BusIO を `#include` していないことを確認(していれば中止)。ボードパッケージのバージョンが [DEPENDENCIES.md](../DEPENDENCIES.md) と一致するか確認(不一致なら中止)。
3. ソース(`xiao_epaper_ble/`)に未コミットの変更があれば中止(`ALLOW_DIRTY=1` で続行可。配布物には非推奨)。
4. ソースのハッシュ(`*.ino`、`*.cpp`、`*.c`、`*.h`)を計算してbuildinfoに記録。
5. クリーンなビルドディレクトリで、**空のライブラリフォルダを指定して**コンパイル(手元のライブラリが紛れ込まない)。
   全ての C/C++ ファイルの先頭で `build_support/inq_no_cryptocell.h` を読み込み、CryptoCell CC310 を除外する(7.1)。
   ビルド後、最終ELFのシンボル・文字列・オブジェクト・リンクマップに GxEPD2 / Adafruit GFX / CC310 / nRFCrypto が無いことを確認(あれば中止)。
6. HEXをUF2に変換(下記)。
7. UF2を検証(ファミリID、通し番号、**書き込み先が 0x27000〜0xED000 内に収まること**=ブートローダー領域に触れないこと)。
8. SHA-256とビルド情報を出力。

必要なもの: Arduino IDE 2(または `arduino-cli`)、ボードマネージャで **Seeed nRF52 Boards 1.1.13** のインストール、
`python3`。**Arduinoのユーザーライブラリは不要**です。
macOS/Linuxで動作確認(WindowsはWSL/Git Bash想定。未確認)。

### 2.2 Arduino IDEで書き込む(開発用)

ボード「Seeed XIAO nRF52840 Plus」を選び、SoftDeviceは S140 7.3.0、Debug は Level 0 (Release)。
通常のアップロードで書き込める(IDEは1200bps touchでブートローダーに入れ、DFU zipを送る)。

### 2.3 再現性

同じソース・同じバージョンの環境なら、**ビルドのたびにバイト単位で同一のUF2が出る**
(複数回のクリーンビルドで同一であることを確認済み。`__DATE__`/`__TIME__` は未使用)。
配布物のSHA-256は `buildinfo.txt` と突き合わせて確認できる。

## 3. UF2ファイルの生成方法(内部の仕組み)

ボードパッケージのArduinoビルドは `.hex`/`.zip`(DFU)までしか出さず、このボードでは `.uf2` を出さない
(`platform.txt` のUF2レシピは特定ボードのみ有効)。そのため、同梱の変換ツールで変換する:

```bash
python3 ~/Library/Arduino15/packages/Seeeduino/hardware/nrf52/1.1.13/tools/uf2conv/uf2conv.py \
  -f 0xADA52840 -c -o InQ_v1.1.1.uf2 xiao_epaper_ble.ino.hex
```

- ファミリID `0xADA52840` = nRF52840。
- 書き込み先は 0x27000(S140 7.3.0の直後)から。リンカスクリプト `nrf52840_s140_v7.ld` の `FLASH ORIGIN = 0x27000` と一致する。
- **UF2に含まれるのはアプリ領域だけ**。SoftDevice(Nordic提供)・ブートローダーは含まない。

## 4. 使用ライブラリとバージョン

正確なバージョン・入手先・検証値は [DEPENDENCIES.md](../DEPENDENCIES.md)、ライセンスは
[THIRD_PARTY_LICENSES.md](../THIRD_PARTY_LICENSES.md)。主要なもの:

| 名前 | バージョン | ライセンス |
|---|---|---|
| Seeed nRF52 Boards(Adafruit nRF52 Arduinoコアの派生) | 1.1.13 | LGPL-2.1以上ほか(混在) |
| (Arduinoのユーザーライブラリ) | なし | GxEPD2 / Adafruit GFX / BusIO は使わない |
| Arm GNU Toolchain | 9-2019-q4(gcc 9.2.1) | — |
| arduino-cli | 1.6.0 | — |

## 5. ブートローダーの要件

- **Adafruit nRF52 Bootloader(UF2対応)** がインストール済みで、**SoftDevice S140 7.3.0** が書き込まれていること。
  Seeedの出荷時の構成で、Seeedのブートローダー配布物は `UF2 Bootloader 0.9.2-29-g6a9a6a3`(Plus用)、ドライブ名 `XIAO-BOOT`
  (ボードパッケージ内の `bootloader/Seeed_XIAO_nRF52840_Plus/` で確認)。
- **新品のXIAO nRF52840 Plus が上記構成で出荷されているかは、実機では未確認**(Seeed出荷時の構成という前提)。
  S140のバージョンが7.3.0以外だと、アプリ(0x27000〜)の配置が合わず動かない可能性がある。
- 利用者がブートローダーを書き換える必要はない。ブートローダー自体は本ファームウェアの配布物では変更しない。
- **OTA(Bluetooth経由の更新)は実装しない方針。** 更新手段はUSB(UF2)のみ。リセットボタンの2回押しでブートローダーに入る仕組みは
  ブートローダー側の機能で、アプリが壊れていても使える(ブートローダー領域には書き込まないことをUF2検証で保証している)。
- BLEプロトコル上は `kFwUpdateStart/End`(0x20/0x21)のコマンドIDが予約されているが、本ファームウェアは `kUnsupportedCommand` を返す。
- 設計方針: 利用者によるファームウェア更新を原則不要とし、機能追加はできるだけアプリ側で行う。端末はBluetooth通信・画像受信・
  電子ペーパー更新・省電力管理に専念する。

### 5.1 外部ボタン長押しでのUF2ブートローダー移行(v1.1.0 で追加)

ケースを開けずに更新できるよう、**USB接続中に外部ボタン(D9)を約10秒押し続ける**と、UF2ブートローダー(`XIAO-BOOT`。リセットボタンの2回押しと同じモード)へ移行する。
**ブートローダー自体は変更しない。追加のハードウェア・ライブラリも使わない。**

- **仕組み**: Arduinoコアの `enterUf2Dfu()`(`cores/nRF5/wiring.c`。LGPL、もともとリンクされるファイル)が、保持レジスタ `NRF_POWER->GPREGRET` に `0x57`(`DFU_MAGIC_UF2_RESET`)を書いてソフトリセットする。
  ブートローダーは起動時に `GPREGRET` を見て、`0x57` ならUF2モード(USBメモリ + シリアル)で起動する。
  - 確認した事実: 上流 Adafruit_nRF52_Bootloader(タグ 0.6.2 / 0.9.2)の `src/main.c` に `DFU_MAGIC_UF2_RESET 0x57` の処理があり、**ボードパッケージ同梱のSeeed製ブートローダー(`UF2 Bootloader 0.9.2-29-g6a9a6a3`)のバイナリを逆アセンブルして**、`GPREGRET` を読み `0x4e`/`0x57` で DFU 開始側へ分岐し、タイムアウト 3000 ms を設定することを確認した。
  - 実機(XIAO nRF52840 Plus、UF2 Bootloader 0.9.2-29-g6a9a6a3)で、10秒長押しによる `XIAO-BOOT` への移行と、再書き込みを確認した。
- **USB接続中のみ有効**: ファームウェアが `VBUS` 検出(`isUsbConnected()`)を条件にする。さらにブートローダー側にも安全装置がある: この経路で入ると「**3秒以内にUSBが列挙されなければアプリへ戻る**」(電池駆動時にブートローダーに居座って電池を消耗しない)。
- **判定ロジック**: `xiao_epaper_ble/dfu_hold.h`(純粋な状態機械。ホストテスト `test/host/test_dfu_hold.cpp`)。
  - 連続 `kHoldMs`(10000 ms)の押下で移行。3秒から紫のゆっくり点滅、8秒から速い点滅(`kFeedbackStartMs`/`kImminentStartMs`)。
  - **入力はチャタリング防止済みの押下状態**(`button_debounce.h`。生の状態が50 ms以上続いて確定したものだけ。従来のボタン検知と同じ実装)。押下・USB・非busyのどれかが途切れた(確定した解放を含む)時点で、カウントを0に戻す。**「短い途切れを続きとみなす」処理は無い**(開発中の試作版は生のピンの値と300 msの猶予を使っていたため、D9のノイズで誤移行した。下記)。
  - 画像受信・表示更新の進行中(`receiving` 状態で、最後の通信から8秒以内)は数えない。
  - 起動した時点でボタンが押されていた場合(スリープからの復帰操作を含む)は、**一度離されるまで数え始めない**(`requireReleaseFirst()`)。スリープ中からボタンを押し続けても移行しない。USB接続中にボタンで起こした場合は、一度離してから押し直して10秒。
  - **10秒が仕様**(誤作動防止を優先して決めた値)。変更する場合は `kHoldMs` の1か所だけ(変更すると、文書・ホストテストも更新が必要)。
- **D9のプルアップ(重要)**: D9(P1.14)はSPIの**MISO**ピンと同じ。EpaperDisplay::begin()の`SPI.begin()`(`nrfx_spim_init`)が、MISOを**プルなしの入力**へ設定し直し、`pinMode(D9, INPUT_PULLUP)`で付けたプルアップを外す(実機で確認: PIN_CNF が `0xC`→`0x0`)。ボタンが接続されていない/接触が弱いと、ピンが浮いて、触れていなくてもLOWを拾う。本ファームウェアは `setup()` で `SPI.begin()` の後に戻し、`loop()` でもレジスタを読んで毎回確認する(`PowerManager::ensureWakeButtonPullup()`)。これは長押しだけでなく、**従来のボタン検知(充電中のボタン操作)にも影響していた不具合の修正**。
- **既存動作への影響**: BLE通信、30秒タイムアウト、スリープ、画像表示は変更なし。`loop()` で1回ボタンを読む処理が増えるだけ(消費電力への影響は、スリープ中は無し、動作中も無視できる程度のはず。**未測定**)。追加される Nordic API のスタブも無い(`sd_*` は55のまま)。CryptoCell除外の構成でも同じに動く。
- **UF2書き込みモード中にUSBを取り外した場合(既存のブートローダーの動作)**: この経路(`GPREGRET=0x57`)で入ったブートローダーは、USBが3秒以内に認識されるまでを待ち、**認識された後は、タイムアウトなしで待機し続ける**
  (起動時の3秒タイマーは1回きりで、認識済みなら何もしない)。USBを取り外しても、ブートローダーはアプリへ戻らない(赤色LEDが速く明滅する。USB認識中はゆっくり明滅)。
  電池がつながっていれば、書き込みモードが維持され、USBを再接続しても `XIAO-BOOT` が出たままになる。**復帰**: USBを再接続し、UF2をもう一度コピーする(書き込み後に自動で再起動する)。
  上流のAdafruit_nRF52_Bootloaderには、これを改善する変更(USB取り外しでアプリへ戻る、無操作で終了するタイムアウト)が後から入っているが、Seeed出荷のブートローダー(0.9.2-29)には入っていない。
  **本プロジェクトはブートローダーを変更しないため、この動作は仕様として扱い、利用者向けの文書に注意として記載している**(USER_GUIDE 3章・5章、FLASHING 2章)。
  書き込みモードでは、ブートローダーは低消費電力待機を使わないため、通常の待機より多くの電力を使う(**消費電流は未測定**。長時間の放置は避けること)。
- **復旧**: 新しいファームウェアが「起動はするが `loop()` が動かない」場合は、長押しも効かない。**リセットボタンの2回押し**で必ず `XIAO-BOOT` に入れる(ブートローダーは常に生きている)。ケースを開けずに復旧する手段は無い(ブートローダーを変えない方針のため)。

## 6. Androidアプリとの通信仕様

詳細な定義は [ble_protocol.h](../xiao_epaper_ble/ble_protocol.h)(ファームウェア側)。アプリ側は非公開リポジトリの実装で、
**プロトコルを変更するときは両方を揃えること**(アプリは `HELLO_ACK` のバージョンが一致しないと接続を中止する)。

- **プロトコルバージョン: 2**
- 値はすべてリトルエンディアン。CRC32はIEEE 802.3。
- **広告名: `InQ-XXXX`**(XXXX = チップ固有ID `NRF_FICR->DEVICEID[0]` の下位16bitの16進数)。スキャンレスポンスに載せる。
  アプリは**名前ではなくサービスUUIDで検索**し、名前は表示・登録名にだけ使う。
  - 旧名称は `TaskEpaper-XXXX`(バージョン1.0.0の以前のビルド)。IDの生成方式は変更していない。
- GATT

| 種別 | UUID | プロパティ |
|---|---|---|
| Service | `2b81afe8-aef3-4068-8629-265368fa2bc4` | |
| Control | `ea24b5d6-43f7-4928-8969-383cc954c776` | Write + Notify |
| Data | `97596f8a-0dde-4ef2-931d-56a69fe79260` | Write + Write Without Response |

- **UUIDの状態**: 乱数(UUID v4)で発行した固定値。[6.1](#61-uuidの発行と管理)参照。
- 権限: `SECMODE_OPEN`(**ペアリング・暗号化・認証なし**。今回の方針では追加しない。利用者向けの注意事項に明記)。
  MTUは247を要求(`configPrphConn(251,…)`)。

| コマンド(Control Write) | ID | 内容 | 応答(Control Notify) |
|---|---|---|---|
| HELLO | 0x00 | | `0x80` + protocolVersion(1) + featureBitmap(u16) |
| IMAGE_START | 0x10 | totalSize(u32) chunkSize(u16) totalChunks(u16) crc32(u32) width(u16) height(u16) version(1) = 計18byte | `0x90` + chunkSize(u16) + bufferSize(u32) |
| IMAGE_END | 0x11 | | `0x91` + batteryMilliVolts(u16) + batteryPercent(1) + isCharging(1)。表示更新後に返す |
| IDENTIFY | 0x32 | LEDを緑で点滅 | `0x92` |
| (未実装) | 0x20,0x21,0x30,0x31 | | `0x9F` + `0x06`(未対応) |

- 画像チャンク(Data Write): `chunkIndex(u16)` + データ(最大 chunkSize)。画像は1bpp・横8px=1byte・MSBが左端。幅は8の倍数、
  パネル(400×300)以内。`totalSize == width×height/8` のみ検証し、特定サイズのホワイトリストは持たない。
  表示は左上基点で、余白は白。
- エラー応答 `0x9F` + コード: 0x02 サイズ不正 / 0x03 CRC不一致 / 0x04 チャンク欠落 / 0x06 未対応コマンド など。
- 同時に1接続・1転送。切断で受信状態を破棄する。

### 6.1 UUIDの発行と管理

- サービスと2つの特性のUUIDは、**乱数(UUID v4)で一度だけ発行した固定値**です。ビルドごと・端末ごとに変わりません。
  3つとも互いに異なり、Bluetooth SIGの標準ベースUUID(`0000xxxx-0000-1000-8000-00805f9b34fb`)や、
  連番のようなプレースホルダー値ではありません。値は上の表と [`BLE_PROTOCOL.md`](BLE_PROTOCOL.md) にあります。
- **ファームウェアのバイト列は、文字列表記の並びを丸ごと逆にした順序**(Adafruit Bluefruitのワイヤー順)で書かれています
  (`ble_service.cpp` の `kServiceUuid` / `kControlCharUuid` / `kDataCharUuid`)。文字列の左から読んだ順ではない点に注意してください。
- アプリ側(別リポジトリ)は同じ文字列を使います。ファームウェアとアプリで**完全一致している必要があり、互換や代替の仕組みはありません**。
  一致しないと、アプリは端末を見つけられません。
- 一致の確認: `python3 test/host/check_uuid_consistency.py`(ファームウェアのバイト列 ↔ コメント ↔ `BLE_PROTOCOL.md` を照合。
  `--dart <アプリのble_transport_service.dart>` を付けるとアプリ側の定義も照合)。UUIDがv4であること、3つが異なることも検査します。
- **UUIDを変えるとき**: ファームウェアのバイト列(逆順で記入)・`BLE_PROTOCOL.md`・アプリ側の定義を同時に変え、上の検査を通してください。
  OTAが無いため、書き込み済みの全端末で再書き込みが必要になります。
- 前のバージョン(v1.0.0 以前)は、別のUUID(開発用の仮値)を使っていました。**そのUUIDは現在のアプリ・ファームウェアのどちらでも使いません**。
  旧版のファームウェアを使う場合は、旧版のアプリと組み合わせてください(新旧は互いに接続できません)。

## 7. ライセンスに関する注意事項

**詳細は [../THIRD_PARTY_LICENSES.md](../THIRD_PARTY_LICENSES.md)。法的助言ではありません。**

- 本ファームウェア自身のソースは **MIT**([LICENSE](../LICENSE))。電子ペーパードライバは自前の実装で、GxEPD2(GPL-3.0)の
  コードは使っていない([EPAPER_DRIVER.md](EPAPER_DRIVER.md))。
- ビルドされたUF2には、サードパーティーのコンポーネント(LGPL-2.1のArduinoコア、MITのBluefruit等、
  Nordic APIヘッダ、newlib、libgcc)が含まれる。**ARM CryptoCell CC310 は v1.1.0 以降は含まれない**(下の7.1)。それぞれの条件(著作権表示の同梱、LGPLの再リンク可能性など)は
  THIRD_PARTY_LICENSES.md の3章。
- Androidアプリは別プログラム(BLEで通信するだけ)で、本リポジトリに含めない。
- **残る確認事項**: Nordic APIヘッダ(Nordic製ICでのみ使用)は、GPL-3.0のコードが無くなったことで「GPLとの矛盾」の問題は消えたが、
  その条件を守って再配布することになる。LGPL-2.1のコアのソース提供の方法は、準備案の段階(LGPL_RELINKING.md、DEPENDENCIES.md)。コアのソースZIPからは、Nordic の旧形式のライセンス表示を持つ `bootloader_util.c` を除外している(THIRD_PARTY_LICENSES.md 4-6)。
  詳しくは THIRD_PARTY_LICENSES.md の4章。
### 7.1 ARM CryptoCell CC310 を含めない仕組み(v1.1.0 以降)

- Seeed のコアの Bluefruit は、`#ifdef NRF_CRYPTOCELL` の中で CC310 を初期化(LESC ペアリング用)する。`NRF_CRYPTOCELL` は nRF52840 のヘッダが無条件に
  定義するため、何もしないと、BLE の認証を使わなくても CC310 のライブラリ(`libnrf_cc310`)と Adafruit nRFCrypto がリンクされる。
- `build_uf2.sh` は、全ての C / C++ ファイルの先頭で `build_support/inq_no_cryptocell.h`(`-include`)を読み込み、`NRF_CRYPTOCELL` を未定義にする。
  **Arduinoコアやライブラリのソースは変更しない**。
- 失う機能は LESC(楕円曲線の鍵交換を使うペアリング)のみ。InQ は認証を使わない(`SECMODE_OPEN`)ので、通信仕様に影響しない。
- ビルド時に、最終ELF・文字列・オブジェクト・リンクマップに `cc310` / `nRFCrypto` / `CRYS_` / `SaSi` / LESC が無いことを自動検査する(あれば失敗する)。
- **Arduino IDE から直接ビルドすると、この除外は効かず、CC310 を含むバイナリになる**。配布用のビルドは `build_uf2.sh` で行うこと。

### 7.2 LGPL対象部分の改変と再生成

[LGPL_RELINKING.md](LGPL_RELINKING.md) を参照。`build_uf2.sh` は、ビルドに使ったコアが公式の無改変か(`firmware/CORE_FINGERPRINT` との一致)を
`buildinfo.txt` に記録し、実際のコンパイル/リンクのコマンドを `build-commands.txt` に残す。

- 公開リポジトリの作成方法は[8. 公開用リポジトリ](#8-公開用リポジトリinq-firmware)。

### 個人情報・認証情報の混入

ソースを検索した範囲(メールアドレス、ユーザー名、パス、パスワード、トークン、Wi-Fi等)では**該当なし**。
チップ固有IDは広告名の下位16bitとして電波に乗る(個人情報ではない)。公開用のエクスポートスクリプト
(`tool/export_inq_firmware.sh`)は、公開前に禁止パターンの検査を自動で行う。

## 8. 公開用リポジトリ(inq-firmware)

非公開リポジトリ(アプリ+ファームウェア)の `firmware/` ディレクトリが、そのまま公開リポジトリの中身になるように構成している
(`firmware/` の中だけで、ビルド・ドキュメント・ライセンスが完結する)。

```
inq-firmware/
├── LICENSE                     MIT(InQ自身のコード)
├── README.md
├── THIRD_PARTY_LICENSES.md
├── third_party_licenses/       ライセンス全文
├── DEPENDENCIES.md             依存関係(バージョン・入手先・検証値)
├── VERSION                     ファームウェアのバージョン
├── CORE_FINGERPRINT            公式の無改変コアの指紋(ビルドが改変コアかの判定用)
├── build_uf2.sh                ビルドスクリプト
├── build_support/              ビルド補助(CryptoCell を除外するヘッダ)
├── xiao_epaper_ble/            ファームウェアのソース(Arduinoスケッチ。初期画面は welcome_screen.*、welcome_image.*、inq_welcome_marker.c)
├── assets/                     初期画面の元画像(InQのロゴを含む。MITの対象外。NOTICE.md 参照)
├── tools/                      元画像を埋め込みデータに変換するスクリプト(png_to_welcome.py)
├── docs/
│   ├── USER_GUIDE.md           利用者向けガイド
│   ├── DEVELOPER_GUIDE.md      このファイル
│   ├── HARDWARE.md             対応ハードウェアと配線
│   ├── PARTS.md                部品一覧
│   ├── FLASHING.md             書き込み手順と動作条件
│   ├── LGPL_RELINKING.md       LGPL対象部分(Arduinoコア)の改変と再生成
│   ├── DISTRIBUTION_PAGE.md    配布ページ・リリースノートの文面(案)
│   ├── BLE_PROTOCOL.md         Bluetooth通信仕様(UUID、コマンド、画像形式)
│   └── EPAPER_DRIVER.md        電子ペーパードライバの仕様・参考資料
├── test/host/                  ホスト(PC)でのテスト(ドライバ、UUID一致検査)
└── dist/                       配布用UF2・SHA-256・ビルド情報
```

**公開対象だけを安全に分離する方法**: 非公開リポジトリの履歴をそのまま公開(`git subtree split` 等)すると、アプリに関する
コミットメッセージが含まれるため、使わない。代わりに、**許可リスト方式のエクスポートスクリプト**で、上記のファイルだけを
別のディレクトリへコピーする(履歴は引き継がない)。

```bash
tool/export_inq_firmware.sh [出力先]    # 既定: ../inq-firmware(ローカルのディレクトリを作るだけ。gitの操作や公開はしない)
```

スクリプトは、(1) 許可リストにあるファイルだけをコピー、(2) 非公開リポジトリのパスへのリンクを平文に置換、
(3) 出力先を禁止パターン(署名鍵・キーストア、メールアドレス、個人のホームディレクトリのパス、広告ID等)で検査し、
アプリのソースや設定ファイル(`.dart`、`pubspec.yaml`、Gradle等)が混入していないことも確認して、見つかったら中止する。出力先を確認したあとで、`git init` と公開は手動で行う。

## 9. 配布前の動作確認項目

リリース前に、次を確認する。

- `test/host/run.sh` が両プロファイルで通る。`python3 test/host/check_uuid_consistency.py` が通る。
- `./build_uf2.sh` が成功し(CryptoCell・GxEPD2が含まれないことの自動検査を含む)、`buildinfo.txt` の `core sources` が **unmodified** になっている。
- `ALLOW_DIRTY` を付けずに `./build_uf2.sh` でビルドでき、同じソースから同じUF2(同じSHA-256)ができる。
- 実機: 書き込み、表示、LED、30秒のタイムアウト、省電力と復帰、連続送信、電池表示、複数台の識別、**ボタン長押しでの `XIAO-BOOT` 移行(USBあり/なし、途中で離す、受信中)**。
- UF2の中に、ビルド環境の絶対パス・GxEPD2・Adafruit GFXが無い(`build_uf2.sh` が自動検査)。
- `THIRD_PARTY_LICENSES.md` の「残る確認事項」が確認済みである。
