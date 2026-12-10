#include "OverloadDetector.h"

namespace sxb {

void OverloadDetector::configure(float budgetA, float tripTimeAt120S, float instantRatio,
                                 float inrushRelax) {
  budgetA_ = budgetA;
  // At ratio r the bucket fills at (r^2 - 1) per second; at r = 1.2 that is 0.44/s.
  capacity_ = (1.2f * 1.2f - 1.0f) * tripTimeAt120S;
  instantRatio_ = instantRatio;
  inrushRelax_ = inrushRelax;
}

void OverloadDetector::reset() {
  heat_ = 0.0f;
  ratio_ = 0.0f;
  level_ = OverloadLevel::Normal;
}

OverloadLevel OverloadDetector::update(float currentA, float dtS, bool inrushActive) {
  ratio_ = budgetA_ > 0.0f ? currentA / budgetA_ : 0.0f;
  const float r2 = ratio_ * ratio_;

  heat_ += (r2 - 1.0f) * dtS;
  if (heat_ < 0.0f) heat_ = 0.0f;
  if (heat_ > capacity_) heat_ = capacity_;

  const float instant = instantRatio_ * (inrushActive ? inrushRelax_ : 1.0f);
  if (ratio_ >= instant) {
    level_ = OverloadLevel::HardTrip;
  } else if (ratio_ > 1.0f) {
    level_ = (heat_ >= capacity_) ? OverloadLevel::Trip : OverloadLevel::Warning;
  } else {
    level_ = OverloadLevel::Normal;
  }
  return level_;
}

float OverloadDetector::secondsToTrip() const {
  if (ratio_ <= 1.0f) return -1.0f;
  const float rate = ratio_ * ratio_ - 1.0f;
  const float left = capacity_ - heat_;
  return left > 0.0f ? left / rate : 0.0f;
}

}  // namespace sxb
