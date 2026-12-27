# xiao_epaper_ble

Flutterアプリ(`task_epaper`)からBLE経由で画像を受信し、電子ペーパーへ表示するXIAO nRF52840用ファームウェア。

対応するFlutter側の設計・実装:
- `../../lib/ble/ble_protocol.dart`
- `../../lib/ble/ble_transport_service.dart`
- `../../lib/ble/epaper_transfer_service.dart`
- `../../lib/models/ble_command.dart`

## セットアップ

Arduino IDEで以下を用意する。

1. ボードマネージャで **Seeed nRF52 Boards** をインストールし、`Seeed XIAO nRF52840` を選択する。
   (Adafruit nRF52コアの派生であり、`bluefruit.h`によるBLE GATTサーバーAPIが標準搭載されている。追加インストールは不要)
2. 追加のライブラリは不要(電子ペーパーはこのフォルダの `epaper_display.cpp` が直接駆動する。GxEPD2 / Adafruit GFX は使わない)。
   配布用UF2の作り方は [../docs/DEVELOPER_GUIDE.md](../docs/DEVELOPER_GUIDE.md) を参照。

## ファイル構成

| ファイル | 役割 |
|---|---|
| `xiao_epaper_ble.ino` | エントリポイント。起床〜Bluetooth待機〜受信〜表示更新〜再待機〜Deep Sleepのセッション状態機械(`SessionState`)を持つ |
| `ble_protocol.h` / `.cpp` | コマンド/応答/エラーコードの定数、CRC32、リトルエンディアン読み書き。Flutter側`ble_protocol.dart`と1対1対応する純粋な実装 |
| `ble_service.h` / `.cpp` | GATTサービス/キャラクタリスティックの構成、書き込みコールバック、画像転送の状態機械(HELLO→IMAGE_START→チャンク受信→IMAGE_END→CRC照合→表示)。`.ino`側へは`BleService::Event`(接続/データ受信/転送成功/転送エラー)を`pollEvent()`で通知する |
| `led_indicator.h` / `.cpp` | 内蔵RGB LED(アクティブLOW)の状態表示。`delay()`を使わずmillis()ベースで点滅する |
| `dfu_hold.h` | 外部ボタン長押し(USB接続中・約10秒)でUF2ブートローダーへ移行する判定ロジック(純粋な状態機械。ホストテスト有り)。実際の移行は `power_manager.cpp` の `enterUf2Bootloader()` |
| `power_manager.h` / `.cpp` | D9起床ボタンの設定、Deep Sleep(System OFF)への移行、バッテリー電圧測定、USB接続/充電状態の検出 |
| `epaper_display.h` / `.cpp` | 電子ペーパー(SSD1683、400×300)の最小ドライバ(初期化・RAM書き込み・全画面更新・ディープスリープのみ)。MIT。仕様と根拠は [../docs/EPAPER_DRIVER.md](../docs/EPAPER_DRIVER.md) |

## 電源管理・LED表示の仕様

起床(D9押下)→ Bluetooth待機(30秒)→ データ受信(受信のたびに待機タイマーをリセット)
→ 表示更新 → 結果表示(3秒)→ 成功ならそのままDeep Sleepへ(エラー時はBluetooth待機に
戻り再送を受け付ける)、という1本の「待機タイマー」で構成している
(`xiao_epaper_ble.ino`の`SessionState`)。転送成功後に「新規受信が無ければ」という
猶予は設けておらず、結果表示が終わった時点で即座にDeep Sleepへ入る(v1では15秒の
猶予があったが、体感の待ち時間を減らすため廃止した)。
LEDは状態に応じて`led_indicator.h`の`State`を切り替えるだけで、点滅パターン自体は
`led_indicator.cpp`の`update()`が管理する。

`setup()`が実行されると、USB未接続時、またはボタン起床時(`PowerManager::wasResetByWakeButton()`)
は常にBluetooth待機から始まる。USB接続中(充電中)かつボタン起床以外の理由での
リセット(USB接続による電源投入・物理RESETボタン等)のときだけは例外で、
Bluetooth待機を始めずに充電状態の表示のままにする(ボタン操作が必要、後述)。
Deep Sleepに入るのは、待機タイマーがタイムアウトしたとき(充電中でない場合の
初回30秒)、または転送成功直後(結果表示3秒のあと、充電中でない場合)のみ。

