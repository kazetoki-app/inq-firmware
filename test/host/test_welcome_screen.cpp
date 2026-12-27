// SPDX-License-Identifier: MIT
// Copyright (c) 2026 kazetoki
//
// welcome_screen.cpp のホストテスト。電子ペーパーはSSD1683のモデル(host_hal.h)、
// 「表示済み」のフラッシュページはRAM上の配列で模擬する。
//  UF2の書き込み = ページ全体を0xFFに戻す(ブートローダーの挙動: 内容が違えば消去して書く)
//  通常の再起動 / 電源の入れ直し / スリープ復帰 = 何もしない(フラッシュは残る)
#include <cstdio>
#include <cstring>
#include <vector>

#include "../../xiao_epaper_ble/epaper_display.h"
#include "../../xiao_epaper_ble/welcome_image.h"
#include "../../xiao_epaper_ble/welcome_screen.h"
#include "host_hal.h"
#include "stubs/Arduino.h"
#include "stubs/SPI.h"

using hosttest::Panel;
using hosttest::panel;

// ---- フラッシュの模擬 ----
extern "C" {
volatile uint8_t inq_welcome_marker[4096];   // welcome_screen.cpp側ではconst volatileとして参照される
bool g_flashWriteFails = false;
int g_flashWrites = 0;
int g_flashFlushes = 0;
int flash_nrf5x_write(uint32_t dst, void const* src, uint32_t len) {
  if (g_flashWriteFails) return -1;
  if (dst != static_cast<uint32_t>(reinterpret_cast<uintptr_t>(inq_welcome_marker))) return -1;  // 他の場所には書かない
  g_flashWrites++;
  for (uint32_t i = 0; i < len; i++) {
    // フラッシュは1→0にしか書けない(消去していない領域へは、書き込みで0のビットだけが変わる)
    inq_welcome_marker[i] = static_cast<uint8_t>(inq_welcome_marker[i] & static_cast<const uint8_t*>(src)[i]);
  }
  return static_cast<int>(len);
}
void flash_nrf5x_flush(void) { g_flashFlushes++; }
}

static void flashUf2() { memset(const_cast<uint8_t*>(inq_welcome_marker), 0xFF, sizeof inq_welcome_marker); }  // UF2書き込み直後

static int g_failures = 0;
#define CHECK(cond, ...) do { if (!(cond)) { g_failures++; printf("  FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static void bootWorld(bool panelPresent) {   // 電源投入(パネルのモデルを初期化して begin())
  auto& p = panel();
  bool rec = p.recordEvents;
  p = Panel();
  p.recordEvents = rec;
  p.absent = !panelPresent;
  g_flashWrites = g_flashFlushes = 0;
  EpaperDisplay::begin();
}

static long mismatchedPixels(const Panel& p) {
  long wrong = 0;
  for (int y = 0; y < Panel::kH; y++)
    for (int x = 0; x < Panel::kW; x++) {
      int shownBit = (p.shown[y * Panel::kBytesPerRow + x / 8] >> (7 - (x % 8))) & 1;           // 1=白
      int black = (WelcomeImage::kBitmap[y * Panel::kBytesPerRow + x / 8] >> (7 - (x % 8))) & 1;  // 1=黒
      if (shownBit != (black ? 0 : 1)) wrong++;
    }
  return wrong;
}

static void testImageSize() {
  printf("-- image\n");
  CHECK(WelcomeImage::kSize == 15000, "size %zu", (size_t)WelcomeImage::kSize);
  CHECK(sizeof(WelcomeImage::kBitmap) == 15000, "array size %zu", sizeof(WelcomeImage::kBitmap));
}

static void testFirstBootShowsOnceAndRebootsDoNot() {
  printf("-- first boot shows once; reboot / power cycle / sleep-wake do not\n");
  flashUf2();
  bootWorld(true);
  auto& p = panel();
  CHECK(!WelcomeScreen::isShown(), "fresh UF2 must be 'not shown'");
  auto r = WelcomeScreen::showIfNeeded();
  CHECK(r == WelcomeScreen::Result::shown, "result %d", (int)r);
  CHECK(p.updates == (INQ_EPD_PROFILE == 1 ? 2 : 1), "updates=%d", p.updates);
  CHECK(p.violations.empty(), "model violations: %zu (first: %s)", p.violations.size(), p.violations.empty() ? "" : p.violations[0].c_str());
  CHECK(mismatchedPixels(p) == 0, "%ld pixels differ from the embedded bitmap", mismatchedPixels(p));
  CHECK(p.sleeping && p.lastDeepSleepMode == 1, "panel must be left in deep sleep");
  CHECK(g_flashWrites == 1 && g_flashFlushes == 1, "flash writes=%d flushes=%d (expect exactly one record)", g_flashWrites, g_flashFlushes);
  CHECK(WelcomeScreen::isShown(), "must be recorded as shown");
  CHECK(p.busyMode == 0, "BUSY pin must be restored to plain INPUT (mode %d)", p.busyMode);

  for (int i = 0; i < 3; i++) {   // 通常の再起動・電源の入れ直し・スリープ復帰(いずれもリセット=フラッシュは残る)
    bootWorld(true);
    p.events.clear(); p.log.clear();
    auto r2 = WelcomeScreen::showIfNeeded();
    CHECK(r2 == WelcomeScreen::Result::alreadyShown, "boot %d: result %d", i, (int)r2);
    CHECK(p.updates == 0 && p.log.empty() && g_flashWrites == 0, "boot %d: must not touch the panel or flash (updates=%d writes=%d)", i, p.updates, g_flashWrites);
  }
}

