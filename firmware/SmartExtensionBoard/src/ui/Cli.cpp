#include "Cli.h"

#include <string.h>

#include "../app/App.h"
#include "../app/Features.h"
#include "../core/TextFormat.h"
#include "../hal/Platform.h"
#include "Format.h"
#include "Names.h"

namespace sxb {

namespace {

inline const __FlashStringHelper* FS(const char* p) {
  return reinterpret_cast<const __FlashStringHelper*>(p);
}

struct Command;

/// Everything a command handler needs.
struct Ctx {
  App& app;
  Print& out;
  uint8_t argc;
  char** argv;
  uint32_t now;
  const Command* cmd;
  const char* arg(uint8_t i) const { return i < argc ? argv[i] : ""; }
};

typedef void (*Handler)(Ctx&);

struct Command {
  const char* name;
  Handler fn;
  const char* usage;
  const char* help;  ///< empty = alias, hidden from `help`
};

// ---------------------------------------------------------------- helpers

void badUsage(Ctx& c) {
  c.out.print(F("usage: "));
  c.out.print(FS(c.cmd->name));
  c.out.print(' ');
  c.out.println(FS(c.cmd->usage));
}

void fail(Ctx& c, const __FlashStringHelper* msg) {
  c.out.print(F("error: "));
  c.out.println(msg);
}

void unsavedHint(Ctx& c) { c.out.println(F("(applied now - type 'save' to keep it after a reset)")); }

bool socketArg(Ctx& c, uint8_t argi, uint8_t& index) {
  uint32_t n = 0;
  if (!text::parseUnsigned(c.arg(argi), n) || n < 1 || n > c.app.socketCount()) {
    c.out.print(F("error: socket number must be 1.."));
    c.out.println(c.app.socketCount());
    return false;
  }
  index = static_cast<uint8_t>(n - 1);
  return true;
}

bool boolArg(Ctx& c, uint8_t argi, bool& value) {
  if (text::parseBool(c.arg(argi), value)) return true;
  fail(c, F("expected on/off"));
  return false;
}

void socketLabel(Ctx& c, uint8_t i) {
  c.out.print('S');
  c.out.print(i + 1);
  c.out.print(' ');
  c.out.print(c.app.settings().socket[i].name);
}

void describeSocket(Ctx& c, uint8_t i) {
  const SocketConfig& sc = c.app.settings().socket[i];
  socketLabel(c, i);
  c.out.print(F(": "));
  if (!sc.has(socketflag::kEnabled)) {
    c.out.println(F("not in use"));
    return;
  }
  c.out.print(names::appliance(sc.appliance));
  c.out.print(F(", priority "));
  c.out.print(sc.priority);
  if (sc.has(socketflag::kEssential)) c.out.print(F(", essential"));
  if (sc.has(socketflag::kDeferrable)) c.out.print(F(", deferrable"));
  c.out.print(F(", expected "));
  fmt::fixed(c.out, sc.expectedA, 2);
  c.out.println(F(" A"));
}

#if !SXB_LITE
void printWindow(Ctx& c, uint16_t start, uint16_t end) {
  fmt::clock(c.out, start);
  c.out.print('-');
  fmt::clock(c.out, end);
}
#endif

// ---------------------------------------------------------------- commands

void cmdHelp(Ctx& c);

void cmdSockets(Ctx& c) {
  const LoadManager& m = c.app.manager();
  c.out.println(F(" #  Name        Class        Pri Flags Mode        State  Draw A  Learned  Note"));
  for (uint8_t i = 0; i < c.app.socketCount(); ++i) {
    const SocketConfig& sc = c.app.settings().socket[i];
    const SocketRuntime& s = m.socket(i);
    c.out.print(' ');
    c.out.print(i + 1);
    c.out.print(F("  "));
    fmt::padded(c.out, sc.name, 12);
    fmt::padded(c.out, names::appliance(sc.appliance), 13);
    c.out.print(sc.priority);
    c.out.print(F("   "));
    char flags[4] = {'-', ' ', ' ', '\0'};
    uint8_t f = 0;
    if (sc.has(socketflag::kEssential)) flags[f++] = 'E';
    if (sc.has(socketflag::kDeferrable)) flags[f++] = 'D';
    fmt::padded(c.out, flags, 6);
    fmt::padded(c.out, names::mode(s.mode), 12);
    fmt::padded(c.out, names::state(s.state), 5);
    fmt::fixed(c.out, s.relayOn ? s.drawA : 0.0f, 2, 7);
    fmt::fixed(c.out, s.learnedA, 2, 9);
    c.out.print(F("  "));
    const uint32_t wait = m.secondsUntilAllowed(i, c.now);
    if ((s.state == SocketState::Waiting || s.state == SocketState::Shed) && wait) {
      c.out.print(F("retry in "));
      c.out.print(wait);
      c.out.print('s');
    } else if (s.state == SocketState::Waiting || s.state == SocketState::Shed) {
      c.out.print(F("waiting for headroom"));
    } else if (s.state == SocketState::LockedOut) {
      c.out.print(F("'ack' or long-press"));
    } else if (s.boosted) {
      c.out.print(F("boost "));
      c.out.print((s.boostUntilMs - c.now) / 60000UL + 1);
      c.out.print(F(" min"));
    }
    if (s.strikes) {
      c.out.print(F(" strikes="));
      c.out.print(s.strikes);
    }
    c.out.println();
  }
}

void cmdStatus(Ctx& c) {
  const LoadManager& m = c.app.manager();
  const Settings& st = c.app.settings();
  c.out.print(F("Load     "));
  fmt::fixed(c.out, m.currentA(), 2);
  c.out.print(F(" A of "));
  fmt::fixed(c.out, m.budgetA(), 2);
  c.out.print(F(" A ("));
  c.out.print(static_cast<unsigned>(m.overload().loadRatio() * 100.0f + 0.5f));
  c.out.print(F("%) on "));
  c.out.print(m.supplySource() == SupplySource::Grid ? F("mains") : F("inverter"));
  c.out.print(F(" - "));
  c.out.println(names::level(m.level()));
  if (m.level() == OverloadLevel::Warning) {
    c.out.print(F("         shedding in "));
    fmt::fixed(c.out, m.overload().secondsToTrip(), 1);
    c.out.println(F(" s unless the load drops"));
  }
  c.out.print(F("Supply   "));
  fmt::fixed(c.out, c.app.voltage(), 1);
  c.out.print(F(" V, "));
  fmt::fixed(c.out, c.app.voltage() * m.currentA(), 1);
  c.out.print(F(" W   energy "));
  fmt::fixed(c.out, c.app.energy().totalWh(), 2);
  c.out.print(F(" Wh   peak "));
  fmt::fixed(c.out, c.app.peakCurrent(), 2);
  c.out.println(F(" A"));
  c.out.print(F("Clock    "));
  if (c.app.clock().isSet()) {
    fmt::clock(c.out, c.app.clock().minuteOfDay(c.now));
  } else {
    c.out.print(F("not set"));
  }
  c.out.print(F("   tariff "));
  c.out.print(names::tariff(m.tariffBand()));
  c.out.print(F("   speed x"));
  c.out.print(st.timeScale);
  c.out.print(F("   unexplained "));
  fmt::fixed(c.out, m.unattributedA(), 2);
  c.out.println(F(" A"));
  if (m.sensorFault()) c.out.println(F("!! SENSOR FAULT - only essential sockets are powered"));
  if (m.cannotShed()) c.out.println(F("!! Over budget and nothing left to shed - switch something off"));
  if (c.app.simulationActive()) c.out.println(F("Note: virtual loads are being added ('sim' lists them)"));
  cmdSockets(c);
}

void cmdOn(Ctx& c) {
  uint8_t i;
  if (!socketArg(c, 1, i)) return;
  uint32_t minutes = 0;
  if (c.argc > 2 && (!text::parseUnsigned(c.arg(2), minutes) || minutes < 1 || minutes > 1440)) {
    fail(c, F("boost minutes must be 1..1440"));
    return;
  }
  c.app.manager().setSocketMode(i, SocketMode::ForceOn, c.now, static_cast<uint16_t>(minutes));
  if (minutes == 0) c.app.settings().socket[i].mode = SocketMode::ForceOn;
  socketLabel(c, i);
  if (minutes) {
    c.out.print(F(" boosted for "));
    c.out.print(minutes);
    c.out.println(F(" min (not shed or deferred)"));
  } else {
    c.out.print(F(" forced on until 'auto "));
    c.out.print(i + 1);
    c.out.println('\'');
  }
}

void cmdOff(Ctx& c) {
  uint8_t i;
  if (!socketArg(c, 1, i)) return;
  c.app.manager().setSocketMode(i, SocketMode::ForceOff, c.now);
  c.app.settings().socket[i].mode = SocketMode::ForceOff;
  socketLabel(c, i);
  c.out.println(F(" kept off"));
}

void cmdAuto(Ctx& c) {
  uint8_t i;
  if (!socketArg(c, 1, i)) return;
  c.app.manager().setSocketMode(i, SocketMode::Auto, c.now);
  c.app.settings().socket[i].mode = SocketMode::Auto;
  socketLabel(c, i);
  c.out.println(F(" back under automatic control"));
}

void cmdAck(Ctx& c) {
  if (c.app.manager().acknowledge(c.now)) {
    c.out.println(F("Lockouts cleared; sockets will be retried."));
  } else {
    c.out.println(F("Nothing is locked out."));
  }
}

void cmdSet(Ctx& c) {
  if (c.argc < 4) {
    badUsage(c);
    return;
  }
  uint8_t i;
  if (!socketArg(c, 1, i)) return;
  SocketConfig& sc = c.app.settings().socket[i];
  const char* field = c.arg(2);
  const char* value = c.arg(3);
  bool b = false;
  float f = 0.0f;
  uint32_t u = 0;

  if (names::equals(field, F("name"))) {
    setSocketName(sc, value);
  } else if (names::equals(field, F("class"))) {
    ApplianceClass a;
    if (!names::parseAppliance(value, a)) {
      fail(c, F("class is one of: general heater compressor motor electronics lighting"));
      return;
    }
    sc.appliance = a;
    applyApplianceDefaults(sc);  // priority, essential and deferrable follow the class
    c.app.manager().forgetSocket(i);
  } else if (names::equals(field, F("prio"))) {
    if (!text::parseUnsigned(value, u) || u < 1 || u > 9) {
      fail(c, F("priority is 1 (most important) .. 9 (shed first)"));
      return;
    }
    sc.priority = static_cast<uint8_t>(u);
  } else if (names::equals(field, F("rated"))) {
    if (!text::parseDecimal(value, f) || f < 0.0f || f > 50.0f) {
      fail(c, F("rated current in amps, e.g. 0.4"));
      return;
    }
    sc.expectedA = f;
  } else if (names::equals(field, F("essential"))) {
    if (!boolArg(c, 3, b)) return;
    sc.set(socketflag::kEssential, b);
  } else if (names::equals(field, F("defer"))) {
    if (!boolArg(c, 3, b)) return;
    sc.set(socketflag::kDeferrable, b);
  } else if (names::equals(field, F("enabled"))) {
    if (!boolArg(c, 3, b)) return;
    sc.set(socketflag::kEnabled, b);
  } else {
    fail(c, F("field is one of: name class prio rated essential defer enabled"));
    return;
  }
  c.app.applySettings();
  describeSocket(c, i);
  unsavedHint(c);
}

void cmdBudget(Ctx& c) {
  Settings& st = c.app.settings();
  if (c.argc >= 3) {
    float a = 0.0f;
    if (!text::parseDecimal(c.arg(2), a) || a < 0.05f || a > 50.0f) {
      fail(c, F("budget in amps, 0.05..50"));
      return;
    }
    if (names::equals(c.arg(1), F("grid"))) {
      st.gridBudgetA = a;
    } else if (names::equals(c.arg(1), F("inverter")) || names::equals(c.arg(1), F("backup"))) {
      st.backupBudgetA = a;
    } else {
      badUsage(c);
      return;
    }
    c.app.applySettings();
  } else if (c.argc != 1) {
    badUsage(c);
    return;
  }
  c.out.print(F("Budget on mains "));
  fmt::fixed(c.out, st.gridBudgetA, 2);
  c.out.print(F(" A, on inverter "));
  fmt::fixed(c.out, st.backupBudgetA, 2);
  c.out.print(F(" A; shed after "));
  fmt::fixed(c.out, st.tripTimeS, 0);
  c.out.println(F(" s at 120 %"));
  if (c.argc >= 3) unsavedHint(c);
}

#if !SXB_LITE
void cmdGrace(Ctx& c) {
  float s = 0.0f;
  if (!text::parseDecimal(c.arg(1), s) || s < 1.0f || s > 120.0f) {
    fail(c, F("seconds allowed at 120 % load, 1..120"));
    return;
  }
  c.app.settings().tripTimeS = s;
  c.app.applySettings();
  c.out.print(F("A 20 % overload is now tolerated for "));
  fmt::fixed(c.out, s, 0);
  c.out.println(F(" s (shorter for bigger overloads)"));
  unsavedHint(c);
}
#endif  // !SXB_LITE

void cmdSupply(Ctx& c) {
  if (names::equals(c.arg(1), F("auto"))) {
    c.app.setSupplyOverride(SupplyOverride::Auto);
    c.out.println(F("Supply source follows the changeover input (D3)"));
  } else if (names::equals(c.arg(1), F("grid"))) {
    c.app.setSupplyOverride(SupplyOverride::Grid);
    c.out.println(F("Forced: on mains"));
  } else if (names::equals(c.arg(1), F("inverter")) || names::equals(c.arg(1), F("backup"))) {
    c.app.setSupplyOverride(SupplyOverride::Backup);
    c.out.println(F("Forced: on inverter"));
  } else {
    badUsage(c);
  }
}

void cmdTime(Ctx& c) {
  uint16_t minute = 0;
  if (!text::parseClock(c.arg(1), minute)) {
    badUsage(c);
    return;
  }
  c.app.setClock(static_cast<uint32_t>(minute) * 60UL);
  c.out.print(F("Clock set to "));
  fmt::clock(c.out, minute);
  c.out.println(c.app.rtcPresent() ? F(" (RTC updated)") : F(" (no RTC: lost at reset)"));
}

#if !SXB_LITE
void cmdTod(Ctx& c) {
  Settings& st = c.app.settings();
  bool b = false;
  if (c.argc == 2 && text::parseBool(c.arg(1), b)) {
    st.set(sysflag::kTodEnabled, b);
  } else if (c.argc == 3 && names::equals(c.arg(1), F("peak"))) {
    if (!text::parseClockRange(c.arg(2), st.tou.peakStartMin, st.tou.peakEndMin)) {
      badUsage(c);
      return;
    }
  } else if (c.argc == 3 && names::equals(c.arg(1), F("solar"))) {
    if (!text::parseClockRange(c.arg(2), st.tou.solarStartMin, st.tou.solarEndMin)) {
      badUsage(c);
      return;
    }
  } else if (c.argc != 1) {
    badUsage(c);
    return;
  }
  if (c.argc > 1) c.app.applySettings();
  c.out.print(F("Time-of-Day deferral "));
  c.out.print(st.has(sysflag::kTodEnabled) ? F("ON") : F("OFF"));
  c.out.print(F("   peak "));
  printWindow(c, st.tou.peakStartMin, st.tou.peakEndMin);
  c.out.print(F("   solar "));
  printWindow(c, st.tou.solarStartMin, st.tou.solarEndMin);
  c.out.println();
  if (!c.app.clock().isSet()) c.out.println(F("Clock not set: deferral is inactive until 'time HH:MM'"));
  if (c.argc > 1) unsavedHint(c);
}
#endif  // !SXB_LITE

void cmdSpeed(Ctx& c) {
  uint32_t k = 0;
  if (!text::parseUnsigned(c.arg(1), k) || k < 1 || k > 60) {
    fail(c, F("speed is 1 (real time) .. 60"));
    return;
  }
  c.app.settings().timeScale = static_cast<uint8_t>(k);
  c.app.applySettings();
  c.out.print(F("Policy timers (restart delays, back-off, max off-time) now run x"));
  c.out.println(k);
  unsavedHint(c);
}

void cmdCal(Ctx& c) {
  Settings& st = c.app.settings();
  float v = 0.0f;
  if (c.argc == 1) {
    c.out.print(F("Current: zero "));
    fmt::fixed(c.out, st.cal.zeroCounts, 1);
    c.out.print(F(" counts, gain "));
    fmt::fixed(c.out, st.cal.ampsPerCount * 1000.0f, 2);
    c.out.print(F(" mA/count (= "));
    fmt::fixed(c.out, (5000.0f / 1023.0f) / st.cal.ampsPerCount, 0);
    c.out.println(F(" mV/A)"));
    c.out.print(F("Voltage: "));
    fmt::fixed(c.out, st.cal.voltsPerCount * 1000.0f, 2);
    c.out.print(F(" mV/count, nominal "));
    fmt::fixed(c.out, st.nominalVoltage, 1);
    c.out.println(F(" V"));
    return;
  }
  if (names::equals(c.arg(1), F("zero"))) {
    if (c.app.calibrateZero(c.out)) unsavedHint(c);
  } else if (names::equals(c.arg(1), F("amps")) && text::parseDecimal(c.arg(2), v)) {
    if (c.app.calibrateAmps(v, c.out)) unsavedHint(c);
  } else if (names::equals(c.arg(1), F("volts")) && text::parseDecimal(c.arg(2), v)) {
    if (c.app.calibrateVolts(v, c.out)) unsavedHint(c);
  } else if (names::equals(c.arg(1), F("sensor"))) {
    uint32_t rating = 0;
    text::parseUnsigned(c.arg(2), rating);
    float mvPerA;
    if (rating == 5) {
      mvPerA = 185.0f;
    } else if (rating == 20) {
      mvPerA = 100.0f;
    } else if (rating == 30) {
      mvPerA = 66.0f;
    } else {
      fail(c, F("ACS712 variant is 5, 20 or 30 (amps, printed on the chip: 05B/20A/30A)"));
      return;
    }
    st.cal.ampsPerCount = (5.0f / 1023.0f) / (mvPerA / 1000.0f);
    c.app.applySettings();
    c.out.print(F("Nominal ACS712 sensitivity "));
    c.out.print(static_cast<unsigned>(mvPerA));
    c.out.println(F(" mV/A. For best accuracy follow with 'cal amps <multimeter reading>'."));
    unsavedHint(c);
  } else {
    badUsage(c);
  }
}

void cmdSim(Ctx& c) {
  App& app = c.app;
  if (c.argc == 2 && names::equals(c.arg(1), F("off"))) {
    for (uint8_t i = 0; i <= app.socketCount(); ++i) app.setVirtualLoad(i, 0.0f);
    c.out.println(F("All virtual loads removed."));
    return;
  }
  if (c.argc == 3) {
    float a = 0.0f;
    if (!text::parseDecimal(c.arg(2), a) || a < 0.0f || a > 20.0f) {
      fail(c, F("amps 0..20"));
      return;
    }
    uint8_t index = 0;
    if (!names::equals(c.arg(1), F("extra"))) {
      uint8_t s;
      if (!socketArg(c, 1, s)) return;
      index = static_cast<uint8_t>(s + 1);
    }
    app.setVirtualLoad(index, a);
  } else if (c.argc != 1) {
    badUsage(c);
    return;
  }
  c.out.print(F("Virtual loads (added to the measured current): extra "));
  fmt::fixed(c.out, app.virtualLoad(0), 2);
  c.out.print(F(" A"));
  for (uint8_t i = 0; i < app.socketCount(); ++i) {
    c.out.print(F(", S"));
    c.out.print(i + 1);
    c.out.print(' ');
    fmt::fixed(c.out, app.virtualLoad(static_cast<uint8_t>(i + 1)), 2);
  }
  c.out.println();
  c.out.println(F("A socket's virtual load only counts while that socket's relay is on."));
}

#if !SXB_LITE
void cmdLog(Ctx& c) {
  const EventLog& log = c.app.events();
  if (log.size() == 0) c.out.println(F("(no events yet)"));
  for (uint8_t i = 0; i < log.size(); ++i) c.app.printEvent(c.out, log.at(i));
  c.out.print(F("Since boot: "));
  c.out.print(log.count(EventType::Shed));
  c.out.print(F(" sheds, "));
  c.out.print(log.count(EventType::Restore));
  c.out.print(F(" restores, "));
  c.out.print(log.count(EventType::OverloadTrip) + log.count(EventType::HardTrip));
  c.out.print(F(" trips, "));
  c.out.print(log.count(EventType::Lockout));
  c.out.print(F(" lockouts, "));
  c.out.print(log.count(EventType::Deferred));
  c.out.println(F(" deferrals"));
}
#endif  // !SXB_LITE

void cmdFlag(Ctx& c, uint8_t flag, const __FlashStringHelper* what) {
  bool b = false;
  if (!boolArg(c, 1, b)) return;
  c.app.settings().set(flag, b);
  c.app.applySettings();
  c.out.print(what);
  c.out.println(b ? F(" on") : F(" off"));
}

void cmdTelemetry(Ctx& c) { cmdFlag(c, sysflag::kTelemetry, F("Telemetry")); }
#if !SXB_LITE
void cmdBuzzer(Ctx& c) { cmdFlag(c, sysflag::kBuzzer, F("Buzzer")); }
void cmdBackupDefer(Ctx& c) { cmdFlag(c, sysflag::kBackupDefers, F("Hold deferrable loads on inverter")); }
#endif  // !SXB_LITE

void cmdSave(Ctx& c) {
  if (c.app.saveSettings()) {
    c.out.print(F("Saved "));
    c.out.print(static_cast<unsigned>(sizeof(Settings)));
    c.out.println(F(" bytes to EEPROM (learned currents stored as expected currents)."));
  } else {
    fail(c, F("EEPROM write failed"));
  }
}

#if !SXB_LITE
void cmdLoad(Ctx& c) {
  switch (c.app.reloadSettingsFromEeprom()) {
    case SettingsStore::LoadResult::Loaded: c.out.println(F("Settings loaded.")); break;
    case SettingsStore::LoadResult::Repaired: c.out.println(F("Settings loaded; out-of-range values were clamped.")); break;
    case SettingsStore::LoadResult::Blank: c.out.println(F("Nothing saved yet: factory defaults in use.")); break;
    case SettingsStore::LoadResult::Corrupt: c.out.println(F("Saved image was corrupt: factory defaults in use.")); break;
  }
}
#endif  // !SXB_LITE

void cmdDefaults(Ctx& c) {
  c.app.factoryDefaults();
  c.out.println(F("Factory defaults restored (sensor zero kept). 'save' to make it permanent."));
}

#if !SXB_LITE
void cmdInfo(Ctx& c) {
  c.out.print(F("Smart Extension Board firmware "));
  c.out.println(F(SXB_FIRMWARE_VERSION));
  c.out.print(F("Board     "));
  c.out.println(platform::boardName());
  c.out.print(F("Sockets   "));
  c.out.print(c.app.socketCount());
  c.out.print(F("   settings "));
  c.out.print(static_cast<unsigned>(sizeof(Settings)));
  c.out.print(F(" B   free RAM "));
  const int ram = platform::freeMemory();
  if (ram >= 0) {
    c.out.print(ram);
    c.out.println(F(" B"));
  } else {
    c.out.println(F("n/a"));
  }
  c.out.print(F("LCD       "));
  c.out.println(c.app.lcdPresent() ? F("found") : F("not found (headless)"));
  c.out.print(F("RTC       "));
  c.out.println(c.app.rtcPresent() ? F("DS3231") : F("none"));
  c.out.print(F("Uptime    "));
  c.out.print(c.now / 1000UL);
  c.out.println(F(" s"));
}
#endif  // !SXB_LITE

// ---------------------------------------------------------------- the table

#define SXB_COMMAND(id, nameText, usageText, helpText) \
  const char kName_##id[] PROGMEM = nameText;          \
  const char kUsage_##id[] PROGMEM = usageText;        \
  const char kHelp_##id[] PROGMEM = helpText;

SXB_COMMAND(help, "help", "", "this list")
SXB_COMMAND(qm, "?", "", "")
SXB_COMMAND(status, "status", "", "load, budget, clock, and the socket table")
SXB_COMMAND(sockets, "sockets", "", "socket table only")
SXB_COMMAND(ls, "ls", "", "")
SXB_COMMAND(on, "on", "<n> [minutes]", "force socket on (with minutes: timed boost)")
SXB_COMMAND(off, "off", "<n>", "keep socket off")
SXB_COMMAND(autom, "auto", "<n>", "return socket to automatic control")
SXB_COMMAND(ack, "ack", "", "clear lockouts (same as a long button press)")
SXB_COMMAND(set, "set", "<n> <field> <value>", "name|class|prio|rated|essential|defer|enabled")
SXB_COMMAND(budget, "budget", "[grid|inverter <amps>]", "show / set the load budgets")
#if !SXB_LITE
SXB_COMMAND(grace, "grace", "<seconds>", "time tolerated at 120 % load")
#endif
SXB_COMMAND(supply, "supply", "auto|grid|inverter", "override the mains/inverter input")
#if !SXB_LITE
SXB_COMMAND(invdefer, "invdefer", "on|off", "hold deferrable loads while on inverter")
#endif
SXB_COMMAND(time, "time", "<HH:MM>", "set the clock (and RTC if fitted)")
#if !SXB_LITE
SXB_COMMAND(tod, "tod", "[on|off | peak|solar HH:MM-HH:MM]", "Time-of-Day tariff windows")
#endif
SXB_COMMAND(speed, "speed", "<1-60>", "demo time-scale for policy timers")
SXB_COMMAND(cal, "cal", "[zero | amps <A> | volts <V> | sensor 5|20|30]", "sensor calibration")
SXB_COMMAND(sim, "sim", "[<n>|extra <amps> | off]", "virtual loads for demonstrations")
#if !SXB_LITE
SXB_COMMAND(log, "log", "", "recent events")
#endif
SXB_COMMAND(telemetry, "telemetry", "on|off", "JSON stream for tools/live_monitor.py")
#if !SXB_LITE
SXB_COMMAND(buzzer, "buzzer", "on|off", "audible alarms")
#endif
SXB_COMMAND(save, "save", "", "store settings in EEPROM")
#if !SXB_LITE
SXB_COMMAND(load, "load", "", "reload settings from EEPROM")
#endif
SXB_COMMAND(defaults, "defaults", "", "factory settings")
#if !SXB_LITE
SXB_COMMAND(info, "info", "", "firmware, board and memory")
#endif

#define SXB_ROW(id, fn) {kName_##id, fn, kUsage_##id, kHelp_##id}

const Command kCommands[] PROGMEM = {
    SXB_ROW(help, cmdHelp),
    SXB_ROW(qm, cmdHelp),
    SXB_ROW(status, cmdStatus),
    SXB_ROW(sockets, cmdSockets),
    SXB_ROW(ls, cmdSockets),
    SXB_ROW(on, cmdOn),
    SXB_ROW(off, cmdOff),
    SXB_ROW(autom, cmdAuto),
    SXB_ROW(ack, cmdAck),
    SXB_ROW(set, cmdSet),
    SXB_ROW(budget, cmdBudget),
#if !SXB_LITE
    SXB_ROW(grace, cmdGrace),
#endif
    SXB_ROW(supply, cmdSupply),
#if !SXB_LITE
    SXB_ROW(invdefer, cmdBackupDefer),
#endif
    SXB_ROW(time, cmdTime),
#if !SXB_LITE
    SXB_ROW(tod, cmdTod),
#endif
    SXB_ROW(speed, cmdSpeed),
    SXB_ROW(cal, cmdCal),
    SXB_ROW(sim, cmdSim),
#if !SXB_LITE
    SXB_ROW(log, cmdLog),
#endif
    SXB_ROW(telemetry, cmdTelemetry),
#if !SXB_LITE
    SXB_ROW(buzzer, cmdBuzzer),
#endif
    SXB_ROW(save, cmdSave),
#if !SXB_LITE
    SXB_ROW(load, cmdLoad),
#endif
    SXB_ROW(defaults, cmdDefaults),
#if !SXB_LITE
    SXB_ROW(info, cmdInfo),
#endif
};
constexpr uint8_t kCommandCount = sizeof(kCommands) / sizeof(kCommands[0]);

void loadCommand(uint8_t i, Command& out) { platform::flashCopy(&out, &kCommands[i], sizeof(Command)); }

void cmdHelp(Ctx& c) {
  c.out.println(F("Commands (sockets are numbered from 1):"));
  for (uint8_t i = 0; i < kCommandCount; ++i) {
    Command cmd;
    loadCommand(i, cmd);
    if (platform::flashByte(cmd.help) == '\0') continue;  // alias
    char name[12];
    char usage[44];
    names::copy(name, sizeof name, FS(cmd.name));
    names::copy(usage, sizeof usage, FS(cmd.usage));
    c.out.print(F("  "));
    c.out.print(name);
    c.out.print(' ');
    fmt::padded(c.out, usage, static_cast<uint8_t>(44 - strlen(name)));
    c.out.println(FS(cmd.help));
  }
}

}  // namespace

// ---------------------------------------------------------------- Cli

void Cli::poll() {
  while (io_.available() > 0) {
    const int ch = io_.read();
    if (ch < 0) break;
    if (ch == '\r' || ch == '\n') {
      if (overflow_) {
        io_.println(F("error: line too long"));
      } else if (len_ > 0) {
        line_[len_] = '\0';
        execute(line_);
      }
      len_ = 0;
      overflow_ = false;
    } else if (ch == 8 || ch == 127) {  // backspace / delete
      if (len_) --len_;
    } else if (len_ < kLineMax - 1) {
      line_[len_++] = static_cast<char>(ch);
    } else {
      overflow_ = true;
    }
  }
}

void Cli::execute(char* line) {
  char* argv[kMaxArgs];
  uint8_t argc = 0;
  for (char* p = line; *p && argc < kMaxArgs;) {
    while (*p == ' ' || *p == '\t') *p++ = '\0';
    if (!*p) break;
    argv[argc++] = p;
    while (*p && *p != ' ' && *p != '\t') ++p;
  }
  if (argc == 0) return;

  for (uint8_t i = 0; i < kCommandCount; ++i) {
    Command cmd;
    loadCommand(i, cmd);
    if (names::equals(argv[0], FS(cmd.name))) {
      Ctx ctx{app_, io_, argc, argv, millis(), &cmd};
      cmd.fn(ctx);
      return;
    }
  }
  io_.print(F("Unknown command '"));
  io_.print(argv[0]);
  io_.println(F("'. Type 'help'."));
}

}  // namespace sxb