**LEDの実機動作LED_STATE_ONについて**: 使用したボードパッケージ(Seeeduino nRF52
1.1.13)の`variant.h`には`LED_RED`/`LED_GREEN`/`LED_BLUE`(値: 11/13/12)に加えて
`LED_STATE_ON = 1`という定義もあり、これは額面通りに読むとHIGH=点灯を示唆する。
しかし本仕様の「アクティブLOW(LOW=点灯)」を優先してそのまま実装しているため、
実機でLEDの点灯/消灯が逆に見える場合はこの食い違いが原因の可能性が高い。

**実機確認前に必ず見てほしい点**(私はArduino IDEでの書き込み・実機確認を行っていない):

- **`power_manager.cpp`の`g_ADigitalPinMap[]`と`sd_power_system_off()`**: Deep Sleepからの
  復帰ピン設定に、Adafruit/Seeed nRF52コアが内部で使っているピン変換テーブル
  `g_ADigitalPinMap[]`を使っている。もしこのシンボルが見つからずコンパイルエラーに
  なる場合は、ボードパッケージの`variant.h`/`variant.cpp`を見て、D9に対応する
  実ピン番号(nRF52のPxx.yy形式)に直接置き換える必要がある。
- **ボタンの配線**: D9をGNDに接続し、内部プルアップ+アクティブLOW(押すとLOW)で
  検出する前提で書いている。プルダウン配線の場合は`power_manager.cpp`の
  `NRF_GPIO_PIN_PULLUP`/`NRF_GPIO_PIN_SENSE_LOW`を反転させる必要がある。
- **Deep Sleepからの復帰はリセット**: System OFFからの復帰はチップのリセットとして
  扱われ、`loop()`の続きではなく`setup()`から再実行される。これは意図した動作。

- **不具合修正: ボタン起床からLEDが点くまでのラグ**: `setup()`冒頭の
  「USBシリアル接続を最大3秒待つ」処理を、USB未接続時にも無条件で実行して
  いたため、Deep Sleep(System OFF)からボタンで起床するたび(=毎回フルリブート)
  に、シリアルモニタが繋がりようがない(ケーブル自体が挿さっていない)状況でも
  律儀に最大3秒待ってしまい、それがそのまま「ボタンを押してからLEDが点くまでの
  ラグ」として体感されていた。`PowerManager::isUsbConnected()`でUSB接続時のみ
  待つように修正した([xiao_epaper_ble.ino:209-220](xiao_epaper_ble.ino))。

- **長押しによる強制Deep Sleepは試したが撤回した**: 通常のボタン操作(短押し)
  では復帰できなくなった場合の最終手段として、3秒以上の長押しで強制的に
  Deep Sleepへ戻す機能を一時実装したが、実機で「長押ししていないのに止まる」
  という新たな不具合が出たため、いったん撤回した。ボタン配線側のノイズ/
  接触不良(このREADME内の他の箇所でも触れている)の影響を受けやすく、
  対策が難しいと判断したため。関連コード(`PowerManager::wasWakeButtonLongPressed()`
  等)は削除済み。

- **Deep Sleepへ入る直前、ボタンが離されるまで待つ**: ボタンがまだ押されたまま
  (D9がLOWのまま)`nrf_gpio_cfg_sense_input()`でセンス設定して
  `sd_power_system_off()`を呼ぶと、起床条件(SENSE LOW)がその時点で既に
  満たされているため、System OFFに入った瞬間に即座に起床(ほぼ一瞬で
  リセット)してしまうというnRF52の既知の挙動がある。上記の長押し機能を
  検証した際にこれを踏んだとみられる(LEDは電源を切る前に消灯させるため
  見た目上は「スリープした」ように見えるが、実際は一瞬でリブートしていた
  可能性がある)。`PowerManager::enterDeepSleepUntilButtonPress()`の冒頭で、
  実際にボタンが離される(D9がHIGHになる)まで待ってからセンス設定・
  電源断を行うようにしてある。長押し機能自体は撤回したが、このガード自体は
  一般に無害(通常の呼び出し元ではボタンは既に離されているため実質待たない)
  かつ他の呼び出し経路でも同じ問題を予防できるため残してある。

