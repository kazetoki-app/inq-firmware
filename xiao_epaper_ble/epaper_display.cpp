// SPDX-License-Identifier: MIT
// Copyright (c) 2026 kazetoki
//
// SSD1683(400x300 白黒EPD)用の最小ドライバ。InQが使う機能(初期化、RAM書き込み、
// 全画面更新、ディープスリープ)だけを実装している。
//
// 実装の根拠(詳細と出典・ライセンスは docs/EPAPER_DRIVER.md):
//  - コマンドの意味、動作フロー、SPIタイミング、スリープ電流:
//    Solomon Systech, "SSD1683 Rev 1.0" (2021-01) の
//    "Operation Flow and Code Sequence"(9章)とコマンド表。
//  - パネル固有の値(border、温度センサ、更新シーケンス0xF7)は、パネルのOTP内蔵波形を
//    使う前提で、Zephyr ssd16xx ドライバ(Apache-2.0)・Adafruit_EPD(MIT)の同種の値と
//    照合し、実機で動作確認済みの従来構成と同じ値にしてある。
//  - 駆動電圧・波形(VCOM、ゲート/ソース電圧、LUT)は上書きしない。パネルOTPの値
//    (メーカーが設定したもの)をそのまま使う。
// GxEPD2(GPL-3.0)のコードは使用していない。
//
// 更新プロファイル(ビルド時に INQ_EPD_PROFILE で選ぶ。既定は 2):
//   2 = STANDARD(既定): データシート標準の更新(内蔵温度センサ→温度ロード→0xF7)。
//       ベンダー(WeAct)公開のSSD1683 4.2"サンプルと同じ値。1枚=更新1回。
//   1 = BASELINE(任意): 従来(GxEPD2版 v1.0.0)と同じ駆動。高速フル更新
//       (温度レジスタへ0x6Eを手動書き込み → 温度ロード無しで0xD7)に加え、起動後最初の
//       1枚だけ、画像の前に全面白の更新を1回入れる。従来の見た目・時間を再現したい
//       場合用。※0x6Eの選ぶ波形がパネルメーカーの推奨かどうかは公式資料で未確認
//       (従来から実機で使っている値であることだけが根拠)。
// 詳細は docs/EPAPER_DRIVER.md。

#include "epaper_display.h"

#include <Arduino.h>
#include <SPI.h>

#define INQ_EPD_PROFILE_BASELINE 1
#define INQ_EPD_PROFILE_STANDARD 2
#ifndef INQ_EPD_PROFILE
#define INQ_EPD_PROFILE INQ_EPD_PROFILE_STANDARD
#endif
#if INQ_EPD_PROFILE != INQ_EPD_PROFILE_BASELINE && INQ_EPD_PROFILE != INQ_EPD_PROFILE_STANDARD
#error "INQ_EPD_PROFILE must be 1 (baseline-compatible) or 2 (datasheet standard)"
#endif

