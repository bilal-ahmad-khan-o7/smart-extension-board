// Behavioural tests of the LoadManager against a simulated extension board.
//
// Default demo board (Settings defaults, time-scale x10):
//   S1 Fridge  compressor  prio 2   0.15 A  (restart delay 180 s -> 18 s demo)
//   S2 Geyser  heater      prio 8   0.40 A  deferrable
//   S3 Pump    motor       prio 6   0.35 A  deferrable, 3x surge for 0.8 s
//   S4 WiFi-TV electronics prio 1   0.30 A  essential

#include "../BoardSim.h"
#include "../TestHarness.h"

using namespace sxb;
using sim::BoardSim;

namespace {
constexpr uint8_t kFridge = 0, kGeyser = 1, kPump = 2, kRouter = 3;

bool isOn(const BoardSim& b, uint8_t i) { return b.lm.relayOn(i); }
SocketState stateOf(const BoardSim& b, uint8_t i) { return b.lm.socket(i).state; }
}  // namespace

// ------------------------------------------------------------- start-up

TEST(boot_is_staggered_essential_first_and_fridge_waits_for_restart_delay) {
  BoardSim b;
  b.begin();
  b.run(30000);

  const auto restores = b.eventsOf(EventType::Restore);
  EXPECT_EQ(restores.size(), 3u);  // geyser has no headroom on a 1.0 A budget
  if (restores.size() == 3) {
    EXPECT_EQ(restores[0].socket, kRouter);  // essential first
    EXPECT_EQ(restores[1].socket, kPump);    // then by priority
    EXPECT_EQ(restores[2].socket, kFridge);  // only after its compressor delay
    EXPECT_TRUE(restores[1].timeMs - restores[0].timeMs >= 1500);  // staggered
    EXPECT_TRUE(restores[2].timeMs >= 18000);
  }
  // Capacity was kept for the fridge instead of being given to the geyser.
  EXPECT_TRUE(stateOf(b, kGeyser) == SocketState::Waiting);
  EXPECT_EQ(b.eventsOf(EventType::Shed).size(), 0u);
}

TEST(motor_and_compressor_surges_do_not_cause_sheds) {
  BoardSim b;
  b.bootAllOn(1.4f);
  for (uint8_t i = 0; i < 4; ++i) EXPECT_TRUE(isOn(b, i));
  EXPECT_EQ(b.eventsOf(EventType::Shed).size(), 0u);
  EXPECT_EQ(b.eventsOf(EventType::HardTrip).size(), 0u);
}

TEST(running_currents_are_learned_from_own_switching) {
  BoardSim b;
  b.noiseA = 0.02f;
  b.bootAllOn(1.4f);
  EXPECT_NEAR(b.lm.socket(kFridge).learnedA, 0.15, 0.03);
  EXPECT_NEAR(b.lm.socket(kGeyser).learnedA, 0.40, 0.03);
  EXPECT_NEAR(b.lm.socket(kPump).learnedA, 0.35, 0.03);
  EXPECT_NEAR(b.lm.socket(kRouter).learnedA, 0.30, 0.03);
  EXPECT_NEAR(b.lm.unattributedA(), 0.0, 0.05);
}

// ------------------------------------------------------------- overload handling

TEST(sustained_overload_sheds_least_important_load_after_grace_period) {
  BoardSim b;
  b.bootAllOn(1.4f);
  const uint32_t t0 = b.now();
  b.settings.gridBudgetA = 1.0f;  // 1.2 A on a 1.0 A budget = 120 %
  b.lm.reloadSettings(b.now());
  b.run(15000);

  const int shed = b.firstEvent(EventType::Shed, t0);
  EXPECT_TRUE(shed >= 0);
  if (shed >= 0) {
    EXPECT_EQ(b.events[shed].socket, kGeyser);
    const double after = (b.events[shed].timeMs - t0) / 1000.0;
    EXPECT_NEAR(after, 10.0, 0.6);  // the configured grace period at 120 %
  }
  EXPECT_EQ(b.eventsOf(EventType::Shed).size(), 1u);  // only one load interrupted
  EXPECT_TRUE(b.firstEvent(EventType::OverloadWarning, t0) >= 0);
  EXPECT_TRUE(isOn(b, kRouter) && isOn(b, kFridge) && isOn(b, kPump));
  EXPECT_TRUE(b.lm.level() == OverloadLevel::Normal);
}

