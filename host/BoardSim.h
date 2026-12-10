/**
 * @file BoardSim.h
 * @brief A virtual extension board for host-side tests and scenario runs.
 *
 * Wraps the real firmware core (LoadManager & co.) and replaces the hardware
 * with a simple electrical model: each socket has an appliance with a running
 * current, an optional start-up surge, and its own on/off switch. The
 * simulated ACS712 reports the sum of whatever is energised.
 */
#pragma once

#include <functional>
#include <vector>

#include "core/EventLog.h"
#include "core/LoadManager.h"
#include "core/Settings.h"

namespace sim {

struct Appliance {
  float runA = 0.0f;         ///< running current when its own switch is on
  float surgeFactor = 1.0f;  ///< start-up current multiplier
  uint16_t surgeMs = 0;      ///< how long the surge lasts
  bool switchedOn = true;    ///< the appliance's own switch (manual)
};

class BoardSim {
 public:
  static constexpr uint32_t kStepMs = 100;  ///< matches the firmware's measurement window

  BoardSim();

  /// Default demo loads: fridge 0.15 A, geyser 0.40 A, pump 0.35 A, router 0.30 A.
  void useDefaultAppliances();

  /// Start the controller (call after editing `settings`).
  void begin();

  /// Boot with a generous budget so all four sockets come on, then run until settled.
  void bootAllOn(float gridBudgetA = 1.4f);

  void step();
  void run(uint32_t ms);

  float plantCurrent() const;
  uint32_t now() const { return now_; }

  /// Events of one type, in order.
  std::vector<sxb::Event> eventsOf(sxb::EventType t) const;
  /// Index (into events) of the first event of a type at or after `fromMs`, or -1.
  int firstEvent(sxb::EventType t, uint32_t fromMs = 0, uint8_t socket = sxb::kNoSocket) const;

  sxb::Settings settings;
  sxb::EventLog log;
  sxb::LoadManager lm;
  Appliance app[sxb::kMaxSockets];
  float extraA = 0.0f;   ///< current drawn outside any managed socket's estimate
  float noiseA = 0.0f;   ///< +/- uniform measurement noise
  bool sensorOk = true;  ///< false simulates a disconnected/implausible sensor
  float voltage = 12.0f;
  std::vector<sxb::Event> events;
  /// Called before every measurement; lets a test script behaviour.
  std::function<void(BoardSim&)> behaviour;
  /// Called after every control step.
  std::function<void(const BoardSim&)> observer;

 private:
  static void onEvent(const sxb::Event& e, void* ctx);
  float noise();

  uint32_t now_ = 0;
  uint32_t rng_ = 12345;
  bool wasOn_[sxb::kMaxSockets] = {};
  uint32_t onSince_[sxb::kMaxSockets] = {};
};

}  // namespace sim
