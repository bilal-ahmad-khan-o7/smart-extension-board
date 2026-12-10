#include "App.h"

#include <Wire.h>
#include <math.h>

#include "../hal/Platform.h"
#include "../ui/Format.h"
#include "../ui/Names.h"
#include "../ui/Telemetry.h"
#include "BoardConfig.h"

namespace sxb {

namespace {
constexpr uint32_t kDisplayPeriodMs = 250;
constexpr uint32_t kTelemetryPeriodMs = 500;
constexpr float kAdcMid = 511.5f;
}  // namespace

App::App() : manager_(log_), display_(*this), cli_(*this, Serial) {
  for (uint8_t i = 0; i <= kMaxSockets; ++i) virtualA_[i] = 0.0f;
}

uint8_t App::socketCount() const {
  return board::kSocketCount < kMaxSockets ? board::kSocketCount : kMaxSockets;
}

// =========================================================================
// Start-up
// =========================================================================

void App::setup() {
  // 1. Outputs into a known, safe state before anything else can go wrong.
  relays_.begin(board::kRelayPins, socketCount(), board::kRelayActiveHigh);
  buzzer_.begin(board::kBuzzerPin, board::kBuzzerActiveHigh);
  led_.begin(board::kStatusLedPin, true);
  Serial.begin(board::kSerialBaud);
  button_.begin(board::kButtonPin);
  supplySense_.begin(board::kSupplySensePin, true, 50);

  // 2. Configuration (falls back to factory defaults if EEPROM is blank/corrupt).
  const SettingsStore::LoadResult loaded = SettingsStore::load(settings_);
  buzzer_.setEnabled(settings_.has(sysflag::kBuzzer));
  voltageV_ = settings_.nominalVoltage;

  // 3. Optional I2C peripherals: the board runs without either of them.
  if (feature::kLcd || feature::kRtc) Wire.begin();
  if (feature::kLcd) {
    lcd_.begin(board::kLcdAddresses, board::kLcdAddressCount, board::kLcdColumns, board::kLcdRows);
    display_.begin(&lcd_);
    display_.splash(F("Smart Ext. Board"), F("Calibrating...."));
  }
  uint32_t secondsOfDay = 0;
  if (feature::kRtc && rtc_.begin() && rtc_.readSecondsOfDay(secondsOfDay)) {
    clock_.set(secondsOfDay, millis());
  }

  // 4. Sensors. Every relay is open, so the ACS712 sees zero current: re-zero
  //    it on every boot (its offset drifts with temperature and supply).
  current_.begin(board::kCurrentPin, board::kCurrentMode, board::kWindowMs, board::kSampleIntervalUs);
  if (board::kHasVoltageSense) {
    voltage_.begin(board::kVoltagePin, SenseMode::Dc, board::kWindowMs, 2000);
  }
  if (board::kCurrentMode == SenseMode::Dc) {
    bootZero_ = current_.measureBlocking(800, nullptr).mean();
    zeroOk_ = fabsf(bootZero_ - kAdcMid) <= board::kZeroToleranceCounts;
    if (zeroOk_) settings_.cal.zeroCounts = bootZero_;
  }

  // 5. Start the controller. Sockets come on one by one from here.
  log_.setListener(&App::eventThunk, this);
  manager_.begin(settings_, socketCount(), millis());
  lastStepMs_ = millis();
  platform::watchdogStart();

  printBanner(loaded);
  buzzer_.burst(2, 40, 80);
}

void App::printBanner(SettingsStore::LoadResult loaded) {
  Serial.println();
  Serial.println(F("=== Smart Extension Board - firmware " SXB_FIRMWARE_VERSION " ==="));
  Serial.print(F("Board    "));
  Serial.print(platform::boardName());
  Serial.print(F(", "));
  Serial.print(socketCount());
  Serial.println(F(" sockets"));
  Serial.print(F("Settings "));
  switch (loaded) {
    case SettingsStore::LoadResult::Loaded: Serial.println(F("loaded from EEPROM")); break;
    case SettingsStore::LoadResult::Repaired: Serial.println(F("loaded (some values clamped)")); break;
    case SettingsStore::LoadResult::Blank: Serial.println(F("factory defaults (nothing saved yet)")); break;
    case SettingsStore::LoadResult::Corrupt: Serial.println(F("EEPROM image corrupt - factory defaults")); break;
  }
  if (board::kCurrentMode == SenseMode::Dc) {
    Serial.print(F("Sensor   ACS712 zero "));
    fmt::fixed(Serial, bootZero_, 1);
    Serial.println(zeroOk_ ? F(" counts") : F(" counts  !! far from mid-scale: check ACS712 wiring"));
  }
  if (feature::kLite) {
    Serial.println(F("Profile  LITE (UNO R3): no LCD/RTC, compact console"));
  } else {
    Serial.print(F("LCD      "));
    Serial.println(lcd_.present() ? F("found") : F("not found - running headless"));
  }
  Serial.print(F("Clock    "));
  if (clock_.isSet()) {
    fmt::clock(Serial, clock_.minuteOfDay(millis()));
    Serial.println(F(" from DS3231"));
  } else {
    Serial.println(F("not set - 'time HH:MM' enables Time-of-Day deferral"));
  }
  if (settings_.timeScale > 1) {
    Serial.print(F("Demo     policy timers run x"));
    Serial.print(settings_.timeScale);
    Serial.println(F(" ('speed 1' = real time)"));
  }
  Serial.println(F("Type 'help' for commands."));
}

// =========================================================================
// Main loop
// =========================================================================

void App::loop() {
  if (current_.poll(micros())) controlStep(millis());
  if (board::kHasVoltageSense && voltage_.poll(micros())) {
    voltageV_ = voltage_.meanCounts() * settings_.cal.voltsPerCount;
  }

  const uint32_t now = millis();
  supplySense_.update(now);
  handleButton(now);
  cli_.poll();
  updateAnnunciators(now);

  if (feature::kLcd && now - lastDisplayMs_ >= kDisplayPeriodMs) {
    lastDisplayMs_ = now;
    display_.render(now);
  }
  if (settings_.has(sysflag::kTelemetry) && now - lastTelemetryMs_ >= kTelemetryPeriodMs) {
    lastTelemetryMs_ = now;
    telemetry::emit(Serial, *this, now);
  }
  platform::watchdogKick();
}

void App::controlStep(uint32_t nowMs) {
  const float dt = static_cast<float>(nowMs - lastStepMs_) * 0.001f;
  lastStepMs_ = nowMs;
  readEnvironment(nowMs);

  // Raw window -> amps.
  Measurement m;
  m.valid = current_.withinRails(board::kRailMarginCounts);
  const float signal = (board::kCurrentMode == SenseMode::Dc)
                           ? current_.meanCounts() - settings_.cal.zeroCounts
                           : current_.acRmsCounts();
  float amps = fabsf(signal * settings_.cal.ampsPerCount);  // DC: works either way round
  if (amps < board::kNoiseFloorA) amps = 0.0f;
  m.currentA = amps + virtualLoadA();
  if (!board::kHasVoltageSense) voltageV_ = settings_.nominalVoltage;
  m.voltageV = voltageV_;

  // Decide, then actuate.
  manager_.update(m, nowMs);
  for (uint8_t i = 0; i < socketCount(); ++i) relays_.set(i, manager_.relayOn(i));

  if (m.valid) {
    if (m.currentA > peakA_) peakA_ = m.currentA;
    energy_.addTotal(voltageV_ * m.currentA, dt);
    for (uint8_t i = 0; i < socketCount(); ++i) {
      if (manager_.relayOn(i)) energy_.addSocket(i, voltageV_ * manager_.socket(i).drawA, dt);
    }
  }
}

void App::readEnvironment(uint32_t nowMs) {
  SupplySource src = SupplySource::Grid;
  switch (supplyOverride_) {
    case SupplyOverride::Auto:
      src = supplySense_.active() ? SupplySource::Backup : SupplySource::Grid;
      break;
    case SupplyOverride::Grid: src = SupplySource::Grid; break;
    case SupplyOverride::Backup: src = SupplySource::Backup; break;
  }
  manager_.setSupplySource(src, nowMs);

  clock_.tick(nowMs);
  const TariffBand band = settings_.has(sysflag::kTodEnabled)
                              ? classifyTariff(settings_.tou, clock_.isSet(), clock_.minuteOfDay(nowMs))
                              : TariffBand::Unknown;
  manager_.setTariffBand(band, nowMs);
}

void App::handleButton(uint32_t nowMs) {
  switch (button_.update(nowMs)) {
    case Button::Press::Short:
      if (feature::kLcd) display_.nextPage(nowMs);
      buzzer_.burst(1, 15, 0);
      break;
    case Button::Press::Long:
      if (manager_.acknowledge(nowMs)) {
        buzzer_.burst(2, 60, 60);
      } else {
        buzzer_.burst(1, 200, 0);
      }
      break;
    default:
      break;
  }
}

void App::updateAnnunciators(uint32_t nowMs) {
  const LoadManager& m = manager_;
  const bool overloaded = m.level() != OverloadLevel::Normal && !m.surgeWindowOpen();
  if (m.sensorFault()) {
    buzzer_.setPattern(100, 2900);
    led_.setPattern(100, 100);
  } else if (m.cannotShed()) {
    buzzer_.setPattern(150, 150);
    led_.setPattern(1, 0);
  } else if (overloaded) {
    // Beeps speed up as the shed point approaches: 1.2 s -> 0.2 s apart.
    float h = m.overload().heatFraction();
    if (h > 1.0f) h = 1.0f;
    buzzer_.setPattern(80, static_cast<uint16_t>(1200.0f - 1000.0f * h));
    led_.setPattern(100, 100);
  } else if (m.anyLockedOut()) {
    buzzer_.setPattern(60, 9940);
    led_.setPattern(500, 500);
  } else {
    buzzer_.setPattern(0, 0);
    led_.setPattern(30, 1970);  // heartbeat
  }
  buzzer_.update(nowMs);
  led_.update(nowMs);
}

// =========================================================================
// Events
// =========================================================================

void App::eventThunk(const Event& e, void* ctx) { static_cast<App*>(ctx)->onEvent(e); }

void App::onEvent(const Event& e) {
  printEvent(Serial, e);
  switch (e.type) {
    case EventType::Shed: buzzer_.burst(1, 600, 0); break;
    case EventType::Lockout: buzzer_.burst(3, 150, 100); break;
    case EventType::Restore: buzzer_.burst(1, 30, 0); break;
    default: break;
  }
}

void App::printEvent(Print& out, const Event& e) const {
  out.print('[');
  fmt::fixed(out, e.timeMs / 1000.0f, 1, 7);
  out.print(F("s] "));
  fmt::padded(out, names::event(e.type), 13);
  if (e.socket != kNoSocket && e.socket < socketCount()) {
    out.print('S');
    out.print(e.socket + 1);
    out.print(' ');
    fmt::padded(out, settings_.socket[e.socket].name, 12);
  }
  switch (e.type) {
    case EventType::Restore:
    case EventType::Shed:
    case EventType::Lockout:
    case EventType::Rotation:
    case EventType::LoadLearned:
    case EventType::OverloadWarning:
    case EventType::OverloadTrip:
    case EventType::HardTrip:
    case EventType::CannotShed:
    case EventType::ManualStep:
      if (e.type == EventType::ManualStep && e.value > 0) out.print('+');
      fmt::fixed(out, e.value / 100.0f, 2);
      out.print(F(" A"));
      break;
    case EventType::SupplyGrid:
    case EventType::SupplyBackup:
      out.print(F("budget "));
      fmt::fixed(out, e.value / 100.0f, 2);
      out.print(F(" A"));
      break;
    case EventType::TariffChange:
      out.print(names::tariff(static_cast<TariffBand>(e.value)));
      break;
    case EventType::ModeChange:
      out.print(names::mode(static_cast<SocketMode>(e.value)));
      break;
    default:
      break;
  }
  out.println();
}

// =========================================================================
// Console actions
// =========================================================================

void App::applySettings() {
  sanitizeSettings(settings_);
  buzzer_.setEnabled(settings_.has(sysflag::kBuzzer));
  manager_.reloadSettings(millis());
}

bool App::saveSettings() {
  // Keep what the board has learned: next boot starts with good estimates.
  for (uint8_t i = 0; i < socketCount(); ++i) {
    const float learned = manager_.socket(i).learnedA;
    if (learned > 0.0f) settings_.socket[i].expectedA = learned;
  }
  return SettingsStore::save(settings_);
}

void App::syncModesFromSettings() {
  const uint32_t now = millis();
  for (uint8_t i = 0; i < socketCount(); ++i) {
    if (manager_.socket(i).mode != settings_.socket[i].mode) {
      manager_.setSocketMode(i, settings_.socket[i].mode, now);
    }
  }
}

SettingsStore::LoadResult App::reloadSettingsFromEeprom() {
  const float zero = settings_.cal.zeroCounts;
  const SettingsStore::LoadResult r = SettingsStore::load(settings_);
  if (r == SettingsStore::LoadResult::Blank || r == SettingsStore::LoadResult::Corrupt) {
    settings_.cal.zeroCounts = zero;
  }
  applySettings();
  syncModesFromSettings();
  return r;
}

void App::factoryDefaults() {
  const float zero = settings_.cal.zeroCounts;  // measured at boot; better than the default
  loadDefaultSettings(settings_);
  settings_.cal.zeroCounts = zero;
  applySettings();
  syncModesFromSettings();
}

void App::setClock(uint32_t secondsOfDay) {
  clock_.set(secondsOfDay, millis());
  if (rtc_.present()) rtc_.writeSecondsOfDay(secondsOfDay);
}

void App::setVirtualLoad(uint8_t index, float amps) {
  if (index <= socketCount()) virtualA_[index] = amps < 0.0f ? 0.0f : amps;
}

float App::virtualLoad(uint8_t index) const { return index <= socketCount() ? virtualA_[index] : 0.0f; }

bool App::simulationActive() const {
  for (uint8_t i = 0; i <= socketCount(); ++i) {
    if (virtualA_[i] > 0.0f) return true;
  }
  return false;
}

float App::virtualLoadA() const {
  float a = virtualA_[0];
  for (uint8_t i = 0; i < socketCount(); ++i) {
    if (manager_.relayOn(i)) a += virtualA_[i + 1];
  }
  return a;
}

void App::kickWatchdog() { platform::watchdogKick(); }

bool App::calibrateZero(Print& out) {
  if (board::kCurrentMode != SenseMode::Dc) {
    out.println(F("AC-RMS mode removes the offset automatically - nothing to do."));
    return false;
  }
  if (manager_.currentA() - virtualLoadA() > 0.1f) {
    out.println(F("Current is flowing. Switch the appliances off at their own switches, then retry."));
    return false;
  }
  const float mean = current_.measureBlocking(1000, &App::kickWatchdog).mean();
  if (fabsf(mean - kAdcMid) > board::kZeroToleranceCounts) {
    out.print(F("Reading "));
    fmt::fixed(out, mean, 1);
    out.println(F(" counts is implausible for zero current - check the ACS712 wiring."));
    return false;
  }
  settings_.cal.zeroCounts = mean;
  out.print(F("Sensor zero set to "));
  fmt::fixed(out, mean, 1);
  out.println(F(" counts."));
  return true;
}

bool App::calibrateAmps(float actualA, Print& out) {
  if (actualA < 0.05f) {
    out.println(F("Give the current your multimeter shows, e.g. 'cal amps 0.52'."));
    return false;
  }
  const SignalStats st = current_.measureBlocking(1000, &App::kickWatchdog);
  const float signal =
      (board::kCurrentMode == SenseMode::Dc) ? st.mean() - settings_.cal.zeroCounts : st.acRms();
  if (fabsf(signal) < 5.0f) {
    out.println(F("Signal too small for a reliable calibration - use a load of at least 0.3 A."));
    return false;
  }
  settings_.cal.ampsPerCount = actualA / signal;  // sign kept: a reversed sensor still works
  applySettings();
  out.print(F("Gain set: "));
  fmt::fixed(out, fabsf(settings_.cal.ampsPerCount) * 1000.0f, 2);
  out.print(F(" mA/count (sensor ~"));
  fmt::fixed(out, (5000.0f / 1023.0f) / fabsf(settings_.cal.ampsPerCount), 0);
  out.println(F(" mV/A)."));
  return true;
}

bool App::calibrateVolts(float actualV, Print& out) {
  if (actualV < 1.0f || actualV > 300.0f) {
    out.println(F("Give the supply voltage your multimeter shows, e.g. 'cal volts 12.1'."));
    return false;
  }
  if (!board::kHasVoltageSense) {
    settings_.nominalVoltage = actualV;
    applySettings();
    out.println(F("No voltage divider fitted: nominal voltage updated instead."));
    return true;
  }
  const float mean = voltage_.measureBlocking(500, &App::kickWatchdog).mean();
  if (mean < 20.0f) {
    out.println(F("Divider reads ~0 V - check the wiring to A1."));
    return false;
  }
  settings_.cal.voltsPerCount = actualV / mean;
  applySettings();
  out.println(F("Voltage gain set."));
  return true;
}

}  // namespace sxb
