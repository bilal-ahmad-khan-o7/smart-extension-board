/**
 * @file Inputs.h
 * @brief Debounced digital inputs and a short/long-press button.
 */
#pragma once

#include <Arduino.h>

namespace sxb {

class DebouncedInput {
 public:
  /// Uses the internal pull-up; "active" means pulled to GND when activeLow.
  void begin(uint8_t pin, bool activeLow = true, uint16_t debounceMs = 30);

  /// Returns true when the debounced state has just changed.
  bool update(uint32_t nowMs);

  bool active() const { return stable_; }
  uint32_t changedAtMs() const { return changedAtMs_; }

 private:
  bool readActive() const;

  uint8_t pin_ = 0;
  bool activeLow_ = true;
  uint16_t debounceMs_ = 30;
  bool stable_ = false;
  bool raw_ = false;
  uint32_t rawSinceMs_ = 0;
  uint32_t changedAtMs_ = 0;
};

class Button {
 public:
  enum class Press : uint8_t { None = 0, Short, Long };

  void begin(uint8_t pin, uint16_t longPressMs = 1500);

  /// Long press fires while still held (immediate feedback); short fires on release.
  Press update(uint32_t nowMs);

 private:
  DebouncedInput input_;
  uint16_t longPressMs_ = 1500;
  bool longFired_ = false;
};

}  // namespace sxb
