// Unit tests for the small, self-contained modules of the firmware core.

#include <cmath>
#include <cstring>

#include "../TestHarness.h"
#include "core/Crc16.h"
#include "core/EnergyMeter.h"
#include "core/EventLog.h"
#include "core/OverloadDetector.h"
#include "core/Settings.h"
#include "core/SignalStats.h"
#include "core/TextFormat.h"
#include "core/TimeOfDay.h"

using namespace sxb;

// ------------------------------------------------------------- OverloadDetector

namespace {
// Seconds of constant load until the detector reaches Trip (or -1 if never within limitS).
double timeToTrip(float ratio, float tripTimeS = 10.0f, float limitS = 120.0f) {
  OverloadDetector d;
  d.configure(1.0f, tripTimeS, 1.5f, 1.6f);
  for (float t = 0.1f; t <= limitS; t += 0.1f) {
    if (d.update(ratio, 0.1f, false) == OverloadLevel::Trip) return t;
  }
  return -1.0;
}
}  // namespace

TEST(overload_trips_after_configured_time_at_120_percent) {
  EXPECT_NEAR(timeToTrip(1.2f), 10.0, 0.15);
}

TEST(overload_trip_time_is_inverse_to_severity) {
  EXPECT_NEAR(timeToTrip(1.1f), 21.0, 0.3);
  EXPECT_NEAR(timeToTrip(1.4f), 4.6, 0.15);
  EXPECT_TRUE(timeToTrip(1.1f) > timeToTrip(1.2f));
  EXPECT_TRUE(timeToTrip(1.2f) > timeToTrip(1.4f));
}

TEST(overload_never_trips_at_or_below_budget) {
  EXPECT_EQ(timeToTrip(1.0f), -1.0);
  EXPECT_EQ(timeToTrip(0.7f), -1.0);
}

TEST(overload_instant_trip_and_inrush_relaxation) {
  OverloadDetector d;
  d.configure(1.0f, 10.0f, 1.5f, 1.6f);
  EXPECT_TRUE(d.update(1.6f, 0.1f, false) == OverloadLevel::HardTrip);
  d.reset();
  // A pump starting at 1.6x is tolerated while its surge window is open...
  EXPECT_TRUE(d.update(1.6f, 0.1f, true) == OverloadLevel::Warning);
  // ...but not 2.5x.
  EXPECT_TRUE(d.update(2.5f, 0.1f, true) == OverloadLevel::HardTrip);
}

TEST(overload_short_surge_is_absorbed_and_cools_down) {
  OverloadDetector d;
  d.configure(1.0f, 10.0f, 1.5f, 1.6f);
  for (int i = 0; i < 15; ++i) d.update(1.4f, 0.1f, true);  // 1.5 s motor start
  EXPECT_TRUE(d.level() == OverloadLevel::Warning);
  EXPECT_TRUE(d.heatFraction() < 0.5f);
  for (int i = 0; i < 100; ++i) d.update(0.6f, 0.1f, false);
  EXPECT_TRUE(d.level() == OverloadLevel::Normal);
  EXPECT_NEAR(d.heat(), 0.0, 1e-6);
}

TEST(overload_seconds_to_trip_counts_down) {
  OverloadDetector d;
  d.configure(1.0f, 10.0f, 1.5f, 1.6f);
  d.update(1.2f, 0.1f, false);
  EXPECT_NEAR(d.secondsToTrip(), 9.9, 0.05);
  for (int i = 0; i < 50; ++i) d.update(1.2f, 0.1f, false);
  EXPECT_NEAR(d.secondsToTrip(), 4.9, 0.1);
  d.update(0.5f, 0.1f, false);
  EXPECT_TRUE(d.secondsToTrip() < 0.0f);
}

// ------------------------------------------------------------- Time of day

TEST(tod_windows_including_midnight_wrap) {
  EXPECT_TRUE(inWindow(18 * 60, 22 * 60, 19 * 60));
  EXPECT_FALSE(inWindow(18 * 60, 22 * 60, 22 * 60));  // end is exclusive
  EXPECT_TRUE(inWindow(22 * 60, 6 * 60, 23 * 60));
  EXPECT_TRUE(inWindow(22 * 60, 6 * 60, 2 * 60));
  EXPECT_FALSE(inWindow(22 * 60, 6 * 60, 12 * 60));
  EXPECT_FALSE(inWindow(600, 600, 600));  // empty window
}

