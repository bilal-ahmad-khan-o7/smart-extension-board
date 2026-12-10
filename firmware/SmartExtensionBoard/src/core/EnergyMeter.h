/**
 * @file EnergyMeter.h
 * @brief Energy accounting for the whole board and (estimated) per socket.
 *
 * Energy is accumulated as integer watt-seconds plus a float remainder, so
 * thousands of tiny increments do not lose precision the way a single float
 * accumulator would on an 8-bit MCU (where double == float).
 */
#pragma once

#include <stdint.h>

#include "Types.h"

namespace sxb {

class EnergyAccumulator {
 public:
  void add(float watts, float dtS) {
    if (watts <= 0.0f || dtS <= 0.0f) return;
    fractionWs_ += watts * dtS;
    if (fractionWs_ >= 1.0f) {
      const uint32_t whole = static_cast<uint32_t>(fractionWs_);
      wattSeconds_ += whole;
      fractionWs_ -= static_cast<float>(whole);
    }
  }
  float wattHours() const { return (wattSeconds_ + fractionWs_) / 3600.0f; }
  void reset() {
    wattSeconds_ = 0;
    fractionWs_ = 0.0f;
  }

 private:
  uint32_t wattSeconds_ = 0;
  float fractionWs_ = 0.0f;
};

class EnergyMeter {
 public:
  void addTotal(float watts, float dtS) { total_.add(watts, dtS); }
  void addSocket(uint8_t i, float watts, float dtS) {
    if (i < kMaxSockets) socket_[i].add(watts, dtS);
  }
  float totalWh() const { return total_.wattHours(); }
  float socketWh(uint8_t i) const { return i < kMaxSockets ? socket_[i].wattHours() : 0.0f; }
  void reset() {
    total_.reset();
    for (uint8_t i = 0; i < kMaxSockets; ++i) socket_[i].reset();
  }

 private:
  EnergyAccumulator total_;
  EnergyAccumulator socket_[kMaxSockets];
};

}  // namespace sxb
