// SPDX-License-Identifier: MIT
// Copyright (c) 2026 kazetoki
// タスク管理アプリ(Flutter)からBLE経由で送られてくる400×300の1bit画像を受信し、
// 電子ペーパー(WeAct Studio 4.2インチ)へ表示するファームウェア。
//
// 対応するFlutter側の実装:
//   lib/ble/ble_protocol.dart, ble_transport_service.dart, epaper_transfer_service.dart
//   lib/models/ble_command.dart
//
// 通信プロトコルの詳細は ble_protocol.h を、GATT構成・状態機械は ble_service.cpp を、
// 電子ペーパーへの描画は epaper_display.cpp を参照。
//
// 電源管理(Deep Sleep)とLED表示については power_manager.h / led_indicator.h と、
// 本ファイルのセッション状態機械を参照。仕様:
//   起床(D9押下) -> Bluetooth待機(30秒、無ければDeep Sleepへ)
//   -> データ受信(受信のたびに待機タイマーをリセット) -> 表示更新
//   -> 結果表示(3秒) -> 成功ならそのままDeep Sleepへ
//      (エラー時はBluetooth待機に戻り、再送を受け付ける)
//
// 充電中にBluetooth待機(アドバタイズ)が始まるのは、D9ボタンで明示的に
// 起こした/操作したときだけにしている(USB接続による電源投入や物理RESET
// ボタンなど、ボタン起床以外の理由でリセットされた場合は、充電中は
// アドバタイズを始めない。setup()のPowerManager::wasResetByWakeButton()参照)。
// ボタン操作が無ければ、充電中は充電状態の表示(赤=充電中/青=充電完了)の
// ままになる。実際に受信中/結果表示中や、充電中にボタンが押された後
// (既にアドバタイズ中かどうかは問わない)は、通常時と同じBluetooth状態の
// LED(青点滅/低電池時は黄点滅)を優先する(resumedByButtonWhileCharging参照)。
//
// 充電中はチップ自体はDeep Sleep(System OFF)させない(充電LED表示を継続する
// ため)が、Bluetooth待機(アドバタイズ)はボタン操作が無ければ通常と同じ
// kInitialWaitTimeoutMsで打ち切る(=充電中だからといって無期限にBluetooth
// 待機し続けることはない)。打ち切った後は、ボタンを押すまでアドバタイズを
// 再開しない(PowerManager::wasWakeButtonPressed()、advertisingActive参照)。
// また、待機中(waitingForConnection)にUSBが抜かれた瞬間を検出したときは、
// 通常のタイムアウトを待たずに即座にDeep Sleepへ入る(wasChargingLastLoop参照。
// 抜いた直後に点滅がしばらく残るのを避けるため)。

#include "ble_service.h"
#include "dfu_hold.h"
#include "epaper_display.h"
#include "led_indicator.h"
#include "power_manager.h"
#include "welcome_screen.h"

