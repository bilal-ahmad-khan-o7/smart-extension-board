#include "Ds3231.h"

#include <Wire.h>

namespace sxb {

namespace {
constexpr uint8_t kRegSeconds = 0x00;
constexpr uint8_t kRegStatus = 0x0F;
constexpr uint8_t kOscillatorStopped = 0x80;
}  // namespace

bool Ds3231::begin() {
  Wire.beginTransmission(kAddress);
  present_ = Wire.endTransmission() == 0;
  return present_;
}

bool Ds3231::readRegisters(uint8_t first, uint8_t* out, uint8_t count) {
  Wire.beginTransmission(kAddress);
  Wire.write(first);
  if (Wire.endTransmission() != 0) return false;
  if (Wire.requestFrom(kAddress, count) != count) return false;
  for (uint8_t i = 0; i < count; ++i) out[i] = static_cast<uint8_t>(Wire.read());
  return true;
}

bool Ds3231::readSecondsOfDay(uint32_t& secondsOfDay) {
  if (!present_) return false;
  uint8_t status = 0;
  if (!readRegisters(kRegStatus, &status, 1) || (status & kOscillatorStopped)) return false;

  uint8_t r[3];
  if (!readRegisters(kRegSeconds, r, 3)) return false;
  const uint8_t s = fromBcd(r[0] & 0x7F);
  const uint8_t m = fromBcd(r[1] & 0x7F);
  uint8_t h;
  if (r[2] & 0x40) {  // 12-hour mode
    h = fromBcd(r[2] & 0x1F) % 12;
    if (r[2] & 0x20) h = static_cast<uint8_t>(h + 12);
  } else {
    h = fromBcd(r[2] & 0x3F);
  }
  if (s > 59 || m > 59 || h > 23) return false;
  secondsOfDay = static_cast<uint32_t>(h) * 3600UL + m * 60UL + s;
  return true;
}

bool Ds3231::writeSecondsOfDay(uint32_t secondsOfDay) {
  if (!present_) return false;
  secondsOfDay %= 86400UL;
  const uint8_t h = static_cast<uint8_t>(secondsOfDay / 3600UL);
  const uint8_t m = static_cast<uint8_t>((secondsOfDay / 60UL) % 60UL);
  const uint8_t s = static_cast<uint8_t>(secondsOfDay % 60UL);

  Wire.beginTransmission(kAddress);
  Wire.write(kRegSeconds);
  Wire.write(toBcd(s));
  Wire.write(toBcd(m));
  Wire.write(toBcd(h));  // bit 6 clear = 24-hour mode
  if (Wire.endTransmission() != 0) return false;

  uint8_t status = 0;
  if (!readRegisters(kRegStatus, &status, 1)) return false;
  Wire.beginTransmission(kAddress);
  Wire.write(kRegStatus);
  Wire.write(static_cast<uint8_t>(status & ~kOscillatorStopped));
  return Wire.endTransmission() == 0;
}

}  // namespace sxb
