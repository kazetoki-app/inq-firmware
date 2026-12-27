// SPDX-License-Identifier: MIT
// Copyright (c) 2026 kazetoki
#pragma once

// XIAOのBLE GATTサーバー(Control/Dataキャラクタリスティック)のセットアップと、
// 画像転送プロトコルの状態機械(HELLO -> IMAGE_START -> チャンク受信 -> IMAGE_END
// -> CRC照合 -> 電子ペーパー表示)を担当する。

namespace BleService {

// メインループ側が電源/LED状態を更新するために監視するイベント。
// pollEvent()を呼ぶたびに直近の1件を取り出し、内部状態はnoneに戻る
// (複数イベントをキューイングはせず、直近1件のみ保持する単純な仕組み)。
enum class Event {
  none,
  connectionActivity,  // 接続確立(データの有無に関わらず。待機タイマーをリセットする)
  dataActivity,        // Control/Dataキャラクタリスティックへの書き込みを受信
  transferSuccess,     // 画像転送が完了し電子ペーパーの表示を更新した
  transferError,       // プロトコルエラー(CRC不一致・欠落チャンク等)
  identifyRequested,   // IDENTIFYコマンドを受信(LEDを短時間点滅させる)
};

// BLEスタックの初期化・GATTサービス公開・アドバタイズ開始。setup()から1度だけ呼ぶ。
void begin();

// 直近に発生したイベントを取り出す(取り出すと内部状態はnoneにリセットされる)。
Event pollEvent();

// 直近で切断が発生したかどうかを取り出す(取り出すとfalseにリセットされる)。
// pendingEvent(Event)とは別に管理している。転送完了(transferSuccess)の直後に
// アプリ側がすぐ切断するタイミングと、メインループがpollEvent()する
// タイミングが競合すると、Eventを1件しか保持できない仕組みの都合で
// transferSuccessが上書きされて消えてしまう恐れがあるため。
bool pollDisconnected();

// Deep Sleepへ移行する前に呼ぶ。アドバタイズを停止する。
void stopAdvertising();

// stopAdvertising()で止めたアドバタイズを再開する。充電中、ボタン操作の
// 無いままBluetooth待機を打ち切った後、ボタン押下で再開する用途で使う
// (Deep Sleepは経由しない=setup()からのやり直しにはならない)。
void resumeAdvertising();

}  // namespace BleService