namespace {

// Bluetooth待機のタイムアウト(起床直後、およびエラー後に再度待機する場合)。
constexpr uint32_t kInitialWaitTimeoutMs = 30000;
// 成功(緑)/エラー(赤)表示を保持する時間。
constexpr uint32_t kResultDisplayMs = 3000;
// 外部ボタン長押しによるUF2ブートローダー移行(dfu_hold.h)の状態。
DfuHold::Detector dfuDetector;
// 画像の受信・表示更新が進行中とみなす期間。最後の通信から、この時間内に
// receiving状態であれば「進行中」として長押しを数えない(表示更新の途中で
// リセットして、パネルを中途半端な状態に残さないため)。表示更新(約2秒)+電池測定
// より十分長く、通信が途絶えたまま固まった場合は、この時間を過ぎれば数え始める。
constexpr uint32_t kDfuBusyGuardMs = 8000;
// ブートローダーへ移行する直前に、紫の点灯を見せる時間。
constexpr uint32_t kDfuEnterLedMs = 400;

// IDENTIFY受信時、緑点滅を表示する時間。ユーザーが実機を見に行って確認する
// までの余裕を持たせるため、結果表示等より長めに取ってある。見逃した場合は
// アプリ側で該当端末を再タップすれば再送信できる。
constexpr uint32_t kIdentifyDisplayMs = 6000;

// このスケッチ自体の状態(BleService::Eventを受けて遷移する)。
// LED表示・Deep Sleepへ入るかどうかの判断は、すべてこの状態を見て行う。
enum class SessionState {
  waitingForConnection,  // アドバタイズ中、接続/データ待ち
  receiving,             // データ受信中(チャンク到着のたびに待機タイマーをリセット)
  showingResult,         // 成功/エラーをkResultDisplayMsの間だけ表示している
};

SessionState sessionState = SessionState::waitingForConnection;
uint32_t lastActivityMillis = 0;
uint32_t currentTimeoutMs = kInitialWaitTimeoutMs;
uint32_t resultDisplayUntilMillis = 0;
LedIndicator::State resultLedState = LedIndicator::State::success;
// showingResultの表示を終えたあと、そのままDeep Sleepへ入るか
// (=このタイミングで再度Bluetooth待機に戻らない)。転送成功時のみtrue。
bool sleepAfterResult = false;

// IDENTIFYコマンドによる緑点滅の表示期限(0=非表示)。SessionStateとは独立
// して管理し、充電LED/通常のBluetooth状態LEDより常に優先して表示する。
uint32_t identifyUntilMillis = 0;

// 現在アドバタイズ中かどうか。setup()のBleService::begin()で起動するので
// 初期値はtrue。充電中にボタン操作の無いままBluetooth待機がタイムアウトすると
// falseになり、ボタンが押されるまで再開しない(下記loop()参照)。
bool advertisingActive = true;

// 直前のloop()時点で充電中だったか(USBが抜かれた瞬間を検出するために使う)。
bool wasChargingLastLoop = false;

// 現在のBluetooth待機が、ボタン操作によって始まった/継続しているものかどうか
// (充電中にのみ意味を持つ)。setup()で、ボタン起床でのリセットならtrue、
// USB接続等ボタン起床以外の理由でのリセットならfalseに初期化する
// (PowerManager::wasResetByWakeButton())。false(=ケーブルを挿しただけ)の間は
// 充電LED(赤/青)を見せ、ボタンが押された瞬間から「今まさに使おうとしている」
// ことが分かるよう、通常と同じBluetooth状態のLED(青点滅)に切り替える
// (showChargingLedの判定で使う)。
bool resumedByButtonWhileCharging = false;

// 起動直後の診断ログ(RESETREAS/USB接続/充電判定)。ネイティブUSBの
// CDCシリアルは、リセット直後の数十〜数百msはホスト側とまだ再接続中で、
// setup()内で1度だけ出力してもシリアルモニタ側の接続タイミング次第で
// 取りこぼされてしまうことがあった(READYだけ見えて、その直前の[DEBUG]行が
// 見えない、という報告があった)。そのため文字列として保持しておき、
// loop()側で起動後しばらく(kBootDebugRepeatWindowMs)繰り返し再出力して、
// シリアルモニタをいつ開いても確実に読めるようにする。
// 注意: この文字列はsetup()時点のスナップショットで固定であり、
// その後のsessionState/advertisingActive等の変化は反映されない
// (起動直後の状態確認専用)。実行中の状態変化を追うにはkStateTicker系
// (下記)のログを見ること。
String bootDebugSummary;
constexpr uint32_t kBootDebugRepeatWindowMs = 8000;
constexpr uint32_t kBootDebugRepeatIntervalMs = 500;
uint32_t bootDebugLastPrintMillis = 0;

// 実行中の状態変化を追うための生きた診断ログ。1秒おきにsessionState・
// 充電状態・resumedByButtonWhileCharging・advertisingActiveのスナップショットを
// 出力する(bootDebugSummaryは起動時点で固定のスナップショットのため、
// これだけでは「いつ・なぜ青点滅に変わったか/戻らないか」を追えなかった)。
constexpr uint32_t kStateTickerIntervalMs = 1000;
uint32_t stateTickerLastPrintMillis = 0;

const char* sessionStateName(SessionState state) {
  switch (state) {
    case SessionState::waitingForConnection:
      return "waitingForConnection";
    case SessionState::receiving:
      return "receiving";
    case SessionState::showingResult:
      return "showingResult";
  }
  return "?";
}

const char* chargingStatusName(PowerManager::ChargingStatus status) {
  switch (status) {
    case PowerManager::ChargingStatus::notCharging:
      return "notCharging";
    case PowerManager::ChargingStatus::charging:
      return "charging";
    case PowerManager::ChargingStatus::chargeComplete:
      return "chargeComplete";
  }
  return "?";
}

// BleServiceから届いたイベントに応じてセッション状態・タイマーを更新する。
void handleEvent(BleService::Event event) {
  switch (event) {
    case BleService::Event::connectionActivity:
      lastActivityMillis = millis();
      break;
    case BleService::Event::dataActivity:
      lastActivityMillis = millis();
      sessionState = SessionState::receiving;
      break;
    case BleService::Event::transferSuccess:
      sessionState = SessionState::showingResult;
      resultLedState = LedIndicator::State::success;
      resultDisplayUntilMillis = millis() + kResultDisplayMs;
      // 表示更新が終わったらもう待たず、結果表示の直後にDeep Sleepへ入る。
      sleepAfterResult = true;
      lastActivityMillis = millis();
      break;
    case BleService::Event::transferError:
      sessionState = SessionState::showingResult;
      resultLedState = LedIndicator::State::error;
      resultDisplayUntilMillis = millis() + kResultDisplayMs;
      // エラー時は今まで通りBluetooth待機に戻り、再送を受け付ける。
      sleepAfterResult = false;
      lastActivityMillis = millis();
      break;
    case BleService::Event::identifyRequested:
      // SessionState(受信中/結果表示)には触れない。画像転送とは無関係の
      // 短い連絡で、表示中も普段のセッション進行を邪魔しないようにするため。
      identifyUntilMillis = millis() + kIdentifyDisplayMs;
      lastActivityMillis = millis();
      break;
    case BleService::Event::none:
    default:
      break;
  }
}

// 現在のセッション状態に応じてLED表示を選ぶ(バッテリー低下時の黄色は
// 「充電中でない」Bluetooth待機中のみ適用し、受信中/結果表示中や充電中は
// 通常の表示(青)を優先する)。USB接続中に、この通常表示より充電状態の表示
// (赤/青点灯)自体を優先するかどうかは、呼び出し元のloop()側で分岐する
// (showChargingLed)。
void applyNormalLed(bool isCharging) {
  switch (sessionState) {
    case SessionState::waitingForConnection:
      LedIndicator::setState((!isCharging && PowerManager::isBatteryLow()) ? LedIndicator::State::lowBattery
                                                                            : LedIndicator::State::bleWait);
      break;
    case SessionState::receiving:
      LedIndicator::setState(LedIndicator::State::receiving);
      break;
    case SessionState::showingResult:
      LedIndicator::setState(resultLedState);
      break;
  }
}

void enterDeepSleep(const char* reason) {
  Serial.print("[EVENT] enterDeepSleep() reason=");
  Serial.println(reason);
  BleService::stopAdvertising();
  LedIndicator::setState(LedIndicator::State::sleep);
  LedIndicator::update();
  PowerManager::enterDeepSleepUntilButtonPress();
  // System OFFからの復帰はリセットとして扱われるため、通常ここには戻らない。
  // (万一戻ってきた場合に気づけるよう念のため出力しておく)
  Serial.println("[EVENT] enterDeepSleepUntilButtonPress() returned (unexpected)");
}

}  // namespace