TEST(user_reducing_load_during_grace_period_prevents_a_shed) {
  BoardSim b;
  b.bootAllOn(1.4f);
  const uint32_t t0 = b.now();
  b.extraA = 0.4f;  // someone switches on an iron: 1.6 A on 1.4 A
  b.run(8000);      // ...and switches it off again within the warning period
  b.extraA = 0.0f;
  b.run(10000);
  EXPECT_EQ(b.eventsOf(EventType::Shed).size(), 0u);
  EXPECT_TRUE(b.firstEvent(EventType::OverloadWarning, t0) >= 0);
  EXPECT_EQ(b.firstEvent(EventType::OverloadTrip, t0), -1);
}

TEST(gross_overload_sheds_immediately_but_never_the_essential_socket) {
  BoardSim b;
  b.bootAllOn(1.4f);
  const uint32_t t0 = b.now();
  b.extraA = 1.2f;  // 2.4 A on a 1.4 A budget
  b.run(400);
  EXPECT_TRUE(b.firstEvent(EventType::HardTrip, t0) >= 0);
  EXPECT_FALSE(isOn(b, kGeyser));
  b.run(30000);
  EXPECT_TRUE(isOn(b, kRouter));  // essential
  EXPECT_FALSE(isOn(b, kPump));
  EXPECT_FALSE(isOn(b, kFridge));
  EXPECT_TRUE(b.lm.cannotShed());  // still 1.5 A: the user has to act
  EXPECT_TRUE(b.firstEvent(EventType::CannotShed, t0) >= 0);
}

TEST(idle_socket_is_skipped_when_choosing_what_to_shed) {
  BoardSim b;
  b.bootAllOn(1.4f);
  b.app[kGeyser].switchedOn = false;  // geyser thermostat / own switch off
  b.run(2000);
  const int step = b.firstEvent(EventType::ManualStep);
  EXPECT_TRUE(step >= 0);
  if (step >= 0) EXPECT_EQ(b.events[step].socket, kGeyser);  // attributed correctly
  EXPECT_NEAR(b.lm.socket(kGeyser).drawA, 0.0, 1e-6);

  const uint32_t t0 = b.now();
  b.settings.gridBudgetA = 0.9f;
  b.lm.reloadSettings(t0);
  // 0.25 A extra (not geyser-sized, so it cannot be mistaken for the geyser
  // thermostat switching back on): 1.05 A on 0.9 A.
  b.extraA = 0.25f;
  b.run(20000);
  const int shed = b.firstEvent(EventType::Shed, t0);
  EXPECT_TRUE(shed >= 0);
  if (shed >= 0) EXPECT_EQ(b.events[shed].socket, kPump);  // not the idle geyser
  EXPECT_TRUE(isOn(b, kGeyser));
}

TEST(shed_socket_returns_when_headroom_appears) {
  BoardSim b;
  b.bootAllOn(1.4f);
  b.settings.gridBudgetA = 1.0f;
  b.lm.reloadSettings(b.now());
  b.run(15000);
  EXPECT_TRUE(stateOf(b, kGeyser) == SocketState::Shed);
  b.run(10000);
  EXPECT_TRUE(stateOf(b, kGeyser) == SocketState::Shed);  // 0.4 A does not fit in 0.1 A

  const uint32_t t0 = b.now();
  b.app[kPump].switchedOn = false;  // overhead tank full: pump stops
  b.run(10000);
  const int r = b.firstEvent(EventType::Restore, t0, kGeyser);
  EXPECT_TRUE(r >= 0);
  EXPECT_TRUE(isOn(b, kGeyser));
  EXPECT_TRUE(b.lm.level() == OverloadLevel::Normal);
}