namespace {

// ---- 接続(従来のGxEPD2版と同一) ----
constexpr int kPinCs = D1;
constexpr int kPinDc = D0;
constexpr int kPinRst = D2;
constexpr int kPinBusy = D3;  // HIGH=ビジー(データシート 5章 BUSY)

// ---- SPI: モード0、MSB先頭。データシートの上限は書き込み20MHz。従来と同じ4MHzを使う ----
constexpr uint32_t kSpiHz = 4000000;

// ---- 待ち時間 ----
constexpr uint32_t kResetPulseMs = 10;           // RES#のHIGH/LOW/HIGH各10ms
constexpr uint32_t kSoftResetSettleMs = 10;      // データシート9章: SW Reset後に10ms待つ
// 全画面更新は約2秒(Good Display仕様)。従来(GxEPD2)と同じ10秒でタイムアウトとして打ち切る。
constexpr uint32_t kBusyTimeoutMs = 10000;
// 「更新が実際に行われた」と見なす最短のBUSY時間。全画面更新は約2秒かかるので、これより短ければ
// パネルが応答していない(未接続など)。showVerified()の判定だけに使う(通常のshow()の動作は変えない)。
constexpr uint32_t kMinConfirmedRefreshMs = 500;

// ---- SSD1683 コマンド(データシート コマンド表) ----
constexpr uint8_t kCmdDriverOutput = 0x01;   // Driver Output Control
constexpr uint8_t kCmdDeepSleep = 0x10;      // Deep Sleep mode
constexpr uint8_t kCmdDataEntry = 0x11;      // Data Entry mode setting
constexpr uint8_t kCmdSwReset = 0x12;        // SW RESET
constexpr uint8_t kCmdTempSensor = 0x18;     // Temperature Sensor Control (選択)
[[maybe_unused]] constexpr uint8_t kCmdTempWrite = 0x1A;      // Write to temperature register
constexpr uint8_t kCmdMasterActivate = 0x20; // Master Activation
constexpr uint8_t kCmdUpdateCtrl1 = 0x21;    // Display Update Control 1 (RAMオプション)
constexpr uint8_t kCmdUpdateCtrl2 = 0x22;    // Display Update Control 2 (更新シーケンス)
constexpr uint8_t kCmdWriteRamBw = 0x24;     // Write RAM (Black White)
constexpr uint8_t kCmdBorder = 0x3C;         // Border Waveform Control
constexpr uint8_t kCmdRamXRange = 0x44;      // Set RAM X start/end (8px単位)
constexpr uint8_t kCmdRamYRange = 0x45;      // Set RAM Y start/end
constexpr uint8_t kCmdRamXCounter = 0x4E;    // Set RAM X address counter
constexpr uint8_t kCmdRamYCounter = 0x4F;    // Set RAM Y address counter

// ---- コマンドのパラメータ ----
// MUX = 300行 → MUX[8:0] = 299 (0x12B)。第3バイト(GD/SM/TB)=0は既定値(データシート 8.1)。
constexpr uint16_t kMuxValue = EpaperDisplay::kHeight - 1;
// Data Entry: A[2]=AM=0(X方向へ進む)、A[1:0]=ID=11(X増加、Y増加)=既定値(同 8.2)。
constexpr uint8_t kDataEntryXIncYInc = 0x03;
// 内蔵温度センサを使う(0x18のA=0x80。データシート コマンド表 0x18)。
constexpr uint8_t kTempSensorInternal = 0x80;
// Border Waveform: A[7:6]=00(GS Transition)、A[1:0]=01(LUT1)。従来の構成と同じ値。
constexpr uint8_t kBorderGsLut1 = 0x01;
// Update Control 1: RED RAMを「0として扱う(bypass)」、BW RAMは通常、単一チップ(同 0x21)。
// → 画像はBW RAM(0x24)だけで決まる(同 6.5 表6-5)。
constexpr uint8_t kUpdateCtrl1RedBypassBwNormal = 0x40;
constexpr uint8_t kUpdateCtrl1SingleChip = 0x00;
// Update Control 2 (データシート 0x22の表。bit7=クロック有効、bit6=アナログ有効、
// bit5=温度値ロード、bit4=LUTロード、bit3=モード、bit2=表示、bit1=アナログ無効、bit0=クロック無効)。
// 電圧・波形はパネルOTP任せ。
//  - 0xF7: 温度センサの値をロード → その温度のLUTをロード → 表示 → 終了処理(STANDARD)
//  - 0xD7: 温度値のロードはせず、0x1Aで書いた温度レジスタの値でLUTをロード → 表示 → 終了
//          処理(BASELINE。従来と同じ)
[[maybe_unused]] constexpr uint8_t kUpdateSequenceFull = 0xF7;
[[maybe_unused]] constexpr uint8_t kUpdateSequenceFixedTemp = 0xD7;
// BASELINEで0x1Aへ書く温度(従来と同じ0x6E)。パネルの動作温度(0〜50℃)より高い値を設定して
// OTP内の高温用の短い波形を選ぶ。実際の温度とは無関係。
[[maybe_unused]] constexpr uint8_t kFixedTempRegister = 0x6E;
// Deep Sleep mode 1(RAM保持)。従来と同じ。mode 2(0x03)はRAMを保持しない代わりに
// データシート上の電流がさらに小さい(典型3uA→1uA)が、従来の挙動を変えないよう1を使う。
constexpr uint8_t kDeepSleepMode1 = 0x01;

constexpr uint8_t kRamBytesPerRow = EpaperDisplay::kWidth / 8;  // 50

SPISettings spiSettings(kSpiHz, MSBFIRST, SPI_MODE0);

// パネルがディープスリープ中(または未初期化)ではなく、リセット済みで受け付け可能な状態か。
bool g_panelAwake = false;

void spiBegin() { SPI.beginTransaction(spiSettings); }
void spiEnd() { SPI.endTransaction(); }

void writeCommand(uint8_t command) {
  spiBegin();
  digitalWrite(kPinDc, LOW);
  digitalWrite(kPinCs, LOW);
  SPI.transfer(command);
  digitalWrite(kPinCs, HIGH);
  digitalWrite(kPinDc, HIGH);
  spiEnd();
}

void writeData(uint8_t data) {
  spiBegin();
  digitalWrite(kPinCs, LOW);
  SPI.transfer(data);
  digitalWrite(kPinCs, HIGH);
  spiEnd();
}

void writeCommand(uint8_t command, uint8_t d0) {
  writeCommand(command);
  writeData(d0);
}

void writeCommand(uint8_t command, uint8_t d0, uint8_t d1) {
  writeCommand(command);
  writeData(d0);
  writeData(d1);
}

void writeCommand(uint8_t command, uint8_t d0, uint8_t d1, uint8_t d2) {
  writeCommand(command);
  writeData(d0);
  writeData(d1);
  writeData(d2);
}

void writeCommand(uint8_t command, uint8_t d0, uint8_t d1, uint8_t d2, uint8_t d3) {
  writeCommand(command);
  writeData(d0);
  writeData(d1);
  writeData(d2);
  writeData(d3);
}

// BUSYがLOWになる(=内部動作が終わる)まで待つ。待った時間(ms)を返す。
// BUSYがHIGHの間は、コマンドを送ってはいけない(データシート 5章 BUSY)。
// 最後のwaitWhileBusy()がタイムアウトで打ち切られたか(showVerified()の判定用)。
bool g_busyTimedOut = false;

uint32_t waitWhileBusy(const char* what) {
  g_busyTimedOut = false;
  const uint32_t start = millis();
  delay(1);  // コマンド受理後にBUSYが立ち上がるまでの余裕
  while (digitalRead(kPinBusy) == HIGH) {
    if (millis() - start > kBusyTimeoutMs) {
      Serial.print("[DEBUG] epaper busy timeout: ");
      Serial.println(what);
      g_busyTimedOut = true;
      break;
    }
    delay(1);
  }
  return millis() - start;
}

void hardwareReset() {
  digitalWrite(kPinRst, HIGH);
  delay(kResetPulseMs);
  digitalWrite(kPinRst, LOW);
  delay(kResetPulseMs);
  digitalWrite(kPinRst, HIGH);
  delay(kResetPulseMs);
  g_panelAwake = true;
}

// 受信バッファ(1=黒)をSSD1683のBW RAM(0=黒、1=白)へ流し込む。
// パネル全体(50バイト×300行)を書く。画像の外側は白(0xFF)。
// 画面全体のコピーは持たず、1行(50バイト)ずつ作ってSPIへ送る。
void writeImageToRam(const uint8_t* buffer, uint16_t width, uint16_t height) {
  const uint16_t srcBytesPerRow = (width + 7) / 8;
  // widthが8の倍数でない場合、最後のバイトの余りビットは白として扱う(呼び出し側は8の倍数を保証)。
  const uint8_t lastByteMask =
      (width % 8 == 0) ? 0xFF : static_cast<uint8_t>(0xFF << (8 - (width % 8)));

  writeCommand(kCmdWriteRamBw);

  uint8_t row[kRamBytesPerRow];
  spiBegin();
  for (uint16_t y = 0; y < EpaperDisplay::kHeight; ++y) {
    for (uint16_t x = 0; x < kRamBytesPerRow; ++x) {
      uint8_t value = 0xFF;  // 白
      if (y < height && x < srcBytesPerRow) {
        uint8_t source = buffer[static_cast<size_t>(y) * srcBytesPerRow + x];
        if (x == srcBytesPerRow - 1) {
          source &= lastByteMask;
        }
        value = static_cast<uint8_t>(~source);  // 1=黒 → RAMでは0=黒
      }
      row[x] = value;
    }
    digitalWrite(kPinCs, LOW);
    SPI.transfer(row, kRamBytesPerRow);  // 受信分でrowが上書きされるが、次の行で作り直す
    digitalWrite(kPinCs, HIGH);
  }
  spiEnd();
}

// BW RAMを全面「白」(0xFF)にする。
[[maybe_unused]] void fillRamWhite() {
  uint8_t row[kRamBytesPerRow];
  for (uint8_t& b : row) b = 0xFF;
  writeCommand(kCmdWriteRamBw);
  spiBegin();
  for (uint16_t y = 0; y < EpaperDisplay::kHeight; ++y) {
    digitalWrite(kPinCs, LOW);
    SPI.transfer(row, kRamBytesPerRow);
    digitalWrite(kPinCs, HIGH);
    for (uint8_t& b : row) b = 0xFF;  // transfer()が受信値で上書きするため作り直す
  }
  spiEnd();
}

// RAMの位置(0,0)から書き込めるようにする。
void resetRamCounters() {
  writeCommand(kCmdRamXCounter, 0x00);
  writeCommand(kCmdRamYCounter, 0x00, 0x00);
}

// 全画面更新を1回実行し、BUSYが解除されるまで待つ。更新時間(ms)を返す。
uint32_t fullUpdate(const char* what) {
  writeCommand(kCmdUpdateCtrl1, kUpdateCtrl1RedBypassBwNormal, kUpdateCtrl1SingleChip);
#if INQ_EPD_PROFILE == INQ_EPD_PROFILE_BASELINE
  writeCommand(kCmdTempWrite, kFixedTempRegister);
  writeCommand(kCmdUpdateCtrl2, kUpdateSequenceFixedTemp);
#else
  writeCommand(kCmdUpdateCtrl2, kUpdateSequenceFull);
#endif
  writeCommand(kCmdMasterActivate);
  return waitWhileBusy(what);
}

#if INQ_EPD_PROFILE == INQ_EPD_PROFILE_BASELINE
// 起動後(begin()後)の最初の1枚だけ、画像の前に全面白の更新を1回入れる(従来の動作)。
bool g_clearBeforeNextImage = false;
#endif

}  // namespace

