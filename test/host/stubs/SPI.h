// SPDX-License-Identifier: MIT
// ホストテスト用の最小SPI互換ヘッダ
#pragma once
#include <cstdint>
#include <cstddef>
#include "../host_hal.h"

#define MSBFIRST 1
#define LSBFIRST 0
#define SPI_MODE0 0

struct SPISettings {
  uint32_t clock; uint8_t order; uint8_t mode;
  SPISettings(uint32_t c, uint8_t o, uint8_t m) : clock(c), order(o), mode(m) {}
  SPISettings() : clock(4000000), order(MSBFIRST), mode(SPI_MODE0) {}
};

struct SPIClass {
  bool begun = false;
  void begin() { begun = true; }
  void end() { begun = false; }
  void beginTransaction(SPISettings s) {
    auto& p = hosttest::panel();
    if (!begun) p.violation("SPI used before SPI.begin()");
    if (p.inTransaction) p.violation("nested beginTransaction");
    p.inTransaction = true; p.spiHz = s.clock; p.spiMode = s.mode; p.spiOrder = s.order;
  }
  void endTransaction() { hosttest::panel().inTransaction = false; }
  uint8_t transfer(uint8_t b) { return hosttest::panel().spiTransfer(b); }
  void transfer(void* buf, size_t n) {
    uint8_t* p = (uint8_t*)buf;
    for (size_t i = 0; i < n; i++) p[i] = hosttest::panel().spiTransfer(p[i]);
  }
};
inline SPIClass SPI;
