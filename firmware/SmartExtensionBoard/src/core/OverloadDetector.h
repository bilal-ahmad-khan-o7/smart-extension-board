/**
 * @file OverloadDetector.h
 * @brief Inverse-time overload detection, modelled on an MCB's thermal element.
 *
 * The original prototype compared one analogRead() with a threshold every
 * 10 s. That trips on noise and ignores how *far* over the limit we are.
 *
 * Here a "heat" bucket integrates (I/Ib)^2 - 1 over time:
 *   - above budget it fills, faster the bigger the overload;
 *   - below budget it drains, faster the lighter the load.
 * The board sheds when the bucket is full. The capacity is chosen so that a
 * 20 % overload is tolerated for Settings::tripTimeS (10 s by default):
 *
 *   load 110 % -> 21.0 s      load 120 % -> 10.0 s      load 140 % -> 4.6 s
 *   a pump's 1-2 s start-up surge -> absorbed without a shed
 *
 * A separate instantaneous threshold handles gross overloads (like the
 * magnetic trip of an MCB). The aim is to act *before* the MCB, fuse or
 * inverter overload protection does, never to replace it.
 */
#pragma once

#include "Types.h"

namespace sxb {

class OverloadDetector {
 public:
  void configure(float budgetA, float tripTimeAt120S, float instantRatio, float inrushRelax);
  void setBudget(float budgetA) { budgetA_ = budgetA; }
  void reset();

  /**
   * Feed one measurement.
   * @param currentA     total current drawn through the board
   * @param dtS          time since the previous call, seconds
   * @param inrushActive an appliance is inside its start-up surge window
   */
  OverloadLevel update(float currentA, float dtS, bool inrushActive);

  OverloadLevel level() const { return level_; }
  float budgetA() const { return budgetA_; }
  float loadRatio() const { return ratio_; }
  float heat() const { return heat_; }
  /// 0 = cold, 1 = shed point reached.
  float heatFraction() const { return capacity_ > 0.0f ? heat_ / capacity_ : 0.0f; }
  /// Seconds until a shed at the present load, or -1 if not over budget.
  float secondsToTrip() const;

 private:
  float budgetA_ = 1.0f;
  float capacity_ = 4.4f;
  float instantRatio_ = 1.5f;
  float inrushRelax_ = 1.6f;
  float heat_ = 0.0f;
  float ratio_ = 0.0f;
  OverloadLevel level_ = OverloadLevel::Normal;
};

}  // namespace sxb
