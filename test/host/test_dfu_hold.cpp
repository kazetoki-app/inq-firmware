// SPDX-License-Identifier: MIT
// Copyright (c) 2026 kazetoki
// button_debounce.h(チャタリング防止)と dfu_hold.h(外部ボタン長押しでUF2ブートローダーへ
// 移行する判定ロジック)のホストテスト。生のピン波形 → チャタリング防止 → 判定、を通して検証する。
// 実機のボタン・USB・ブートローダーへの移行そのものは、ここでは検証できない
// (実機テストで確認する。docs/ の実機テスト手順を参照)。
#include <cstdint>
#include <cstdio>
#include <cstdlib>

#include "../../xiao_epaper_ble/button_debounce.h"
#include "../../xiao_epaper_ble/dfu_hold.h"

using DfuHold::Detector;
using DfuHold::Phase;

static int failures = 0;
#define CHECK(cond)                                                          \
  do {                                                                       \
    if (!(cond)) {                                                           \
      std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);            \
      failures++;                                                            \
    }                                                                        \
  } while (0)

// 実機のloop()と同じ流れ: 1msごとに「生のピン→チャタリング防止→判定」を回す。
struct Rig {
  ButtonDebounce::Debouncer deb;
  Detector det;
  uint32_t t = 0;
  bool usb = true;
  bool busy = false;
  Phase last = Phase::idle;
  int pressEdges = 0;  // 確定した押下の回数(従来のwakeButtonPressedの回数)

  // 生のピンがrawDownのまま ms 進める。
  void hold(bool rawDown, uint32_t ms) {
    for (uint32_t i = 0; i < ms; i++, t++) {
      if (deb.update(t, rawDown)) pressEdges++;
      last = det.update(t, deb.down(), usb, busy);
    }
  }
  // 起動直後に押されていた場合: setup()の終わりでの生の状態でrequireReleaseFirst()を呼ぶ。
  void bootWithRaw(bool rawDown) {
    if (rawDown) det.requireReleaseFirst();
  }
};

// ---------- 基本 ----------
static void testNotPressed() {
  Rig r;
  r.hold(false, 60000);
  CHECK(r.last == Phase::idle);
}

static void testNormalLongPress() {
  Rig r;
  r.hold(false, 500);
  r.hold(true, 9900);
  CHECK(r.last != Phase::triggered);
  r.hold(true, 200);
  CHECK(r.last == Phase::triggered);
  r.hold(false, 100);  // 一度トリガーしたら、離しても戻らない(呼び出し側が移行する)
  CHECK(r.last == Phase::triggered);
}

static void testShortPressNeverTriggers() {
  Rig r;
  r.hold(false, 500);
  r.hold(true, 200);
  r.hold(false, 5000);
  CHECK(r.last == Phase::idle);
  CHECK(r.pressEdges == 1);  // 通常の押下検知は従来どおり1回
}

static void testPhases() {
  Rig r;
  r.hold(false, 500);
  r.hold(true, 100);
  CHECK(r.last == Phase::holding);
  r.hold(true, 3000);  // 約3.1秒
  CHECK(r.last == Phase::prompt);
  r.hold(true, 5000);  // 約8.1秒
  CHECK(r.last == Phase::imminent);
}

// ---------- USB・busy ----------
static void testNoUsbNeverReacts() {
  Rig r;
  r.usb = false;
  r.hold(false, 500);
  r.hold(true, 60000);
  CHECK(r.last == Phase::idle);
}

static void testUsbLostMidHoldResets() {
  Rig r;
  r.hold(false, 500);
  r.hold(true, 6000);
  r.usb = false;
  r.hold(true, 100);
  CHECK(r.last == Phase::idle);
  r.usb = true;
  r.hold(true, 9000);  // 再接続から数え直し(まだ10秒に届かない)
  CHECK(r.last != Phase::triggered);
  r.hold(true, 1200);
  CHECK(r.last == Phase::triggered);
}

static void testBusyDoesNotCount() {
  Rig r;
  r.busy = true;
  r.hold(false, 500);
  r.hold(true, 30000);
  CHECK(r.last == Phase::idle);
}

static void testBusyMidHoldResets() {
  Rig r;
  r.hold(false, 500);
  r.hold(true, 7000);
  r.busy = true;
  r.hold(true, 100);
  r.busy = false;
  r.hold(true, 9500);  // 数え直し。合計は10秒を超えるが、連続ではないので移行しない
  CHECK(r.last != Phase::triggered);
}

// ---------- ノイズ・断続的な押下(開発中の試作版の不具合の再現と、その防止) ----------
// 短い(50ms未満の)LOWが頻繁に入るノイズ。試作版の判定(生のピン+300ms猶予)は、これで
// 10秒数えて誤移行した。現在の判定では確定した押下にならないため、何も起きない。
static void testShortNoiseNeverTriggers() {
  Rig r;
  r.hold(false, 500);
  for (int i = 0; i < 400; i++) {  // 100msごとに 1〜40ms のLOWを、約40秒
    r.hold(true, 1 + (i % 40));
    r.hold(false, 100 - (i % 40));
  }
  CHECK(r.last == Phase::idle);
  CHECK(r.pressEdges == 0);  // 通常の押下検知(wakeButtonPressed)も反応しない
}