TEST(socket_that_keeps_retripping_backs_off_then_locks_out) {
  // Someone keeps switching an iron on (outside the board's knowledge) each
  // time the geyser comes back. Every restore leads to a new overload.
  BoardSim b;
  b.settings.tripTimeS = 3.0f;
  b.bootAllOn(1.6f);
  uint32_t geyserChange = b.now();
  bool lastGeyser = true;
  b.behaviour = [&](BoardSim& s) {
    const bool g = s.lm.relayOn(kGeyser);
    if (g != lastGeyser) {
      geyserChange = s.now();
      lastGeyser = g;
    }
    const uint32_t since = s.now() - geyserChange;
    if (g && since > 1000) s.extraA = 0.55f;
    if (!g && since > 1500) s.extraA = 0.0f;
  };
  b.run(150000);

  const auto sheds = b.eventsOf(EventType::Shed);
  EXPECT_TRUE(sheds.size() >= 3);
  for (const auto& e : sheds) EXPECT_EQ(e.socket, kGeyser);
  // Retry gaps grow: 3 s, 6 s, 12 s (demo time-scale).
  const auto restores = b.eventsOf(EventType::Restore);
  EXPECT_TRUE(b.firstEvent(EventType::Lockout, 0, kGeyser) >= 0);
  EXPECT_TRUE(stateOf(b, kGeyser) == SocketState::LockedOut);
  EXPECT_TRUE(b.lm.anyLockedOut());
  if (sheds.size() >= 3) {
    // gap between shed[k] and the next restore must roughly double
    std::vector<uint32_t> gaps;
    for (const auto& s : sheds) {
      for (const auto& r : restores) {
        if (r.timeMs > s.timeMs && r.socket == kGeyser) {
          gaps.push_back(r.timeMs - s.timeMs);
          break;
        }
      }
    }
    EXPECT_TRUE(gaps.size() >= 2);
    if (gaps.size() >= 3) EXPECT_TRUE(gaps[2] > gaps[1] && gaps[1] > gaps[0]);
  }

  // The user fixes the problem and acknowledges with a long press.
  b.behaviour = nullptr;
  b.extraA = 0.0f;
  EXPECT_TRUE(b.lm.acknowledge(b.now()));
  b.run(5000);
  EXPECT_TRUE(isOn(b, kGeyser));
}

// ------------------------------------------------------------- inverter backup

TEST(power_cut_to_inverter_defers_heavy_loads_without_any_overload) {
  BoardSim b;
  b.bootAllOn(1.4f);
  const uint32_t t0 = b.now();
  b.lm.setSupplySource(SupplySource::Backup, t0);  // 0.6 A inverter budget
  b.step();
  EXPECT_FALSE(isOn(b, kGeyser));
  EXPECT_FALSE(isOn(b, kPump));
  EXPECT_TRUE(isOn(b, kFridge) && isOn(b, kRouter));
  b.run(10000);
  EXPECT_EQ(b.firstEvent(EventType::OverloadWarning, t0), -1);
  EXPECT_EQ(b.firstEvent(EventType::HardTrip, t0), -1);

  b.lm.setSupplySource(SupplySource::Grid, b.now());  // mains is back
  b.run(10000);
  EXPECT_TRUE(isOn(b, kGeyser) && isOn(b, kPump));
}

TEST(power_cut_sheds_preemptively_from_learned_currents) {
  BoardSim b;
  b.settings.set(sysflag::kBackupDefers, false);
  b.bootAllOn(1.4f);
  const uint32_t t0 = b.now();
  b.lm.setSupplySource(SupplySource::Backup, t0);
  b.step();  // within one 100 ms window
  EXPECT_FALSE(isOn(b, kGeyser));
  EXPECT_FALSE(isOn(b, kPump));
  EXPECT_TRUE(isOn(b, kFridge) && isOn(b, kRouter));
  b.run(5000);
  EXPECT_EQ(b.firstEvent(EventType::HardTrip, t0), -1);
  EXPECT_EQ(b.firstEvent(EventType::OverloadTrip, t0), -1);
}