void setup() {
  Serial.begin(115200);
  // USBシリアル接続を最大3秒待つ(デバッグ出力用途のみで、画像データの送受信は
  // BLE側で行うため必須ではない)。シリアルモニタが繋がり得るのはUSBケーブルが
  // 挿さっている場合だけなので、ケーブル未接続(=ボタンで起床する通常使用時)は
  // 待たずにスキップする。Deep Sleepからの復帰はフルリブートのため、ここで
  // 毎回最大3秒待ってしまうと、ボタンを押してからLEDが点くまでのラグとして
  // そのまま体感されてしまっていた。
  if (PowerManager::isUsbConnected()) {
    const uint32_t startTime = millis();
    while (!Serial && millis() - startTime < 3000) {
      delay(10);
    }
  }

  LedIndicator::begin();
  PowerManager::begin();
  EpaperDisplay::begin();
  // D9はSPIのMISOピンと同じ。SPI.begin()がD9のプルアップを外すため、ここで戻す。
  // 戻さないと、未操作でもD9が浮いてLOWを拾い、ボタン検知や長押し判定が誤動作する。
  PowerManager::ensureWakeButtonPullup();

  // リセット理由がボタン起床かどうかを、他の処理より先に確定させておく
  // (wasResetByWakeButton()はレジスタをクリアする副作用があるため、
  // setup()内で1度だけ呼ぶ)。
  const bool bootedByWakeButton = PowerManager::wasResetByWakeButton();
  BleService::begin();  // ここで一旦アドバタイズが始まる(下記で条件次第すぐ止める)

  sessionState = SessionState::waitingForConnection;
  currentTimeoutMs = kInitialWaitTimeoutMs;
  lastActivityMillis = millis();
  advertisingActive = true;

  // USB接続(VBUS)によるリセット直後は、電源まわりが安定するまでの短い時間、
  // isUsbConnected()がまだ正しい値を返さないことがあるようだった(充電中に
  // ケーブルを挿しても、この直後の判定がnotChargingになってしまい、下の
  // 「ボタン操作が無ければアドバタイズを始めない」処理がスキップされ、
  // 通常のBluetooth待機タイムアウト(30秒)が終わるまで充電LEDに切り替わらない
  // 不具合があった)。念のため少し待ってから最初の判定を行う。
  delay(50);
  const bool usbConnectedRawAtBoot = PowerManager::isUsbConnected();
  const bool chargingAtBoot =
      PowerManager::updateChargingStatus() != PowerManager::ChargingStatus::notCharging;
  wasChargingLastLoop = chargingAtBoot;
  // 充電していない状態でボタン起床した場合にtrueにしてしまうと、後から
  // (ボタンを押さずに)USBを挿してもこのフラグが残ったままになり、充電LED
  // (赤/青)ではなくBluetooth待機表示(青点滅)が誤って出続けてしまう。
  // 「充電中に」ボタンで待機を始めた場合だけtrueにする。
  resumedByButtonWhileCharging = bootedByWakeButton && chargingAtBoot;

  if (chargingAtBoot && !bootedByWakeButton) {
    // 充電中で、かつボタン起床ではない(USB接続による電源投入や物理RESETボタン
    // など)場合は、ボタン操作が無いままBluetooth待機を始めない仕様にする
    // (BleService::begin()で一旦始まったアドバタイズを、すぐ止める)。
    BleService::stopAdvertising();
    advertisingActive = false;
  }

  // 起動直後の診断ログをまとめて保持しておき、loop()側で起動後しばらく
  // 繰り返し出力する(ネイティブUSBのCDCシリアルはリセット直後の数十〜
  // 数百msはホスト側と再接続中で、ここで1度Serial.printlnしても
  // シリアルモニタを開くタイミング次第で取りこぼされてしまうため)。
  bootDebugSummary = "[DEBUG] RESETREAS=0x" + String(PowerManager::lastResetReasonRaw(), HEX) +
                     " wasResetByWakeButton=" + String(bootedByWakeButton ? "true" : "false") +
                     " / isUsbConnected(raw)=" + String(usbConnectedRawAtBoot ? "true" : "false") +
                     " chargingAtBoot=" + String(chargingAtBoot ? "true" : "false") +
                     " / resumedByButtonWhileCharging=" +
                     String(resumedByButtonWhileCharging ? "true" : "false") +
                     " advertisingActive=" + String(advertisingActive ? "true" : "false");
  Serial.println(bootDebugSummary);
  // 起動した時点でボタンが押されていた(スリープからの復帰操作を含む)場合は、一度離される
  // まで長押しを数え始めない(dfu_hold.h参照)。
  if (PowerManager::isWakeButtonDown()) {
    dfuDetector.requireReleaseFirst();
  }
  // ファームウェアを書き込んだ後の最初の起動なら、初期画面を表示する(表示済みの記録は
  // UF2を書き込むたびに消える。通常の再起動・電源の入れ直し・スリープ復帰では何もしない)。
  // 表示した場合は、更新が終わった時点からBluetooth待機の時間(30秒)を数え直す。
  if (WelcomeScreen::showIfNeeded() != WelcomeScreen::Result::alreadyShown) {
    lastActivityMillis = millis();
  }
  Serial.println("READY (BLE advertising started)");
}

