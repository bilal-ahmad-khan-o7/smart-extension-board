/**
 * @file Settings.h
 * @brief Everything the user can configure at run time (persisted in EEPROM).
 *
 * Design rule: *how the board is wired* lives in app/BoardConfig.h and needs
 * a recompile; *how the board behaves* lives here and can be changed over the
 * serial console without reflashing.
 */
#pragma once

#include <stdint.h>

#include "Types.h"

namespace sxb {

constexpr uint8_t kSocketNameLen = 11;  ///< characters, excluding the terminator

namespace socketflag {
constexpr uint8_t kEnabled = 0x01;     ///< a relay channel is fitted and in use
constexpr uint8_t kEssential = 0x02;   ///< never shed automatically
constexpr uint8_t kDeferrable = 0x04;  ///< may be held off in peak / on backup
}  // namespace socketflag

namespace sysflag {
constexpr uint8_t kTodEnabled = 0x01;    ///< apply Time-of-Day deferral
constexpr uint8_t kBackupDefers = 0x02;  ///< hold deferrable loads while on inverter
constexpr uint8_t kTelemetry = 0x04;     ///< stream JSON telemetry on the serial port
constexpr uint8_t kBuzzer = 0x08;        ///< audible alarms enabled
}  // namespace sysflag

struct SocketConfig {
  char name[kSocketNameLen + 1];
  ApplianceClass appliance;
  uint8_t priority;  ///< 1 = most important ... 9 = shed first
  uint8_t flags;     ///< socketflag::*
  SocketMode mode;   ///< persisted user override
  float expectedA;   ///< typical running current; seeds the learner (0 = unknown)

  bool has(uint8_t f) const { return (flags & f) != 0; }
  void set(uint8_t f, bool on) { flags = on ? (flags | f) : (flags & ~f); }
};

/** Sensor calibration. Counts are raw 10-bit ADC values. */
struct Calibration {
  float zeroCounts;     ///< ACS712 output at zero current (re-measured at every boot)
  float ampsPerCount;   ///< current sensor gain
  float voltsPerCount;  ///< supply voltage divider gain
};

/** Time-of-Day windows in minutes after midnight, [start, end), may wrap midnight. */
struct TouConfig {
  uint16_t peakStartMin;
  uint16_t peakEndMin;
  uint16_t solarStartMin;
  uint16_t solarEndMin;
};

struct Settings {
  SocketConfig socket[kMaxSockets];
  float gridBudgetA;       ///< limit on mains: extension-board rating / sanctioned load
  float backupBudgetA;     ///< limit on inverter backup
  float tripTimeS;         ///< time allowed at 120 % of budget before shedding
  float instantTripRatio;  ///< shed immediately above this multiple of budget
  float nominalVoltage;    ///< used for power/energy when no voltage sensor is fitted
  Calibration cal;
  TouConfig tou;
  uint8_t timeScale;  ///< 1 = real time, 10 = demo (policy timers run 10x faster)
  uint8_t flags;      ///< sysflag::*

  bool has(uint8_t f) const { return (flags & f) != 0; }
  void set(uint8_t f, bool on) { flags = on ? (flags | f) : (flags & ~f); }
};

/** Factory defaults: the 4-socket demonstration board described in docs/hardware.md. */
void loadDefaultSettings(Settings& s);

/** Reset priority and flags of one socket to the defaults of its appliance class. */
void applyApplianceDefaults(SocketConfig& sc);

/** Copy a name into a socket, truncating and terminating it. */
void setSocketName(SocketConfig& sc, const char* name);

/**
 * Clamp every field into its legal range (protects against corrupt EEPROM or
 * bad console input). Returns true if anything had to be changed.
 */
bool sanitizeSettings(Settings& s);

}  // namespace sxb
