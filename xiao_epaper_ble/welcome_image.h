// SPDX-License-Identifier: MIT
// Copyright (c) 2026 kazetoki
#pragma once

#include <cstddef>
#include <cstdint>

#include "epaper_display.h"

// 初期画面(InQロゴ、キャッチコピー、Google PlayへのQRコード)のビットマップ。
// EpaperDisplay::show() にそのまま渡せる形式(400x300、1=黒、横8px=1byte・MSBが左端)。
// 実体は welcome_image.cpp(自動生成)。constなのでフラッシュに置かれ、RAMは使わない。
// 【権利】この宣言(コード)は MIT。画像の中身(InQのロゴ等)は MIT の対象外(assets/NOTICE.md)。
namespace WelcomeImage {

constexpr size_t kSize = EpaperDisplay::kImageSize;  // 15000
extern const uint8_t kBitmap[kSize];

}  // namespace WelcomeImage
