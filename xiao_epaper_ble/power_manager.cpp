// SPDX-License-Identifier: MIT
// Copyright (c) 2026 kazetoki
#include "power_manager.h"

#include "button_debounce.h"

#include <Arduino.h>
#include <nrf.h>
#include <nrf_gpio.h>
#include <nrf_soc.h>
#include <cstddef>

namespace {

// XIAO nRF52840 Plus基板に内蔵のバッテリー電圧測定回路(追加部品不要)。
// VBAT_ENABLE/PIN_VBATはSeeedのボードパッケージ(variant.h)で定義されている。
// Seeed公式Wikiの注意事項により、VBAT_ENABLEは常にLOWのままにしておく
// (HIGHにするとPIN_VBATが耐圧3.6Vを超え、ピンを損傷する恐れがあるため。
// 充電中は特にHIGHにしてはいけない):
// https://wiki.seeedstudio.com/XIAO_BLE/#q3-what-are-the-considerations-when-using-xiao-nrf52840-sense-for-battery-charging

// 3000mV ADCレンジ・12bit分解能でのLSBあたりの電圧。
constexpr float kVbatMvPerLsb = 0.73242188f;  // 3000mV / 4096

// 分圧比の補正係数。実機のバッテリー電圧をテスターで実測し(約4.15V)、
// そのときのraw値(1827〜1858)から逆算して校正した値。nRF52840向け公式
// サンプル(Bluefruit52Lib/examples/Hardware/adc_vbat)が想定する
// 「150K+150Kの1:1分圧」(2.0倍)は、XIAO nRF52840 Plus実機には合わなかった
// (実際は概ね1:2の分圧比のようで、約3.0倍が実測値に近かった)。
constexpr float kDividerComp = 3.0f;

// 一般的なLiPo放電カーブで「残量10%相当」に近い電圧(要実機校正)。
constexpr float kLowBatteryThresholdMv = 3600.0f;

// 充電完了とみなす電圧(直近30秒平均がこれ以上でchargeComplete)。
// mvToPercent()の「100%」の基準にもこの値を使う(下記参照)。
// この機体が実際に落ち着く充電完了電圧を使うため、ここを変更すれば
// 残量%の計算も自動的に追従する(値は要実機校正、README参照)。
//
// 4120mVのままだと実機でどれだけ充電してもchargeCompleteにならなかった
// (=実際の到達電圧がこの値まで届いていなかった)ため、いったん4000mVに
// 下げてある。この値も確定ではなく仮の見積もり
// (kDividerCompの校正コメントにある実測値とkVbatMvPerLsb×kDividerCompでの
// 計算値の間に~100mVほどの差があったため、その分低めに振っただけ)。
// readVbatMilliVolts()の[DEBUG] computed_mVログ(シリアルモニタ)で、実際に
// 充電が落ち着いたときの値を確認し、必要ならさらに調整すること。
constexpr float kChargeCompleteThresholdMv = 4000.0f;

// ADC測定は多少時間がかかる(リファレンス切替+設定安定待ち)ため、
// loop()から毎回呼ばれても実際の測定はこの間隔でしか行わずキャッシュする。
constexpr uint32_t kBatteryCheckIntervalMs = 5000;

uint32_t lastCheckMillis = 0;
float cachedMilliVolts = 0;

// 一般的なLiPo放電カーブに基づく電圧->残量%の大まかな近似式。
// (Bluefruit52Lib/examples/Hardware/adc_vbatのmvToPercent()がベースだが、
// 「100%」の基準は理論上の満充電電圧(4200mV)ではなく、この機体が実際に
// 「充電完了」と判定する電圧(kChargeCompleteThresholdMv)にしている。
// 4200mVを基準にすると、充電が完了してLEDが緑になっても計算上90%前後
// にしかならず、実感と合わなかったため。正確な残量計ではなく、あくまで目安。
uint8_t mvToPercent(float mvolts) {
  if (mvolts < 3300.0f) return 0;
  if (mvolts < 3600.0f) {
    return static_cast<uint8_t>((mvolts - 3300.0f) / 30.0f);
  }
  const float upperRangeMv = kChargeCompleteThresholdMv - 3600.0f;
  const float percent = 10.0f + (mvolts - 3600.0f) * (90.0f / upperRangeMv);
  return static_cast<uint8_t>(percent > 100.0f ? 100.0f : (percent < 0.0f ? 0.0f : percent));
}

// nRF52はBLEの無線動作と同時にSAADC(ADC)を使うと、まれに測定値が
// 大きく乱れることがある(電波干渉)。1回の値をそのまま使うと、BLE広告中の
// サンプリングでこの異常値がそのまま残量%に出てしまう。奇数個(7個)を
// サンプリングして中央値を取ることで、この単発の異常値を除去する
// (7個中3個までの異常値には影響されない)。
constexpr int kVbatSampleCount = 7;

uint16_t readVbatRawMedian() {
  uint16_t samples[kVbatSampleCount];
  for (int i = 0; i < kVbatSampleCount; i++) {
    samples[i] = analogRead(PIN_VBAT);
  }
  // 要素数が少ないので単純な挿入ソートで十分。
  for (int i = 1; i < kVbatSampleCount; i++) {
    const uint16_t key = samples[i];
    int j = i - 1;
    while (j >= 0 && samples[j] > key) {
      samples[j + 1] = samples[j];
      j--;
    }
    samples[j + 1] = key;
  }
  return samples[kVbatSampleCount / 2];
}

float readVbatMilliVolts() {
  // 内部3.0Vリファレンス・12bit分解能に切り替えて測定する。
  analogReference(AR_INTERNAL_3_0);
  analogReadResolution(12);
  delay(1);  // ADCの安定待ち

  const uint16_t raw = readVbatRawMedian();

  // 他のanalogRead呼び出しに影響しないよう、既定値に戻しておく。
  analogReference(AR_DEFAULT);
  analogReadResolution(10);

  const float milliVolts = raw * kVbatMvPerLsb * kDividerComp;

  // [DEBUG] kDividerCompの校正用。テスターで実測したバッテリー電圧と
  // computed_mVを見比べて、ズレていればkDividerCompを調整すること。
  Serial.print("[DEBUG] VBAT raw=");
  Serial.print(raw);
  Serial.print(" computed_mV=");
  Serial.print(milliVolts);
  Serial.print(" percent=");
  Serial.println(mvToPercent(milliVolts));

  return milliVolts;
}

// 5秒キャッシュ付きで現在のバッテリー電圧(mV)を返す。isBatteryLow()と
// batteryPercent()の両方から呼ばれるため、キャッシュをここで共通化している。
float currentBatteryMilliVolts() {
  const uint32_t now = millis();
  if (lastCheckMillis == 0 || now - lastCheckMillis >= kBatteryCheckIntervalMs) {
    lastCheckMillis = now;
    cachedMilliVolts = readVbatMilliVolts();
  }
  return cachedMilliVolts;
}

// ---- 充電状態(USB接続中のみ使用) ----
// kChargeCompleteThresholdMvはファイル冒頭で定義済み(mvToPercent()と共有)。

constexpr uint32_t kChargingSampleIntervalMs = 1000;  // 1秒ごとにサンプリング
constexpr size_t kChargingHistorySize = 30;           // 直近30秒分

float chargingHistory[kChargingHistorySize] = {0};
size_t chargingHistoryIndex = 0;
size_t chargingHistoryCount = 0;
float chargingHistorySum = 0;
uint32_t lastChargingSampleMillis = 0;
bool wasUsbConnected = false;

// VBUS検出が瞬間的に「切断」を示しても、これ未満の時間ならノイズとみなして
// 無視する(updateChargingStatus()参照)。
constexpr uint32_t kUsbDisconnectDebounceMs = 2000;
// 「切断に見える」状態が続いている開始時刻(0=現在は接続中とみなしている)。
uint32_t usbDisconnectedSinceMillis = 0;

void resetChargingHistory() {
  chargingHistoryIndex = 0;
  chargingHistoryCount = 0;
  chargingHistorySum = 0;
}

// リングバッファに1件追加する。あふれた分は合計値から差し引くだけなので、
// 平均を求めるたびに全件を足し直す必要がない。
void pushChargingSample(float milliVolts) {
  if (chargingHistoryCount == kChargingHistorySize) {
    chargingHistorySum -= chargingHistory[chargingHistoryIndex];
  } else {
    chargingHistoryCount++;
  }
  chargingHistory[chargingHistoryIndex] = milliVolts;
  chargingHistorySum += milliVolts;
  chargingHistoryIndex = (chargingHistoryIndex + 1) % kChargingHistorySize;
}

float chargingHistoryAverage() {
  return chargingHistoryCount == 0 ? 0.0f : chargingHistorySum / static_cast<float>(chargingHistoryCount);
}

// ---- ボタン押下検知(動作中のみ。Deep Sleep復帰用のGPIOセンスとは別経路) ----
// チャタリング防止の本体はbutton_debounce.h(ホストでテスト済み)。
constexpr uint32_t kButtonDebounceMs = ButtonDebounce::kDebounceMs;
ButtonDebounce::Debouncer wakeButtonDebouncer;

// 直近に読んだRESETREASの生値(診断ログ表示用)。
uint32_t resetReasonRawCache = 0;

}  // namespace