static void testReflashShowsAgain() {
  printf("-- UF2 re-flash (new firmware, update, or the same version again) shows again\n");
  flashUf2(); bootWorld(true);
  CHECK(WelcomeScreen::showIfNeeded() == WelcomeScreen::Result::shown, "first");
  flashUf2(); bootWorld(true);
  CHECK(WelcomeScreen::showIfNeeded() == WelcomeScreen::Result::shown, "after re-flash");
  bootWorld(true);
  CHECK(WelcomeScreen::showIfNeeded() == WelcomeScreen::Result::alreadyShown, "and then not again");
}

static void testPanelMissing() {
  printf("-- panel not connected: not recorded, no hang, retried when connected\n");
  flashUf2();
  bootWorld(false);
  auto& p = panel();
  uint64_t t0 = p.nowUs;
  auto r = WelcomeScreen::showIfNeeded();
  double sec = (p.nowUs - t0) / 1e6;
  CHECK(r == WelcomeScreen::Result::notConfirmed, "result %d", (int)r);
  CHECK(sec < 0.5, "took %.3f s with no panel (must return quickly)", sec);
  CHECK(!WelcomeScreen::isShown() && g_flashWrites == 0, "must not be recorded as shown without a confirmed display");
  CHECK(p.busyMode == 0, "BUSY pin must be restored (mode %d)", p.busyMode);
  for (int i = 0; i < 5; i++) {   // 未接続のまま何度起動しても、記録されず、毎回すぐ戻る
    bootWorld(false);
    uint64_t t1 = panel().nowUs;
    CHECK(WelcomeScreen::showIfNeeded() == WelcomeScreen::Result::notConfirmed, "retry %d", i);
    CHECK((panel().nowUs - t1) / 1e6 < 0.5, "retry %d slow", i);
  }
  CHECK(g_flashWrites == 0, "flash must not be written while the panel is missing");
  bootWorld(true);   // 後から接続して起動
  CHECK(WelcomeScreen::showIfNeeded() == WelcomeScreen::Result::shown, "connected later");
  CHECK(mismatchedPixels(panel()) == 0, "image after late connection");
}

static void testStuckBusyIsNotConfirmed() {
  printf("-- BUSY stuck HIGH (timeout): not confirmed\n");
  flashUf2(); bootWorld(true);
  auto& p = panel();
  p.stuckBusy = true;
  uint64_t t0 = p.nowUs;
  auto r = WelcomeScreen::showIfNeeded();
  CHECK(r == WelcomeScreen::Result::notConfirmed, "result %d", (int)r);
  CHECK((p.nowUs - t0) / 1e6 < 60, "did not give up");
  CHECK(!WelcomeScreen::isShown(), "must not be recorded");
}

static void testRecordFailure() {
  printf("-- flash write failure / partial record\n");
  flashUf2(); bootWorld(true);
  g_flashWriteFails = true;
  auto r = WelcomeScreen::showIfNeeded();
  CHECK(r == WelcomeScreen::Result::recordFailed, "result %d", (int)r);
  CHECK(!WelcomeScreen::isShown(), "not shown after a failed record");
  g_flashWriteFails = false;
  bootWorld(true);
  CHECK(WelcomeScreen::showIfNeeded() == WelcomeScreen::Result::shown, "retried and recorded");

  // 電源断などで中途半端な値になった場合は「未表示」として扱う
  flashUf2();
  inq_welcome_marker[0] = 0x43; inq_welcome_marker[1] = 0x4C; inq_welcome_marker[2] = 0xFF; inq_welcome_marker[3] = 0xFF;
  CHECK(!WelcomeScreen::isShown(), "partial value must not count as shown");
}

int main() {
  testImageSize();
  testFirstBootShowsOnceAndRebootsDoNot();
  testReflashShowsAgain();
  testPanelMissing();
  testStuckBusyIsNotConfirmed();
  testRecordFailure();
  printf(g_failures ? "\n[welcome, profile %d] %d FAILURE(S)\n" : "\n[welcome, profile %d] ALL TESTS PASSED\n", INQ_EPD_PROFILE, g_failures);
  return g_failures ? 1 : 0;
}
