// SPDX-License-Identifier: MIT
// Copyright (c) 2026 kazetoki
#include "ble_service.h"

#include <bluefruit.h>
#include <nrf.h>

#include <cstdio>
#include <cstring>

#include "ble_protocol.h"
#include "epaper_display.h"
#include "power_manager.h"

namespace {

// Flutter側 lib/ble/ble_transport_service.dart の EpaperBleUuids、および
// docs/BLE_PROTOCOL.md の表と、必ず一致させること(下の文字列表記が正):
//   Service : 2b81afe8-aef3-4068-8629-265368fa2bc4
//   Control : ea24b5d6-43f7-4928-8969-383cc954c776
//   Data    : 97596f8a-0dde-4ef2-931d-56a69fe79260
// 3つとも乱数(UUID v4)で一度だけ生成した固定値で、ビルドや端末ごとに変わらない。
// AdafruitのBLEUuid(uint8_t[16])は、UUID文字列の並び順ではなく、
// バイト列を丸ごと反転させたワイヤーフォーマット順で渡す必要がある
// (Nordic UART Serviceの公式サンプルと同じ慣習)。
// 一致は test/host/check_uuid_consistency.py で検査できる。
uint8_t const kServiceUuid[16] = {0xc4, 0x2b, 0xfa, 0x68, 0x53, 0x26, 0x29, 0x86,
                                   0x68, 0x40, 0xf3, 0xae, 0xe8, 0xaf, 0x81, 0x2b};
uint8_t const kControlCharUuid[16] = {0x76, 0xc7, 0x54, 0xc9, 0x3c, 0x38, 0x69, 0x89,
                                       0x28, 0x49, 0xf7, 0x43, 0xd6, 0xb5, 0x24, 0xea};
uint8_t const kDataCharUuid[16] = {0x60, 0x92, 0xe7, 0x9f, 0xa6, 0x56, 0x1d, 0x93,
                                    0xf2, 0x4e, 0xde, 0x0d, 0x8a, 0x6f, 0x59, 0x97};

BLEService epaperService(kServiceUuid);
BLECharacteristic controlChar(kControlCharUuid);
BLECharacteristic dataChar(kDataCharUuid);

// ---- 画像受信の状態 ----
// v1方針: 欠落チャンクの部分再送はせず、IMAGE_END時に受信数とCRC32をまとめて
// 検証する。不整合があればERROR応答を返し、Flutter側が丸ごと再送する。
enum class TransferState : uint8_t { kIdle, kReceiving };

TransferState transferState = TransferState::kIdle;
uint8_t imageBuffer[EpaperDisplay::kImageSize];
uint32_t expectedTotalSize = 0;
uint16_t expectedChunkSize = 0;
uint16_t expectedTotalChunks = 0;
uint32_t expectedCrc32 = 0;
uint16_t expectedWidth = 0;
uint16_t expectedHeight = 0;
uint16_t receivedChunkCount = 0;

// メインループがpollEvent()で取り出すまで保持する直近のイベント1件。
// BLEコールバックはRTOSの別タスクから呼ばれるため、単純な代入で十分な
// enum(1ワード)であってもvolatileを付けて最新値の読み取りを保証する。
volatile BleService::Event pendingEvent = BleService::Event::none;

// 直近で切断が発生したかを示すフラグ。pendingEventとは別に持つ理由は
// pollDisconnected()のコメント、およびonDisconnect()のコメントを参照。
volatile bool disconnectOccurred = false;

void sendControlNotify(const uint8_t* data, uint16_t len) {
  // [DEBUG] notify()の成否とnotifyEnabled状態を確認するための一時的な出力。
  // 動作確認が取れたら削除してよい。
  const bool enabled = controlChar.notifyEnabled();
  const bool ok = controlChar.notify(data, len);
  Serial.print("[DEBUG] notify id=0x");
  Serial.print(data[0], HEX);
  Serial.print(" len=");
  Serial.print(len);
  Serial.print(" notifyEnabled=");
  Serial.print(enabled);
  Serial.print(" notify()=");
  Serial.println(ok);
}

void sendError(uint8_t errorCode) {
  uint8_t payload[2] = {BleProtocol::Response::kError, errorCode};
  sendControlNotify(payload, sizeof(payload));
  pendingEvent = BleService::Event::transferError;
}

void handleHello() {
  Serial.println("[DEBUG] handleHello() called");
  uint8_t payload[4];
  payload[0] = BleProtocol::Response::kHelloAck;
  payload[1] = BleProtocol::kProtocolVersion;
  BleProtocol::writeUint16LE(payload + 2, BleProtocol::kFeatureImageTransfer);
  sendControlNotify(payload, sizeof(payload));
}

void handleImageStart(const uint8_t* data, uint16_t len) {
  // ペイロード: totalSize(u32) + chunkSize(u16) + totalChunks(u16) + crc32(u32)
  //           + width(u16) + height(u16) + protocolVersion(1byte) = 17byte、
  //           CMD(1byte)と合わせて18byte。
  // width/heightはアプリ側の設定画面で選べるプリセットに対応するもので、
  // ここでは特定の値をホワイトリストで受け付けるのではなく、
  // 「パネルの物理サイズに収まっているか」「totalSizeと矛盾しないか」
  // だけを汎用的に検証する。こうすることで、アプリ側で新しいプリセットを
  // 追加してもファームウェアの修正が不要になる。
  if (len < 18) {
    sendError(BleProtocol::ErrorCode::kUnsupportedCommand);
    return;
  }

  const uint32_t totalSize = BleProtocol::readUint32LE(data + 1);
  const uint16_t chunkSize = BleProtocol::readUint16LE(data + 5);
  const uint16_t totalChunks = BleProtocol::readUint16LE(data + 7);
  const uint32_t crc = BleProtocol::readUint32LE(data + 9);
  const uint16_t width = BleProtocol::readUint16LE(data + 13);
  const uint16_t height = BleProtocol::readUint16LE(data + 15);

  // パネルの物理解像度(EpaperDisplay::kWidth/kHeight)を超えていないか、
  // 1byte=横8pxへの詰め方に合わせて横幅が8の倍数になっているか、
  // そのうえでtotalSizeが実際にwidth×height/8と一致しているかを確認する。
  const bool sizeIsValid = width > 0 && height > 0 && width % 8 == 0 &&
                            width <= EpaperDisplay::kWidth && height <= EpaperDisplay::kHeight &&
                            totalSize == (static_cast<uint32_t>(width) * height / 8);
  if (!sizeIsValid || chunkSize == 0) {
    sendError(BleProtocol::ErrorCode::kSizeTooLarge);
    return;
  }

  expectedTotalSize = totalSize;
  expectedChunkSize = chunkSize;
  expectedTotalChunks = totalChunks;
  expectedCrc32 = crc;
  expectedWidth = width;
  expectedHeight = height;
  receivedChunkCount = 0;
  memset(imageBuffer, 0, sizeof(imageBuffer));
  transferState = TransferState::kReceiving;

  uint8_t payload[7];
  payload[0] = BleProtocol::Response::kReady;
  BleProtocol::writeUint16LE(payload + 1, expectedChunkSize);
  BleProtocol::writeUint32LE(payload + 3, static_cast<uint32_t>(sizeof(imageBuffer)));
  sendControlNotify(payload, sizeof(payload));
}

void handleImageEnd() {
  if (transferState != TransferState::kReceiving) {
    sendError(BleProtocol::ErrorCode::kUnsupportedCommand);
    return;
  }
  transferState = TransferState::kIdle;

  if (receivedChunkCount != expectedTotalChunks) {
    sendError(BleProtocol::ErrorCode::kMissingChunk);
    return;
  }

  const uint32_t actualCrc = BleProtocol::crc32(imageBuffer, expectedTotalSize);
  if (actualCrc != expectedCrc32) {
    sendError(BleProtocol::ErrorCode::kCrcMismatch);
    return;
  }

  EpaperDisplay::show(imageBuffer, expectedWidth, expectedHeight);

  // 転送完了の瞬間の最新バッテリー情報を測定し、応答に乗せてアプリへ返す。
  // freshBatteryMilliVolts()は既存のVBAT取得処理(readVbatMilliVolts())を
  // そのまま再利用しており、直後のbatteryPercent()はそのキャッシュを見る
  // だけなので二重測定にはならない。
  const float batteryMv = PowerManager::freshBatteryMilliVolts();
  const uint8_t batteryPct = PowerManager::batteryPercent();
  const uint8_t isCharging = PowerManager::isUsbConnected() ? 1 : 0;

  // ペイロード: responseId(1) + batteryMilliVolts(u16) + batteryPercent(1) + isCharging(1) = 5byte
  uint8_t payload[5];
  payload[0] = BleProtocol::Response::kTransferComplete;
  BleProtocol::writeUint16LE(payload + 1, static_cast<uint16_t>(batteryMv));
  payload[3] = batteryPct;
  payload[4] = isCharging;
  sendControlNotify(payload, sizeof(payload));
  pendingEvent = BleService::Event::transferSuccess;
}

// 複数台が近くにある場合に、アプリの端末選択画面から「これで合っているか」を
// LED点滅で目視確認させるためのコマンド。画像転送の状態(TransferState)には
// 一切関与しない単発コマンドなので、pendingEventも専用のidentifyRequestedへ
// 上書きし、SessionState(受信中扱い)を誤って変化させないようにする。
void handleIdentify() {
  uint8_t payload[1] = {BleProtocol::Response::kIdentifyAck};
  sendControlNotify(payload, sizeof(payload));
  pendingEvent = BleService::Event::identifyRequested;
}

void onControlWrite(uint16_t connHdl, BLECharacteristic* chr, uint8_t* data, uint16_t len) {
  (void)connHdl;
  (void)chr;
  // [DEBUG] 動作確認が取れたら削除してよい。
  Serial.print("[DEBUG] onControlWrite len=");
  Serial.print(len);
  Serial.print(" cmd=0x");
  Serial.println(len > 0 ? data[0] : 0xFF, HEX);
  if (len == 0) return;

  pendingEvent = BleService::Event::dataActivity;

  switch (data[0]) {
    case BleProtocol::Command::kHello:
      handleHello();
      break;
    case BleProtocol::Command::kImageStart:
      handleImageStart(data, len);
      break;
    case BleProtocol::Command::kImageEnd:
      handleImageEnd();
      break;
    case BleProtocol::Command::kIdentify:
      handleIdentify();
      break;
    default:
      // バッテリー取得・ファームウェア更新などは本ファームウェアでは未実装。
      // コマンド体系だけは既に用意してあるので、対応する処理を追加すれば拡張できる。
      sendError(BleProtocol::ErrorCode::kUnsupportedCommand);
      break;
  }
}

void onDataWrite(uint16_t connHdl, BLECharacteristic* chr, uint8_t* data, uint16_t len) {
  (void)connHdl;
  (void)chr;
  if (transferState != TransferState::kReceiving) return;
  if (len < 3) return;  // チャンク番号(2byte) + データ(最低1byte)

  pendingEvent = BleService::Event::dataActivity;

  const uint16_t chunkIndex = BleProtocol::readUint16LE(data);
  const uint16_t chunkDataLen = len - 2;
  const uint32_t offset = static_cast<uint32_t>(chunkIndex) * expectedChunkSize;

  // 範囲外書き込みの防止。不正なチャンクは黙って無視し、IMAGE_END時の
  // 受信数チェック・CRC照合で異常として検出させる。
  if (offset + chunkDataLen > sizeof(imageBuffer)) {
    return;
  }

  memcpy(imageBuffer + offset, data + 2, chunkDataLen);
  receivedChunkCount++;
}

void onConnect(uint16_t connHdl) {
  (void)connHdl;
  // 接続確立自体も「反応があった」とみなし、待機タイマーをリセットさせる
  pendingEvent = BleService::Event::connectionActivity;
}

void onDisconnect(uint16_t connHdl, uint8_t reason) {
  (void)connHdl;
  (void)reason;
  // 接続が切れたら受信中の状態を破棄する(再接続後に前の転送と混線しないため)
  transferState = TransferState::kIdle;
  // アプリ側が転送を中止した場合など、IMAGE_ENDを送らずに切断されることが
  // ある。この場合pendingEventにdataActivity以降の更新が無いため、
  // メインループ側のSessionStateが受信中のまま固まってしまい(LEDの点滅が
  // 変わらず、ボタンを押しても反応しない不具合になる)、pollDisconnected()
  // 経由でメインループに知らせて待機状態へ戻す。pendingEvent(Event)を使わず
  // 別フラグにしているのは、転送成功直後にアプリ側がすぐ切断するタイミングと
  // 競合してtransferSuccessイベントを上書きしてしまわないようにするため。
  disconnectOccurred = true;
}

// 複数台を区別できるよう、広告名にチップ固有のIDを4桁の16進数で付与する
// ("InQ-XXXX")。NRF_FICR->DEVICEIDは工場出荷時に書き込まれる64bitの
// 一意な値で、書き込みのたびに変わることはない(=同じ機体なら毎回同じ名前になる)。
// 下位16bitだけを使うが、衝突の可能性はごく低く、実運用では
// 選択画面のIDENTIFY(LED点滅)で最終確認するため実害はない。
const char* uniqueDeviceName() {
  static char nameBuffer[24];
  snprintf(nameBuffer, sizeof(nameBuffer), "InQ-%04X", static_cast<unsigned>(NRF_FICR->DEVICEID[0] & 0xFFFFu));
  return nameBuffer;
}

// アドバタイズパケットの内容を組み立てる。begin()から1度だけ呼ぶこと
// (addFlags/addTxPower/addService/addNameはいずれも「追加」であり上書きでは
// ないため、2回以上呼ぶとレガシー広告パケットの31byte上限を超えて壊れる。
// 実際に、これをresumeAdvertising()からも呼んでしまっていたことで、充電中に
// 一度停止したアドバタイズをボタン操作で再開しようとしても、パケットが
// 壊れてBluetoothが一切反応しなくなる不具合があった)。
void configureAdvertising() {
  // レガシー広告パケットは31byte上限。Flags(3) + TxPower(3) + 128bit
  // サービスUUID(18) で既に24byteを使っており、残り7byteには"InQ-XXXX"
  // (AD構造として10byte分)が収まらない。メイン広告パケットにサービスUUIDが正しく
  // 載らずスキャン側で見つからなくなるため、名前はスキャンレスポンス側
  // (別枠の31byte、こちらには余裕で収まる)に含める。
  Bluefruit.Advertising.addFlags(BLE_GAP_ADV_FLAGS_LE_ONLY_GENERAL_DISC_MODE);
  Bluefruit.Advertising.addTxPower();
  Bluefruit.Advertising.addService(epaperService);
  Bluefruit.ScanResponse.addName();
  Bluefruit.Advertising.restartOnDisconnect(true);
  Bluefruit.Advertising.setInterval(32, 244);  // 20ms 〜 152.5ms
  Bluefruit.Advertising.setFastTimeout(30);
}

// 組み立て済みのアドバタイズパケットで公告を開始する。begin()の初回起動時、
// およびstopAdvertising()で止めた後の再開(resumeAdvertising())の両方から
// 呼べる、副作用の無い(パケット内容を変更しない)単純な開始処理。
void startAdvertising() {
  Bluefruit.Advertising.start(0);  // 0 = タイムアウトなしで公告し続ける
}

}  // namespace