// 実機ログに近い: 0.1〜0.4秒間隔のごく短いLOW(最大49ms)が連続。
static void testRc4FailureShape() {
  Rig r;
  r.hold(false, 500);
  for (int i = 0; i < 300; i++) {
    r.hold(true, 49);
    r.hold(false, 250);
  }
  CHECK(r.last == Phase::idle);
}

// 確定した押下でも、間に確定した解放(50ms以上のHIGH)が入れば、0に戻る。
static void testIntermittentPressesReset() {
  Rig r;
  r.hold(false, 500);
  for (int i = 0; i < 5; i++) {
    r.hold(true, 9000);   // 9秒押す
    r.hold(false, 80);    // 80ms離す(50ms以上なので、確定した解放)
  }
  CHECK(r.last != Phase::triggered);
  CHECK(r.pressEdges == 5);
}

// 押している最中の短い途切れ(50ms未満のHIGH)は、チャタリングとして無視される
// (接点のチャタリングで解除されないための、デバウンスの範囲の許容)。
static void testBounceDuringPressIgnored() {
  Rig r;
  r.hold(false, 500);
  r.hold(true, 5000);
  r.hold(false, 20);  // 20msだけHIGH
  r.hold(true, 5200);
  CHECK(r.last == Phase::triggered);
}

// 解放の直前直後のチャタリングで誤って数え続けない。
static void testReleaseBounceThenIdle() {
  Rig r;
  r.hold(false, 500);
  r.hold(true, 4000);
  for (int i = 0; i < 5; i++) {
    r.hold(false, 5);
    r.hold(true, 5);
  }
  r.hold(false, 5000);
  CHECK(r.last == Phase::idle);
}

// ---------- 起動時の押下 ----------
// 押されたまま起動(スリープ復帰を含む)した場合、離すまで何秒押していても移行しない。
static void testHeldAtBootNeverTriggers() {
  Rig r;
  r.bootWithRaw(true);
  r.hold(true, 60000);
  CHECK(r.last == Phase::idle);
}

// 起動時の押下を一度離せば、そこから通常どおり10秒で移行する。
static void testReleaseThenLongPressWorks() {
  Rig r;
  r.bootWithRaw(true);
  r.hold(true, 1500);
  r.hold(false, 300);
  r.hold(true, 9900);
  CHECK(r.last != Phase::triggered);
  r.hold(true, 200);
  CHECK(r.last == Phase::triggered);
}

// 起動直後(確定前)に一瞬離されたように見えても、確定した解放になるまで武装しない。
static void testBootSettleIgnoresPreDebounceRelease() {
  Rig r;
  r.bootWithRaw(true);
  // 起動直後は確定状態がまだ「離されている」。そのまま押し続ける。
  r.hold(true, 12000);
  CHECK(r.last == Phase::idle);
}

// 起動時に押されていなければ、すぐ使える。
static void testNotHeldAtBootArmedImmediately() {
  Rig r;
  r.bootWithRaw(false);
  r.hold(true, 10200);
  CHECK(r.last == Phase::triggered);
}

// 起動時に押されていて、離したあと短い押下を繰り返しても移行しない。
static void testBootHeldThenShortPresses() {
  Rig r;
  r.bootWithRaw(true);
  r.hold(true, 800);
  r.hold(false, 300);
  for (int i = 0; i < 20; i++) {
    r.hold(true, 400);
    r.hold(false, 400);
  }
  CHECK(r.last == Phase::idle);
}

// ---------- 従来動作との互換(チャタリング防止) ----------
static void testDebounceMatchesLegacy() {
  // 従来のpower_manager.cppの実装を、そのまま書き写したもの。
  struct Legacy {
    bool raw = false, deb = false;
    uint32_t last = 0;
    bool update(uint32_t now, bool r) {
      if (r != raw) {
        raw = r;
        last = now;
      }
      if (deb == r) return false;
      if (now - last < 50) return false;
      deb = r;
      return deb;
    }
  };
  Legacy a;
  ButtonDebounce::Debouncer b;
  uint32_t seed = 12345;
  bool level = false;
  for (uint32_t t = 0; t < 200000; t++) {
    seed = seed * 1664525u + 1013904223u;
    if ((seed >> 20) % 97 == 0) level = !level;
    CHECK(a.update(t, level) == b.update(t, level));
    CHECK(a.deb == b.down());
  }
}

int main() {
  testNotPressed();
  testNormalLongPress();
  testShortPressNeverTriggers();
  testPhases();
  testNoUsbNeverReacts();
  testUsbLostMidHoldResets();
  testBusyDoesNotCount();
  testBusyMidHoldResets();
  testShortNoiseNeverTriggers();
  testRc4FailureShape();
  testIntermittentPressesReset();
  testBounceDuringPressIgnored();
  testReleaseBounceThenIdle();
  testHeldAtBootNeverTriggers();
  testReleaseThenLongPressWorks();
  testBootSettleIgnoresPreDebounceRelease();
  testNotHeldAtBootArmedImmediately();
  testBootHeldThenShortPresses();
  testDebounceMatchesLegacy();
  if (failures == 0) {
    std::printf("DFU HOLD: all tests passed\n");
    return 0;
  }
  std::printf("DFU HOLD: %d failure(s)\n", failures);
  return 1;
}
