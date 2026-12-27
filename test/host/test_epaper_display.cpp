// SPDX-License-Identifier: MIT
// Copyright (c) 2026 kazetoki
//
// epaper_display.cpp のホストテスト。SSD1683のモデル(host_hal.h)に対して、
// コマンド列・RAMの内容・BUSY待ち・スリープ復帰手順・SPI条件を検証する。
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "../../xiao_epaper_ble/epaper_display.h"
#include "host_hal.h"
#include "stubs/Arduino.h"
#include "stubs/SPI.h"

using hosttest::Panel;
using hosttest::panel;

#ifndef INQ_EPD_PROFILE
#define INQ_EPD_PROFILE 2
#endif
// プロファイル: 1=BASELINE(従来互換: 高速フル更新+最初の1枚は白クリア付き)、2=STANDARD(0xF7)
static const bool kBaseline = (INQ_EPD_PROFILE == 1);

static int g_failures = 0;
#define CHECK(cond, ...) do { if (!(cond)) { g_failures++; printf("  FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static std::vector<uint8_t> randomImage(int w, int h, unsigned seed) {
  std::vector<uint8_t> v((size_t)w / 8 * h);
  srand(seed);
  for (auto& b : v) b = (uint8_t)(rand() & 0xFF);
  return v;
}

// 期待されるRAMのビット(1=白)。入力は1=黒。画像の外側は白。
static int expectedRamBit(const std::vector<uint8_t>& img, int w, int h, int x, int y) {
  if (x >= w || y >= h) return 1;
  int bytesPerRow = (w + 7) / 8;
  int black = (img[(size_t)y * bytesPerRow + x / 8] >> (7 - (x % 8))) & 1;
  return black ? 0 : 1;
}

static int shownBit(const Panel& p, int x, int y) {
  return (p.shown[y * Panel::kBytesPerRow + x / 8] >> (7 - (x % 8))) & 1;
}

static void resetWorld() {
  auto& p = panel();
  bool rec = p.recordEvents;
  p = Panel();
  p.recordEvents = rec;
}

static void expectClean(const char* name) {
  auto& p = panel();
  if (!p.violations.empty()) {
    for (auto& v : p.violations) CHECK(false, "[%s] violation: %s", name, v.c_str());
  }
}

static void expectImage(const char* name, const std::vector<uint8_t>& img, int w, int h) {
  auto& p = panel();
  long wrong = 0;
  for (int y = 0; y < Panel::kH; y++)
    for (int x = 0; x < Panel::kW; x++)
      if (shownBit(p, x, y) != expectedRamBit(img, w, h, x, y)) wrong++;
  CHECK(wrong == 0, "[%s] %ld pixels differ from the expected image", name, wrong);
}

static void testSequence() {
  printf("-- sequence\n");
  resetWorld();
  auto& p = panel();
  EpaperDisplay::begin();
  CHECK(p.hwResets == 1, "begin() must reset the panel once (got %d)", p.hwResets);
  CHECK(SPI.begun, "SPI.begin() not called");
  CHECK(p.pin[1] == 1, "CS must be HIGH after begin()");
  CHECK(p.pin[0] == 1, "DC must be HIGH after begin()");
  CHECK(p.pin[2] == 1, "RST must be HIGH after begin()");

  auto img = randomImage(400, 300, 1);
  p.log.clear();
  EpaperDisplay::show(img.data(), 400, 300);
  expectClean("full");
  CHECK(p.updates == (kBaseline ? 2 : 1), "expected %d update(s), got %d", kBaseline ? 2 : 1, p.updates);
  CHECK(p.lastUpdateSeq == (kBaseline ? 0xD7 : 0xF7), "update sequence 0x%02X", p.lastUpdateSeq);
  if (kBaseline) {
    CHECK(p.updateRecords.size() == 2, "records=%zu", p.updateRecords.size());
    if (p.updateRecords.size() == 2) {
      bool allWhite = true;
      for (int i = 0; i < 50 * 300; i++) if (p.updateRecords[0].bw[i] != 0xFF) allWhite = false;
      CHECK(allWhite, "the first (pre-clear) update must show an all-white RAM");
      CHECK(p.updateRecords[0].tempReg == 0x6E && p.updateRecords[1].tempReg == 0x6E, "temperature register must be 0x6E for both updates");
    }
  } else {
    CHECK(!p.tempRegWritten, "STANDARD must not write the temperature register");
  }
  CHECK(p.lastUpdate1a == 0x40 && p.lastUpdate1b == 0x00, "update ctrl1 %02X %02X", p.lastUpdate1a, p.lastUpdate1b);
  CHECK(p.mux == 0x12B && p.gd == 0, "mux=%X gd=%X", p.mux, p.gd);
  CHECK(p.entry == 0x03, "entry=%X", p.entry);
  CHECK(p.xs == 0 && p.xe == 0x31 && p.ys == 0 && p.ye == 0x12B, "window %d-%d / %d-%d", p.xs, p.xe, p.ys, p.ye);
  CHECK(p.border == 0x01, "border=%X", p.border);
  CHECK(p.tempSel == 0x80, "temp sensor=%X", p.tempSel);
  CHECK(p.deepSleeps == 1 && p.lastDeepSleepMode == 1 && p.sleeping, "panel not left in deep sleep mode 1");
  CHECK(p.swResets == 1, "sw resets=%d", p.swResets);
  CHECK(p.spiHz == 4000000 && p.spiMode == SPI_MODE0 && p.spiOrder == MSBFIRST, "SPI settings %u/%d/%d", p.spiHz, p.spiMode, p.spiOrder);
  CHECK(p.pin[1] == 1, "CS must be HIGH after show()");
  expectImage("full", img, 400, 300);

  // 期待するコマンド列(順序)
  const char* expectedStd[] = {"12", "01", "11", "44", "45", "3C", "18", "4E", "4F", "24", "21", "22", "20", "10"};
  const char* expectedBase[] = {"12", "01", "11", "44", "45", "3C", "18",
                                "4E", "4F", "24", "21", "1A", "22", "20",   // 白クリア更新
                                "4E", "4F", "24", "21", "1A", "22", "20",   // 画像の更新
                                "10"};
  const char* const* expected = kBaseline ? expectedBase : expectedStd;
  const size_t expectedCount = kBaseline ? sizeof(expectedBase) / sizeof(expectedBase[0]) : sizeof(expectedStd) / sizeof(expectedStd[0]);
  std::vector<std::string> cmds;
  for (auto& l : p.log) if (l.rfind("CMD ", 0) == 0) cmds.push_back(l.substr(4));
  CHECK(cmds.size() == expectedCount, "command count %zu (expected %zu)", cmds.size(), expectedCount);
  for (size_t i = 0; i < cmds.size() && i < expectedCount; i++)
    CHECK(cmds[i] == expected[i], "command[%zu]=%s expected %s", i, cmds[i].c_str(), expected[i]);
  CHECK(p.maxDelayMs <= 10, "unexpectedly long fixed delay: %ld ms", p.maxDelayMs);
}

