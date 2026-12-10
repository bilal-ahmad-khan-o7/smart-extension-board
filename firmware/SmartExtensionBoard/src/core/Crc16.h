/**
 * @file Crc16.h
 * @brief CRC-16/CCITT-FALSE, used to validate the settings image in EEPROM.
 */
#pragma once

#include <stddef.h>
#include <stdint.h>

namespace sxb {

inline uint16_t crc16Update(uint16_t crc, uint8_t byte) {
  crc ^= static_cast<uint16_t>(byte) << 8;
  for (uint8_t bit = 0; bit < 8; ++bit) {
    crc = (crc & 0x8000) ? static_cast<uint16_t>((crc << 1) ^ 0x1021) : static_cast<uint16_t>(crc << 1);
  }
  return crc;
}

inline uint16_t crc16(const void* data, size_t length, uint16_t crc = 0xFFFF) {
  const uint8_t* p = static_cast<const uint8_t*>(data);
  for (size_t i = 0; i < length; ++i) crc = crc16Update(crc, p[i]);
  return crc;
}

}  // namespace sxb
