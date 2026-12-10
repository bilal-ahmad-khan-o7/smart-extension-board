/**
 * @file Platform.h
 * @brief The few things that differ between Arduino UNO R3 (AVR) and UNO R4 (Renesas RA4M1).
 */
#pragma once

#include <Arduino.h>

#if defined(__AVR__)
#include <avr/pgmspace.h>
#endif
#ifndef PROGMEM
#define PROGMEM
#endif

namespace sxb {
namespace platform {

/// Start the hardware watchdog (~2 s). A hung loop() resets the board into its safe boot.
void watchdogStart();
void watchdogKick();

/// Free RAM between heap and stack in bytes, or -1 where not measurable.
int freeMemory();

const __FlashStringHelper* boardName();

/// Read one byte / pointer from a PROGMEM table (plain reads on non-AVR targets).
inline char flashByte(const char* p) {
#if defined(__AVR__)
  return static_cast<char>(pgm_read_byte(p));
#else
  return *p;
#endif
}

inline const char* flashPtr(const char* const* p) {
#if defined(__AVR__)
  return reinterpret_cast<const char*>(pgm_read_word(p));
#else
  return *p;
#endif
}

inline void flashCopy(void* dst, const void* src, size_t n) {
#if defined(__AVR__)
  memcpy_P(dst, src, n);
#else
  memcpy(dst, src, n);
#endif
}

}  // namespace platform
}  // namespace sxb