// ------------------------------------------------------------- time of day

TEST(peak_tariff_defers_geyser_and_pump_and_boost_overrides) {
  BoardSim b;
  b.bootAllOn(1.4f);
  b.lm.setTariffBand(TariffBand::Peak, b.now());
  b.step();
  EXPECT_TRUE(stateOf(b, kGeyser) == SocketState::Deferred);
  EXPECT_TRUE(stateOf(b, kPump) == SocketState::Deferred);
  EXPECT_TRUE(isOn(b, kFridge));

  // "I need hot water now": one-minute boost.
  b.lm.setSocketMode(kGeyser, SocketMode::ForceOn, b.now(), 1);
  b.run(3000);
  EXPECT_TRUE(isOn(b, kGeyser));
  b.run(60000);  // boost expires -> back to Auto -> deferred again
  EXPECT_TRUE(stateOf(b, kGeyser) == SocketState::Deferred);

  b.lm.setTariffBand(TariffBand::Normal, b.now());
  b.run(10000);
  EXPECT_TRUE(isOn(b, kGeyser) && isOn(b, kPump));
}

// ------------------------------------------------------------- fairness

TEST(fridge_off_too_long_displaces_a_less_important_load) {
  BoardSim b;
  b.bootAllOn(1.4f);
  b.extraA = 1.0f;  // big surprise load: everything sheddable goes
  b.run(2000);
  EXPECT_FALSE(isOn(b, kFridge));
  b.extraA = 0.1f;  // most of it goes away
  b.run(30000);
  // Pump and geyser came back first (shorter delays) and filled the budget.
  EXPECT_TRUE(isOn(b, kPump) && isOn(b, kGeyser));
  EXPECT_FALSE(isOn(b, kFridge));

  b.run(180000);  // max off-time of a compressor: 30 min real = 180 s demo
  EXPECT_TRUE(b.firstEvent(EventType::Rotation, 0, kFridge) >= 0);
  EXPECT_TRUE(isOn(b, kFridge));
  EXPECT_FALSE(isOn(b, kGeyser));  // the geyser made room
  EXPECT_EQ(b.lm.socket(kGeyser).strikes, 0);
}

// ------------------------------------------------------------- robustness

TEST(sensor_fault_keeps_only_essential_sockets_then_recovers) {
  BoardSim b;
  b.bootAllOn(1.4f);
  b.sensorOk = false;
  b.run(1000);
  EXPECT_TRUE(b.lm.sensorFault());
  EXPECT_TRUE(isOn(b, kRouter));
  EXPECT_FALSE(isOn(b, kFridge) || isOn(b, kGeyser) || isOn(b, kPump));
  EXPECT_TRUE(stateOf(b, kGeyser) == SocketState::FailSafe);

  b.sensorOk = true;
  b.run(3000);
  EXPECT_FALSE(b.lm.sensorFault());
  b.run(25000);  // fridge waits for its restart delay again
  for (uint8_t i = 0; i < 4; ++i) EXPECT_TRUE(isOn(b, i));
}

TEST(user_overrides_and_disabling_a_socket) {
  BoardSim b;
  b.bootAllOn(1.4f);
  b.lm.setSocketMode(kPump, SocketMode::ForceOff, b.now());
  b.step();
  EXPECT_TRUE(stateOf(b, kPump) == SocketState::UserOff);
  b.lm.setSocketMode(kPump, SocketMode::Auto, b.now());
  b.run(5000);
  EXPECT_TRUE(isOn(b, kPump));

  b.settings.socket[kGeyser].set(socketflag::kEnabled, false);
  b.lm.reloadSettings(b.now());
  b.step();
  EXPECT_TRUE(stateOf(b, kGeyser) == SocketState::Unused);
  EXPECT_FALSE(isOn(b, kGeyser));
}
