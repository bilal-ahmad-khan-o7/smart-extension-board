#include "RelayBank.h"

namespace sxb {

void RelayBank::begin(const uint8_t* pins, uint8_t count, bool activeHigh) {
  pins_ = pins;
  count_ = count > 8 ? 8 : count;
  activeHigh_ = activeHigh;
  state_ = 0;
  for (uint8_t i = 0; i < count_; ++i) {
    digitalWrite(pins_[i], activeHigh_ ? LOW : HIGH);  // latch the released level first
    pinMode(pins_[i], OUTPUT);
    digitalWrite(pins_[i], activeHigh_ ? LOW : HIGH);
  }
}

void RelayBank::set(uint8_t channel, bool energised) {
  if (channel >= count_ || get(channel) == energised) return;
  write(channel, energised);
}

void RelayBank::allOff() {
  for (uint8_t i = 0; i < count_; ++i) write(i, false);
}

void RelayBank::write(uint8_t channel, bool energised) {
  const bool level = energised == activeHigh_;
  digitalWrite(pins_[channel], level ? HIGH : LOW);
  if (energised) {
    state_ |= static_cast<uint8_t>(1u << channel);
  } else {
    state_ &= static_cast<uint8_t>(~(1u << channel));
  }
}

}  // namespace sxb
