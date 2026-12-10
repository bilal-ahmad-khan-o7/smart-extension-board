/**
 * @file EventLog.h
 * @brief Small ring buffer of what the controller did and why.
 *
 * Every decision (shed, restore, lockout, ...) is recorded with a timestamp,
 * so the behaviour can be explained after the fact (`log` on the console).
 * A listener can be attached to print events as they happen.
 */
#pragma once

#include <stdint.h>

#include "Types.h"

namespace sxb {

enum class EventType : uint8_t {
  Boot = 0,
  Restore,          ///< socket re-energised (value: expected centiamps)
  Shed,             ///< socket shed (value: estimated centiamps relieved)
  Rotation,         ///< lower priorities shed to make room for a starved socket
  Lockout,          ///< socket locked out after repeated re-trips
  Deferred,         ///< deferrable socket held off (peak tariff / backup)
  Resumed,          ///< deferral ended
  OverloadWarning,  ///< load crossed the budget (value: centiamps)
  OverloadTrip,     ///< sustained overload, shedding (value: centiamps)
  HardTrip,         ///< gross overload, immediate shedding (value: centiamps)
  CannotShed,       ///< over budget and nothing left that may be shed
  SupplyGrid,       ///< switched to grid budget
  SupplyBackup,     ///< switched to inverter budget
  TariffChange,     ///< value: TariffBand
  ManualStep,       ///< unexplained current step (value: signed centiamps)
  LoadLearned,      ///< running current learned (value: centiamps)
  SensorFault,
  SensorOk,
  Acknowledged,
  ModeChange,       ///< value: SocketMode
  Count
};

struct Event {
  uint32_t timeMs;
  EventType type;
  uint8_t socket;  ///< 0-based, or kNoSocket
  int16_t value;   ///< meaning depends on type (see above)
};

class EventLog {
 public:
  typedef void (*Listener)(const Event& e, void* context);

  static constexpr uint8_t kCapacity = 16;

  void setListener(Listener listener, void* context) {
    listener_ = listener;
    context_ = context;
  }

  void push(uint32_t timeMs, EventType type, uint8_t socket = kNoSocket, int16_t value = 0);

  uint8_t size() const { return size_; }
  /// 0 = oldest retained event.
  const Event& at(uint8_t index) const;
  /// Total occurrences since boot (not limited by the ring size).
  uint16_t count(EventType type) const;
  void clear();

 private:
  Event buffer_[kCapacity] = {};
  uint16_t totals_[static_cast<uint8_t>(EventType::Count)] = {};
  uint8_t head_ = 0;  ///< next write position
  uint8_t size_ = 0;
  Listener listener_ = nullptr;
  void* context_ = nullptr;
};

/** Convert amps to the centiamp encoding used in Event::value (saturating). */
int16_t toCentiAmps(float amps);

}  // namespace sxb
