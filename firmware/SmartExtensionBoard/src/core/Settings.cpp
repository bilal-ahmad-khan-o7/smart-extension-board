#include "Settings.h"

#include <string.h>

#include "ApplianceProfile.h"

namespace sxb {

namespace {

// ACS712-05B: 185 mV/A, ratiometric to its 5 V supply, read by a 10-bit ADC.
constexpr float kDefaultAmpsPerCount = (5.0f / 1023.0f) / 0.185f;
// 22 k / 10 k divider: 15 V full scale on a 5 V ADC.
constexpr float kDefaultVoltsPerCount = (5.0f / 1023.0f) * (32.0f / 10.0f);

struct SocketDefault {
  const char* name;
  ApplianceClass appliance;
  float expectedA;
  bool enabled;
};

// The demonstration board: four sockets, each standing in for a typical
// Indian household appliance (see docs/hardware.md for the 12 V stand-ins).
const SocketDefault kSocketDefaults[kMaxSockets] = {
    {"Fridge", ApplianceClass::Compressor, 0.15f, true},
    {"Geyser", ApplianceClass::Heater, 0.40f, true},
    {"Pump", ApplianceClass::Motor, 0.35f, true},
    {"WiFi-TV", ApplianceClass::Electronics, 0.30f, true},
    {"Spare5", ApplianceClass::General, 0.0f, false},
    {"Spare6", ApplianceClass::General, 0.0f, false},
};

template <typename T>
bool clampValue(T& v, T lo, T hi) {
  if (v < lo) { v = lo; return true; }
  if (v > hi) { v = hi; return true; }
  return false;
}

// NaN compares false with everything, so check explicitly.
bool fixFloat(float& v, float lo, float hi, float fallback) {
  if (!(v == v)) { v = fallback; return true; }
  return clampValue(v, lo, hi);
}

}  // namespace

void setSocketName(SocketConfig& sc, const char* name) {
  strncpy(sc.name, name, kSocketNameLen);
  sc.name[kSocketNameLen] = '\0';
}

void applyApplianceDefaults(SocketConfig& sc) {
  const ApplianceProfile& p = applianceProfile(sc.appliance);
  sc.priority = p.defaultPriority;
  sc.set(socketflag::kEssential, p.essential);
  sc.set(socketflag::kDeferrable, p.deferrable);
}

void loadDefaultSettings(Settings& s) {
  memset(&s, 0, sizeof(s));
  for (uint8_t i = 0; i < kMaxSockets; ++i) {
    SocketConfig& sc = s.socket[i];
    const SocketDefault& d = kSocketDefaults[i];
    setSocketName(sc, d.name);
    sc.appliance = d.appliance;
    sc.mode = SocketMode::Auto;
    sc.expectedA = d.expectedA;
    sc.flags = d.enabled ? socketflag::kEnabled : 0;
    applyApplianceDefaults(sc);
  }
  s.gridBudgetA = 1.00f;    // stands in for a 6 A / 10 A extension board rating
  s.backupBudgetA = 0.60f;  // stands in for a home inverter's continuous rating
  s.tripTimeS = 10.0f;      // the original prototype's 10 s "user grace" window
  s.instantTripRatio = 1.5f;
  s.nominalVoltage = 12.0f;
  s.cal.zeroCounts = 511.5f;
  s.cal.ampsPerCount = kDefaultAmpsPerCount;
  s.cal.voltsPerCount = kDefaultVoltsPerCount;
  // Example ToD windows. Each state commission sets its own: check your tariff order.
  s.tou.peakStartMin = 18 * 60;
  s.tou.peakEndMin = 22 * 60;
  s.tou.solarStartMin = 9 * 60;
  s.tou.solarEndMin = 17 * 60;
  s.timeScale = 10;  // demo speed: a 3-minute fridge delay becomes 18 s
  s.flags = sysflag::kTodEnabled | sysflag::kBackupDefers | sysflag::kBuzzer;
}

bool sanitizeSettings(Settings& s) {
  bool changed = false;
  for (uint8_t i = 0; i < kMaxSockets; ++i) {
    SocketConfig& sc = s.socket[i];
    if (sc.name[kSocketNameLen] != '\0') { sc.name[kSocketNameLen] = '\0'; changed = true; }
    if (static_cast<uint8_t>(sc.appliance) >= static_cast<uint8_t>(ApplianceClass::Count)) {
      sc.appliance = ApplianceClass::General;
      changed = true;
    }
    if (static_cast<uint8_t>(sc.mode) > static_cast<uint8_t>(SocketMode::ForceOff)) {
      sc.mode = SocketMode::Auto;
      changed = true;
    }
    changed |= clampValue<uint8_t>(sc.priority, 1, 9);
    const uint8_t validFlags = socketflag::kEnabled | socketflag::kEssential | socketflag::kDeferrable;
    if (sc.flags & ~validFlags) { sc.flags &= validFlags; changed = true; }
    changed |= fixFloat(sc.expectedA, 0.0f, 50.0f, 0.0f);
  }
  changed |= fixFloat(s.gridBudgetA, 0.05f, 50.0f, 1.0f);
  changed |= fixFloat(s.backupBudgetA, 0.05f, 50.0f, 0.6f);
  changed |= fixFloat(s.tripTimeS, 1.0f, 120.0f, 10.0f);
  changed |= fixFloat(s.instantTripRatio, 1.1f, 5.0f, 1.5f);
  changed |= fixFloat(s.nominalVoltage, 1.0f, 300.0f, 12.0f);
  changed |= fixFloat(s.cal.zeroCounts, 100.0f, 923.0f, 511.5f);
  // Gain may be negative (sensor fitted the other way round) but never ~0.
  float g = s.cal.ampsPerCount;
  if (!(g == g) || (g > -1e-4f && g < 1e-4f) || g > 1.0f || g < -1.0f) {
    s.cal.ampsPerCount = kDefaultAmpsPerCount;
    changed = true;
  }
  changed |= fixFloat(s.cal.voltsPerCount, 1e-4f, 1.0f, kDefaultVoltsPerCount);
  uint16_t* windows[] = {&s.tou.peakStartMin, &s.tou.peakEndMin, &s.tou.solarStartMin,
                         &s.tou.solarEndMin};
  for (uint8_t i = 0; i < 4; ++i) {
    if (*windows[i] >= 1440) { *windows[i] = 0; changed = true; }
  }
  changed |= clampValue<uint8_t>(s.timeScale, 1, 60);
  const uint8_t validSys = sysflag::kTodEnabled | sysflag::kBackupDefers | sysflag::kTelemetry |
                           sysflag::kBuzzer;
  if (s.flags & ~validSys) { s.flags &= validSys; changed = true; }
  return changed;
}

}  // namespace sxb
