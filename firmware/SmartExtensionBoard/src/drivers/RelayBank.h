/**
 * @file RelayBank.h
 * @brief One relay channel per socket, with configurable drive polarity.
 */
#pragma once

#include <Arduino.h>

namespace sxb {

class RelayBank {
 public:
  /**
   * Drives every channel to "released" *before* making the pin an output,
   * so a socket never blips on at power-up or after a watchdog reset.
   */
  void begin(const uint8_t* pins, uint8_t count, bool activeHigh);

  void set(uint8_t channel, bool energised);
  bool get(uint8_t channel) const { return channel < count_ && ((state_ >> channel) & 1u); }
  void allOff();
  uint8_t count() const { return count_; }

 private:
  void write(uint8_t channel, bool energised);

  const uint8_t* pins_ = nullptr;
  uint8_t count_ = 0;
  bool activeHigh_ = true;
  uint8_t state_ = 0;  ///< bit n = channel n energised
};

}  // namespace sxb
