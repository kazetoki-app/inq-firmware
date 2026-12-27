// SPDX-License-Identifier: MIT
// Copyright (c) 2026 kazetoki
#include "led_indicator.h"

#include <Arduino.h>

namespace {

LedIndicator::State currentState = LedIndicator::State::sleep;
uint32_t stateStartMillis = 0;

// アクティブLOW: LOW=点灯, HIGH=消灯
void setColor(bool red, bool green, bool blue) {
  digitalWrite(LED_RED, red ? LOW : HIGH);
  digitalWrite(LED_GREEN, green ? LOW : HIGH);
  digitalWrite(LED_BLUE, blue ? LOW : HIGH);
}

// periodMsを周期として、前半を点灯・後半を消灯として点滅させる。
void blink(uint32_t now, uint32_t periodMs, bool red, bool green, bool blue) {
  const uint32_t phase = (now - stateStartMillis) % periodMs;
  const bool on = phase < (periodMs / 2);
  setColor(on && red, on && green, on && blue);
}

}  // namespace

namespace LedIndicator {

void begin() {
  pinMode(LED_RED, OUTPUT);
  pinMode(LED_GREEN, OUTPUT);
  pinMode(LED_BLUE, OUTPUT);
  setColor(false, false, false);
}

void setState(State state) {
  if (state != currentState) {
    currentState = state;
    stateStartMillis = millis();
  }
}

void update() {
  const uint32_t now = millis();
  switch (currentState) {
    case State::sleep:
      setColor(false, false, false);
      break;
    case State::bleWait:
      blink(now, 1000, false, false, true);
      break;
    case State::receiving:
      blink(now, 200, false, false, true);
      break;
    case State::success:
      setColor(false, true, false);
      break;
    case State::error:
      setColor(true, false, false);
      break;
    case State::lowBattery:
      // 黄 = 赤+緑
      blink(now, 1000, true, true, false);
      break;
    case State::charging:
      setColor(true, false, false);
      break;
    case State::chargeComplete:
      setColor(false, false, true);
      break;
    case State::identify:
      blink(now, 400, false, true, false);
      break;
    case State::dfuPrompt:
      blink(now, 1000, true, false, true);
      break;
    case State::dfuImminent:
      blink(now, 250, true, false, true);
      break;
    case State::dfuEnter:
      setColor(true, false, true);
      break;
  }
}

}  // namespace LedIndicator
