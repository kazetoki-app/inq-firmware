// SPDX-License-Identifier: MIT
// Copyright (c) 2026 kazetoki
#include "ble_protocol.h"

namespace BleProtocol {

uint16_t readUint16LE(const uint8_t* p) {
  return static_cast<uint16_t>(p[0]) | (static_cast<uint16_t>(p[1]) << 8);
}

uint32_t readUint32LE(const uint8_t* p) {
  return static_cast<uint32_t>(p[0]) | (static_cast<uint32_t>(p[1]) << 8) |
         (static_cast<uint32_t>(p[2]) << 16) | (static_cast<uint32_t>(p[3]) << 24);
}

void writeUint16LE(uint8_t* p, uint16_t value) {
  p[0] = static_cast<uint8_t>(value & 0xFF);
  p[1] = static_cast<uint8_t>((value >> 8) & 0xFF);
}

void writeUint32LE(uint8_t* p, uint32_t value) {
  p[0] = static_cast<uint8_t>(value & 0xFF);
  p[1] = static_cast<uint8_t>((value >> 8) & 0xFF);
  p[2] = static_cast<uint8_t>((value >> 16) & 0xFF);
  p[3] = static_cast<uint8_t>((value >> 24) & 0xFF);
}

namespace {
uint32_t crcTable[256];
bool crcTableReady = false;
}  // namespace

void initCrc32Table() {
  for (uint32_t i = 0; i < 256; i++) {
    uint32_t c = i;
    for (uint8_t k = 0; k < 8; k++) {
      c = (c & 1) ? (0xEDB88320UL ^ (c >> 1)) : (c >> 1);
    }
    crcTable[i] = c;
  }
  crcTableReady = true;
}

uint32_t crc32(const uint8_t* data, size_t length) {
  if (!crcTableReady) {
    initCrc32Table();
  }
  uint32_t crc = 0xFFFFFFFFUL;
  for (size_t i = 0; i < length; i++) {
    crc = crcTable[(crc ^ data[i]) & 0xFF] ^ (crc >> 8);
  }
  return crc ^ 0xFFFFFFFFUL;
}

}  // namespace BleProtocol
