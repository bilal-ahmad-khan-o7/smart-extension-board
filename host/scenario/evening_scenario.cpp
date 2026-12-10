// Runs the real firmware core through a scripted "Indian evening" on the
// simulated board and writes a CSV trace (plotted in docs/img/evening_scenario.drawio.svg).
//
// Demo time-scale x10, grid budget 1.0 A, inverter budget 0.6 A.
//   0 s   mains returns after a power cut: soft start, fridge waits 18 s
//  35 s   overhead tank full, pump stops -> geyser now fits and is restored
//  60 s   pump restarted -> 120 % load -> warning beeps -> geyser shed
//  95 s   pump stops -> geyser back
// 120 s   18:00, peak tariff -> geyser and pump deferred
// 150 s   power cut, house on inverter -> 0.6 A budget
// 190 s   mains back
// 200 s   "boost geyser 1 min" for a bath, despite the peak tariff
// 260 s   boost over -> geyser deferred again

#include <cstdio>

#include "../BoardSim.h"
#include "core/TimeOfDay.h"

using namespace sxb;

namespace {

const char* eventText(const Event& e) {
  switch (e.type) {
    case EventType::Restore: return "restore";
    case EventType::Shed: return "shed";
    case EventType::Deferred: return "defer";
    case EventType::Resumed: return "resume";
    case EventType::OverloadWarning: return "warning";
    case EventType::OverloadTrip: return "trip";
    case EventType::HardTrip: return "hard-trip";
    case EventType::SupplyBackup: return "on-inverter";
    case EventType::SupplyGrid: return "mains-back";
    case EventType::TariffChange: return "tariff";
    case EventType::ManualStep: return "manual-step";
    case EventType::ModeChange: return "mode";
    case EventType::Lockout: return "lockout";
    case EventType::Rotation: return "rotation";
    default: return nullptr;
  }
}

}  // namespace

int main(int argc, char** argv) {
  const char* path = argc > 1 ? argv[1] : "evening_scenario.csv";
  FILE* f = std::fopen(path, "w");
  if (!f) {
    std::perror(path);
    return 1;
  }

  sim::BoardSim b;
  b.noiseA = 0.015f;
  WallClock clock;
  clock.set(17 * 3600UL + 58 * 60UL, 0);  // 17:58:00

  std::fprintf(f, "t_s,clock_min,current_a,budget_a,heat,level,supply,tariff,s1,s2,s3,s4,event\n");

  size_t seen = 0;
  b.behaviour = [&](sim::BoardSim& s) {
    const uint32_t t = s.now();
    clock.tick(t);
    s.lm.setTariffBand(classifyTariff(s.settings.tou, true, clock.minuteOfDay(t)), t);
    if (t == 35000) s.app[2].switchedOn = false;
    if (t == 60000) s.app[2].switchedOn = true;
    if (t == 95000) s.app[2].switchedOn = false;
    if (t == 150000) s.lm.setSupplySource(SupplySource::Backup, t);
    if (t == 190000) s.lm.setSupplySource(SupplySource::Grid, t);
    if (t == 200000) s.lm.setSocketMode(1, SocketMode::ForceOn, t, 1);
  };
  b.observer = [&](const sim::BoardSim& s) {
    const LoadManager& lm = s.lm;
    std::fprintf(f, "%.1f,%u,%.3f,%.2f,%.3f,%u,%u,%u", s.now() / 1000.0,
                 clock.minuteOfDay(s.now()), lm.currentA(), lm.budgetA(),
                 lm.overload().heatFraction(), static_cast<unsigned>(lm.level()),
                 static_cast<unsigned>(lm.supplySource()), static_cast<unsigned>(lm.tariffBand()));
    for (uint8_t i = 0; i < 4; ++i) std::fprintf(f, ",%u", static_cast<unsigned>(lm.socket(i).state));
    std::fprintf(f, ",");
    // Attach any events raised in this step.
    bool first = true;
    for (; seen < s.events.size(); ++seen) {
      const Event& e = s.events[seen];
      const char* txt = eventText(e);
      if (!txt) continue;
      std::fprintf(f, "%s%s", first ? "" : "|", txt);
      if (e.socket != kNoSocket) std::fprintf(f, ":S%u", e.socket + 1);
      first = false;
    }
    std::fprintf(f, "\n");
  };

  b.begin();
  b.run(280000);
  std::fclose(f);

  std::printf("wrote %s (%u events)\n", path, static_cast<unsigned>(b.events.size()));
  for (const Event& e : b.events) {
    const char* txt = eventText(e);
    if (!txt || e.type == EventType::ManualStep) continue;
    std::printf("  %6.1f s  %-12s %s%u\n", e.timeMs / 1000.0, txt, e.socket == kNoSocket ? "" : "S",
                e.socket == kNoSocket ? 0u : e.socket + 1u);
  }
  return 0;
}
