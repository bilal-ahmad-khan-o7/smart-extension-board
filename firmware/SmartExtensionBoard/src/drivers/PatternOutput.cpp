#include "PatternOutput.h"

namespace sxb {

void PatternOutput::begin(uint8_t pin, bool activeHigh) {
  pin_ = pin;
  activeHigh_ = activeHigh;
  pinMode(pin_, OUTPUT);
  level_ = true;  // force the first drive() to write
  drive(false);
}

void PatternOutput::setPattern(uint16_t onMs, uint16_t offMs) {
  // Only the durations change; the running phase continues, so calling this
  // every loop with a slowly changing period does not restart the beep.
  onMs_ = onMs;
  offMs_ = offMs;
}

void PatternOutput::burst(uint8_t pulses, uint16_t onMs, uint16_t offMs) {
  if (pulses == 0) return;
  burstLeft_ = pulses;
  burstOnMs_ = onMs;
  burstOffMs_ = offMs;
  phaseOn_ = true;
  phaseStartMs_ = millis();
  drive(true);
}

void PatternOutput::setEnabled(bool enabled) {
  enabled_ = enabled;
  if (!enabled_) drive(false);
}

void PatternOutput::update(uint32_t nowMs) {
  const uint32_t elapsed = nowMs - phaseStartMs_;

  if (burstLeft_) {
    if (phaseOn_ && elapsed >= burstOnMs_) {
      phaseOn_ = false;
      phaseStartMs_ = nowMs;
      drive(false);
      --burstLeft_;
    } else if (!phaseOn_ && elapsed >= burstOffMs_) {
      phaseOn_ = true;
      phaseStartMs_ = nowMs;
      drive(true);
    }
    return;
  }

  if (onMs_ == 0) {
    phaseOn_ = false;
    drive(false);
    return;
  }
  if (offMs_ == 0) {
    phaseOn_ = true;
    drive(true);
    return;
  }
  if (phaseOn_ && elapsed >= onMs_) {
    phaseOn_ = false;
    phaseStartMs_ = nowMs;
    drive(false);
  } else if (!phaseOn_ && elapsed >= offMs_) {
    phaseOn_ = true;
    phaseStartMs_ = nowMs;
    drive(true);
  }
}

void PatternOutput::drive(bool on) {
  if (!enabled_) on = false;
  if (on == level_) return;
  level_ = on;
  digitalWrite(pin_, (on == activeHigh_) ? HIGH : LOW);
}

}  // namespace sxb
