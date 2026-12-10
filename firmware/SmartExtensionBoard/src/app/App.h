/**
 * @file App.h
 * @brief Composition root: owns every module and runs the cooperative main loop.
 *
 *   sensor window (100 ms) ──► LoadManager.update() ──► relays
 *          ▲                         ▲      │
 *   ACS712 │       supply input, ToD │      └──► event log ──► serial / buzzer
 *                                    │
 *   button, console (Cli), LCD (Display), telemetry run in between, never blocking.
 *
 * Nothing in here makes decisions about loads; that is LoadManager's job.
 */
#pragma once

#include <Arduino.h>

#include "../core/EnergyMeter.h"
#include "../core/EventLog.h"
#include "../core/LoadManager.h"
#include "../core/Settings.h"
#include "../core/TimeOfDay.h"
#include "../drivers/AnalogSensor.h"
#include "../drivers/Ds3231.h"
#include "../drivers/Inputs.h"
#include "../drivers/LcdI2c.h"
#include "../drivers/PatternOutput.h"
#include "../drivers/RelayBank.h"
#include "../storage/SettingsStore.h"
#include "../ui/Cli.h"
#include "../ui/Display.h"

#define SXB_FIRMWARE_VERSION "2.0.0"

namespace sxb {

enum class SupplyOverride : int8_t { Auto = -1, Grid = 0, Backup = 1 };

class App {
 public:
  App();

  void setup();
  void loop();

  // ---- state, for the UI modules -----------------------------------------
  const Settings& settings() const { return settings_; }
  /// Edit, then call applySettings().
  Settings& settings() { return settings_; }
  const LoadManager& manager() const { return manager_; }
  LoadManager& manager() { return manager_; }
  const EventLog& events() const { return log_; }
  const EnergyMeter& energy() const { return energy_; }
  const WallClock& clock() const { return clock_; }
  uint8_t socketCount() const;
  float voltage() const { return voltageV_; }
  float peakCurrent() const { return peakA_; }
  bool lcdPresent() const { return lcd_.present(); }
  bool rtcPresent() const { return rtc_.present(); }
  SupplyOverride supplyOverride() const { return supplyOverride_; }
  bool simulationActive() const;
  /// index 0 = "extra" (always drawn), 1..N = socket N (drawn while its relay is on)
  float virtualLoad(uint8_t index) const;

  // ---- actions, for the console -------------------------------------------
  void applySettings();
  bool saveSettings();
  SettingsStore::LoadResult reloadSettingsFromEeprom();
  void factoryDefaults();
  void setClock(uint32_t secondsOfDay);
  void setSupplyOverride(SupplyOverride o) { supplyOverride_ = o; }
  void setVirtualLoad(uint8_t index, float amps);
  bool calibrateZero(Print& out);
  bool calibrateAmps(float actualA, Print& out);
  bool calibrateVolts(float actualV, Print& out);
  void printEvent(Print& out, const Event& e) const;

 private:
  void controlStep(uint32_t nowMs);
  void readEnvironment(uint32_t nowMs);
  void handleButton(uint32_t nowMs);
  void updateAnnunciators(uint32_t nowMs);
  void syncModesFromSettings();
  float virtualLoadA() const;
  void printBanner(SettingsStore::LoadResult loaded);
  void onEvent(const Event& e);
  static void eventThunk(const Event& e, void* ctx);
  static void kickWatchdog();

  // Core
  Settings settings_;
  EventLog log_;
  LoadManager manager_;
  EnergyMeter energy_;
  WallClock clock_;

  // Hardware
  RelayBank relays_;
  AnalogSensor current_;
  AnalogSensor voltage_;
  PatternOutput buzzer_;
  PatternOutput led_;
  Button button_;
  DebouncedInput supplySense_;
  LcdI2c lcd_;
  Ds3231 rtc_;

  // User interface
  Display display_;
  Cli cli_;

  SupplyOverride supplyOverride_ = SupplyOverride::Auto;
  float virtualA_[kMaxSockets + 1];
  float voltageV_ = 12.0f;
  float peakA_ = 0.0f;
  float bootZero_ = 0.0f;
  bool zeroOk_ = true;
  uint32_t lastStepMs_ = 0;
  uint32_t lastDisplayMs_ = 0;
  uint32_t lastTelemetryMs_ = 0;
};

}  // namespace sxb