namespace PowerManager {

void begin() {
  pinMode(kWakeButtonPin, INPUT_PULLUP);

  // バッテリー電圧読み取り経路を有効化する。前述の安全上の理由から、
  // 以後ずっとLOWのままにしておき、読み取りのたびに切り替えたりしない。
  pinMode(VBAT_ENABLE, OUTPUT);
  digitalWrite(VBAT_ENABLE, LOW);
}

bool wasResetByWakeButton() {
  const uint32_t reasonRaw = NRF_POWER->RESETREAS;
  resetReasonRawCache = reasonRaw;
  const bool wasOff = (reasonRaw & POWER_RESETREAS_OFF_Msk) != 0;
  // RESETREASは各ビットに1を書き込むとクリアされる(nRF52の仕様)。読んだ値を
  // そのまま書き戻すことで、立っていたビットだけをクリアする。次回以降の
  // リセットで古い理由を引きずらないようにするため、読んだら都度クリアする。
  NRF_POWER->RESETREAS = NRF_POWER->RESETREAS;
  return wasOff;
}

uint32_t lastResetReasonRaw() {
  return resetReasonRawCache;
}

bool isBatteryLow() {
  return currentBatteryMilliVolts() < kLowBatteryThresholdMv;
}

uint8_t batteryPercent() {
  return mvToPercent(currentBatteryMilliVolts());
}

float freshBatteryMilliVolts() {
  // readVbatMilliVolts()(既存のVBAT取得処理)をそのまま呼び、結果を
  // キャッシュにも反映しておく。直後にbatteryPercent()を呼んでも
  // 二重測定にならず、同じ値から一貫した%が得られる。
  lastCheckMillis = millis();
  cachedMilliVolts = readVbatMilliVolts();
  return cachedMilliVolts;
}

bool isUsbConnected() {
  return (NRF_POWER->USBREGSTATUS & POWER_USBREGSTATUS_VBUSDETECT_Msk) != 0;
}

ChargingStatus updateChargingStatus() {
  const bool usbConnectedRaw = isUsbConnected();
  const uint32_t now = millis();

  if (!usbConnectedRaw) {
    // VBUS検出やこの後のVBAT測定はまれに瞬間的なノイズで乱れることがある
    // (BLE無線動作との干渉等)。単純にその場で「切断された」と判定すると、
    // 充電完了判定用の30秒平均(chargingHistory)がそのたびリセットされて
    // やり直しになり、LED表示が赤(充電中)⇄黄(低電池、切断中扱いのため)/
    // 通常表示の間で不安定にちらつく原因になっていた。そのため、
    // 「切断に見える」状態がkUsbDisconnectDebounceMs以上続いて初めて、
    // 本当に切断されたとみなす。
    if (usbDisconnectedSinceMillis == 0) {
      usbDisconnectedSinceMillis = now;
    }
    if (now - usbDisconnectedSinceMillis < kUsbDisconnectDebounceMs) {
      // デバウンス期間中は、直前まで充電中だった場合に限り「充電中」の
      // 判定を継続する(そもそも一度も接続していなければ素直にnotChargingを
      // 返す)。
      if (wasUsbConnected) {
        return chargingHistoryCount < kChargingHistorySize
                   ? ChargingStatus::charging
                   : (chargingHistoryAverage() >= kChargeCompleteThresholdMv ? ChargingStatus::chargeComplete
                                                                              : ChargingStatus::charging);
      }
      return ChargingStatus::notCharging;
    }
    if (wasUsbConnected) {
      // デバウンス期間を超えて切断が続いた: 本当に抜かれたとみなし、
      // 次に挿したときに古いサンプルを引きずらないようにする。
      resetChargingHistory();
    }
    wasUsbConnected = false;
    return ChargingStatus::notCharging;
  }
  usbDisconnectedSinceMillis = 0;
  wasUsbConnected = true;

  if (lastChargingSampleMillis == 0 || now - lastChargingSampleMillis >= kChargingSampleIntervalMs) {
    lastChargingSampleMillis = now;
    // readVbatMilliVolts()(既存のVBAT取得処理)を1秒間隔でそのまま再利用する。
    pushChargingSample(readVbatMilliVolts());
  }

  // 30秒分のサンプルが揃うまでは、不十分なデータで「充電完了」と
  // 誤判定しないよう「充電中」として扱う。
  if (chargingHistoryCount < kChargingHistorySize) {
    return ChargingStatus::charging;
  }

  return chargingHistoryAverage() >= kChargeCompleteThresholdMv ? ChargingStatus::chargeComplete
                                                                 : ChargingStatus::charging;
}

bool wasWakeButtonPressed() {
  const bool rawDown = digitalRead(kWakeButtonPin) == LOW;  // アクティブLOW
  return wakeButtonDebouncer.update(millis(), rawDown);
}

bool isWakeButtonDebouncedDown() {
  return wakeButtonDebouncer.down();
}

bool isWakeButtonDown() {
  return digitalRead(kWakeButtonPin) == LOW;  // アクティブLOW
}

bool ensureWakeButtonPullup() {
  // D9はSPIのMISOピンでもあるため、SPI.begin()(nrfx_spim_init)がプルなしの入力へ
  // 設定し直してしまう。そのままだとピンが浮いて、触れていないのにLOWを拾う。
  uint32_t pin = g_ADigitalPinMap[kWakeButtonPin];
  NRF_GPIO_Type* port = nrf_gpio_pin_port_decode(&pin);
  const uint32_t pull = (port->PIN_CNF[pin] & GPIO_PIN_CNF_PULL_Msk) >> GPIO_PIN_CNF_PULL_Pos;
  if (pull == GPIO_PIN_CNF_PULL_Pullup) return false;
  pinMode(kWakeButtonPin, INPUT_PULLUP);
  return true;
}

[[noreturn]] void enterUf2Bootloader() {
  // Adafruit系UF2ブートローダー(XIAO nRF52840 Plusのもの)は、リセット後の起動時に
  // 保持レジスタGPREGRETを見て、0x57ならUF2モード(USBメモリ XIAO-BOOT + シリアル)で
  // 起動する(DFU_MAGIC_UF2_RESET)。ボードパッケージ(Arduinoコア)が用意している
  // enterUf2Dfu()が「GPREGRETへ0x57を書いてソフトリセット」を行うので、それを呼ぶ。
  // (SoftDevice動作中でも、コア自身のUSB 1200bpsタッチによる書き込み移行が同じ方法で
  // 動作している。InQ側でSoftDeviceのAPIを新たに呼ぶ必要はない。)
  Serial.flush();
  enterUf2Dfu();
  while (true) {
  }
}

void enterDeepSleepUntilButtonPress() {
  // ボタンがまだ押されたまま(D9がLOWのまま)センス設定してSystem OFFに入ると、
  // 起床条件(SENSE LOW)がその時点で既に満たされているため、入った瞬間に
  // 即座に起床(ほぼ一瞬でリセット)してしまう(nRF52の既知の挙動)。呼び出し
  // タイミングによってはボタンがまだ押されている可能性があるため、実際に
  // 離されるまで待ってから電源を切る。LEDは呼び出し元
  // (xiao_epaper_ble.inoのenterDeepSleep())で既に消灯させてあるため、
  // この待機中も見た目上は「スリープした」ように見える。
  while (digitalRead(kWakeButtonPin) == LOW) {
    delay(10);
  }
  // 離された直後のチャタリングが収まるのを少し待つ。
  delay(kButtonDebounceMs);

  // g_ADigitalPinMap[]はArduinoのピン番号(D9等)をnRF52の実ピン番号へ変換する、
  // Adafruit/Seeed nRF52コアが内部で使っているテーブル。pinMode/digitalWriteと
  // 同じ変換を使うことで、ボード差異があっても正しいピンにセンス設定できる。
  // もしこの変数が見つからずコンパイルエラーになる場合は、ボードパッケージの
  // variant.h/variant.cppを確認し、D9に対応する実ピン番号に置き換えること。
  nrf_gpio_cfg_sense_input(g_ADigitalPinMap[kWakeButtonPin], NRF_GPIO_PIN_PULLUP, NRF_GPIO_PIN_SENSE_LOW);

  // System OFF: 消費電力が最も低いスリープモード。D9(センス設定したピン)が
  // LOWになると復帰するが、復帰は「起床」ではなく「リセット」として扱われ、
  // setup()から実行し直される(loop()の続きには戻らない)。
  sd_power_system_off();

  // 通常はここに到達しない。万一戻ってきた場合に暴走しないよう待機する。
  while (true) {
    delay(1000);
  }
}

}  // namespace PowerManager