## 外部ボタン長押しでのファームウェア更新モード(v1.1.0で追加)

USBが接続されているときに、外部ボタン(D9)を**約10秒連続で押す**と、UF2ブートローダー(`XIAO-BOOT`)へ移行する(ケースを開けずに更新するため)。

- 最初の約3秒は何も変わらない。3秒以降は **紫(赤+青)がゆっくり点滅**、8秒以降は**速い点滅**、10秒で**紫を一瞬点灯**してブートローダーへ移行する。途中で離す(チャタリング防止の確定で50 ms以上)と中止で、最初から数え直し。起動した時点で押されていた場合(スリープからの復帰操作を含む)は、一度離すまで数え始めない。
- 電池駆動(USBなし)、および画像受信・表示更新の進行中は、反応しない。
- 入力は、従来のボタン検知と同じチャタリング防止済みの押下状態(`button_debounce.h`)。D9はSPIのMISOピンでもあり、`SPI.begin()`がD9の内部プルアップを外すため、`setup()`で戻し、`loop()`でも毎回確認している(`PowerManager::ensureWakeButtonPullup()`。開発中の試作版で誤移行の原因だった)。
- LED表示は、長押しの予告中は他のどの表示よりも優先する。
- 実装は `dfu_hold.h`(判定)、`power_manager.cpp`(`enterUf2Bootloader()`)、`.ino`(`loop()`)。詳しくは [../docs/DEVELOPER_GUIDE.md](../docs/DEVELOPER_GUIDE.md) の5.1。

## バッテリー残量低下の検知

XIAO nRF52840 Plus基板に内蔵のバッテリー電圧測定回路(`VBAT_ENABLE`=P0.14,
`PIN_VBAT`=P0.31、追加部品不要)を使って、`PowerManager::isBatteryLow()`が
概ね「残量10%相当」以下でtrueを返すよう実装している。厳密な残量%ではなく
低電圧警告(Bluetooth待機中のLEDを黄色ゆっくり点滅にする)が目的のため、
多少の誤差は許容している。

- **`VBAT_ENABLE`は常にLOWのまま**にしている。Seeed公式Wikiの注意事項により、
  HIGHにすると`PIN_VBAT`が耐圧3.6Vを超えピンを損傷する恐れがあるため
  (充電中は特に注意): https://wiki.seeedstudio.com/XIAO_BLE/#q3-what-are-the-considerations-when-using-xiao-nrf52840-sense-for-battery-charging
- **分圧比の補正係数(`kDividerComp`)は実機校正済み**。nRF52840向け公式
  サンプル(`Bluefruit52Lib/examples/Hardware/adc_vbat`)が想定する
  「150K+150Kの1:1分圧」(2.0倍)はXIAO nRF52840 Plus実機には合わなかった。
  テスターでバッテリー電圧を実測(約4.15V)し、そのときのraw値(1827〜1858)
  から逆算した結果、実際の分圧比は概ね1:2で、補正係数は`3.0`が近い値
  だった。バッテリーやロットによって多少前後する可能性はあるため、
  判定がおかしい場合は同じ手順(`power_manager.cpp`の`readVbatMilliVolts()`
  内の`[DEBUG]`出力とテスター実測値を見比べる)で再校正する。
- テスターで電圧を測る際、JSTコネクタのピンに直接プローブを当てると
  接触不良で電圧が激しく揺れて読み取りにくい(触れるたびに大きく変化する
  場合は実際の電圧変動ではなく接触不良を疑うこと)。
- `kLowBatteryThresholdMv`(3600mV、一般的なLiPo放電カーブで10%相当に
  近い値)は分圧比の校正とは独立した値なので、変更不要。
- ADC測定は`isBatteryLow()`内で5秒間隔にキャッシュしており、`loop()`から
  毎回呼んでも実際の測定は5秒に1回しか走らない(`analogReference`切り替えを
  伴う測定を毎ループ行うと無駄が大きいため)。
