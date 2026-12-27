# BLE 通信仕様(InQ 端末ファームウェア)

InQ アプリ(スマートフォン)と InQ 端末(XIAO nRF52840 Plus)の間の、Bluetooth Low Energy(BLE)の通信仕様です。
**プロトコルバージョン: 2**(`xiao_epaper_ble/ble_protocol.h` の `kProtocolVersion`)。

> この文書は、ファームウェアのソース(`ble_protocol.h`、`ble_service.cpp`)から書き起こしています。食い違いがある場合はソースが正です。

## 1. 認証について(必ずお読みください)

**この通信には認証・暗号化がありません。** ペアリングやパスキーは使いません。端末がBluetooth待機中(ボタンを押してから約30秒)は、
近くにいる第三者が、同じ仕様のアプリや機器を使って表示を書き換えられる可能性があります。待機中以外は接続を受け付けません。

## 2. 広告(アドバタイズ)

| 項目 | 内容 |
|---|---|
| ローカル名 | `InQ-XXXX`(`XXXX` はチップ固有ID `FICR->DEVICEID[0]` の下位16ビットを16進4桁。複数台を区別するための識別子で、個人情報ではない) |
| 広告パケット | Flags、TxPower、128ビット Service UUID(下の表) |
| スキャンレスポンス | ローカル名(広告パケットの31バイト上限に収まらないため) |
| 接続 | 同時に1台のみ(ペリフェラル。`Bluefruit.begin()` の既定値 `prph_count = 1` を使用) |

アプリは、Service UUID でスキャンをフィルタして端末を見つけます。

## 3. GATT サービス

UUID は、乱数(UUID v4)で一度だけ生成した固定値です。ビルドや端末ごとには変わりません。
Bluetooth SIG が定めた標準 UUID(Generic Access 等)は変更していません。

| 名前 | UUID | プロパティ |
|---|---|---|
| Service | `2b81afe8-aef3-4068-8629-265368fa2bc4` | — |
| Control キャラクタリスティック | `ea24b5d6-43f7-4928-8969-383cc954c776` | Write(応答あり)+ Notify |
| Data キャラクタリスティック | `97596f8a-0dde-4ef2-931d-56a69fe79260` | Write(応答あり)+ Write Without Response |

- 権限は Open(暗号化なし)。Control の最大長 32 バイト、Data の最大長 248 バイト(MTU 247 に対応)。
- **ファームウェア内では、UUID は「文字列の並びを丸ごと反転したバイト列」で保持します**(Adafruit Bluefruit ライブラリの慣習)。
  たとえば Service UUID は `{0xc4, 0x2b, 0xfa, 0x68, …, 0xaf, 0x81, 0x2b}` です。この並びと上の文字列表記の一致は
  `test/host/check_uuid_consistency.py` で検査できます。
- 旧版(v1.0.0)の仮の UUID とは**互換性がありません**。旧 UUID を探す処理は入っていません。

## 4. 数値の表現

すべての複数バイトの数値は**リトルエンディアン**です。CRC32 は IEEE 802.3 多項式(`0xEDB88320`、初期値・最終 XOR とも `0xFFFFFFFF`)。

## 5. Control へのコマンド(アプリ → 端末)

| ID | 名前 | ペイロード | 備考 |
|---|---|---|---|
| `0x00` | HELLO | protocolVersion(1) | ハンドシェイク |
| `0x10` | IMAGE_START | totalSize(u32)、chunkSize(u16)、totalChunks(u16)、crc32(u32)、width(u16)、height(u16)、protocolVersion(1)(計17バイト) | 画像転送の開始 |
| `0x11` | IMAGE_END | totalChunksSent(u16) | 転送の終了。受信チャンク数とCRC32を検証して表示 |
| `0x32` | IDENTIFY | なし | 端末のLEDを点滅させる(複数台の区別用)。画像転送とは無関係 |
| `0x20`、`0x21`、`0x30`、`0x31` | (ファームウェア更新、バッテリー取得、状態取得) | — | **未実装**(将来用に予約。受け取ると `UNSUPPORTED_COMMAND` を返す) |

## 6. Control の応答(端末 → アプリ。Notify)

| ID | 名前 | ペイロード |
|---|---|---|
| `0x80` | HELLO_ACK | protocolVersion(1)、featureBitmap(u16)(bit0=画像転送) |
| `0x90` | READY | maxChunkSize(u16)、availableBuffer(u32) |
| `0x91` | TRANSFER_COMPLETE | batteryMilliVolts(u16)、batteryPercent(1)、isCharging(1) |
| `0x92` | IDENTIFY_ACK | なし |
| `0x9F` | ERROR | errorCode(1) |

エラーコード: `0x01` BUSY、`0x02` SIZE_TOO_LARGE(サイズ不正)、`0x03` CRC_MISMATCH、`0x04` MISSING_CHUNK、`0x05` TIMEOUT、
`0x06` UNSUPPORTED_COMMAND、`0x07` PROTOCOL_VERSION_MISMATCH。

## 7. 画像の転送手順

1. アプリが Control の Notify を購読する。
2. `HELLO` → `HELLO_ACK`。
3. `IMAGE_START`(サイズ・チャンク情報・CRC32・幅・高さ)→ `READY`。
4. Data へ、チャンクを順に書き込む。**各チャンク = チャンク番号(u16) + データ**。1チャンクのデータ長は `chunkSize`
   (MTUから ATT ヘッダ 3 + チャンク番号 2 を引いた値)。アプリは応答ありの書き込みを使う。
5. `IMAGE_END` → 端末が受信チャンク数とCRC32を検証 → 電子ペーパーを更新 → `TRANSFER_COMPLETE`(バッテリー情報つき)。
   検証に失敗すると `ERROR`(`MISSING_CHUNK` / `CRC_MISMATCH`)。

### 画像データの形式

- 1ビット/ピクセル、**横8ピクセル = 1バイト、MSB が左端**。**1 = 黒、0 = 白**。上から下へ、行ごとに詰める。
- `totalSize = width × height ÷ 8`。`width` は **8の倍数**で、`width ≤ 400`、`height ≤ 300`(パネルの物理解像度)。
  条件を満たさない場合は `SIZE_TOO_LARGE`。
- パネルの左上を基点に描画する。余白は白。

## 8. 端末のタイミング(参考)

ボタンを押すと Bluetooth 待機(約30秒。受信のたびにリセット)→ 受信 → 表示更新 → 結果表示(約3秒)→ Deep Sleep(System OFF)。
表示更新中は約数秒かかる([EPAPER_DRIVER.md](EPAPER_DRIVER.md))。
