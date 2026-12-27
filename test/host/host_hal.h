// SPDX-License-Identifier: MIT
// Copyright (c) 2026 kazetoki
//
// ホストテスト用: GPIO/SPI/時間のフェイクと、SSD1683の挙動モデル。
// モデルは SSD1683 Rev 1.0 データシートの記述(コマンド表、8.1〜8.5節、9章)だけに基づく。
#pragma once

#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

namespace hosttest {

struct UpdateRecord {
  uint8_t seq, ctrl1a, ctrl1b, tempReg, border, tempSel;
  bool tempRegWritten;
  uint8_t bw[50 * 300];
};

struct Event {
  enum Kind { Command, Data, PinWrite, Delay, HwReset } kind;
  uint32_t a;  // Command/Data: バイト値、PinWrite: pin、Delay: ms
  uint32_t b;  // PinWrite: 値
};

// SSD1683のモデル
struct Panel {
  static constexpr int kW = 400, kH = 300, kBytesPerRow = 50;
  // ---- 状態 ----
  uint8_t ramBw[kBytesPerRow * kH];
  uint8_t ramRed[kBytesPerRow * kH];
  uint8_t shown[kBytesPerRow * kH];   // 最後の「表示」で使われたBW RAMのスナップショット
  bool sleeping = false;
  bool awaitingFirstResetOrFresh = false;
  uint8_t entry = 0x03;
  uint8_t xs = 0, xe = 0x31;
  uint16_t ys = 0, ye = 0x12B;
  uint8_t xc = 0;
  uint16_t yc = 0;
  uint8_t border = 0xC0, tempSel = 0x48, upd1a = 0, upd1b = 0, upd2 = 0xFF;
  uint16_t mux = 0x12B;
  uint8_t gd = 0;
  // ---- 解釈用 ----
  int cmd = -1;
  int paramIndex = 0;
  uint8_t params[8];
  bool ramWriting = false;
  uint8_t ramTarget = 0;  // 0x24 / 0x26
  // ---- 記録 ----
  std::vector<std::string> violations;
  std::vector<std::string> log;
  int updates = 0;
  int deepSleeps = 0;
  int hwResets = 0;
  int swResets = 0;
  uint8_t lastUpdateSeq = 0, lastUpdate1a = 0, lastUpdate1b = 0, lastDeepSleepMode = 0;
  bool ramWrittenSinceUpdate = false;
  uint8_t tempReg = 0x7F;  // 0x1Aで書く温度レジスタ(POR=0x7F)
  bool tempRegWritten = false;
  std::vector<UpdateRecord> updateRecords;
  // ---- ピン ----
  int pin[16];
  uint64_t nowUs = 0;
  uint64_t busyUntilUs = 0;
  int64_t rstLowAtUs = -1;  // RES#がLOWになった時刻(1ms以上LOWだったときだけリセットとみなす)
  uint32_t spiHz = 0; int spiMode = -1; int spiOrder = -1;
  bool inTransaction = false;
  int eventsSinceBegin = 0;
  std::vector<Event> events;
  bool recordEvents = true;
  long maxDelayMs = 0;

  Panel() { reset_all(); }
  void reset_all() {
    for (auto& v : ramBw) v = 0; for (auto& v : ramRed) v = 0; for (auto& v : shown) v = 0xAA;
    for (auto& p : pin) p = 0;
    pin[1] = pin[0] = pin[2] = 0;
    nowUs = 0; busyUntilUs = 0;
  }
  void violation(const std::string& m) { violations.push_back(m); }
  bool stuckBusy = false;  // テスト用: BUSYが永久にHIGH
  // テスト用: パネル未接続。SPIは何も受け付けず、BUSYピンは浮いている(プルダウン設定ならLOW、
  // そうでなければ不定=最悪のケースとしてHIGHを返す)。
  bool absent = false;
  int busyMode = 0;  // BUSYピンのpinMode(0=INPUT、3=INPUT_PULLDOWN)
  bool busy() const { return stuckBusy || nowUs < busyUntilUs || sleeping; }  // ディープスリープ中はBUSYがHIGHのまま

  void softResetRegs() {
    entry = 0x03; xs = 0; xe = 0x31; ys = 0; ye = 0x12B; xc = 0; yc = 0;
    border = 0xC0; tempSel = 0x48; upd1a = upd1b = 0; upd2 = 0xFF; mux = 0x12B; gd = 0;
    tempReg = 0x7F; tempRegWritten = false;
  }
  void hwReset() {
    softResetRegs(); sleeping = false; cmd = -1; ramWriting = false; hwResets++;
    busyUntilUs = nowUs + 2000;  // 起動処理中はBUSY
    if (recordEvents) events.push_back({Event::HwReset, 0, 0});
  }

  // ---- ピン ----
  void digitalWrite(int p, int v) {
    int old = pin[p];
    pin[p] = v;
    if (recordEvents) events.push_back({Event::PinWrite, (uint32_t)p, (uint32_t)v});
    if (p == 2 && old == 1 && v == 0) { rstLowAtUs = (int64_t)nowUs; cmd = -1; ramWriting = false; }
    if (p == 2 && old == 0 && v == 1) {  // RES#の立ち上がりでリセット解除(LOWが1ms以上続いた場合)
      if (rstLowAtUs >= 0 && (int64_t)nowUs - rstLowAtUs >= 1000) hwReset();
      rstLowAtUs = -1;
    }
  }
  int digitalRead(int p) {
    if (p == 3) { if (absent) return busyMode == 3 ? 0 : 1; return busy() ? 1 : 0; }
    return pin[p];
  }
  void delayMs(unsigned long ms) {
    nowUs += (uint64_t)ms * 1000;
    if ((long)ms > maxDelayMs) maxDelayMs = ms;
    if (recordEvents) events.push_back({Event::Delay, (uint32_t)ms, 0});
  }

