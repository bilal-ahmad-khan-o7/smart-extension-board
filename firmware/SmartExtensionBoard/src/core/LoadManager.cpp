#include "LoadManager.h"

#include "ApplianceProfile.h"
#include "Tuning.h"

namespace sxb {

using namespace tuning;

namespace {

/// Wrap-safe "now >= deadline" for millisecond timestamps.
inline bool reached(uint32_t now, uint32_t deadline) {
  return static_cast<int32_t>(now - deadline) >= 0;
}

inline uint32_t laterOf(uint32_t a, uint32_t b) {
  return static_cast<int32_t>(a - b) >= 0 ? a : b;
}

}  // namespace

LoadManager::LoadManager(EventLog& log) : log_(log), steps_(kStepDetectA, kStepConfirmWindows) {
  for (uint8_t i = 0; i < kMaxSockets; ++i) rt_[i] = SocketRuntime();
}

// =========================================================================
// Lifecycle
// =========================================================================

void LoadManager::begin(const Settings& settings, uint8_t socketCount, uint32_t nowMs) {
  settings_ = &settings;
  count_ = socketCount > kMaxSockets ? kMaxSockets : socketCount;
  supply_ = SupplySource::Grid;
  tariff_ = TariffBand::Unknown;
  supplyDropPending_ = false;
  sensorFault_ = false;
  cannotShed_ = false;
  badWindows_ = 0;
  goodWindows_ = 0;
  lastShedSocket_ = kNoSocket;
  lastUpdateMs_ = nowMs;
  lastSwitchMs_ = nowMs - kStaggerMs;  // allow the first start straight away
  currentA_ = 0.0f;

  overload_.configure(budgetA(), settings.tripTimeS, settings.instantTripRatio, kInrushRelax);
  overload_.reset();
  learner_.cancel();

  for (uint8_t i = 0; i < kMaxSockets; ++i) {
    SocketRuntime& s = rt_[i];
    s = SocketRuntime();
    s.stateSinceMs = nowMs;
    s.earliestStartMs = nowMs;
    if (i >= count_) continue;

    s.mode = cfg(i).mode;
    if (!cfg(i).has(socketflag::kEnabled)) {
      s.state = SocketState::Unused;
    } else if (s.mode == SocketMode::ForceOff) {
      s.state = SocketState::UserOff;
    } else {
      s.state = SocketState::Waiting;
      // We may be booting because mains just came back after a power cut:
      // a compressor must not restart before its restart delay.
      s.earliestStartMs = nowMs + scaledMs(applianceProfile(cfg(i).appliance).restartDelayS);
    }
  }
  log_.push(nowMs, EventType::Boot);
}

void LoadManager::reloadSettings(uint32_t nowMs) {
  if (!settings_) return;
  overload_.configure(budgetA(), settings_->tripTimeS, settings_->instantTripRatio, kInrushRelax);
  for (uint8_t i = 0; i < count_; ++i) {
    SocketRuntime& s = rt_[i];
    const bool enabled = cfg(i).has(socketflag::kEnabled);
    if (!enabled) {
      if (s.state != SocketState::Unused) switchOff(i, SocketState::Unused, nowMs);
    } else if (s.state == SocketState::Unused) {
      s.mode = cfg(i).mode;
      s.strikes = 0;
      if (s.mode == SocketMode::ForceOff) {
        setState(i, SocketState::UserOff, nowMs);
      } else {
        setState(i, (sensorFault_ && !isProtected(i)) ? SocketState::FailSafe : SocketState::Waiting,
                 nowMs);
      }
    }
  }
}

void LoadManager::forgetSocket(uint8_t i) {
  if (i >= count_) return;
  rt_[i].learnedA = 0.0f;
  rt_[i].drawA = rt_[i].relayOn ? expectedNeed(i) : 0.0f;
}

// =========================================================================
// The control step
// =========================================================================

void LoadManager::update(const Measurement& m, uint32_t nowMs) {
  if (!settings_) return;

  float dt = static_cast<float>(nowMs - lastUpdateMs_) * 0.001f;
  if (dt > 1.0f) dt = 1.0f;
  lastUpdateMs_ = nowMs;
  reliefA_ = 0.0f;
  switchesThisStep_ = 0;

  serviceTimers(nowMs);

  if (!trackSensorHealth(m, nowMs)) {
    // Without a trustworthy reading only protected (essential) sockets may start.
    if (sensorFault_) planRestore(nowMs);
    return;
  }
  currentA_ = m.currentA;

  learn(currentA_, nowMs);
  applyDeferral(nowMs);

  if (supplyDropPending_) {
    // Just changed over to the inverter: shed from the learned estimates now,
    // instead of waiting for an overload to build up and trip the inverter.
    supplyDropPending_ = false;
    const float excess = currentA_ - reliefA_ - budgetA() * kShedTargetRatio;
    if (excess > 0.0f) shedFor(excess, nowMs, false);
  }

  // Judge the load we expect after this step's switching; the next window
  // measures the real result.
  const OverloadLevel before = overload_.level();
  const OverloadLevel lvl = overload_.update(currentA_ - reliefA_, dt, anyStarting());
  reportLevelChange(before, lvl, nowMs);

  if (lvl == OverloadLevel::Trip || lvl == OverloadLevel::HardTrip) {
    respondToOverload(lvl, nowMs);
  } else {
    cannotShed_ = false;
    if (lvl == OverloadLevel::Normal && overload_.heat() <= 0.0f) planRestore(nowMs);
  }
}

void LoadManager::serviceTimers(uint32_t nowMs) {
  for (uint8_t i = 0; i < count_; ++i) {
    SocketRuntime& s = rt_[i];
    if (s.boosted && reached(nowMs, s.boostUntilMs)) {
      s.boosted = false;
      s.mode = SocketMode::Auto;
      log_.push(nowMs, EventType::ModeChange, i, static_cast<int16_t>(SocketMode::Auto));
    }
    if (s.state == SocketState::Starting &&
        nowMs - s.lastOnMs >= applianceProfile(cfg(i).appliance).inrushMs) {
      setState(i, SocketState::On, nowMs);
    }
    if (s.state == SocketState::On && s.strikes && nowMs - s.lastOnMs >= scaledMs(kStableOnS)) {
      s.strikes = 0;  // it has run happily for a while: forgive earlier re-trips
    }
  }
}

void LoadManager::reportLevelChange(OverloadLevel before, OverloadLevel after, uint32_t nowMs) {
  const int16_t ca = toCentiAmps(currentA_);
  // A start-up surge briefly exceeds the budget by design: only report an
  // overload warning once no surge window is open (once per episode).
  if (after == OverloadLevel::Normal) {
    warningReported_ = false;
  } else if (after == OverloadLevel::Warning && !warningReported_ && !anyStarting()) {
    warningReported_ = true;
    log_.push(nowMs, EventType::OverloadWarning, kNoSocket, ca);
  }
  if (before == after) return;
  if (after == OverloadLevel::Trip &&
             (before == OverloadLevel::Normal || before == OverloadLevel::Warning)) {
    log_.push(nowMs, EventType::OverloadTrip, kNoSocket, ca);
  } else if (after == OverloadLevel::HardTrip) {
    log_.push(nowMs, EventType::HardTrip, kNoSocket, ca);
  }
}

// =========================================================================
// Sensor health / fail-safe
// =========================================================================

bool LoadManager::trackSensorHealth(const Measurement& m, uint32_t nowMs) {
  if (m.valid) {
    badWindows_ = 0;
    if (sensorFault_ && ++goodWindows_ >= kFaultExitWindows) exitFailSafe(nowMs);
  } else {
    goodWindows_ = 0;
    if (!sensorFault_ && ++badWindows_ >= kFaultEnterWindows) enterFailSafe(nowMs);
  }
  return m.valid && !sensorFault_;
}

void LoadManager::enterFailSafe(uint32_t nowMs) {
  sensorFault_ = true;
  goodWindows_ = 0;
  cannotShed_ = false;
  learner_.cancel();
  overload_.reset();
  for (uint8_t i = 0; i < count_; ++i) {
    if (isProtected(i)) continue;  // essential loads stay as they are
    switch (rt_[i].state) {
      case SocketState::Starting:
      case SocketState::On:
        switchOff(i, SocketState::FailSafe, nowMs);
        break;
      case SocketState::Waiting:
      case SocketState::Shed:
        setState(i, SocketState::FailSafe, nowMs);
        break;
      default:
        break;
    }
  }
  log_.push(nowMs, EventType::SensorFault);
}

void LoadManager::exitFailSafe(uint32_t nowMs) {
  sensorFault_ = false;
  badWindows_ = 0;
  lastSwitchMs_ = nowMs;  // let the step detector re-learn its reference
  for (uint8_t i = 0; i < count_; ++i) {
    if (rt_[i].state == SocketState::FailSafe) setState(i, SocketState::Waiting, nowMs);
  }
  log_.push(nowMs, EventType::SensorOk);
}

// =========================================================================
// Learning what each socket draws
// =========================================================================

void LoadManager::learn(float currentA, uint32_t nowMs) {
  LearnResult r;
  if (learner_.feed(currentA, nowMs, r)) {
    SocketRuntime& s = rt_[r.socket];
    if (r.deltaA >= kMinLearnA) {
      s.learnedA = (s.learnedA <= 0.0f) ? r.deltaA : s.learnedA + kLearnAlpha * (r.deltaA - s.learnedA);
      log_.push(nowMs, EventType::LoadLearned, r.socket, toCentiAmps(s.learnedA));
    }
    // A socket switched on whose appliance draws nothing is idle (its own switch is off).
    if (r.turnedOn && s.relayOn) s.drawA = (r.deltaA >= kMinLearnA) ? r.deltaA : 0.0f;
    steps_.rebase(currentA);
  }

  const bool quiet = !learner_.busy() && !anyStarting() && (nowMs - lastSwitchMs_) >= kSettleMs;
  float step = 0.0f;
  if (steps_.feed(currentA, quiet, step)) attributeStep(step, nowMs);
}

void LoadManager::attributeStep(float stepA, uint32_t nowMs) {
  const bool rising = stepA > 0.0f;
  const float mag = rising ? stepA : -stepA;
  uint8_t best = kNoSocket;
  float bestErr = 0.0f;
  uint8_t unknownCount = 0;
  uint8_t unknownIdx = kNoSocket;

  for (uint8_t i = 0; i < count_; ++i) {
    const SocketRuntime& s = rt_[i];
    if (!s.relayOn) continue;
    float ref;
    if (rising) {
      // An appliance was switched on: look among energised sockets we believe are idle.
      if (s.drawA >= kMinLearnA) continue;
      ref = s.learnedA > 0.0f ? s.learnedA : cfg(i).expectedA;
      if (ref <= 0.0f) {
        ++unknownCount;
        unknownIdx = i;
        continue;
      }
    } else {
      // An appliance was switched off: look among sockets we believe are drawing.
      if (s.drawA < kMinLearnA) continue;
      ref = s.drawA;
    }
    float err = ref - mag;
    if (err < 0.0f) err = -err;
    float tol = ref * kStepMatchTolerance;
    if (tol < kStepMatchFloorA) tol = kStepMatchFloorA;
    if (err <= tol && (best == kNoSocket || err < bestErr)) {
      best = i;
      bestErr = err;
    }
  }

  // Only one idle socket with nothing known about it: it must have been that one.
  if (best == kNoSocket && rising && unknownCount == 1) {
    best = unknownIdx;
    if (rt_[best].learnedA <= 0.0f) rt_[best].learnedA = mag;
  }
  if (best != kNoSocket) rt_[best].drawA = rising ? mag : 0.0f;
  log_.push(nowMs, EventType::ManualStep, best, toCentiAmps(stepA));
}

// =========================================================================
// Time-of-Day / inverter deferral
// =========================================================================

bool LoadManager::deferralActive(uint8_t i) const {
  const SocketConfig& c = cfg(i);
  if (!c.has(socketflag::kDeferrable) || c.has(socketflag::kEssential)) return false;
  if (rt_[i].mode != SocketMode::Auto) return false;  // boost / user override wins
  const bool peak = settings_->has(sysflag::kTodEnabled) && tariff_ == TariffBand::Peak;
  const bool backup = settings_->has(sysflag::kBackupDefers) && supply_ == SupplySource::Backup;
  return peak || backup;
}

void LoadManager::applyDeferral(uint32_t nowMs) {
  for (uint8_t i = 0; i < count_; ++i) {
    const bool hold = deferralActive(i);
    switch (rt_[i].state) {
      case SocketState::Starting:
      case SocketState::On:
        if (hold) {
          switchOff(i, SocketState::Deferred, nowMs);
          log_.push(nowMs, EventType::Deferred, i);
        }
        break;
      case SocketState::Waiting:
      case SocketState::Shed:
        if (hold) {
          setState(i, SocketState::Deferred, nowMs);
          log_.push(nowMs, EventType::Deferred, i);
        }
        break;
      case SocketState::Deferred:
        if (!hold) {
          setState(i, SocketState::Waiting, nowMs);
          log_.push(nowMs, EventType::Resumed, i);
        }
        break;
      default:
        break;
    }
  }
}

// =========================================================================
// Shedding
// =========================================================================

void LoadManager::respondToOverload(OverloadLevel lvl, uint32_t nowMs) {
  const uint16_t gap = (lvl == OverloadLevel::HardTrip) ? kHardActGapMs : kActGapMs;
  // Let the previous switching show up in the measurement before acting again.
  if (switchesThisStep_ == 0 && nowMs - lastSwitchMs_ < gap) return;

  const float excess = currentA_ - reliefA_ - budgetA() * kShedTargetRatio;
  if (excess <= 0.0f) return;  // switching already done this step is expected to fix it

  if (!shedFor(excess, nowMs, true) && !cannotShed_) {
    cannotShed_ = true;
    log_.push(nowMs, EventType::CannotShed, kNoSocket, toCentiAmps(currentA_));
  }
}

bool LoadManager::shedFor(float excessA, uint32_t nowMs, bool countStrikes) {
  uint8_t order[kMaxSockets];
  const uint8_t n = rankShedCandidates(order, nowMs);
  if (n == 0) return false;

  float freed = 0.0f;
  for (uint8_t k = 0; k < n; ++k) {
    const uint8_t i = order[k];
    const float d = expectedDraw(i);
    shedSocket(i, nowMs, countStrikes);
    freed += d;
    // An idle/unknown socket frees an unknown amount: shed one, then re-measure.
    if (d < kMinLearnA || freed >= excessA) break;
  }
  return true;
}

void LoadManager::shedSocket(uint8_t i, uint32_t nowMs, bool countStrike) {
  SocketRuntime& s = rt_[i];
  const float d = expectedDraw(i);

  // Shed again soon after we restored it? Then restoring it was the mistake.
  if (countStrike && nowMs - s.lastOnMs < scaledMs(kRetripWindowS) && s.strikes < 0xFF) {
    ++s.strikes;
  }

  if (s.strikes >= kMaxStrikes) {
    switchOff(i, SocketState::LockedOut, nowMs);
    log_.push(nowMs, EventType::Lockout, i, toCentiAmps(d));
  } else {
    uint32_t backoff = scaledMs(kBackoffBaseS) << s.strikes;  // 30 s, 60 s, 120 s ...
    const uint32_t cap = scaledMs(kBackoffMaxS);
    if (backoff > cap) backoff = cap;
    switchOff(i, SocketState::Shed, nowMs);
    s.earliestStartMs = laterOf(s.earliestStartMs, nowMs + backoff);
    log_.push(nowMs, EventType::Shed, i, toCentiAmps(d));
  }
  lastShedSocket_ = i;
  lastShedMs_ = nowMs;
}

uint8_t LoadManager::rankShedCandidates(uint8_t* out, uint32_t nowMs) const {
  uint8_t n = 0;
  for (uint8_t i = 0; i < count_; ++i) {
    if (!rt_[i].relayOn || isProtected(i)) continue;
    uint8_t k = n++;
    while (k > 0 && shedsBefore(i, out[k - 1], nowMs)) {
      out[k] = out[k - 1];
      --k;
    }
    out[k] = i;
  }
  return n;
}

bool LoadManager::shedsBefore(uint8_t a, uint8_t b, uint32_t nowMs) const {
  const float da = expectedDraw(a);
  const float db = expectedDraw(b);
  // 1. Sockets that are actually drawing current: shedding an idle one achieves nothing.
  const bool drawingA = da >= kMinLearnA;
  const bool drawingB = db >= kMinLearnA;
  if (drawingA != drawingB) return drawingA;
  // 2. Least important first.
  if (cfg(a).priority != cfg(b).priority) return cfg(a).priority > cfg(b).priority;
  // 3. Among equals, leave a recently restored socket alone (anti-chatter).
  const bool freshA = inMinOn(a, nowMs);
  const bool freshB = inMinOn(b, nowMs);
  if (freshA != freshB) return freshB;
  // 4. Bigger first: fewer interruptions for the household.
  return da > db;
}

// =========================================================================
// Restoration
// =========================================================================

void LoadManager::planRestore(uint32_t nowMs) {
  // One socket at a time, and only once the last change (ours or the user's)
  // has been measured and attributed: measure first, then act.
  if (nowMs - lastSwitchMs_ < kStaggerMs || learner_.busy() || anyStarting() || steps_.pending()) {
    return;
  }

  uint8_t order[kMaxSockets];
  const uint8_t n = rankRestoreCandidates(order, nowMs);
  const float headroom = budgetA() * kRestoreRatio - currentA_;

  for (uint8_t k = 0; k < n; ++k) {
    const uint8_t i = order[k];
    const float need = expectedNeed(i);
    if (isProtected(i) || need <= headroom - reservedFor(i, nowMs)) {
      switchOn(i, nowMs);
      log_.push(nowMs, EventType::Restore, i, toCentiAmps(need));
      return;
    }
    if (isStarved(i, nowMs) && tryRotation(i, need - headroom, nowMs)) return;
    // Otherwise try the next candidate: a smaller, less important load may still fit.
  }
}

float LoadManager::reservedFor(uint8_t i, uint32_t nowMs) const {
  // Capacity kept for more important sockets that are queued but not yet allowed
  // to start (typically a fridge sitting out its compressor delay after power-up).
  // Without this, less important loads would grab the headroom first and the
  // fridge would find no room when its delay expires: a priority inversion.
  float reserved = 0.0f;
  for (uint8_t j = 0; j < count_; ++j) {
    if (j == i || rt_[j].state != SocketState::Waiting) continue;
    if (reached(nowMs, rt_[j].earliestStartMs)) continue;
    if (isProtected(j) || cfg(j).priority < cfg(i).priority) reserved += expectedNeed(j);
  }
  return reserved;
}

bool LoadManager::tryRotation(uint8_t starved, float deficitA, uint32_t nowMs) {
  uint8_t order[kMaxSockets];
  const uint8_t n = rankShedCandidates(order, nowMs);
  uint8_t victims[kMaxSockets];
  uint8_t v = 0;
  float freed = 0.0f;
  for (uint8_t k = 0; k < n && freed < deficitA; ++k) {
    const uint8_t i = order[k];
    if (cfg(i).priority <= cfg(starved).priority) continue;  // only less important loads
    const float d = expectedDraw(i);
    if (d < kMinLearnA) continue;  // shedding an idle socket frees nothing
    victims[v++] = i;
    freed += d;
  }
  if (freed < deficitA) return false;

  for (uint8_t k = 0; k < v; ++k) shedSocket(victims[k], nowMs, false);
  log_.push(nowMs, EventType::Rotation, starved, toCentiAmps(freed));
  return true;
}

uint8_t LoadManager::rankRestoreCandidates(uint8_t* out, uint32_t nowMs) const {
  uint8_t n = 0;
  for (uint8_t i = 0; i < count_; ++i) {
    const SocketRuntime& s = rt_[i];
    if (s.state != SocketState::Waiting && s.state != SocketState::Shed) continue;
    if (!reached(nowMs, s.earliestStartMs)) continue;
    uint8_t k = n++;
    while (k > 0 && restoresBefore(i, out[k - 1], nowMs)) {
      out[k] = out[k - 1];
      --k;
    }
    out[k] = i;
  }
  return n;
}

bool LoadManager::restoresBefore(uint8_t a, uint8_t b, uint32_t nowMs) const {
  const bool pa = isProtected(a);
  const bool pb = isProtected(b);
  if (pa != pb) return pa;  // essential / boosted first
  const bool sa = isStarved(a, nowMs);
  const bool sb = isStarved(b, nowMs);
  if (sa != sb) return sa;  // then a fridge that has been off too long
  if (cfg(a).priority != cfg(b).priority) return cfg(a).priority < cfg(b).priority;
  return static_cast<int32_t>(rt_[a].stateSinceMs - rt_[b].stateSinceMs) < 0;  // longest wait
}

// =========================================================================
// User / environment inputs
// =========================================================================

void LoadManager::setSocketMode(uint8_t i, SocketMode mode, uint32_t nowMs, uint16_t boostMinutes) {
  if (!settings_ || i >= count_ || rt_[i].state == SocketState::Unused) return;
  SocketRuntime& s = rt_[i];
  s.mode = mode;
  s.boosted = (mode == SocketMode::ForceOn && boostMinutes > 0);
  s.boostUntilMs = nowMs + static_cast<uint32_t>(boostMinutes) * 60000UL;

  if (mode == SocketMode::ForceOff) {
    switchOff(i, SocketState::UserOff, nowMs);
  } else {
    if (mode == SocketMode::ForceOn) {
      s.strikes = 0;
      if (s.state == SocketState::Shed) {
        // The user wants it now: drop the retry back-off, keep the restart delay.
        const uint32_t restart = scaledMs(applianceProfile(cfg(i).appliance).restartDelayS);
        s.earliestStartMs = laterOf(nowMs, s.stateSinceMs + restart);
      }
    }
    const bool resume = s.state == SocketState::UserOff || s.state == SocketState::LockedOut ||
                        (s.state == SocketState::Deferred && mode == SocketMode::ForceOn) ||
                        (s.state == SocketState::FailSafe && isProtected(i));
    if (resume) {
      setState(i, (sensorFault_ && !isProtected(i)) ? SocketState::FailSafe : SocketState::Waiting,
               nowMs);
    }
  }
  log_.push(nowMs, EventType::ModeChange, i, static_cast<int16_t>(mode));
}

bool LoadManager::acknowledge(uint32_t nowMs) {
  bool any = false;
  for (uint8_t i = 0; i < count_; ++i) {
    if (rt_[i].state != SocketState::LockedOut) continue;
    rt_[i].strikes = 0;
    setState(i, sensorFault_ ? SocketState::FailSafe : SocketState::Waiting, nowMs);
    any = true;
  }
  if (any) log_.push(nowMs, EventType::Acknowledged);
  return any;
}

void LoadManager::setSupplySource(SupplySource source, uint32_t nowMs) {
  if (source == supply_) return;
  supply_ = source;
  overload_.setBudget(budgetA());
  supplyDropPending_ = (source == SupplySource::Backup);
  log_.push(nowMs, source == SupplySource::Backup ? EventType::SupplyBackup : EventType::SupplyGrid,
            kNoSocket, toCentiAmps(budgetA()));
}

void LoadManager::setTariffBand(TariffBand band, uint32_t nowMs) {
  if (band == tariff_) return;
  tariff_ = band;
  log_.push(nowMs, EventType::TariffChange, kNoSocket, static_cast<int16_t>(band));
}

// =========================================================================
// Helpers
// =========================================================================

void LoadManager::setState(uint8_t i, SocketState s, uint32_t nowMs) {
  if (rt_[i].state != s) {
    rt_[i].state = s;
    rt_[i].stateSinceMs = nowMs;
  }
}

void LoadManager::switchOn(uint8_t i, uint32_t nowMs) {
  SocketRuntime& s = rt_[i];
  if (s.relayOn) return;
  s.relayOn = true;
  s.lastOnMs = nowMs;
  s.drawA = expectedNeed(i);  // assume it runs until the learner measures it
  lastSwitchMs_ = nowMs;
  const uint16_t inrush = applianceProfile(cfg(i).appliance).inrushMs;
  if (switchesThisStep_++ == 0 && !learner_.busy()) {
    learner_.arm(i, true, currentA_ - reliefA_, nowMs + inrush, kLearnWindowMs);
  } else {
    learner_.cancel();  // several changes at once cannot be told apart
  }
  setState(i, SocketState::Starting, nowMs);
}

void LoadManager::switchOff(uint8_t i, SocketState next, uint32_t nowMs) {
  SocketRuntime& s = rt_[i];
  if (s.relayOn) {
    reliefA_ += expectedDraw(i);
    s.relayOn = false;
    s.drawA = 0.0f;
    lastSwitchMs_ = nowMs;
    if (switchesThisStep_++ == 0 && !learner_.busy()) {
      learner_.arm(i, false, currentA_, nowMs + kLearnOffDelayMs, kLearnWindowMs);
    } else {
      learner_.cancel();
    }
    const uint32_t restart = scaledMs(applianceProfile(cfg(i).appliance).restartDelayS);
    s.earliestStartMs = laterOf(s.earliestStartMs, nowMs + restart);
  }
  setState(i, next, nowMs);
}

uint32_t LoadManager::scaledMs(uint32_t seconds) const {
  const uint8_t k = (settings_ && settings_->timeScale) ? settings_->timeScale : 1;
  return seconds * 1000UL / k;
}

bool LoadManager::isProtected(uint8_t i) const {
  return cfg(i).has(socketflag::kEssential) || rt_[i].mode == SocketMode::ForceOn;
}

bool LoadManager::isStarved(uint8_t i, uint32_t nowMs) const {
  const uint16_t maxOff = applianceProfile(cfg(i).appliance).maxOffS;
  return maxOff > 0 && rt_[i].state == SocketState::Shed &&
         nowMs - rt_[i].stateSinceMs >= scaledMs(maxOff);
}

bool LoadManager::inMinOn(uint8_t i, uint32_t nowMs) const {
  return isEnergised(rt_[i].state) &&
         nowMs - rt_[i].lastOnMs < scaledMs(applianceProfile(cfg(i).appliance).minOnS);
}

bool LoadManager::anyStarting() const {
  for (uint8_t i = 0; i < count_; ++i) {
    if (rt_[i].state == SocketState::Starting) return true;
  }
  return false;
}

bool LoadManager::anyLockedOut() const {
  for (uint8_t i = 0; i < count_; ++i) {
    if (rt_[i].state == SocketState::LockedOut) return true;
  }
  return false;
}

float LoadManager::budgetA() const {
  if (!settings_) return 1.0f;
  return supply_ == SupplySource::Backup ? settings_->backupBudgetA : settings_->gridBudgetA;
}

float LoadManager::expectedNeed(uint8_t i) const {
  if (rt_[i].learnedA > 0.0f) return rt_[i].learnedA;
  if (cfg(i).expectedA > 0.0f) return cfg(i).expectedA;
  return budgetA() * kUnknownLoadFraction;
}

float LoadManager::expectedDraw(uint8_t i) const {
  if (!rt_[i].relayOn) return 0.0f;
  if (rt_[i].state == SocketState::Starting) return expectedNeed(i);
  return rt_[i].drawA;
}

float LoadManager::unattributedA() const {
  float explained = 0.0f;
  for (uint8_t i = 0; i < count_; ++i) explained += expectedDraw(i);
  return currentA_ - explained;
}

uint32_t LoadManager::secondsUntilAllowed(uint8_t i, uint32_t nowMs) const {
  if (i >= count_ || reached(nowMs, rt_[i].earliestStartMs)) return 0;
  return (rt_[i].earliestStartMs - nowMs + 999UL) / 1000UL;
}

}  // namespace sxb
