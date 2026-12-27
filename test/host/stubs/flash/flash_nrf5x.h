// ホストテスト用スタブ: コアのフラッシュ書き込みAPI(実装はtest_welcome_screen.cpp)
#pragma once
#include <cstdint>
extern "C" {
int flash_nrf5x_write(uint32_t dst, void const* src, uint32_t len);
void flash_nrf5x_flush(void);
}
