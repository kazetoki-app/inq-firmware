/*
 * InQ firmware - build support header (MIT, Copyright (c) 2026 kazetoki / https://kazetoki.net/)
 *
 * 目的: ARM CryptoCell CC310 (libnrf_cc310) を最終バイナリに含めない。
 *
 * 背景:
 *   Seeed nRF52 コアの Bluefruit は、`#ifdef NRF_CRYPTOCELL` の中で CC310 を初期化する
 *   (BLESecurity::begin() -> Adafruit_nRFCrypto -> libnrf_cc310)。NRF_CRYPTOCELL は
 *   nRF52840 の MDK ヘッダ(nrf52840.h)が無条件に定義するため、何もしないと
 *   InQ が BLE の認証を使わなくても CC310 がリンクされる。
 *
 * 方法:
 *   build_uf2.sh が、全ての C / C++ 翻訳単位(コア、Bluefruit、InQ のソース)の先頭で
 *   このヘッダを `-include` する。ここで nrf.h を先に読み込んでから NRF_CRYPTOCELL を
 *   未定義にするので、以降の `#ifdef NRF_CRYPTOCELL` は偽になる。
 *   Arduino コアやライブラリのソースは一切変更しない。
 *
 * 影響:
 *   - LESC(LE Secure Connections。楕円曲線の鍵交換を使うペアリング)が無効になる。
 *     InQ は BLE 認証を使わない(SECMODE_OPEN)ので、通信仕様に影響しない。
 *   - コアの wiring.c / FreeRTOS の `NVIC_ClearPendingIRQ(CRYPTOCELL_IRQn)`(CC310 を
 *     使わないので不要)も同時に除外される。
 *
 * このヘッダを使わずにビルドすると CC310 を含むバイナリになる(v1.1.0-rc2 相当)。
 * 参考: docs/DEVELOPER_GUIDE.md、THIRD_PARTY_LICENSES.md
 */
#ifndef INQ_NO_CRYPTOCELL_H
#define INQ_NO_CRYPTOCELL_H

#include <nrf.h>

#ifdef NRF_CRYPTOCELL
#undef NRF_CRYPTOCELL
#endif

#ifdef NRF_CRYPTOCELL
#error "NRF_CRYPTOCELL を未定義にできませんでした。CC310 が最終バイナリに含まれてしまいます。"
#endif

#endif /* INQ_NO_CRYPTOCELL_H */