namespace EpaperDisplay {

void begin() {
  digitalWrite(kPinCs, HIGH);
  pinMode(kPinCs, OUTPUT);
  digitalWrite(kPinCs, HIGH);
  digitalWrite(kPinDc, HIGH);
  pinMode(kPinDc, OUTPUT);
  digitalWrite(kPinDc, HIGH);
  digitalWrite(kPinRst, HIGH);
  pinMode(kPinRst, OUTPUT);
  digitalWrite(kPinRst, HIGH);
  pinMode(kPinBusy, INPUT);

  hardwareReset();
  SPI.begin();
#if INQ_EPD_PROFILE == INQ_EPD_PROFILE_BASELINE
  g_clearBeforeNextImage = true;
#endif
}

bool show(const uint8_t* buffer, uint16_t width, uint16_t height) {
  // ディープスリープから出るにはハードウェアリセットが必要(データシート コマンド 0x10)。
  if (!g_panelAwake) {
    hardwareReset();
    waitWhileBusy("hw reset");  // データシート9章: リセット後はBUSYがLOWになるまで待つ
  }

  // 1. ソフトウェアリセット(データシート9章 手順2)
  writeCommand(kCmdSwReset);
  waitWhileBusy("sw reset");
  delay(kSoftResetSettleMs);

  // 2. 初期設定(同 手順3): ゲート出力、RAM範囲、ボーダー
  writeCommand(kCmdDriverOutput, kMuxValue & 0xFF, kMuxValue >> 8, 0x00);
  writeCommand(kCmdDataEntry, kDataEntryXIncYInc);
  writeCommand(kCmdRamXRange, 0x00, kRamBytesPerRow - 1);
  writeCommand(kCmdRamYRange, 0x00, 0x00, (kHeight - 1) & 0xFF, (kHeight - 1) >> 8);
  writeCommand(kCmdBorder, kBorderGsLut1);

  // 3. 温度センサの選択(同 手順4。STANDARDでは温度値とLUTのロードが更新シーケンス0xF7に含まれる)
  writeCommand(kCmdTempSensor, kTempSensorInternal);

#if INQ_EPD_PROFILE == INQ_EPD_PROFILE_BASELINE
  // 3.5 起動後最初の1枚: 全面白で1回更新してから画像を描く(従来と同じ)
  if (g_clearBeforeNextImage) {
    resetRamCounters();
    fillRamWhite();
    const uint32_t clearMs = fullUpdate("clear update");
    Serial.print("[DEBUG] epaper clear update busy_ms=");
    Serial.println(clearMs);
    g_clearBeforeNextImage = false;
  }
#endif

  // 4. 画像の書き込み(同 手順5): RAMカウンタを原点へ → BW RAM
  resetRamCounters();
  writeImageToRam(buffer, width, height);

  // 5. 全画面更新
  const uint32_t refreshMs = fullUpdate("full update");
  Serial.print("[DEBUG] epaper full update busy_ms=");
  Serial.println(refreshMs);

  // 6. ディープスリープ(同 コマンド0x10)。以後はBUSYがHIGHのままになり、
  //    次に使うときはハードウェアリセットで復帰する。
  writeCommand(kCmdDeepSleep, kDeepSleepMode1);
  g_panelAwake = false;

  // 全画面更新の間BUSYがHIGHだった(=パネルが更新した)ことが確認できたときだけtrue。
  return !g_busyTimedOut && refreshMs >= kMinConfirmedRefreshMs;
}

bool showVerified(const uint8_t* buffer, uint16_t width, uint16_t height) {
  // BUSYピンは通常プルなし(INPUT)。パネルが無いと浮いて値が不定になり、「更新した」と
  // 誤判定し得るため、判定の間だけ内部プルダウンを有効にする(パネルがあればBUSYは
  // パネル側が駆動するので影響しない。パネルが無ければLOWに固定され、確認できない=false)。
  // ディープスリープ中のパネルはBUSYをHIGHにしたままなので、終わったらすぐ元(プルなし)に戻す。
  pinMode(kPinBusy, INPUT_PULLDOWN);
  const bool confirmed = show(buffer, width, height);
  pinMode(kPinBusy, INPUT);
  return confirmed;
}

}  // namespace EpaperDisplay
