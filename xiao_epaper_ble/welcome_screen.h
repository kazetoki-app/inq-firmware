// SPDX-License-Identifier: MIT
// Copyright (c) 2026 kazetoki
#pragma once

#include <cstdint>

// ファームウェアを書き込んだ後の最初の起動で、初期画面(ウェルカム画面)を電子ペーパーへ表示する。
//
// 表示済みかどうかは、フラッシュの専用ページ(inq_welcome_marker.c)に記録する。このページは
// UF2を書き込むたびに「未表示」へ戻り、通常の再起動・電源の入れ直し・スリープ復帰では
// 変わらない。表示が確認できなかった場合(電子ペーパー未接続など)は「表示済み」にせず、
// 次の起動でもう一度試す。
namespace WelcomeScreen {

enum class Result : uint8_t {
  alreadyShown,   // 表示済み(何もしなかった)
  shown,          // 表示を確認でき、表示済みを記録した
  notConfirmed,   // 表示を確認できなかった(未接続など)。記録していない。次の起動で再試行
  recordFailed,   // 表示はできたが、表示済みの記録に失敗した。次の起動で再試行
};

// setup()の最後(BLE初期化の後)から1度だけ呼ぶ。表示する場合は電子ペーパーの更新が終わるまで
// (約2〜4秒)戻らない。パネル未接続なら数十ミリ秒で戻る(待ち続けない)。
Result showIfNeeded();

// ホストテスト用: 「表示済み」の判定だけを行う。
bool isShown();

}  // namespace WelcomeScreen