- **残量%の「100%」は理論上の満充電電圧(4200mV)ではなく`kChargeCompleteThresholdMv`
  (充電完了しきい値、下記参照)を基準にしている**。理論値の4200mVを基準にすると、
  この機体では充電が完了してLEDが緑になっても計算上90%前後にしかならず、
  実感と合わなかったため。`kChargeCompleteThresholdMv`を校正すれば、
  残量%の計算(`mvToPercent()`)も自動的に追従する。
- **BLE無線動作中、単発のADC異常値で残量%が大きく乱れることがあった**
  (例: 100%表示のすぐ後に27%や44%になる)。nRF52系チップはBLEの無線動作と
  SAADC(ADC)を同時に使うと、まれに測定値が大きく乱れる特性があるため。
  `readVbatMilliVolts()`内で7回連続サンプリングし中央値を取ることで解決した
  (`readVbatRawMedian()`。中央値なら7個中3個までの異常値には影響されない)。
  `isBatteryLow`/`batteryPercent`/充電判定/転送完了時の返信はすべてこの
  関数を経由するため、この修正で一括して対処できている。

## USB充電中のLED表示

USB接続中は、原則として充電状態の表示を優先する。充電中は赤点灯、充電完了は
青点灯(どちらも持続表示で、3秒で自動的に消える転送成功/エラー表示とは別物)。
緑は転送成功(success)の表示に使っているため、充電完了と見分けられるよう
青にしている(bleWait/receivingの「青点滅」とは点灯/点滅のパターンで区別
できる)。USB接続中はチップ自体はDeep Sleep(System OFF)には入らない
(充電LED表示を継続するため)。

- **受信中/結果表示中/充電中にボタンが押された後のBluetooth待機中は充電LEDより
  優先される**: 実際にデータを受信し始めた瞬間(`SessionState::receiving`)、
  転送結果(成功/エラー)を表示している瞬間、そして充電中にボタンが押された
  後は(既にアドバタイズ中かどうかは問わない)、充電LEDより優先して
  Bluetooth状態のLED(青点滅)に切り替える(`xiao_epaper_ble.ino`の
  `showChargingLed`、`!resumedByButtonWhileCharging`が条件に含まれる)。
  低電池時の黄点滅(`applyNormalLed()`)は、充電中でないときにしか出さない
  (`isCharging`引数で判定)。充電中にボタン操作でBluetooth待機になった
  ときは、瞬間的にバッテリー電圧が低く見えても黄点滅にはならず、常に
  通常の青点滅になる(充電中に「残量が少ない」警告を出しても意味が無いため)。

- **充電中、Bluetooth待機(アドバタイズ)が始まるのはボタン操作をしたときだけ**:
  以前は充電中は電源投入のたびに(ボタン操作の有無に関わらず)常時
  アドバタイズし続けていたが、それでは「充電中もボタン操作が無い限り
  Bluetooth待機にならない」という仕様にならないため変更した。setup()で
  `PowerManager::wasResetByWakeButton()`(nRF52の`RESETREAS`レジスタの`OFF`
  ビットを見る)を使い、直近のリセットがDeep SleepからのD9ボタン起床だったか
  どうかを判定する。USB接続による電源投入や物理RESETボタンなど、ボタン起床
  以外の理由でリセットされ、かつそのとき充電中だった場合は、
  `BleService::begin()`で一旦始まったアドバタイズをその場で
  `BleService::stopAdvertising()`により止め、`advertisingActive = false`に
  する。この間、LED表示は充電LED(赤/青)のまま。ボタン(D9)が押されると
  (`PowerManager::wasWakeButtonPressed()`で、Deep Sleep復帰用のGPIOセンスとは
  別に、動作中のボタン押下をチャタリング防止付きでポーリングしている)、
  アドバタイズが止まっていれば`BleService::resumeAdvertising()`で再開し、
  `resumedByButtonWhileCharging`をtrueにする。これはアドバタイズが既に
  動いている場合(ボタン起床でのリセット直後など)も同様で、いずれもすぐに
  通常のBluetooth待機表示(青点滅)へ切り替わる(＝「今まさに使おうとしている」
  ことが充電LEDより優先して分かるように)。
  - 実機確認済み: USBを挿しただけ(ボタン未操作)ではBluetooth待機にならず
    充電LEDのまま、D9を押すとBluetooth待機(青点滅)になる。このボードの
    DFUブートローダー(Adafruit nRF52 Bootloader)は`RESETREAS`を書き換えて
    いない(少なくともこの判定に支障が出るような形では)ことが確認できた。
  - **不具合修正**: `resumedByButtonWhileCharging`をsetup()で
    `bootedByWakeButton`だけを見て初期化していたため、「充電していない
    状態でボタン起床し、そのままの起動セッション中に(ボタンを押さず)
    後からUSBを挿す」という手順を踏むと、このフラグがtrueのまま残り、
    USB接続後も充電LED(赤/青)ではなくBluetooth待機表示(青点滅)が
    出続けてしまう不具合があった。`bootedByWakeButton && chargingAtBoot`
    (起床時点で実際に充電中だったかどうかも見る)に修正した。