namespace BleService {

void begin() {
  BleProtocol::initCrc32Table();

  // MTU247での接続要求(Flutter側)に応えられるよう、あらかじめ広めに確保しておく
  Bluefruit.configPrphConn(251, BLE_GAP_EVENT_LENGTH_MIN, 16, 16);
  Bluefruit.begin();
  Bluefruit.setName(uniqueDeviceName());
  Bluefruit.Periph.setConnectCallback(onConnect);
  Bluefruit.Periph.setDisconnectCallback(onDisconnect);

  epaperService.begin();

  controlChar.setProperties(CHR_PROPS_WRITE | CHR_PROPS_NOTIFY);
  controlChar.setPermission(SECMODE_OPEN, SECMODE_OPEN);
  controlChar.setMaxLen(32);
  controlChar.setWriteCallback(onControlWrite);
  controlChar.begin();

  // 応答ありの書き込み(CHR_PROPS_WRITE)も受け付けるようにする。
  // 応答なし書き込み(WRITE_WO_RESP)だけだと、送信側(特にiOS)がOS側の
  // 送信バッファが空くのを待たずに詰めて書き込んだ場合、エラーにもならず
  // データが黙って欠落することがあり、CRC照合失敗(missingChunk)の原因に
  // なっていた。応答ありの書き込みなら、central側は実際にこの特性への
  // 書き込みがATTレベルで確認できてから次を送れるため、取りこぼしを防げる。
  // Flutter側もwriteCharacteristicWithResponseに変更済み(ble_transport_service.dart)。
  dataChar.setProperties(CHR_PROPS_WRITE | CHR_PROPS_WRITE_WO_RESP);
  dataChar.setPermission(SECMODE_OPEN, SECMODE_OPEN);
  dataChar.setMaxLen(248);
  dataChar.setWriteCallback(onDataWrite);
  dataChar.begin();

  configureAdvertising();
  startAdvertising();
}

Event pollEvent() {
  const Event event = pendingEvent;
  pendingEvent = Event::none;
  return event;
}

bool pollDisconnected() {
  const bool result = disconnectOccurred;
  disconnectOccurred = false;
  return result;
}

void stopAdvertising() {
  Bluefruit.Advertising.stop();
}

void resumeAdvertising() {
  // パケット内容(名前・サービスUUID・アドバタイズ間隔等)はbegin()の
  // configureAdvertising()で組み立て済みのものがそのまま使われる。ここでは
  // 開始(start)するだけで、パケットの組み立て直しは行わない
  // (行うと31byte上限を超えて壊れる。startAdvertisingのコメント参照)。
  startAdvertising();
}

}  // namespace BleService