TEST(tod_classification_peak_wins_over_solar) {
  TouConfig t{18 * 60, 22 * 60, 9 * 60, 17 * 60};
  EXPECT_TRUE(classifyTariff(t, false, 19 * 60) == TariffBand::Unknown);
  EXPECT_TRUE(classifyTariff(t, true, 19 * 60) == TariffBand::Peak);
  EXPECT_TRUE(classifyTariff(t, true, 12 * 60) == TariffBand::Solar);
  EXPECT_TRUE(classifyTariff(t, true, 7 * 60) == TariffBand::Normal);
  TouConfig overlap{12 * 60, 13 * 60, 9 * 60, 17 * 60};
  EXPECT_TRUE(classifyTariff(overlap, true, 12 * 60 + 30) == TariffBand::Peak);
}

TEST(wall_clock_survives_millis_wraparound) {
  WallClock c;
  const uint32_t nearWrap = 0xFFFFFFFFu - 5000u;  // 5 s before millis() overflows
  c.set(23 * 3600UL + 59 * 60UL, nearWrap);       // 23:59:00
  uint32_t t = nearWrap;
  for (int i = 0; i < 120; ++i) {  // two minutes, crossing both the wrap and midnight
    t += 1000;
    c.tick(t);
  }
  EXPECT_EQ(c.minuteOfDay(t), 1u);  // 00:01
  // and across many hours with hourly re-basing
  for (int i = 0; i < 5 * 3600; ++i) {
    t += 1000;
    c.tick(t);
  }
  EXPECT_EQ(c.minuteOfDay(t), 5u * 60u + 1u);
}

// ------------------------------------------------------------- Text helpers

TEST(format_fixed_point_values) {
  char b[16];
  text::formatFixed(b, sizeof b, 1.234f, 2);
  EXPECT_TRUE(std::strcmp(b, "1.23") == 0);
  text::formatFixed(b, sizeof b, 0.05f, 2);
  EXPECT_TRUE(std::strcmp(b, "0.05") == 0);
  text::formatFixed(b, sizeof b, -2.5f, 1, 6);
  EXPECT_TRUE(std::strcmp(b, "  -2.5") == 0);
  text::formatFixed(b, sizeof b, -0.001f, 2);
  EXPECT_TRUE(std::strcmp(b, "0.00") == 0);
  text::formatFixed(b, sizeof b, 12.0f, 0);
  EXPECT_TRUE(std::strcmp(b, "12") == 0);
  text::formatFixed(b, 4, 123.456f, 2);  // truncated safely
  EXPECT_EQ(std::strlen(b), 3u);
}

TEST(parse_numbers_and_times) {
  float f = 0;
  EXPECT_TRUE(text::parseDecimal("1.25", f));
  EXPECT_NEAR(f, 1.25, 1e-6);
  EXPECT_TRUE(text::parseDecimal("-0.5", f));
  EXPECT_NEAR(f, -0.5, 1e-6);
  EXPECT_FALSE(text::parseDecimal("1.2A", f));
  EXPECT_FALSE(text::parseDecimal(".", f));
  uint32_t u = 0;
  EXPECT_TRUE(text::parseUnsigned("42", u));
  EXPECT_EQ(u, 42u);
  EXPECT_FALSE(text::parseUnsigned("4x", u));
  uint16_t m = 0, e = 0;
  EXPECT_TRUE(text::parseClock("18:05", m));
  EXPECT_EQ(m, 18 * 60 + 5);
  EXPECT_FALSE(text::parseClock("24:00", m));
  EXPECT_FALSE(text::parseClock("7:5", m));
  EXPECT_TRUE(text::parseClockRange("22:00-06:30", m, e));
  EXPECT_EQ(m, 22 * 60);
  EXPECT_EQ(e, 6 * 60 + 30);
  char c[6];
  text::formatClock(c, 9 * 60 + 7);
  EXPECT_TRUE(std::strcmp(c, "09:07") == 0);
  bool on = false;
  EXPECT_TRUE(text::parseBool("ON", on) && on);
  EXPECT_TRUE(text::parseBool("no", on) && !on);
  EXPECT_TRUE(text::equalsIgnoreCase("Geyser", "gEYSER"));
}

