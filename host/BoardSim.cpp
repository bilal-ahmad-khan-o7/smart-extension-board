#include "BoardSim.h"

#include <cstddef>

namespace sim {

BoardSim::BoardSim() : lm(log) {
  sxb::loadDefaultSettings(settings);
  log.setListener(&BoardSim::onEvent, this);
  useDefaultAppliances();
}

void BoardSim::useDefaultAppliances() {
  app[0] = Appliance{0.15f, 3.0f, 1500, true};  // fridge stand-in (12 V fan / compressor)
  app[1] = Appliance{0.40f, 1.0f, 0, true};     // geyser stand-in (resistive)
  app[2] = Appliance{0.35f, 3.0f, 800, true};   // pump stand-in (12 V DC pump)
  app[3] = Appliance{0.30f, 1.5f, 200, true};   // router / TV (SMPS)
}

void BoardSim::begin() {
  events.clear();
  log.clear();
  for (uint8_t i = 0; i < sxb::kMaxSockets; ++i) {
    wasOn_[i] = false;
    onSince_[i] = 0;
  }
  lm.begin(settings, 4, now_);
}

void BoardSim::bootAllOn(float gridBudgetA) {
  settings.gridBudgetA = gridBudgetA;
  begin();
  run(25000);
}

float BoardSim::noise() {
  rng_ = rng_ * 1103515245u + 12345u;
  const float u = static_cast<float>((rng_ >> 8) & 0xFFFF) / 65535.0f;  // 0..1
  return (u * 2.0f - 1.0f) * noiseA;
}

float BoardSim::plantCurrent() const {
  float total = extraA;
  for (uint8_t i = 0; i < lm.socketCount(); ++i) {
    if (!lm.relayOn(i) || !app[i].switchedOn) continue;
    const bool surging = (now_ - onSince_[i]) < app[i].surgeMs;
    total += app[i].runA * (surging ? app[i].surgeFactor : 1.0f);
  }
  return total;
}

void BoardSim::step() {
  now_ += kStepMs;
  if (behaviour) behaviour(*this);

  sxb::Measurement m;
  m.currentA = plantCurrent() + noise();
  if (m.currentA < 0.0f) m.currentA = 0.0f;
  m.voltageV = voltage;
  m.valid = sensorOk;
  lm.update(m, now_);

  // Track relay edges so the plant knows when each surge started.
  for (uint8_t i = 0; i < lm.socketCount(); ++i) {
    const bool on = lm.relayOn(i);
    if (on && !wasOn_[i]) onSince_[i] = now_;
    wasOn_[i] = on;
  }
  if (observer) observer(*this);
}

void BoardSim::run(uint32_t ms) {
  const uint32_t steps = ms / kStepMs;
  for (uint32_t i = 0; i < steps; ++i) step();
}

std::vector<sxb::Event> BoardSim::eventsOf(sxb::EventType t) const {
  std::vector<sxb::Event> out;
  for (const auto& e : events) {
    if (e.type == t) out.push_back(e);
  }
  return out;
}

int BoardSim::firstEvent(sxb::EventType t, uint32_t fromMs, uint8_t socket) const {
  for (std::size_t i = 0; i < events.size(); ++i) {
    const auto& e = events[i];
    if (e.type != t || e.timeMs < fromMs) continue;
    if (socket != sxb::kNoSocket && e.socket != socket) continue;
    return static_cast<int>(i);
  }
  return -1;
}

void BoardSim::onEvent(const sxb::Event& e, void* ctx) {
  static_cast<BoardSim*>(ctx)->events.push_back(e);
}

}  // namespace sim
