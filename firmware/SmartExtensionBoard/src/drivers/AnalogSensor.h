/**
 * @file AnalogSensor.h
 * @brief Non-blocking, windowed sampling of an analog sensor (ACS712, divider, ...).
 *
 * Samples are taken at a fixed interval from loop() without delay(), and
 * summarised every window. The same driver serves the 12 V demo (DC mean)
 * and a mains build (AC RMS over whole 50 Hz cycles). Statistics are computed
 * on demand, so a DC-only build does not link the AC-RMS maths.
 */
#pragma once

#include <Arduino.h>

#include "../core/SignalStats.h"

namespace sxb {

enum class SenseMode : uint8_t {
  Dc = 0,  ///< value = mean of the window (minus a zero offset)
  AcRms    ///< value = RMS of the AC component (offset removed automatically)
};

class AnalogSensor {
 public:
  void begin(uint8_t pin, SenseMode mode, uint16_t windowMs, uint16_t sampleIntervalUs);

  /// Take a sample if one is due. Returns true when a window has just completed.
  bool poll(uint32_t nowUs);

  SenseMode mode() const { return mode_; }
  /// Statistics of the last completed window, in ADC counts.
  const SignalStats& window() const { return last_; }
  float meanCounts() const { return last_.mean(); }
  float acRmsCounts() const { return last_.acRms(); }

  /// False if any sample of the last window sat on a rail (disconnected, shorted or clipping).
  bool withinRails(uint16_t margin) const {
    return last_.count() > 0 && last_.lowest() >= margin && last_.highest() <= 1023 - margin;
  }

  /**
   * Blocking measurement for calibration commands.
   * @param idle called between samples (e.g. to keep the watchdog fed)
   */
  SignalStats measureBlocking(uint16_t ms, void (*idle)());

 private:
  uint8_t pin_ = 0;
  SenseMode mode_ = SenseMode::Dc;
  bool started_ = false;
  uint32_t windowUs_ = 100000UL;
  uint32_t intervalUs_ = 500UL;
  uint32_t windowStartUs_ = 0;
  uint32_t nextSampleUs_ = 0;
  SignalStats acc_;
  SignalStats last_;
};

}  // namespace sxb