// ------------------------------------------------------------- Settings / CRC

TEST(crc16_matches_reference_vector) {
  const char* s = "123456789";
  EXPECT_EQ(crc16(s, 9), 0x29B1);  // CRC-16/CCITT-FALSE check value
}

TEST(default_settings_are_already_sane) {
  Settings s;
  loadDefaultSettings(s);
  EXPECT_FALSE(sanitizeSettings(s));
  EXPECT_TRUE(s.socket[0].appliance == ApplianceClass::Compressor);
  EXPECT_TRUE(s.socket[3].has(socketflag::kEssential));
  EXPECT_TRUE(s.socket[1].has(socketflag::kDeferrable));
  EXPECT_FALSE(s.socket[4].has(socketflag::kEnabled));
}

TEST(sanitize_repairs_corrupt_settings) {
  Settings s;
  loadDefaultSettings(s);
  s.socket[1].priority = 0;
  s.socket[2].appliance = static_cast<ApplianceClass>(77);
  s.socket[0].name[kSocketNameLen] = 'X';
  s.gridBudgetA = NAN;
  s.timeScale = 0;
  s.tou.peakEndMin = 5000;
  s.cal.ampsPerCount = 0.0f;
  EXPECT_TRUE(sanitizeSettings(s));
  EXPECT_EQ(s.socket[1].priority, 1);
  EXPECT_TRUE(s.socket[2].appliance == ApplianceClass::General);
  EXPECT_EQ(s.socket[0].name[kSocketNameLen], '\0');
  EXPECT_NEAR(s.gridBudgetA, 1.0, 1e-6);
  EXPECT_EQ(s.timeScale, 1);
  EXPECT_EQ(s.tou.peakEndMin, 0);
  EXPECT_TRUE(s.cal.ampsPerCount > 0.0f);
  EXPECT_FALSE(sanitizeSettings(s));  // idempotent
}

// ------------------------------------------------------------- Signal statistics

TEST(signal_stats_dc_mean_and_ac_rms_of_50hz_sine) {
  SignalStats st;
  // 100 ms window sampled every 500 us = 200 samples = 5 full 50 Hz cycles.
  const double amplitude = 100.0, offset = 512.0, pi = 3.14159265358979;
  for (int k = 0; k < 200; ++k) {
    const double v = offset + amplitude * std::sin(2.0 * pi * 50.0 * k * 0.0005);
    st.add(static_cast<uint16_t>(std::lround(v)));
  }
  EXPECT_NEAR(st.mean(), offset, 0.6);
  EXPECT_NEAR(st.acRms(), amplitude / std::sqrt(2.0), 0.7);  // < 1 % error
  EXPECT_EQ(st.lowest(), 412);
  EXPECT_EQ(st.highest(), 612);

  st.reset();
  for (int k = 0; k < 100; ++k) st.add(520);
  EXPECT_NEAR(st.mean(), 520.0, 1e-6);
  EXPECT_NEAR(st.acRms(), 0.0, 1e-6);
}

// ------------------------------------------------------------- Event log & energy

TEST(event_log_keeps_the_latest_entries_in_order) {
  EventLog log;
  for (int i = 0; i < 20; ++i) log.push(i * 100u, EventType::Shed, 1, static_cast<int16_t>(i));
  EXPECT_EQ(log.size(), EventLog::kCapacity);
  EXPECT_EQ(log.at(0).value, 4);   // the oldest four were overwritten
  EXPECT_EQ(log.at(15).value, 19);
  EXPECT_EQ(log.count(EventType::Shed), 20);
  EXPECT_EQ(toCentiAmps(1.234f), 123);
  EXPECT_EQ(toCentiAmps(-0.5f), -50);
}

TEST(energy_accumulator_is_precise_for_tiny_increments) {
  EnergyAccumulator e;
  // 12 W for one hour in 100 ms steps = 36000 additions of 1.2 Ws.
  for (int i = 0; i < 36000; ++i) e.add(12.0f, 0.1f);
  EXPECT_NEAR(e.wattHours(), 12.0, 0.01);
}