- **送信成功後は、充電中でもBluetooth待機表示をすぐ終える**: 転送成功
  (`SessionState::showingResult`、緑点灯)の表示を終えたあと、充電中で
  Deep Sleepへ入れない場合は`waitingForConnection`に戻るが、この戻り先で
  `resumedByButtonWhileCharging`をfalseにリセットしている。これが無いと、
  ボタン操作で始めたBluetooth待機が送信成功後も残ってしまい、次に
  タイムアウトするまでの最大30秒間、本来なら充電LEDに戻るはずの場面で
  青点滅が続いてしまっていた(エラー後の再送待ちの場合はリセットしない=
  青点滅を継続する。まだ再送しようとしている途中のため)。

- **不具合修正: 充電中の受信中/結果表示中にボタンを押すとセッションが
  壊れていた**: 「充電中にボタンが押されたらBluetooth待機表示に切り替える」
  処理が、`sessionState`を見ずに充電中かどうかだけで判定していたため、
  実際にデータ受信中(`receiving`)や結果表示中(`showingResult`)にボタンへ
  触れただけでも`sessionState`が`waitingForConnection`へ強制的に巻き戻され、
  進行中の転送が中断されたり、送信完了/エラー表示(緑/赤)が一瞬で消えて
  待機表示に戻ったりしていた。実機の`[EVENT]`/`[STATE]`ログで、受信中の
  ボタン押下できっちり`sessionState`が巻き戻る様子を確認して特定した。
  `sessionState == SessionState::waitingForConnection`の場合に限定するよう
  修正した([xiao_epaper_ble.ino:315-338](xiao_epaper_ble.ino)付近)。
  これまで報告されていた「送信中に何かのはずみで失敗する」
  「送信完了直後の表示がおかしい」といった不安定さの一因だった可能性が高い。

- **充電ケーブルを抜いた瞬間、待機中ならすぐDeep Sleepへ**: 待機中
  (`waitingForConnection`)にUSBが抜かれたことを検出すると(`wasChargingLastLoop`)、
  通常のタイムアウト(最大30秒)を待たずに即座にDeep Sleepへ入り、LEDも消える。
  これが無いと、抜いた後もタイムアウトが切れるまでの間、点滅(低電池なら黄、
  それ以外は青)が残ってしまう。受信中/結果表示中の抜線はこの即時スリープの
  対象外(進行中のセッションを中断させないよう、既存の各タイマーにまかせる)。

- **不具合修正: `resumeAdvertising()`がアドバタイズパケットを壊していた**:
  充電中にタイムアウトで`stopAdvertising()`した後、ボタンを押して
  `resumeAdvertising()`を呼ぶと、以前はboot時と同じ`startAdvertising()`を
  呼んでいた。この関数は`Bluefruit.Advertising.addFlags()`/`addTxPower()`/
  `addService()`/`ScanResponse.addName()`など「追記型」(呼ぶたびにパケットへ
  フィールドを足していく、冪等ではない)のAPIを含んでおり、2回目以降の呼び出しで
  レガシーアドバタイズパケットの31byte上限を超えて内容が壊れ、以後
  アドバタイズが実質的に機能しなくなっていた(「ボタンを押しても青点滅にならず
  Bluetoothも受け付けない」不具合の原因)。パケット組み立て(`configureAdvertising()`、
  `begin()`から1度だけ呼ぶ)と、実際にアドバタイズを開始する軽量な処理
  (`startAdvertising()`、`begin()`/`resumeAdvertising()`の両方から呼べる、
  組み立て済みのパケットで`Bluefruit.Advertising.start(0)`するだけ)に分離して
  修正した。

