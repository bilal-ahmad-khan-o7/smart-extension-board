/**
 * @file BoardConfig.h
 * @brief How this particular board is wired. Change this file when the hardware changes.
 *
 * Behaviour (budgets, appliance types, priorities, ToD windows ...) is NOT
 * configured here: that lives in core/Settings and is edited at run time over
 * the serial console, then saved to EEPROM.
 */
#pragma once

#include <Arduino.h>

#include "../drivers/AnalogSensor.h"
#include "Features.h"

namespace sxb {
namespace board {

// ------------------------------------------------------------------- sockets
/// One relay channel per socket, in socket order S1, S2, ... (at most 6).
/// D7 and D4 are the two channels of the original prototype; D6 and D5 are new.
/// Fewer relays fitted? Remove entries here, or disable sockets with `set <n> enabled off`.
constexpr uint8_t kRelayPins[] = {7, 6, 5, 4};
constexpr uint8_t kSocketCount = sizeof(kRelayPins) / sizeof(kRelayPins[0]);

/// The relay module tested in the lab energises on HIGH. Many 4-channel
/// opto-isolated modules are active-LOW (they say "low level trigger"): set false.
constexpr bool kRelayActiveHigh = true;

// ------------------------------------------------------------------- current sensing
constexpr uint8_t kCurrentPin = A0;
/// Dc for the 12 V demonstration board; AcRms for a mains build (CT or ACS712 on AC).
/// AcRms needs the FULL build profile (see Features.h).
constexpr SenseMode kCurrentMode = SenseMode::Dc;
static_assert(kCurrentMode == SenseMode::Dc || feature::kAcSensing,
              "AC-RMS sensing is not available in the LITE build profile");
/// One control step. 100 ms is also exactly five 50 Hz mains cycles.
constexpr uint16_t kWindowMs = 100;
constexpr uint16_t kSampleIntervalUs = 500;  ///< 200 samples per window
/// ADC counts this close to 0 or 1023 mean a disconnected, shorted or clipping sensor.
constexpr uint16_t kRailMarginCounts = 8;
/// At boot, with every relay open, the ACS712 must read within this of mid-scale (511.5).
constexpr float kZeroToleranceCounts = 60.0f;
/// Readings below this are treated as zero (residual sensor noise after averaging).
constexpr float kNoiseFloorA = 0.03f;

// ------------------------------------------------------------------- voltage sensing (optional)
/// 22 k / 10 k divider from the 12 V rail to A1. false = use Settings::nominalVoltage.
constexpr bool kHasVoltageSense = false;
constexpr uint8_t kVoltagePin = A1;

// ------------------------------------------------------------------- user interface
/// Push button to GND. Short press: next LCD page. Long press: acknowledge lockouts.
constexpr uint8_t kButtonPin = 2;
/// Switch to GND = "house is on inverter". Stands in for the grid-presence signal
/// (an opto-isolated mains detector) that a real board would have.
constexpr uint8_t kSupplySensePin = 3;
constexpr uint8_t kBuzzerPin = 8;  ///< active buzzer module
constexpr bool kBuzzerActiveHigh = true;
constexpr uint8_t kStatusLedPin = LED_BUILTIN;
constexpr uint8_t kLcdColumns = 16;
constexpr uint8_t kLcdRows = 2;
/// 16x2 LCD with PCF8574 I2C backpack; both common addresses are probed.
constexpr uint8_t kLcdAddresses[] = {0x27, 0x3F};
constexpr uint8_t kLcdAddressCount = sizeof(kLcdAddresses);

constexpr uint32_t kSerialBaud = 115200;

}  // namespace board
}  // namespace sxb
