#include "Names.h"

#include "../hal/Platform.h"

namespace sxb {
namespace names {

namespace {

template <size_t N>
const __FlashStringHelper* pick(const char* const (&table)[N], uint8_t index) {
  if (index >= N) index = 0;
  return reinterpret_cast<const __FlashStringHelper*>(platform::flashPtr(&table[index]));
}

// ---- appliance classes (also the words accepted by `set <n> class ...`)
const char kApGeneral[] PROGMEM = "general";
const char kApHeater[] PROGMEM = "heater";
const char kApCompressor[] PROGMEM = "compressor";
const char kApMotor[] PROGMEM = "motor";
const char kApElectronics[] PROGMEM = "electronics";
const char kApLighting[] PROGMEM = "lighting";
const char* const kAppliances[] PROGMEM = {kApGeneral, kApHeater, kApCompressor,
                                           kApMotor, kApElectronics, kApLighting};

// ---- socket states
const char kStUnused[] PROGMEM = "----";
const char kStUserOff[] PROGMEM = "OFF ";
const char kStWaiting[] PROGMEM = "WAIT";
const char kStStarting[] PROGMEM = "STRT";
const char kStOn[] PROGMEM = " ON ";
const char kStShed[] PROGMEM = "SHED";
const char kStDeferred[] PROGMEM = "DEFR";
const char kStLocked[] PROGMEM = "LOCK";
const char kStFailSafe[] PROGMEM = "FAIL";
const char* const kStates[] PROGMEM = {kStUnused, kStUserOff, kStWaiting, kStStarting, kStOn,
                                       kStShed,   kStDeferred, kStLocked, kStFailSafe};

const char kSsUnused[] PROGMEM = "--";
const char kSsUserOff[] PROGMEM = "OF";
const char kSsWaiting[] PROGMEM = "WT";
const char kSsStarting[] PROGMEM = "ST";
const char kSsOn[] PROGMEM = "ON";
const char kSsShed[] PROGMEM = "SH";
const char kSsDeferred[] PROGMEM = "DF";
const char kSsLocked[] PROGMEM = "LK";
const char kSsFailSafe[] PROGMEM = "FS";
const char* const kStatesShort[] PROGMEM = {kSsUnused, kSsUserOff, kSsWaiting,
                                            kSsStarting, kSsOn, kSsShed,
                                            kSsDeferred, kSsLocked, kSsFailSafe};

// ---- modes
const char kMoAuto[] PROGMEM = "auto";
const char kMoOn[] PROGMEM = "forced on";
const char kMoOff[] PROGMEM = "forced off";
const char* const kModes[] PROGMEM = {kMoAuto, kMoOn, kMoOff};

// ---- tariff bands
const char kTbUnknown[] PROGMEM = "----";
const char kTbSolar[] PROGMEM = "SOLR";
const char kTbNormal[] PROGMEM = "NORM";
const char kTbPeak[] PROGMEM = "PEAK";
const char* const kTariffs[] PROGMEM = {kTbUnknown, kTbSolar, kTbNormal, kTbPeak};

// ---- supply
const char kSuGrid[] PROGMEM = "GRID";
const char kSuBackup[] PROGMEM = "INVT";
const char* const kSupplies[] PROGMEM = {kSuGrid, kSuBackup};

// ---- overload levels
const char kLvNormal[] PROGMEM = "NORMAL";
const char kLvWarning[] PROGMEM = "WARNING";
const char kLvTrip[] PROGMEM = "TRIP";
const char kLvHard[] PROGMEM = "HARD TRIP";
const char* const kLevels[] PROGMEM = {kLvNormal, kLvWarning, kLvTrip, kLvHard};

// ---- events (order must match EventType)
const char kEvBoot[] PROGMEM = "BOOT";
const char kEvRestore[] PROGMEM = "RESTORE";
const char kEvShed[] PROGMEM = "SHED";
const char kEvRotation[] PROGMEM = "ROTATE";
const char kEvLockout[] PROGMEM = "LOCKOUT";
const char kEvDeferred[] PROGMEM = "DEFER";
const char kEvResumed[] PROGMEM = "RESUME";
const char kEvWarning[] PROGMEM = "OVERLOAD";
const char kEvTrip[] PROGMEM = "TRIP";
const char kEvHardTrip[] PROGMEM = "HARD-TRIP";
const char kEvCannotShed[] PROGMEM = "REDUCE-LOAD";
const char kEvGrid[] PROGMEM = "MAINS";
const char kEvBackup[] PROGMEM = "INVERTER";
const char kEvTariff[] PROGMEM = "TARIFF";
const char kEvManual[] PROGMEM = "MANUAL";
const char kEvLearned[] PROGMEM = "LEARNED";
const char kEvSensorFault[] PROGMEM = "SENSOR-FAULT";
const char kEvSensorOk[] PROGMEM = "SENSOR-OK";
const char kEvAck[] PROGMEM = "ACK";
const char kEvMode[] PROGMEM = "MODE";
const char* const kEvents[] PROGMEM = {
    kEvBoot,     kEvRestore,  kEvShed,       kEvRotation, kEvLockout,
    kEvDeferred, kEvResumed,  kEvWarning,    kEvTrip,     kEvHardTrip,
    kEvCannotShed, kEvGrid,   kEvBackup,     kEvTariff,   kEvManual,
    kEvLearned,  kEvSensorFault, kEvSensorOk, kEvAck,     kEvMode};

static_assert(sizeof(kEvents) / sizeof(kEvents[0]) == static_cast<size_t>(EventType::Count),
              "event name table out of sync with EventType");
static_assert(sizeof(kStates) / sizeof(kStates[0]) == static_cast<size_t>(SocketState::Count),
              "state name table out of sync with SocketState");
static_assert(sizeof(kAppliances) / sizeof(kAppliances[0]) ==
                  static_cast<size_t>(ApplianceClass::Count),
              "appliance name table out of sync with ApplianceClass");

char lower(char c) { return (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c; }

}  // namespace

const __FlashStringHelper* appliance(ApplianceClass c) { return pick(kAppliances, static_cast<uint8_t>(c)); }
const __FlashStringHelper* state(SocketState s) { return pick(kStates, static_cast<uint8_t>(s)); }
const __FlashStringHelper* stateShort(SocketState s) { return pick(kStatesShort, static_cast<uint8_t>(s)); }
const __FlashStringHelper* mode(SocketMode m) { return pick(kModes, static_cast<uint8_t>(m)); }
const __FlashStringHelper* tariff(TariffBand b) { return pick(kTariffs, static_cast<uint8_t>(b)); }
const __FlashStringHelper* supply(SupplySource s) { return pick(kSupplies, static_cast<uint8_t>(s)); }
const __FlashStringHelper* level(OverloadLevel l) { return pick(kLevels, static_cast<uint8_t>(l)); }
const __FlashStringHelper* event(EventType e) { return pick(kEvents, static_cast<uint8_t>(e)); }

bool parseAppliance(const char* text, ApplianceClass& out) {
  for (uint8_t i = 0; i < static_cast<uint8_t>(ApplianceClass::Count); ++i) {
    if (equals(text, appliance(static_cast<ApplianceClass>(i)))) {
      out = static_cast<ApplianceClass>(i);
      return true;
    }
  }
  return false;
}

bool equals(const char* ram, const __FlashStringHelper* flash) {
  const char* f = reinterpret_cast<const char*>(flash);
  for (;; ++ram, ++f) {
    const char a = lower(*ram);
    const char b = lower(platform::flashByte(f));
    if (a != b) return false;
    if (a == '\0') return true;
  }
}

uint8_t copy(char* dst, uint8_t capacity, const __FlashStringHelper* src) {
  const char* f = reinterpret_cast<const char*>(src);
  uint8_t n = 0;
  while (n + 1 < capacity) {
    const char c = platform::flashByte(f + n);
    if (!c) break;
    dst[n++] = c;
  }
  if (capacity) dst[n] = '\0';
  return n;
}

}  // namespace names
}  // namespace sxb
