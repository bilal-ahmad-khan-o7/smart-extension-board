#include "LcdI2c.h"

#include <Wire.h>

namespace sxb {

namespace {
// PCF8574 bit assignment used by the common blue/green "I2C LCD" backpacks.
constexpr uint8_t kRs = 0x01;
constexpr uint8_t kEn = 0x04;
constexpr uint8_t kBacklight = 0x08;
}  // namespace

bool LcdI2c::begin(const uint8_t* addresses, uint8_t count, uint8_t cols, uint8_t rows) {
  cols_ = cols;
  rows_ = rows;
  address_ = 0;
  for (uint8_t i = 0; i < count; ++i) {
    Wire.beginTransmission(addresses[i]);
    if (Wire.endTransmission() == 0) {
      address_ = addresses[i];
      break;
    }
  }
  if (!address_) return false;

  // HD44780 power-on initialisation into 4-bit mode (datasheet figure 24).
  delay(50);
  expanderWrite(backlight_);
  delay(1);
  writeNibble(0x30);
  delayMicroseconds(4500);
  writeNibble(0x30);
  delayMicroseconds(4500);
  writeNibble(0x30);
  delayMicroseconds(150);
  writeNibble(0x20);
  command(0x28);  // 4-bit, 2 lines, 5x8 font
  command(0x0C);  // display on, cursor off, blink off
  clear();
  command(0x06);  // increment, no display shift
  return true;
}

void LcdI2c::clear() {
  if (!address_) return;
  command(0x01);
  delay(2);  // clear needs 1.52 ms
}

void LcdI2c::setCursor(uint8_t col, uint8_t row) {
  static const uint8_t kRowOffset[] = {0x00, 0x40, 0x14, 0x54};
  if (row >= rows_) row = rows_ - 1;
  if (col >= cols_) col = cols_ - 1;
  command(static_cast<uint8_t>(0x80 | (col + kRowOffset[row & 3])));
}

void LcdI2c::backlight(bool on) {
  backlight_ = on ? kBacklight : 0;
  if (address_) expanderWrite(backlight_);
}

size_t LcdI2c::write(uint8_t c) {
  if (!address_) return 0;
  send(c, kRs);
  return 1;
}

void LcdI2c::command(uint8_t value) {
  if (address_) send(value, 0);
}

void LcdI2c::send(uint8_t value, uint8_t mode) {
  const uint8_t hi = static_cast<uint8_t>((value & 0xF0) | mode | backlight_);
  const uint8_t lo = static_cast<uint8_t>(((value << 4) & 0xF0) | mode | backlight_);
  // The controller latches on the falling edge of EN; each I2C byte takes ~90 us,
  // which is far longer than the required pulse width and command time.
  Wire.beginTransmission(address_);
  Wire.write(static_cast<uint8_t>(hi | kEn));
  Wire.write(hi);
  Wire.write(static_cast<uint8_t>(lo | kEn));
  Wire.write(lo);
  Wire.endTransmission();
}

void LcdI2c::writeNibble(uint8_t nibble) {
  expanderWrite(static_cast<uint8_t>(nibble | kEn | backlight_));
  delayMicroseconds(1);
  expanderWrite(static_cast<uint8_t>(nibble | backlight_));
  delayMicroseconds(50);
}

void LcdI2c::expanderWrite(uint8_t data) {
  Wire.beginTransmission(address_);
  Wire.write(data);
  Wire.endTransmission();
}

}  // namespace sxb
