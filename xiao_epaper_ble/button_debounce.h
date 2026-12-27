// SPDX-License-Identifier: MIT
// Copyright (c) 2026 kazetoki
#pragma once

#include <cstdint>

// 外部ボタン(D9)のチャタリング防止。Arduino/nRF固有の部品に依存しない純粋な
// 状態機械で、ホスト(PC)で単体テストできる(test/host/test_dfu_hold.cpp)。
// power_manager.cpp が使う(従来の実装と同じ動作。rc5で切り出しただけ)。
//
// 生の状態が kDebounceMs 以上、変わらずに続いたときだけ「確定」とみなす。
// それより短いパルス(ノイズや接点のチャタリング)は、確定状態に影響しない。

namespace ButtonDebounce {

constexpr uint32_t kDebounceMs = 50;

class Debouncer {
 public:
  // loop()から毎回呼ぶ。rawDown=ピンがLOW(押されている)。
  // 「押された瞬間(確定した押下)」に1度だけtrueを返す。離された瞬間はfalse。
  bool update(uint32_t nowMs, bool rawDown) {
    if (rawDown != rawWasDown_) {
      rawWasDown_ = rawDown;
      lastChangeMs_ = nowMs;
    }
    if (debouncedDown_ == rawDown) return false;
    if (nowMs - lastChangeMs_ < kDebounceMs) return false;
    debouncedDown_ = rawDown;
    return debouncedDown_;
  }

  // 確定した押下状態(update()を呼ぶたびに更新される)。
  bool down() const { return debouncedDown_; }

 private:
  bool rawWasDown_ = false;
  bool debouncedDown_ = false;
  uint32_t lastChangeMs_ = 0;
};

}  // namespace ButtonDebounce
