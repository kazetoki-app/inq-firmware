// SPDX-License-Identifier: MIT
// Copyright (c) 2026 kazetoki
#pragma once

#include <cstdint>

// 電源管理: 起床ボタンの監視とDeep Sleep(System OFF)への移行を担当する。

namespace PowerManager {

// 起床用タクトスイッチのピン。GND側に配線し、内部プルアップ+アクティブLOWで
// 検出する想定(D9を押すとLOWになる配線)。配線が異なる場合はここを直す。
constexpr uint8_t kWakeButtonPin = 9;  // D9

// pinMode設定など。setup()から1度だけ呼ぶ。
void begin();

// 直近のリセット理由が「Deep Sleep(System OFF)からのボタン起床」だったかを
// 判定する(nRF52のRESETREASレジスタのOFFビットを見る)。USB接続による電源
// 投入や物理RESETボタンなど、ボタン起床以外の理由によるリセットとは
// このビットで区別できる。呼ぶとレジスタの該当ビットをクリアする副作用が
// あるため、setup()から1度だけ呼ぶこと(でないと次回以降のリセット理由の
// 判定が不正確になる)。
bool wasResetByWakeButton();

// 直近のwasResetByWakeButton()呼び出し時に読んだRESETREASの生値。
// 診断ログ表示用(setup()で組み立てるbootDebugSummaryに含める)。
uint32_t lastResetReasonRaw();

// 動作中(awake)にボタンが「今押された瞬間」を検知する。Deep Sleepからの
// 復帰に使うGPIOセンス設定(enterDeepSleepUntilButtonPress内)とは別の経路で、
// チップが起きている間にボタン押下イベントを拾うためのもの。簡易的な
// チャタリング防止付きで、押された瞬間だけ1度trueを返す(押しっぱなしの間
// 何度もtrueにはならない)。loop()から毎回(できるだけ頻繁に)呼ぶこと。
bool wasWakeButtonPressed();

// 現在バッテリー残量が低下しているか(概ね10%相当以下でtrue)。
// XIAO nRF52840 Plus基板に内蔵のバッテリー電圧測定回路(追加部品不要、
// VBAT_ENABLE/PIN_VBAT)を使って判定する。しきい値は実機校正済み(README参照)。
// 数秒間キャッシュするため、loop()から毎回呼んでもADC測定は毎回走らない。
bool isBatteryLow();

// 概算のバッテリー残量(0〜100%)。一般的なLiPo放電カーブに基づく近似値
// であり、正確な残量計ではない。isBatteryLow()と同じキャッシュを使う。
uint8_t batteryPercent();

// キャッシュを使わず、その場でバッテリー電圧(mV)を測定する
// (内部でreadVbatMilliVolts()相当の既存処理を再利用する)。測定結果は
// isBatteryLow()/batteryPercent()のキャッシュにも反映されるため、直後に
// batteryPercent()を呼べば同じ測定値からの残量%が得られ、二重測定にならない。
// 画像転送完了時など「今の値」が欲しい場面で使う。
float freshBatteryMilliVolts();

// USB(VBUS)が接続されているか。nRF52840のUSBREGSTATUSレジスタを直接見る
// (USBスタックの初期化は不要)。
bool isUsbConnected();

// USB接続時の充電状態。
enum class ChargingStatus {
  notCharging,    // USB未接続
  charging,       // USB接続中、まだ充電完了と判定していない
  chargeComplete,  // USB接続中、直近30秒間の平均VBATが完了しきい値以上
};

// 充電状態を更新して返す。loop()から毎回(できるだけ頻繁に)呼ぶこと。
// 内部で1秒間隔のVBATサンプリングをmillis()ベースで行い、リングバッファで
// 直近30秒間の移動平均を保持する(合計値を差分更新するため、毎回全件を
// 計算し直すことはない)。USB未接続ならバッファをリセットしてnotChargingを
// 返す(次に接続したとき、以前の古いデータを引きずらないため)。
ChargingStatus updateChargingStatus();

// 起床ボタン(D9)が今この瞬間押されているか(生の状態。チャタリング処理なし)。
// 長押し判定(dfu_hold.h)用。wasWakeButtonPressed()の内部状態には影響しない。
bool isWakeButtonDown();

// チャタリング防止済み(50ms以上安定)のボタン押下状態。wasWakeButtonPressed()が
// 更新するため、loop()でその呼び出しより後に読むこと。長押し判定(dfu_hold.h)が使う。
bool isWakeButtonDebouncedDown();

// D9の内部プルアップが有効か確認し、外れていれば設定し直す(戻したらtrue)。
// D9はSPIのMISOピンと同じため、EpaperDisplay::begin()のSPI.begin()がプルアップを
// 外してしまう(実機で確認。外れると未接続のピンが浮いて、触れていなくてもLOWを拾う)。
// setup()でEpaperDisplay::begin()の後に1度、以後はloop()で毎回呼ぶ(レジスタを読むだけ)。
bool ensureWakeButtonPullup();

// UF2ブートローダーモード(XIAO-BOOT。リセットボタン2回押しと同じ)へ移行する。
// ブートローダーが起動時に見る保持レジスタ(GPREGRET)へ「UF2モードで起動」の値
// (0x57)を書き、ソフトリセットする。戻ってこない。呼ぶ前にBLE/LEDを整えておくこと。
// USBが接続されていない場合、ブートローダーは約3秒でアプリへ戻る
// (docs/DEVELOPER_GUIDE.md「外部ボタン長押しでの更新」参照)。
[[noreturn]] void enterUf2Bootloader();

// Deep Sleep(System OFF)へ移行する。D9ボタン押下(GPIOセンス)で復帰する。
// 復帰時はチップがリセットされてsetup()から再実行されるため、
// この関数は通常戻ってこない。呼ぶ前にBLE/LEDを止めておくこと。
void enterDeepSleepUntilButtonPress();

}  // namespace PowerManager
