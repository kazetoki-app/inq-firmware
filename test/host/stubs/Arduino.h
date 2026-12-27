// SPDX-License-Identifier: MIT
// ホストテスト用の最小Arduino互換ヘッダ
#pragma once
#include <cstdint>
#include <cstddef>
#include "../host_hal.h"

typedef uint8_t byte;
#define HIGH 1
#define LOW 0
#define INPUT 0
#define OUTPUT 1
#define INPUT_PULLUP 2
#define INPUT_PULLDOWN 3
static const uint8_t D0 = 0, D1 = 1, D2 = 2, D3 = 3, D8 = 8, D9 = 9, D10 = 10;

inline void pinMode(uint8_t p, uint8_t m) { if (p == 3) hosttest::panel().busyMode = m; }
inline void digitalWrite(uint8_t p, uint8_t v) { hosttest::panel().digitalWrite(p, v); }
inline int digitalRead(uint8_t p) { return hosttest::panel().digitalRead(p); }
inline void delay(unsigned long ms) { hosttest::panel().delayMs(ms); }
inline unsigned long millis() { return (unsigned long)(hosttest::panel().nowUs / 1000); }
inline unsigned long micros() { return (unsigned long)(hosttest::panel().nowUs); }

struct SerialStub {
  void print(const char* s) { fputs(s, stdout); }
  void print(unsigned long v) { printf("%lu", v); }
  void print(unsigned v) { printf("%u", v); }
  void print(int v) { printf("%d", v); }
  void println(const char* s) { puts(s); }
  void println(unsigned long v) { printf("%lu\n", v); }
  void println(unsigned v) { printf("%u\n", v); }
  void println(int v) { printf("%d\n", v); }
  void begin(unsigned long) {}
};
inline SerialStub Serial;
