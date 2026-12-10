/**
 * @file LoadManager.h
 * @brief The decision-making core: which sockets get power, and when.
 *
 * Inputs (once per 100 ms measurement window):
 *   - total current through the board,
 *   - supply source (grid / inverter backup) -> which budget applies,
 *   - Time-of-Day tariff band,
 *   - user overrides (on / off / boost / acknowledge).
 * Output: the desired state of every relay.
 *
 * Policy in one paragraph:
 *   At power-up sockets are brought on one at a time, most important first,
 *   and a fridge waits out its compressor restart delay (power may have just
 *   come back after a cut). While running, the overload detector gives the
 *   user a grace period (with a rising beep) to switch something off. If the
 *   overload persists, the controller sheds the *fewest, least important
 *   sockets that are actually drawing current* to get back under 90 % of the
 *   budget. Shed sockets come back only when the learned current fits in the
 *   headroom; one that keeps re-tripping waits twice as long each time and is
 *   locked out after three strikes. A fridge that has been off too long may
 *   displace lower-priority loads. Essential sockets are never shed.
 *
 * This class has no hardware dependency; App feeds it measurements and
 * copies relayOn() to the relay driver.
 */
#pragma once

#include "EventLog.h"
#include "LoadEstimator.h"
#include "OverloadDetector.h"
#include "Settings.h"
#include "Types.h"

namespace sxb {

struct Measurement {
  float currentA;  ///< total current through the board
  float voltageV;  ///< supply voltage (measured or nominal)
  bool valid;      ///< false if the sensor reading is implausible
};

struct SocketRuntime {
  SocketState state;
  SocketMode mode;
  bool relayOn;
  bool boosted;          ///< ForceOn with an expiry time
  uint8_t strikes;       ///< consecutive re-trips
  uint32_t stateSinceMs;
  uint32_t earliestStartMs;  ///< must not be energised before this time
  uint32_t lastOnMs;
  uint32_t boostUntilMs;
  float learnedA;  ///< typical running current (0 = never measured)
  float drawA;     ///< present estimated draw (0 if idle or off)
};

class LoadManager {
 public:
  explicit LoadManager(EventLog& log);

  /// Call once after the sensor has been zeroed. All sockets start off.
  void begin(const Settings& settings, uint8_t socketCount, uint32_t nowMs);

  /// One control step; call for every completed measurement window.
  void update(const Measurement& m, uint32_t nowMs);

  // ---- inputs -------------------------------------------------------------
  /// @param boostMinutes with ForceOn: revert to Auto after this many minutes (0 = never)
  void setSocketMode(uint8_t i, SocketMode mode, uint32_t nowMs, uint16_t boostMinutes = 0);
  /// Clear lockouts (button long-press or `ack`).
  bool acknowledge(uint32_t nowMs);
  void setSupplySource(SupplySource source, uint32_t nowMs);
  void setTariffBand(TariffBand band, uint32_t nowMs);
  /// Re-read the configuration after an edit (enable/disable, budgets, ...).
  void reloadSettings(uint32_t nowMs);
  /// Forget what was learned about a socket (e.g. a different appliance was plugged in).
  void forgetSocket(uint8_t i);

  // ---- observers ----------------------------------------------------------
  uint8_t socketCount() const { return count_; }
  const SocketRuntime& socket(uint8_t i) const { return rt_[i]; }
  bool relayOn(uint8_t i) const { return i < count_ && rt_[i].relayOn; }
  const OverloadDetector& overload() const { return overload_; }
  OverloadLevel level() const { return overload_.level(); }
  SupplySource supplySource() const { return supply_; }
  TariffBand tariffBand() const { return tariff_; }
  float budgetA() const;
  float currentA() const { return currentA_; }
  /// Measured current not explained by any socket's estimate.
  float unattributedA() const;
  bool sensorFault() const { return sensorFault_; }
  /// Over budget with nothing left that may be shed: the user must act.
  bool cannotShed() const { return cannotShed_; }
  bool anyLockedOut() const;
  /// An appliance is inside its start-up surge window (UI suppresses the warning beep).
  bool surgeWindowOpen() const { return anyStarting(); }
  /// Seconds until socket i may be energised (0 if allowed now).
  uint32_t secondsUntilAllowed(uint8_t i, uint32_t nowMs) const;
  /// Current a socket is expected to draw when running.
  float expectedNeed(uint8_t i) const;
  uint8_t lastShedSocket() const { return lastShedSocket_; }
  uint32_t lastShedMs() const { return lastShedMs_; }

 private:
  const SocketConfig& cfg(uint8_t i) const { return settings_->socket[i]; }
  uint32_t scaledMs(uint32_t seconds) const;
  bool isProtected(uint8_t i) const;
  bool isStarved(uint8_t i, uint32_t nowMs) const;
  bool inMinOn(uint8_t i, uint32_t nowMs) const;
  bool deferralActive(uint8_t i) const;
  bool anyStarting() const;
  float expectedDraw(uint8_t i) const;

  void setState(uint8_t i, SocketState s, uint32_t nowMs);
  void switchOn(uint8_t i, uint32_t nowMs);
  void switchOff(uint8_t i, SocketState next, uint32_t nowMs);
  void shedSocket(uint8_t i, uint32_t nowMs, bool countStrike);

  bool trackSensorHealth(const Measurement& m, uint32_t nowMs);
  void enterFailSafe(uint32_t nowMs);
  void exitFailSafe(uint32_t nowMs);
  void serviceTimers(uint32_t nowMs);
  void reportLevelChange(OverloadLevel before, OverloadLevel after, uint32_t nowMs);
  void learn(float currentA, uint32_t nowMs);
  void attributeStep(float stepA, uint32_t nowMs);
  void applyDeferral(uint32_t nowMs);
  void respondToOverload(OverloadLevel lvl, uint32_t nowMs);
  bool shedFor(float excessA, uint32_t nowMs, bool countStrikes);
  void planRestore(uint32_t nowMs);
  float reservedFor(uint8_t i, uint32_t nowMs) const;
  bool tryRotation(uint8_t starved, float deficitA, uint32_t nowMs);

  uint8_t rankShedCandidates(uint8_t* out, uint32_t nowMs) const;
  uint8_t rankRestoreCandidates(uint8_t* out, uint32_t nowMs) const;
  bool shedsBefore(uint8_t a, uint8_t b, uint32_t nowMs) const;
  bool restoresBefore(uint8_t a, uint8_t b, uint32_t nowMs) const;

  EventLog& log_;
  const Settings* settings_ = nullptr;
  uint8_t count_ = 0;
  SocketRuntime rt_[kMaxSockets];

  OverloadDetector overload_;
  SwitchLearner learner_;
  StepDetector steps_;

  SupplySource supply_ = SupplySource::Grid;
  TariffBand tariff_ = TariffBand::Unknown;
  bool supplyDropPending_ = false;
  bool warningReported_ = false;
  bool sensorFault_ = false;
  bool cannotShed_ = false;
  uint8_t badWindows_ = 0;
  uint8_t goodWindows_ = 0;
  uint8_t switchesThisStep_ = 0;
  uint8_t lastShedSocket_ = kNoSocket;
  uint32_t lastUpdateMs_ = 0;
  uint32_t lastSwitchMs_ = 0;
  uint32_t lastShedMs_ = 0;
  float currentA_ = 0.0f;
  float reliefA_ = 0.0f;  ///< estimated current removed by switching during this step
};

}  // namespace sxb
