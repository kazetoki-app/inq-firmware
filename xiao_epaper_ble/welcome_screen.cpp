// SPDX-License-Identifier: MIT
// Copyright (c) 2026 kazetoki
//
// 初期画面の表示と「表示済み」の記録。仕組みと理由は welcome_screen.h / inq_welcome_marker.c。
//
// 記録の書き込みはフラッシュ(SoftDevice経由、Arduinoコア同梱の flash_nrf5x_write)で行う。
// SoftDeviceが有効になっている必要があるため、BleService::begin() の後に呼ぶこと。
// 書き込むのは、ファームウェア1回の書き込みにつき、成功したときの1回だけ。

#include "welcome_screen.h"

#include <Arduino.h>
// 同じボードパッケージ同梱のフラッシュ書き込みAPI(Bluefruitが内部で使っているものと同じ)。
#include <InternalFileSystem.h>
#include "flash/flash_nrf5x.h"

#include "epaper_display.h"
#include "welcome_image.h"

extern "C" const volatile uint8_t inq_welcome_marker[4096];

namespace {

// 「表示済み」を表す値。未表示のページは全部0xFF(UF2書き込み直後)。
// 電源断などで中途半端に書かれた場合は、この値と一致しないので「未表示」として扱う。
constexpr uint32_t kShownMagic = 0x57454C43;  // "WELC"

uint32_t markerWord() {
  const volatile uint32_t* word = reinterpret_cast<const volatile uint32_t*>(inq_welcome_marker);
  return *word;
}

bool recordShown() {
  const uint32_t magic = kShownMagic;
  const uint32_t address = static_cast<uint32_t>(reinterpret_cast<uintptr_t>(inq_welcome_marker));
  const int written = flash_nrf5x_write(address, &magic, sizeof(magic));
  flash_nrf5x_flush();
  return written > 0 && markerWord() == kShownMagic;
}

}  // namespace

namespace WelcomeScreen {

bool isShown() { return markerWord() == kShownMagic; }

Result showIfNeeded() {
  if (isShown()) {
    return Result::alreadyShown;
  }
  Serial.println("[EVENT] welcome screen: not shown yet for this firmware image");
  // 既存の表示処理(EpaperDisplay::show)を使う。パネルが実際に更新したことを
  // BUSYで確認できたときだけtrueが返る。
  if (!EpaperDisplay::showVerified(WelcomeImage::kBitmap, EpaperDisplay::kWidth, EpaperDisplay::kHeight)) {
    Serial.println("[EVENT] welcome screen: display not confirmed (panel missing?); will retry on next boot");
    return Result::notConfirmed;
  }
  if (!recordShown()) {
    Serial.println("[EVENT] welcome screen: shown, but recording failed; will retry on next boot");
    return Result::recordFailed;
  }
  Serial.println("[EVENT] welcome screen: shown and recorded");
  return Result::shown;
}

}  // namespace WelcomeScreen
