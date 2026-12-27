// SPDX-License-Identifier: MIT
// Copyright (c) 2026 kazetoki
#pragma once

#include <cstddef>
#include <cstdint>

// FlutterとXIAO間のBLE通信プロトコル定義。
// Flutter側 lib/ble/ble_protocol.dart / lib/models/ble_command.dart と1対1で
// 対応している。どちらか一方を変更した場合は、必ずもう一方も合わせて直すこと。

namespace BleProtocol {

constexpr uint8_t kProtocolVersion = 2;

// Controlキャラクタリスティックへ書き込まれるコマンドのID。
// 範囲でカテゴリを分けている(0x00-0x0F=ハンドシェイク、0x10-0x1F=画像転送、
// 0x20-0x2F=ファームウェア更新、0x30-0x3F=デバイス情報)。
namespace Command {
constexpr uint8_t kHello = 0x00;
constexpr uint8_t kImageStart = 0x10;
constexpr uint8_t kImageEnd = 0x11;
constexpr uint8_t kFwUpdateStart = 0x20;  // 本ファームウェアでは未実装(将来拡張用)
constexpr uint8_t kFwUpdateEnd = 0x21;    // 本ファームウェアでは未実装(将来拡張用)
constexpr uint8_t kGetBattery = 0x30;     // 本ファームウェアでは未実装(将来拡張用)
constexpr uint8_t kGetStatus = 0x31;      // 本ファームウェアでは未実装(将来拡張用)
// 複数台が近くにある場合、アプリ側の選択画面で「この端末で合っているか」を
// LED点滅で目視確認させるためのコマンド。画像転送とは無関係の単発コマンド。
constexpr uint8_t kIdentify = 0x32;
}  // namespace Command

// Controlキャラクタリスティックの通知(Notify)で返す応答のID。
namespace Response {
constexpr uint8_t kHelloAck = 0x80;
constexpr uint8_t kReady = 0x90;
// ペイロード: batteryMilliVolts(u16) + batteryPercent(1byte) + isCharging(1byte) = 4byte
// (responseIdと合わせて5byte)。転送完了の瞬間に測定した最新のバッテリー
// 情報をこの応答に乗せて返す(GET_BATTERY/kBatteryとは別経路)。isChargingは
// USB接続中(充電中)かどうか(0/1)で、アプリ側の「バッテリー残量が少ない」
// 警告を充電中は出さないようにする判定に使う。旧バージョンのファームウェア
// (この2byteを付けていない、3byteのペイロード)ともFlutter側で互換性を
// 保って読む。
constexpr uint8_t kTransferComplete = 0x91;
// kIdentifyコマンドへの応答。ペイロードなし(responseIdの1byteのみ)。
constexpr uint8_t kIdentifyAck = 0x92;
constexpr uint8_t kBattery = 0xB0;
constexpr uint8_t kStatus = 0xB1;
constexpr uint8_t kError = 0x9F;
}  // namespace Response

// kError応答のペイロード先頭バイトに入るエラーコード。
namespace ErrorCode {
constexpr uint8_t kBusy = 0x01;
constexpr uint8_t kSizeTooLarge = 0x02;
constexpr uint8_t kCrcMismatch = 0x03;
constexpr uint8_t kMissingChunk = 0x04;
constexpr uint8_t kTimeout = 0x05;
constexpr uint8_t kUnsupportedCommand = 0x06;
constexpr uint8_t kProtocolVersionMismatch = 0x07;
}  // namespace ErrorCode

// HELLO_ACKのfeatureBitmapで使うビット定義。
constexpr uint16_t kFeatureImageTransfer = 1 << 0;
constexpr uint16_t kFeatureBattery = 1 << 1;
constexpr uint16_t kFeatureFirmwareUpdate = 1 << 2;

// ---- リトルエンディアンでの読み書き(プロトコルは全数値をリトルエンディアンで統一) ----
uint16_t readUint16LE(const uint8_t* p);
uint32_t readUint32LE(const uint8_t* p);
void writeUint16LE(uint8_t* p, uint16_t value);
void writeUint32LE(uint8_t* p, uint32_t value);

// ---- CRC32 (IEEE802.3多項式。Flutter側BleProtocol.crc32と同一アルゴリズム) ----
void initCrc32Table();
uint32_t crc32(const uint8_t* data, size_t length);

}  // namespace BleProtocol