  // ---- RAM書き込み: データシート 8.2〜8.5 ----
  void advance() {
    bool xInc = entry & 1, yInc = entry & 2, amY = entry & 4;
    auto stepX = [&]() {
      if (xInc) { if (xc >= xe) { xc = xs; return true; } xc++; }
      else { if (xc <= xs) { xc = xs; return true; } xc--; }
      return false;
    };
    auto stepY = [&]() {
      if (yInc) { if (yc >= ye) yc = ys; else yc++; }
      else { if (yc <= ys) yc = ys; else yc--; }
    };
    if (!amY) { if (stepX()) stepY(); }
    else { // Y方向優先(未使用)
      bool wrap = false;
      if (yInc) { if (yc >= ye) { yc = ys; wrap = true; } else yc++; }
      else { if (yc <= ys) { yc = ys; wrap = true; } else yc--; }
      if (wrap) stepX();
    }
  }
  void putRam(uint8_t d) {
    if (xc >= kBytesPerRow || yc >= kH) { violation("RAM address out of range"); return; }
    uint8_t* target = ramTarget == 0x24 ? ramBw : ramRed;
    target[yc * kBytesPerRow + xc] = d;
    ramWrittenSinceUpdate = true;
    advance();
  }

  void onCommand(uint8_t c) {
    if (busy() && !sleeping) { violation("command sent while BUSY: 0x" + hex(c)); }
    if (sleeping) { violation("command sent during deep sleep without reset: 0x" + hex(c)); return; }
    cmd = c; paramIndex = 0; ramWriting = false;
    log.push_back("CMD " + hex(c));
    switch (c) {
      case 0x12: softResetRegs(); swResets++; busyUntilUs = nowUs + 3000; break;
      case 0x24: case 0x26: ramWriting = true; ramTarget = c; break;
      case 0x20: {
        updates++; lastUpdateSeq = upd2; lastUpdate1a = upd1a; lastUpdate1b = upd1b;
        for (int i = 0; i < kBytesPerRow * kH; i++) shown[i] = ramBw[i];
        {
          UpdateRecord r; r.seq = upd2; r.ctrl1a = upd1a; r.ctrl1b = upd1b; r.tempReg = tempReg;
          r.border = border; r.tempSel = tempSel; r.tempRegWritten = tempRegWritten;
          for (int i = 0; i < kBytesPerRow * kH; i++) r.bw[i] = ramBw[i];
          updateRecords.push_back(r);
        }
        // 0x22のbit4(LUTロード)でbit5(温度値ロード)が無い場合は、0x1Aで書いた値を使う
        if ((upd2 & 0x10) && !(upd2 & 0x20) && !tempRegWritten) violation("LUT loaded with unwritten temperature register (seq 0x" + hex(upd2) + ")");
        ramWrittenSinceUpdate = false;
        busyUntilUs = nowUs + 2000000;  // 約2秒
        break;
      }
      default: break;
    }
  }
  void onData(uint8_t d) {
    if (sleeping) { violation("data sent during deep sleep"); return; }
    if (busy()) { violation("data sent while BUSY"); }
    if (ramWriting) { putRam(d); return; }
    if (paramIndex < 8) params[paramIndex] = d;
    int i = paramIndex++;
    log.push_back("  D " + hex(d));
    switch (cmd) {
      case 0x01: if (i == 0) mux = (mux & 0x100) | d; else if (i == 1) mux = (mux & 0xFF) | ((d & 1) << 8); else if (i == 2) gd = d; break;
      case 0x10: lastDeepSleepMode = d & 3; if ((d & 3) == 1 || (d & 3) == 3) { sleeping = true; deepSleeps++; } break;
      case 0x11: entry = d & 7; break;
      case 0x18: tempSel = d; break;
      case 0x1A: if (i == 0) { tempReg = d; tempRegWritten = true; } break;
      case 0x21: if (i == 0) upd1a = d; else if (i == 1) upd1b = d; break;
      case 0x22: upd2 = d; break;
      case 0x3C: border = d; break;
      case 0x44: if (i == 0) xs = d & 0x3F; else if (i == 1) xe = d & 0x3F; break;
      case 0x45: if (i == 0) ys = (ys & 0x100) | d; else if (i == 1) ys = (ys & 0xFF) | ((d & 1) << 8);
                 else if (i == 2) ye = (ye & 0x100) | d; else if (i == 3) ye = (ye & 0xFF) | ((d & 1) << 8); break;
      case 0x4E: xc = d & 0x3F; break;
      case 0x4F: if (i == 0) yc = (yc & 0x100) | d; else if (i == 1) yc = (yc & 0xFF) | ((d & 1) << 8); break;
      default: violation("unmodelled command with data: 0x" + hex((uint8_t)cmd)); break;
    }
  }

  // ---- SPI ----
  uint8_t spiTransfer(uint8_t b) {
    if (absent) { nowUs += 3; return 0xFF; }
    if (!inTransaction) violation("SPI transfer outside beginTransaction/endTransaction");
    if (pin[1] != 0) violation("SPI transfer while CS high");
    if (pin[0] == 0) { if (recordEvents) events.push_back({Event::Command, b, 0}); onCommand(b); }
    else { if (recordEvents) events.push_back({Event::Data, b, 0}); onData(b); }
    nowUs += 3;  // 4MHz x 8bit ≈ 2us
    return 0xFF;
  }
  static std::string hex(uint8_t v) { char b[8]; snprintf(b, sizeof b, "%02X", v); return b; }
};

inline Panel& panel() { static Panel p; return p; }

}  // namespace hosttest
