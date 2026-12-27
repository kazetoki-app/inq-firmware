#!/usr/bin/env bash
# epaper_display.cpp のホストテストを両プロファイル(1=BASELINE、2=STANDARD)で実行する。
# 必要なもの: C++17対応のc++(clang/gcc)のみ。
set -euo pipefail
cd "$(dirname "$0")"
OUT_DIR="${TMPDIR:-/tmp}/inq_epaper_host_test_dir"
mkdir -p "$OUT_DIR"
for profile in 1 2; do
  c++ -std=c++17 -Wall -Wextra -O1 -fsanitize=address,undefined -DINQ_EPD_PROFILE=$profile -I stubs \
    -o "$OUT_DIR/test_$profile" test_epaper_display.cpp ../../xiao_epaper_ble/epaper_display.cpp
  "$OUT_DIR/test_$profile" | grep -v '^\[DEBUG\]'
  # 初期画面(welcome_screen)。フラッシュ/パネルのモデルに対する、初回表示・再起動・UF2再書き込み・パネル未接続のテスト
  c++ -std=c++17 -Wall -Wextra -O1 -fsanitize=address,undefined -DINQ_EPD_PROFILE=$profile -I stubs \
    -o "$OUT_DIR/test_welcome_$profile" test_welcome_screen.cpp ../../xiao_epaper_ble/welcome_screen.cpp \
    ../../xiao_epaper_ble/welcome_image.cpp ../../xiao_epaper_ble/epaper_display.cpp
  "$OUT_DIR/test_welcome_$profile" | grep -v '^\[DEBUG\]' | grep -v '^\[EVENT\]'
done

# 外部ボタン長押し(UF2ブートローダー移行)の判定ロジック。Arduino等に依存しない。
c++ -std=c++17 -Wall -Wextra -O1 -fsanitize=address,undefined \
  -o "$OUT_DIR/test_dfu_hold" test_dfu_hold.cpp
"$OUT_DIR/test_dfu_hold"
