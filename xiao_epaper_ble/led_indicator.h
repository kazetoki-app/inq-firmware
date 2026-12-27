// SPDX-License-Identifier: MIT
// Copyright (c) 2026 kazetoki
#pragma once

// XIAO nRF52840内蔵RGB LED(アクティブLOW: LOW=点灯, HIGH=消灯)の状態表示を
// 担当する。delay()を使わずmillis()ベースで点滅を実装しているため、
// update()をloop()から毎回(できるだけ頻繁に)呼び出す必要がある。
//
// 新しい状態を増やす場合はStateに1行追加し、led_indicator.cppのupdate()の
// switchに描画パターンを1ケース追加するだけでよい。

namespace LedIndicator {

enum class State {
  sleep,       // 消灯 (Deep Sleep)
  bleWait,     // 青、ゆっくり点滅 (約1秒周期)
  receiving,   // 青、高速点滅 (約0.2秒周期)
  success,     // 緑、点灯 (保持時間は呼び出し側で管理する)
  error,       // 赤、点灯 (保持時間は呼び出し側で管理する)
  lowBattery,  // 黄、ゆっくり点滅 (約1秒周期。Bluetooth待機中のみ使用)
  charging,        // 赤、点灯 (USB接続中・充電中。持続表示、自動では消えない)
  chargeComplete,  // 青、点灯 (USB接続中・充電完了。持続表示、自動では消えない。
                    // 緑は送信完了(success)で使っているため、区別のため青にしている。
                    // bleWait/receivingの「青点滅」とは点灯/点滅で見分けられる)
  identify,        // 緑、高速点滅 (約0.4秒周期。IDENTIFYコマンド受信時、表示時間は呼び出し側で管理する)
  dfuPrompt,       // 紫(赤+青)、ゆっくり点滅 (約1秒周期。外部ボタン長押し中、UF2ブートローダー移行の予告)
  dfuImminent,     // 紫、速い点滅 (約0.25秒周期。移行の直前。離せば中止できる)
  dfuEnter,        // 紫、点灯 (移行する瞬間。直後にブートローダーモードへ入る)
};

// LEDピンのpinMode設定。setup()から1度だけ呼ぶ。
void begin();

// 表示したい状態を設定する。既に同じ状態であれば点滅の位相は維持したまま
// 何もしない(setStateを毎フレーム呼んでもちらつかない)。
void setState(State state);

// 現在の状態に応じてLEDの点灯/消灯を更新する。loop()から毎回呼ぶこと。
void update();

}  // namespace LedIndicator