- **不具合修正(仮説、実機未確認): USB接続直後、一定時間Bluetooth待機表示が
  残ってしまう**: 「ケーブルを刺すと一定時間青(低電池なら黄)点滅していて、
  ボタンを押していないのにBluetooth待機状態になっている」という報告があった。
  USB接続(VBUS)による電源投入・リセット直後は、電源まわりが安定するまでの
  ごく短い間、`isUsbConnected()`(`NRF_POWER->USBREGSTATUS`のVBUSDETECTビット)が
  まだ正しい値を返さないことがあるのではないかと推測している。これが原因だと、
  setup()内の最初の充電判定が誤って`notCharging`になり、「ボタン操作が無ければ
  アドバタイズを始めない」処理がスキップされてしまい、通常のBluetooth待機
  タイムアウト(最大30秒)が切れるまで充電LEDに切り替わらない。対策として、
  setup()で最初の`updateChargingStatus()`を呼ぶ直前に`delay(50)`を追加した。
  **この修正はまだ実機で効果を確認できていない仮説段階の対応**であり、改善が
  見られない場合は他の原因(例えばVBAT測定側の初回サンプル不安定さなど)を
  疑う必要がある。

- **起動直後の診断ログ(`[DEBUG] RESETREAS=...`)は`loop()`側で数秒間
  繰り返し出力される**: ネイティブUSBのCDCシリアルは、リセット直後の
  数十〜数百msはホストと再接続中で、`setup()`内で1度だけ出力すると
  シリアルモニタを開くタイミング次第で取りこぼしてしまう(実際に
  「`READY`は見えるのに直前の`[DEBUG]`行が見えない」という報告があった)。
  `setup()`で組み立てた文字列を`bootDebugSummary`に保持しておき、
  起動から`kBootDebugRepeatWindowMs`(8秒)の間`kBootDebugRepeatIntervalMs`
  (500ms)おきに`loop()`から再出力することで、シリアルモニタをいつ開いても
  読めるようにしている。

- **USB接続の検出**: nRF52840の`NRF_POWER->USBREGSTATUS`レジスタの
  `VBUSDETECT`ビットを直接見ている(`PowerManager::isUsbConnected()`)。
  USBスタック(TinyUSB等)を起動する必要がなく、軽量に判定できる。
- **切断判定に2秒のデバウンスを設けている**: VBUS検出やこの後のVBAT測定は
  まれに瞬間的なノイズで乱れることがある(BLE無線動作との干渉等)。
  `updateChargingStatus()`が`isUsbConnected()`のfalseをその場でそのまま
  「切断」と判定すると、充電完了判定用の30秒平均(`chargingHistory`)が
  そのたびリセットされてやり直しになり、送信中/送信後にLED表示が
  赤(充電中)⇄黄(低電池、切断中扱いのため)/通常表示の間で不安定にちらつく
  原因になっていた。`kUsbDisconnectDebounceMs`(2000ms)未満の「切断に見える」
  状態は無視し、それ以上続いて初めて本当に抜かれたとみなす
  (`usbDisconnectedSinceMillis`)。
- **充電完了の判定**: VBATは瞬間的に変動するため、1回の測定値では判定せず、
  USB接続中は1秒間隔で`readVbatMilliVolts()`(バッテリー残量検知と同じ
  既存処理)をサンプリングし、直近30秒分の移動平均が`kChargeCompleteThresholdMv`
  (4000mV)以上になったら「充電完了」とする。実装はリングバッファ+合計値の
  差分更新(`power_manager.cpp`の`pushChargingSample()`)で、平均を求めるたびに
  全件を計算し直すことはない。30秒分のサンプルが揃うまでは「充電中」として
  扱う(データ不足での誤判定を避けるため)。
- **4000mVというしきい値も未校正の仮の目安値**。元は4120mVだったが、実機で
  どれだけ充電してもchargeCompleteにならなかったため引き下げた。バッテリー
  残量検知の`kDividerComp`(校正済み)は使うが、「どの電圧を満充電とみなすか」
  は別途実機で確認するのが望ましい(USB給電時の電圧降下や充電回路の特性に
  よって、実際に安定する電圧が変わる可能性がある)。シリアルモニタの
  `[DEBUG] computed_mV`ログで実際の到達電圧を確認し、必要なら調整すること。

