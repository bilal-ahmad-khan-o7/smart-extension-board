/**
 * @file Display.h
 * @brief 16x2 LCD pages. The button's short press cycles through them.
 *
 *   Overview   "0.82A/1.00A GRID"   load / budget / supply
 *              "######---- 82% P"   or an alert: "OVER! SHED IN 6s"
 *   Sockets    "1ON 2SH 3ON 4DF "   every socket at a glance
 *              "18:42 PEAK x10  "   clock, tariff band, demo speed
 *   Socket n   "S2 Geyser   SHED"   one page per socket
 *              "retry in 25s  P8"
 *   Energy     "E 3.21Wh  12.0V "
 *              "pk 1.23A shed 3 "
 *
 * Frames are composed in RAM and only changed characters are sent, so the
 * LCD never flickers and the I2C bus stays mostly idle.
 */
#pragma once

#include <Arduino.h>

namespace sxb {

class App;
class LcdI2c;

class Display {
 public:
  explicit Display(const App& app) : app_(app) {}

  void begin(LcdI2c* lcd);
  void splash(const __FlashStringHelper* line1, const __FlashStringHelper* line2);
  void nextPage(uint32_t nowMs);
  void render(uint32_t nowMs);

 private:
  static constexpr uint8_t kCols = 16;
  uint8_t pageCount() const;
  bool alertActive() const;
  void composeOverview(uint32_t nowMs);
  void composeSockets(uint32_t nowMs);
  void composeSocket(uint8_t i, uint32_t nowMs);
  void composeEnergy();
  void flush();

  const App& app_;
  LcdI2c* lcd_ = nullptr;
  char frame_[2][kCols + 1] = {};
  char shown_[2][kCols + 1] = {};
  uint8_t page_ = 0;
  uint32_t lastPressMs_ = 0;
};

}  // namespace sxb
