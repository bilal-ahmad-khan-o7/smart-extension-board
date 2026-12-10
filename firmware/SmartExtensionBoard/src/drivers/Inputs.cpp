#include "Inputs.h"

namespace sxb {

void DebouncedInput::begin(uint8_t pin, bool activeLow, uint16_t debounceMs) {
  pin_ = pin;
  activeLow_ = activeLow;
  debounceMs_ = debounceMs;
  pinMode(pin_, INPUT_PULLUP);
  delayMicroseconds(50);  // let the pull-up charge the line
  raw_ = stable_ = readActive();
  rawSinceMs_ = changedAtMs_ = millis();
}

bool DebouncedInput::readActive() const {
  const bool high = digitalRead(pin_) == HIGH;
  return activeLow_ ? !high : high;
}

bool DebouncedInput::update(uint32_t nowMs) {
  const bool r = readActive();
  if (r != raw_) {
    raw_ = r;
    rawSinceMs_ = nowMs;
  }
  if (raw_ != stable_ && nowMs - rawSinceMs_ >= debounceMs_) {
    stable_ = raw_;
    changedAtMs_ = nowMs;
    return true;
  }
  return false;
}

void Button::begin(uint8_t pin, uint16_t longPressMs) {
  input_.begin(pin, true, 30);
  longPressMs_ = longPressMs;
  longFired_ = input_.active();  // held at boot: ignore until released
}

Button::Press Button::update(uint32_t nowMs) {
  const bool changed = input_.update(nowMs);
  if (input_.active()) {
    if (!longFired_ && nowMs - input_.changedAtMs() >= longPressMs_) {
      longFired_ = true;
      return Press::Long;
    }
  } else if (changed) {
    const bool wasLong = longFired_;
    longFired_ = false;
    if (!wasLong) return Press::Short;
  }
  return Press::None;
}

}  // namespace sxb