void loop() {
  // 起動直後の診断ログを、シリアルモニタをいつ開いても読めるよう
  // kBootDebugRepeatWindowMsの間だけ繰り返し再出力する。
  if (millis() < kBootDebugRepeatWindowMs &&
      millis() - bootDebugLastPrintMillis >= kBootDebugRepeatIntervalMs) {
    bootDebugLastPrintMillis = millis();
    Serial.println(bootDebugSummary);
  }

  handleEvent(BleService::pollEvent());

  // アプリ側が転送を中止した場合など、IMAGE_ENDを送らずに切断されることが
  // ある。この場合SessionStateがreceivingのまま固まってしまう(LEDの青い
  // 高速点滅が変わらず、ボタンを押しても反応しなくなる)ため、切断を検知したら
  // Bluetooth待機状態へ戻す。showingResult中の切断は既存のタイマーが
  // そのまま処理してくれるため、receivingのときだけ対応すれば十分。
  if (BleService::pollDisconnected() && sessionState == SessionState::receiving) {
    sessionState = SessionState::waitingForConnection;
    currentTimeoutMs = kInitialWaitTimeoutMs;
    lastActivityMillis = millis();
  }

  // USB接続中はBluetooth待機中に限り充電状態の表示を優先する。結果表示の
  // 終了判定(直後に眠るかどうか)にも使うため、先にここで確定させる。
  const PowerManager::ChargingStatus chargingStatus = PowerManager::updateChargingStatus();
  const bool isChargingNow = chargingStatus != PowerManager::ChargingStatus::notCharging;

  // 充電ケーブルが抜かれた瞬間を検出する。何もしていない(待機中)なら、
  // 通常のタイムアウト(最大30秒)を待たずにすぐDeep Sleepへ入る。そうしないと、
  // 抜いた後もタイムアウトが切れるまでの間、点滅(低電池なら黄、それ以外は
  // 青)が残ってしまう。受信中/結果表示中の抜線はここでは扱わない
  // (セッションを中断させないため、既存の各タイマーにまかせる)。
  if (wasChargingLastLoop && !isChargingNow && sessionState == SessionState::waitingForConnection) {
    enterDeepSleep("usb-unplugged-while-waiting");
    return;
  }
  wasChargingLastLoop = isChargingNow;

  // D9のプルアップが何かの拍子に外れていたら戻す(レジスタを読むだけ)。外れたままだと
  // ピンが浮いてボタンの誤検知につながる。通常は起きないので、起きたらログに残す。
  if (PowerManager::ensureWakeButtonPullup()) {
    Serial.println("[EVENT] wake button pull-up was lost; re-applied");
  }
  // advertisingActiveの状態に関わらず毎回呼び、チャタリング防止用の内部状態を
  // 途切れなく更新しておく(if文の条件でショートサーキットしてこの呼び出し
  // 自体をスキップしてしまうと、押されたタイミングを取りこぼすことがある)。
  const bool wakeButtonPressed = PowerManager::wasWakeButtonPressed();

  // 外部ボタンの長押し(USB接続中のみ)で、UF2ブートローダーモード(XIAO-BOOT)へ移行する。
  // ケースを開けずにファームウェアを更新するための機能。判定の詳細・誤操作防止は
  // dfu_hold.hを参照。入力はチャタリング防止済みの押下状態なので、wasWakeButtonPressed()
  // (内部状態を更新する)より後に判定する。受信/表示更新の進行中は数えない。
  const bool transferBusy =
      sessionState == SessionState::receiving && millis() - lastActivityMillis < kDfuBusyGuardMs;
  const DfuHold::Phase dfuPhase =
      dfuDetector.update(millis(), PowerManager::isWakeButtonDebouncedDown(), PowerManager::isUsbConnected(), transferBusy);
  if (dfuPhase == DfuHold::Phase::triggered) {
    Serial.println("[EVENT] long-press: entering UF2 bootloader (XIAO-BOOT)");
    BleService::stopAdvertising();
    LedIndicator::setState(LedIndicator::State::dfuEnter);
    LedIndicator::update();
    delay(kDfuEnterLedMs);
    PowerManager::enterUf2Bootloader();
  }
  if (wakeButtonPressed) {
    Serial.print("[EVENT] wakeButtonPressed sessionState=");
    Serial.print(sessionStateName(sessionState));
    Serial.print(" chargingStatus=");
    Serial.print(chargingStatusName(chargingStatus));
    Serial.print(" advertisingActive(before)=");
    Serial.println(advertisingActive ? "true" : "false");
  }
  // sessionState == waitingForConnectionの場合に限る: 受信中(receiving)や
  // 結果表示中(showingResult)にボタンが押されても無視する。ここを
  // 充電中かどうかだけで判定していたときは、転送中/結果表示中にボタンへ
  // 触れただけでsessionStateがwaitingForConnectionへ強制的に巻き戻され、
  // 進行中の転送が中断されたり結果表示(緑/赤)が一瞬で消えたりする不具合が
  // あった(実機ログで確認済み)。
  if (wakeButtonPressed && chargingStatus != PowerManager::ChargingStatus::notCharging &&
      sessionState == SessionState::waitingForConnection) {
    // 充電中の待機表示中にボタンが押された。アドバタイズが(タイムアウトで)
    // 止まっていれば再開し、既に動いていてもそのまま「ボタン操作で待機中」
    // として扱う。どちらの場合も、通常と同じBluetooth待機表示(青点滅)に
    // すぐ切り替えたいため、advertisingActiveの現在値に関わらず
    // resumedByButtonWhileChargingを立てる。
    if (!advertisingActive) {
      BleService::resumeAdvertising();
      advertisingActive = true;
    }
    resumedByButtonWhileCharging = true;
    currentTimeoutMs = kInitialWaitTimeoutMs;
    lastActivityMillis = millis();
  }

  if (sessionState == SessionState::showingResult && millis() >= resultDisplayUntilMillis) {
    if (sleepAfterResult && chargingStatus == PowerManager::ChargingStatus::notCharging) {
      enterDeepSleep("transfer-success-result-shown");
      return;
    }
    if (sleepAfterResult) {
      // 送信成功後、充電中で眠れなかった場合。本来はDeep Sleepへ入る
      // (=Bluetooth待機を終える)場面なので、ボタン操作による「待機中」表示
      // (青点滅)は終わらせ、通常通りすぐ充電LED表示に戻す。ここでリセット
      // しないと、次にタイムアウトするまでの最大30秒間、青点滅が残ってしまう。
      resumedByButtonWhileCharging = false;
    }
    // 充電中で眠れない場合、またはエラー後で再送を受け付ける場合は
    // Bluetooth待機に戻る。
    sessionState = SessionState::waitingForConnection;
    currentTimeoutMs = kInitialWaitTimeoutMs;
    lastActivityMillis = millis();
  }

  // IDENTIFY表示中は、充電LED/通常のBluetooth状態LEDより常に優先する
  // (選択画面で「この端末で合っているか」を確実に見せるための短い割り込み表示)。
  if (dfuPhase == DfuHold::Phase::prompt || dfuPhase == DfuHold::Phase::imminent) {
    // 長押し中の予告は、他のどのLED表示より優先する(離せば元の表示へ戻る)。
    LedIndicator::setState(dfuPhase == DfuHold::Phase::imminent ? LedIndicator::State::dfuImminent
                                                                 : LedIndicator::State::dfuPrompt);
    LedIndicator::update();
  } else if (millis() < identifyUntilMillis) {
    LedIndicator::setState(LedIndicator::State::identify);
    LedIndicator::update();
  } else {
    // 充電中でも、実際に受信中/結果表示中や、ボタン操作でBluetooth待機が
    // 始まった/継続している間はBluetooth状態のLEDを優先する。ボタン操作に
    // よらない充電中(resumedByButtonWhileChargingがfalse)は充電LEDのまま
    // (上記コメント参照)。
    const bool showChargingLed = chargingStatus != PowerManager::ChargingStatus::notCharging &&
                                  sessionState == SessionState::waitingForConnection &&
                                  !resumedByButtonWhileCharging;
    if (showChargingLed) {
      LedIndicator::setState(chargingStatus == PowerManager::ChargingStatus::chargeComplete
                                  ? LedIndicator::State::chargeComplete
                                  : LedIndicator::State::charging);
    } else {
      applyNormalLed(chargingStatus != PowerManager::ChargingStatus::notCharging);
    }
    LedIndicator::update();
  }

  if (millis() - stateTickerLastPrintMillis >= kStateTickerIntervalMs) {
    stateTickerLastPrintMillis = millis();
    Serial.print("[STATE] t=");
    Serial.print(millis());
    Serial.print(" sessionState=");
    Serial.print(sessionStateName(sessionState));
    Serial.print(" chargingStatus=");
    Serial.print(chargingStatusName(chargingStatus));
    Serial.print(" resumedByButtonWhileCharging=");
    Serial.print(resumedByButtonWhileCharging ? "true" : "false");
    Serial.print(" advertisingActive=");
    Serial.println(advertisingActive ? "true" : "false");
  }

  // Bluetooth待機がタイムアウトした場合の処理。USB未接続ならDeep Sleepへ、
  // USB接続中(充電中)はチップ自体は眠らせず(充電状態の表示を継続するため)、
  // アドバタイズだけを止めておく。ボタンが押されるまで再開しない
  // (advertisingActiveの初期化・再開処理は上記を参照)。
  if (sessionState == SessionState::waitingForConnection && millis() - lastActivityMillis >= currentTimeoutMs) {
    if (chargingStatus == PowerManager::ChargingStatus::notCharging) {
      enterDeepSleep("waiting-timeout-not-charging");
    } else if (advertisingActive) {
      BleService::stopAdvertising();
      advertisingActive = false;
      resumedByButtonWhileCharging = false;
    }
  }
}
