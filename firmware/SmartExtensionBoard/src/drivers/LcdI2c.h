/**
 * @file LcdI2c.h
 * @brief Minimal HD44780 16x2 LCD driver over a PCF8574 I2C backpack.
 *
 * Written against Wire only, so the project builds with no third-party
 * libraries. Each character is sent as one 4-byte I2C transaction
 * (high nibble + strobe, low nibble + strobe), ~0.45 ms at 100 kHz.
 */
#pragma once

#include <Arduino.h>

namespace sxb {

class LcdI2c : public Print {
 public:
  /// Probes the given addresses; returns false (and stays inert) if none answers.
  bool begin(const uint8_t* addresses, uint8_t count, uint8_t cols, uint8_t rows);
  bool present() const { return address_ != 0; }
  uint8_t address() const { return address_; }

  void clear();
  void setCursor(uint8_t col, uint8_t row);
  void backlight(bool on);

  size_t write(uint8_t c) override;
  using Print::write;

 private:
  void command(uint8_t value);
  void send(uint8_t value, uint8_t mode);
  void writeNibble(uint8_t nibble);
  void expanderWrite(uint8_t data);

  uint8_t address_ = 0;
  uint8_t cols_ = 16;
  uint8_t rows_ = 2;
  uint8_t backlight_ = 0x08;
};

}  // namespace sxb