## 複数台の識別(広告名 + IDENTIFY)

同じファームウェアを書き込んだ端末が複数台近くにあっても、アプリ側で
「送信先」を正しく選べるようにするための仕組み。

- **広告名にチップ固有のIDを付与**: `Bluefruit.setName()`に渡す名前は
  固定の`"InQ"`ではなく、`"InQ-XXXX"`(XXXXはチップ固有の
  `NRF_FICR->DEVICEID[0]`下位16bitを16進数化したもの)にしている
  (`ble_service.cpp`の`uniqueDeviceName()`)。工場出荷時に書き込まれる値
  なので、同じ機体であれば毎回同じ名前になる。
- **IDENTIFYコマンド(0x32)**: アプリの端末選択画面で候補をタップすると、
  その端末にだけ接続してこのコマンドを送る。受信すると`kIdentifyAck`(0x92、
  ペイロードなし)を返しつつ、LEDを緑で約6秒間(0.4秒周期)点滅させる
  (`LedIndicator::State::identify`)。ユーザーは実機の点滅を目視確認してから
  「この端末に決定」を選ぶことで、名前やBLEアドレスだけでは区別しづらい
  複数台の中から確実に狙った1台を選べる。
- IDENTIFY表示はSessionState(受信中/結果表示/待機)を一切変更しない独立した
  タイマー(`identifyUntilMillis`)で管理しており、充電LEDやBluetooth状態LED
  より常に優先して表示される。画像転送のセッション進行を妨げることはない。
- 対応するFlutter側の実装: `lib/ble/epaper_identify_service.dart`
  (識別用の短命な接続)、`lib/screens/epaper_device_picker_screen.dart`
  (選択画面)、`lib/ble/epaper_device_preference.dart`(選んだ端末の永続化)。

## アプリへのバッテリー情報返信

タスク画像の転送が成功した瞬間、XIAO側は`freshBatteryMilliVolts()`
(バッテリー低下検知と同じ`readVbatMilliVolts()`を再利用しつつキャッシュを
使わずその場で測定)でバッテリー電圧を測り、`TRANSFER_COMPLETE`(0x91)応答に
乗せてFlutterアプリへ返す。

- **ペイロード形式**: `responseId(1) + batteryMilliVolts(u16 LE) + batteryPercent(1)` = 4byte
  (`ble_protocol.h`のコメント、`ble_service.cpp`の`handleImageEnd()`参照)
- 電子ペーパー自体にはバッテリー残量を表示しない(時間経過で実際の残量と
  表示がズレるため)。代わりにFlutter側の送信完了ダイアログにのみ
  「推定バッテリー残量◯%」として表示する(`lib/screens/epaper_preview_screen.dart`)
- Flutter側は`data.length >= 4`を確認してから追加フィールドを読んでおり、
  ペイロードなし(1byteのみ)の旧ファームウェアと通信しても後方互換で動作する

## データチャンクの書き込み方式(Write With Response)

画像データを送るデータキャラクタリスティック(`dataChar`)は、当初
`CHR_PROPS_WRITE_WO_RESP`(応答なし書き込み)のみを受け付けていたが、
実機テストでiOS版アプリから送信すると`CRC照合に失敗しました
(missingChunk)`という転送失敗が頻発する不具合が見つかった。

**原因**: 応答なし書き込みは、送信側(central)がOS側の送信バッファが
空くのを待たずに次々書き込むと、エラーにもならずデータが黙って欠落する
ことがある仕様。Flutterアプリ側(`writeDataChunk`)はチャンクを詰めて
連続送信していたため、特にiOSでこの欠落が起きやすかった
(Android側では表面化しなかった)。