static void testSmallAndOddSizes() {
  printf("-- small / odd sizes\n");
  struct Case { int w, h; const char* name; } cases[] = {{200, 100, "200x100"}, {8, 8, "8x8"}, {400, 1, "400x1"}, {8, 300, "8x300"}, {205, 77, "205x77(non multiple of 8)"}, {392, 299, "392x299"}};
  for (auto& c : cases) {
    resetWorld();
    EpaperDisplay::begin();
    auto img = randomImage((c.w + 7) / 8 * 8, c.h, 7 + c.w);
    // widthが8の倍数でない場合のバッファ: (w+7)/8 バイト/行
    EpaperDisplay::show(img.data(), c.w, c.h);
    expectClean(c.name);
    expectImage(c.name, img, c.w, c.h);
  }
}

static void testUniform() {
  printf("-- all black / all white\n");
  for (int fill : {0x00, 0xFF}) {
    resetWorld();
    EpaperDisplay::begin();
    std::vector<uint8_t> img(15000, (uint8_t)fill);
    EpaperDisplay::show(img.data(), 400, 300);
    expectClean(fill ? "all black" : "all white");
    expectImage(fill ? "all black" : "all white", img, 400, 300);
  }
}

static void testRepeatedShowNeedsReset() {
  printf("-- repeated show() in one session\n");
  resetWorld();
  auto& p = panel();
  EpaperDisplay::begin();
  auto a = randomImage(400, 300, 11);
  auto b = randomImage(400, 300, 12);
  EpaperDisplay::show(a.data(), 400, 300);
  int resetsAfterFirst = p.hwResets;
  EpaperDisplay::show(b.data(), 400, 300);
  expectClean("repeat");  // スリープ中にコマンドを送ると違反になる
  CHECK(p.hwResets == resetsAfterFirst + 1, "second show() must hardware-reset after deep sleep (resets %d -> %d)", resetsAfterFirst, p.hwResets);
  CHECK(p.updates == (kBaseline ? 3 : 2), "updates=%d (the pre-clear update must happen only for the first image after begin())", p.updates);
  expectImage("repeat second", b, 400, 300);
}

static void testNoBusyViolationsAndRefreshTime() {
  printf("-- BUSY handling\n");
  resetWorld();
  auto& p = panel();
  EpaperDisplay::begin();
  auto img = randomImage(400, 300, 5);
  uint64_t t0 = p.nowUs;
  EpaperDisplay::show(img.data(), 400, 300);
  expectClean("busy");
  double sec = (p.nowUs - t0) / 1e6;
  double expectSec = kBaseline ? 4.0 : 2.0;  // モデルは更新1回=2秒。BASELINEは最初の1枚で2回
  CHECK(sec > expectSec - 0.1 && sec < expectSec + 0.3, "show() took %.3f s in the model (expect ~%.1f s)", sec, expectSec);
}

static void testBusyTimeout() {
  printf("-- BUSY timeout does not hang\n");
  resetWorld();
  auto& p = panel();
  EpaperDisplay::begin();
  p.stuckBusy = true;  // BUSYが永久にHIGH
  auto img = randomImage(400, 300, 6);
  uint64_t t0 = p.nowUs;
  EpaperDisplay::show(img.data(), 400, 300);  // 違反(BUSY中の送信)は出るが、固まらないこと
  double sec = (p.nowUs - t0) / 1e6;
  CHECK(sec < 60, "driver did not give up waiting for BUSY (%.1f s)", sec);
  CHECK(sec > 15, "driver gave up too early (%.1f s)", sec);  // 10秒のタイムアウトを複数回
  CHECK(!p.violations.empty(), "expected BUSY violations to be reported by the model");
}

int main() {
  testSequence();
  testSmallAndOddSizes();
  testUniform();
  testRepeatedShowNeedsReset();
  testNoBusyViolationsAndRefreshTime();
  testBusyTimeout();
  printf(g_failures ? "\n[profile %d] %d FAILURE(S)\n" : "\n[profile %d] ALL TESTS PASSED\n", INQ_EPD_PROFILE, g_failures);
  return g_failures ? 1 : 0;
}
