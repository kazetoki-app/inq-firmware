// SPDX-License-Identifier: MIT
// Copyright (c) 2026 kazetoki
#pragma once

#include <cstdint>

// 「外部ボタンの長押しで、UF2ブートローダーモード(XIAO-BOOT)へ移行する」機能の
// 判定ロジック。Arduino/nRF固有の部品に依存しない純粋な状態機械にしてあり、
// ホスト(PC)で単体テストできる(test/host/test_dfu_hold.cpp)。
// 実際のボタン読み取り・LED・ブートローダーへの移行は xiao_epaper_ble.ino と
// power_manager.cpp が担当する。
//
// 入力 pressed は、チャタリング防止済み(button_debounce.h。生の状態が50ms以上
// 続いて確定したもの)の押下状態。生のピンの値を直接渡さないこと。
//
// 条件(誤操作防止。操作性よりも誤作動の防止を優先する)
//   - USB(VBUS)が接続されている間だけ数える。電池駆動中は一切反応しない。
//   - 画像の受信・表示更新が進行中(busy)のあいだは数えない。
//   - 確定した押下が kHoldMs の間、途切れずに続いたときだけ移行する。
//     確定した解放(または USB 切断・busy)を検知した時点で、カウントを0に戻す。
//     「短い途切れは続きとみなす」処理は無い。
//   - 起動した時点でボタンが押されていた場合は、一度離されるまで数え始めない
//     (スリープ復帰時の押下や、押しっぱなしの状態からの誤移行を防ぐ)。
//   - 最初の kFeedbackStartMs は何も表示しない(普通の短い押下と区別するため)。

namespace DfuHold {

// 移行に必要な連続押下時間。仮の仕様(10秒)。変更するのはこの定数だけでよい。
constexpr uint32_t kHoldMs = 10000;
// この時間を過ぎたら「移行しようとしている」ことをLEDで知らせ始める。
constexpr uint32_t kFeedbackStartMs = 3000;
// 移行直前(残り約2秒)。LEDの点滅を速くして、離すなら今のうちと分かるようにする。
constexpr uint32_t kImminentStartMs = 8000;
// 起動時に押されていた場合の「離された」判定を、この時間が過ぎてから受け付ける。
// (チャタリング防止の確定に kDebounceMs かかるため、確定前の「離された扱い」を捨てる)
constexpr uint32_t kBootSettleMs = 100;

enum class Phase {
  idle,       // 条件を満たしていない、または数え始めていない
  holding,    // 数えている(表示なし)
  prompt,     // kFeedbackStartMs 以降: LEDで予告(ゆっくり点滅)
  imminent,   // kImminentStartMs 以降: LEDで直前の予告(速い点滅)
  triggered,  // kHoldMs に達した(以後、呼び出し側がブートローダーへ移行する)
};

class Detector {
 public:
  // 起動時(setup()の終わり)にボタンが押されていたら呼ぶ。一度離されるまで数えない。
  void requireReleaseFirst() { armed_ = false; }

  // loop() から毎回呼ぶ。pressed=確定した押下状態(チャタリング防止済み)、
  // usbConnected=VBUS検出、busy=受信/表示更新が進行中。
  Phase update(uint32_t nowMs, bool pressed, bool usbConnected, bool busy) {
    if (triggered_) return Phase::triggered;

    if (firstCall_) {
      firstCall_ = false;
      firstMs_ = nowMs;
    }

    if (!armed_) {
      if (!pressed && nowMs - firstMs_ >= kBootSettleMs) armed_ = true;
      return Phase::idle;
    }

    if (!(pressed && usbConnected && !busy)) {
      active_ = false;
      return Phase::idle;
    }
    if (!active_) {
      active_ = true;
      startMs_ = nowMs;
    }

    const uint32_t elapsed = nowMs - startMs_;
    if (elapsed >= kHoldMs) {
      triggered_ = true;
      return Phase::triggered;
    }
    if (elapsed >= kImminentStartMs) return Phase::imminent;
    if (elapsed >= kFeedbackStartMs) return Phase::prompt;
    return Phase::holding;
  }

 private:
  bool firstCall_ = true;
  bool armed_ = true;
  bool active_ = false;
  bool triggered_ = false;
  uint32_t firstMs_ = 0;
  uint32_t startMs_ = 0;
};

}  // namespace DfuHold
