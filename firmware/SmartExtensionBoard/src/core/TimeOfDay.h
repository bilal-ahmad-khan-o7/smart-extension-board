/**
 * @file TimeOfDay.h
 * @brief Wall clock and Time-of-Day (ToD) tariff classification.
 *
 * Indian DISCOMs are moving domestic consumers to ToD tariffs as smart
 * meters are installed (Electricity (Rights of Consumers) Amendment Rules,
 * 2023): the peak-hour rate must be at least 1.10x the normal rate for
 * domestic users, and 8 "solar hours" a day are cheaper. Exact windows are
 * set by each state commission, so they are configurable here.
 */
#pragma once

#include <stdint.h>

#include "Settings.h"
#include "Types.h"

namespace sxb {

/**
 * Seconds-of-day clock built on a millisecond tick.
 * It survives millis() wrap-around (every 49.7 days) by re-basing hourly.
 * The time comes from a DS3231 module if fitted, otherwise from the console.
 */
class WallClock {
 public:
  void set(uint32_t secondsOfDay, uint32_t nowMs) {
    baseS_ = secondsOfDay % 86400UL;
    baseMs_ = nowMs;
    set_ = true;
  }
  void invalidate() { set_ = false; }
  bool isSet() const { return set_; }

  /// Call regularly (e.g. every loop) to keep the base fresh.
  void tick(uint32_t nowMs) {
    const uint32_t elapsed = nowMs - baseMs_;
    if (elapsed >= 3600000UL) {
      const uint32_t s = elapsed / 1000UL;
      baseS_ = (baseS_ + s) % 86400UL;
      baseMs_ += s * 1000UL;
    }
  }

  uint32_t secondsOfDay(uint32_t nowMs) const {
    return (baseS_ + (nowMs - baseMs_) / 1000UL) % 86400UL;
  }
  uint16_t minuteOfDay(uint32_t nowMs) const {
    return static_cast<uint16_t>(secondsOfDay(nowMs) / 60UL);
  }

 private:
  uint32_t baseS_ = 0;
  uint32_t baseMs_ = 0;
  bool set_ = false;
};

/// True if `minute` lies in [start, end). Windows may wrap midnight; start == end is empty.
inline bool inWindow(uint16_t start, uint16_t end, uint16_t minute) {
  if (start == end) return false;
  if (start < end) return minute >= start && minute < end;
  return minute >= start || minute < end;
}

/// Peak takes precedence over solar if the windows overlap.
inline TariffBand classifyTariff(const TouConfig& tou, bool clockSet, uint16_t minute) {
  if (!clockSet) return TariffBand::Unknown;
  if (inWindow(tou.peakStartMin, tou.peakEndMin, minute)) return TariffBand::Peak;
  if (inWindow(tou.solarStartMin, tou.solarEndMin, minute)) return TariffBand::Solar;
  return TariffBand::Normal;
}

}  // namespace sxb
