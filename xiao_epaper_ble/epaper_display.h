// SPDX-License-Identifier: MIT
// Copyright (c) 2026 kazetoki
#pragma once

#include <cstddef>
#include <cstdint>

// 電子ペーパー(WeAct Studio 4.2インチ。Good Display GDEY042T81互換、SSD1683、
// 400x300、白黒)への描画を担当する、InQ専用の最小ドライバ。
//
// 使うのは「初期化」「画像データの書き込み」「全画面更新」「ディープスリープ」だけ。
// 部分更新・高速更新・グレースケールは実装していない(InQは使わない)。
// 駆動条件の根拠と参考資料は docs/EPAPER_DRIVER.md を参照。
//
// ピン配置は従来(旧プロトタイプ img_test/sketch_jul15c/sketch_jul15c.ino →
// GxEPD2版)と同一: CS=D1, DC=D0, RST=D2, BUSY=D3、SPIはハードウェアSPI(SCK=D8, MOSI=D10)。

namespace EpaperDisplay {

constexpr uint16_t kWidth = 400;
constexpr uint16_t kHeight = 300;
constexpr size_t kImageSize = static_cast<size_t>(kWidth) * kHeight / 8;  // 15000

// SPI/パネルの初期化(パネルのハードウェアリセットを含む)。setup()から1度だけ呼ぶ。
void begin();

// buffer(1bppビットマップ、横8px=1byte・MSBが左端ピクセル、width×height/8バイト)を
// 電子ペーパーへ描画する。width/heightはkWidth/kHeight以下であればよく、
// パネルの左上を基点に描画する(余白は白のまま)。呼び出し側
// (ble_service.cppのhandleImageEnd())が、受信時に検証済みの値を渡す。
// ビットの意味: 1=黒、0=白(従来のdrawBitmap(..., 黒)と同じ)。Flutter側
// EpaperImageConverter の詰め方と対応している。
// 全画面を更新し(約2秒、点滅あり)、完了後にパネルをディープスリープへ移行する。
// 受信バッファを直接SPIへ流すため、画面全体のコピー用RAMは不要。
// 戻り値: 全画面更新の間BUSYがHIGHだった(=パネルが実際に更新した)ことを確認できたらtrue。
// タイムアウトした場合や、更新が極端に短い(パネル未接続など)場合はfalse。
// BLEで受信した画像の表示では戻り値は使わない(従来どおり)。
bool show(const uint8_t* buffer, uint16_t width, uint16_t height);

// show()と同じ表示処理で、パネルの接続を確認しながら描く。判定の間だけBUSYピンの
// 内部プルダウンを有効にし、パネル未接続のときに「表示できた」と誤判定しない。
// 初期画面(welcome_screen)専用の入口で、描画処理は新しく作らずshow()を再利用する。
bool showVerified(const uint8_t* buffer, uint16_t width, uint16_t height);

}  // namespace EpaperDisplay
