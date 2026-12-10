#include "LoadEstimator.h"

namespace sxb {

// ------------------------------------------------------------------ SwitchLearner

void SwitchLearner::arm(uint8_t socket, bool turnedOn, float preA, uint32_t startMs,
                        uint16_t windowMs) {
  busy_ = true;
  socket_ = socket;
  turnedOn_ = turnedOn;
  preA_ = preA;
  startMs_ = startMs;
  windowMs_ = windowMs;
  samples_ = 0;
  sumA_ = 0.0f;
}

bool SwitchLearner::feed(float currentA, uint32_t nowMs, LearnResult& out) {
  if (!busy_) return false;
  const int32_t sinceStart = static_cast<int32_t>(nowMs - startMs_);
  if (sinceStart < 0) return false;  // still inside the surge / release time

  sumA_ += currentA;
  ++samples_;
  if (sinceStart < static_cast<int32_t>(windowMs_) || samples_ < 2) return false;

  const float postA = sumA_ / samples_;
  float delta = turnedOn_ ? (postA - preA_) : (preA_ - postA);
  if (delta < 0.0f) delta = 0.0f;

  out.socket = socket_;
  out.turnedOn = turnedOn_;
  out.deltaA = delta;
  busy_ = false;
  return true;
}

// ------------------------------------------------------------------ StepDetector

void StepDetector::rebase(float levelA) {
  refA_ = levelA;
  hasRef_ = true;
  pendingCount_ = 0;
}

bool StepDetector::feed(float currentA, bool quiet, float& stepA) {
  if (!hasRef_ || !quiet) {
    rebase(currentA);
    return false;
  }

  const float d = currentA - refA_;
  const bool big = d >= thresholdA_ || d <= -thresholdA_;
  if (!big) {
    pendingCount_ = 0;
    refA_ += 0.05f * d;  // follow slow drift (temperature, supply voltage)
    return false;
  }

  const int8_t sign = d > 0.0f ? 1 : -1;
  if (pendingCount_ == 0 || sign != pendingSign_) {
    pendingSign_ = sign;
    pendingCount_ = 0;
    pendingSumA_ = 0.0f;
  }
  pendingSumA_ += currentA;
  if (++pendingCount_ < confirm_) return false;

  const float newLevel = pendingSumA_ / pendingCount_;
  stepA = newLevel - refA_;
  rebase(newLevel);
  return true;
}

}  // namespace sxb