**対応**: `dataChar.setProperties(CHR_PROPS_WRITE | CHR_PROPS_WRITE_WO_RESP)`
に変更し、応答ありの書き込み(`CHR_PROPS_WRITE`)も受け付けるようにした。
Flutter側の`writeDataChunk`も`writeCharacteristicWithResponse`に変更済み
(`ble_transport_service.dart`)。応答ありの書き込みなら、central側は実際に
このキャラクタリスティックへの書き込みがATTレベルで確認できてから次の
チャンクを送るため、取りこぼしを防げる。`onDataWrite()`コールバック自体は
書き込み方式に関わらず同じように呼ばれるため、ファームウェア側はこの
プロパティ変更以外の修正は不要だった。

## 動作確認済み

実機(Seeed XIAO nRF52840 + WeAct Studio 4.2インチ)でのBLE接続〜画像表示まで動作確認済み。開発中に踏んだハマりどころを記録しておく。

- **GATT UUIDのバイト順**: `ble_service.cpp`の`uint8_t[16]`配列は、UUID文字列をそのまま並べたものではなく、**バイト列を丸ごと反転させたワイヤーフォーマット順**で書く必要がある(Nordic UART Serviceの公式サンプルと同じ慣習)。素直に文字列順で書くと、実際に公開されるUUIDが一致せずFlutter側のスキャンで見つからなくなる。`lib/ble/ble_transport_service.dart`の`EpaperBleUuids`とは文字列としては一致させつつ、C++側だけ反転させる。
- **広告パケットのサイズ超過**: レガシー広告パケットは31byte上限。128bit UUID(18byte)+Flags(3)+TxPower(3)で24byte使うため、デバイス名は`Bluefruit.Advertising.addName()`ではなく`Bluefruit.ScanResponse.addName()`(別枠の31byte)に入れる。同じパケットに詰め込むとUUIDが正しく載らずスキャンで見つからなくなる。
- **AndroidのGATTキャッシュ**: ファームウェアのGATT構成(UUID等)を変更しながら開発していると、スマホ側が古い構成をキャッシュしたままになり「キャラクタリスティックが見つからない」というエラーになることがある。特に何らかの理由でデバイスが「ペア設定済み(BONDED)」になっていると顕著。Android側で対象デバイスの「ペア設定を解除」すると直る。
- **StreamQueueの遅延購読**: これはFlutter側の話だが、`package:async`の`StreamQueue`は単一購読ストリームに対しては`.next`を呼ぶまで実際には購読(CCCD書き込み)を開始しない。`asBroadcastStream()`で明示的にbroadcast化していないと、コマンド送信より後に購読が始まってしまい、`notifyEnabled()`がfalseのまま応答が届かない(`lib/ble/epaper_transfer_service.dart`参照)。
- **IMAGE_END後のタイムアウトが短すぎた**: これもFlutter側の話だが、`EpaperTransferService`はIMAGE_END送信後の`TRANSFER_COMPLETE`待ちに、他の制御コマンドと同じ5秒タイムアウトを使っていた。XIAO側は`EpaperDisplay::show()`(電子ペーパーの物理的な全画面更新、数秒かかる)が終わってから応答するため、更新が5秒を超えると更新完了前にFlutter側がタイムアウトして「失敗」と誤判定し、画像を丸ごと再送してしまう。実際には最初の更新は成功しているため、電子ペーパーが二重に更新される不具合になっていた。表示完了待ちだけ別の長いタイムアウト(`_displayUpdateTimeout`, 20秒)に分けて解決した。
- **白黒の反転**: `epaper_display.cpp`の`drawBitmap`呼び出しと、Flutter側`EpaperImageConverter`のビット詰め方(`blackBitIsSet`)の組み合わせは、実機確認の結果`blackBitIsSet = true`(ビット1=黒)が正しい組み合わせだった。

## デバッグ出力について

`ble_service.cpp`の`onControlWrite`・`sendControlNotify`には`[DEBUG]`付きのシリアル出力が残っている(通知購読の問題を切り分けるために追加したもの)。動作確認が済んでいるので、次にファームウェアを書き込む機会に削除してよい。

## 未実装(将来拡張)

`ble_protocol.h`にはコマンド体系のみ用意してあり、実処理は未実装。

- バッテリー残量取得 (`GET_BATTERY` / `BATTERY`)
- ファームウェア更新 (`FW_UPDATE_START` / `FW_UPDATE_END`)

`ble_service.cpp`の`onControlWrite`にcaseを追加する形で拡張できる。
