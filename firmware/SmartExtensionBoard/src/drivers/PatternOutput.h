/**
 * @file PatternOutput.h
 * @brief Non-blocking on/off patterns for a buzzer or an LED.
 *
 * A continuous pattern (e.g. warning beeps that speed up as the shed point
 * approaches) plus one-shot bursts (e.g. a long beep when a socket is shed)
 * that temporarily override it. No delay() anywhere.
 */
#pragma once

#include <Arduino.h>

namespace sxb {

class PatternOutput {
 public:
  void begin(uint8_t pin, bool activeHigh);

  /// Continuous pattern. onMs == 0: off. offMs == 0: solid on. Cheap to call every loop.
  void setPattern(uint16_t onMs, uint16_t offMs);
  /// One-shot burst of `pulses`, then the continuous pattern resumes.
  void burst(uint8_t pulses, uint16_t onMs, uint16_t offMs);
  /// Mute (buzzer) without losing the requested pattern.
  void setEnabled(bool enabled);

  void update(uint32_t nowMs);

 private:
  void drive(bool on);

  uint8_t pin_ = 0;
  bool activeHigh_ = true;
  bool enabled_ = true;
  bool level_ = false;
  bool phaseOn_ = false;
  uint32_t phaseStartMs_ = 0;
  uint16_t onMs_ = 0;
  uint16_t offMs_ = 0;
  uint8_t burstLeft_ = 0;
  uint16_t burstOnMs_ = 0;
  uint16_t burstOffMs_ = 0;
};

}  // namespace sxb
