/**
 * @file Ds3231.h
 * @brief Optional DS3231 real-time clock (keeps ToD scheduling correct across power cuts).
 *
 * Only time-of-day is used. Without the module the clock is set over the
 * console and is lost at reset, in which case ToD deferral simply stays off.
 */
#pragma once

#include <Arduino.h>

namespace sxb {

class Ds3231 {
 public:
  static constexpr uint8_t kAddress = 0x68;

  bool begin();
  bool present() const { return present_; }

  /// False if absent, or if the oscillator stopped (battery flat / never set).
  bool readSecondsOfDay(uint32_t& secondsOfDay);
  bool writeSecondsOfDay(uint32_t secondsOfDay);

 private:
  static uint8_t toBcd(uint8_t v) { return static_cast<uint8_t>(((v / 10) << 4) | (v % 10)); }
  static uint8_t fromBcd(uint8_t v) { return static_cast<uint8_t>((v >> 4) * 10 + (v & 0x0F)); }
  bool readRegisters(uint8_t first, uint8_t* out, uint8_t count);

  bool present_ = false;
};

}  // namespace sxb
