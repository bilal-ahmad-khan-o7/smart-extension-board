/**
 * @file Tuning.h
 * @brief Policy constants of the load manager, in one place, with the reasoning.
 *
 * Values marked "physical" describe the electrical system (relay release,
 * sensor settling, appliance surge) and are never time-scaled.
 * Values marked "policy" are in real-world seconds and are divided by
 * Settings::timeScale, so a classroom demo can run 10x faster without
 * touching the code.
 */
#pragma once

#include <stdint.h>

namespace sxb {
namespace tuning {

// ---------------------------------------------------------------- physical
/// After any relay change, wait this long before shedding again on a soft trip,
/// so the next decision is based on a measurement that already reflects the change.
constexpr uint16_t kActGapMs = 400;
/// Minimum gap between two emergency (hard-trip) sheds.
constexpr uint16_t kHardActGapMs = 250;
/// The current reading is considered "quiet" this long after any switching.
constexpr uint16_t kSettleMs = 1000;
/// Minimum gap between two restorations: the soft-start stagger.
constexpr uint16_t kStaggerMs = 1500;

// ---------------------------------------------------------------- learning
/// After opening a relay, wait for the relay to release before measuring.
constexpr uint16_t kLearnOffDelayMs = 200;
/// Averaging window used to measure the current step caused by one switching event.
constexpr uint16_t kLearnWindowMs = 600;
/// Steps smaller than this are treated as "appliance not drawing" (sensor noise).
constexpr float kMinLearnA = 0.06f;
/// Weight of a new measurement in the learned running current (EMA).
constexpr float kLearnAlpha = 0.5f;
/// An unexplained change in total current at least this big is a "manual step".
constexpr float kStepDetectA = 0.10f;
/// ...and it must persist for this many measurement windows.
constexpr uint8_t kStepConfirmWindows = 3;
/// A manual step is attributed to a socket when it matches its learned current
/// within this fraction (or kStepMatchFloorA, whichever is larger).
constexpr float kStepMatchTolerance = 0.30f;
constexpr float kStepMatchFloorA = 0.08f;

// ---------------------------------------------------------------- shedding
/// When shedding, aim to bring the load down to this fraction of the budget.
constexpr float kShedTargetRatio = 0.90f;
/// Only restore a socket if the predicted load stays at or below this fraction.
constexpr float kRestoreRatio = 0.90f;
/// While an appliance is inside its start-up surge window the instantaneous
/// trip ratio is multiplied by this, so a pump starting does not cause a shed.
constexpr float kInrushRelax = 1.6f;
/// Assumed draw of a socket that has never been measured, as a fraction of budget.
constexpr float kUnknownLoadFraction = 0.25f;

// ---------------------------------------------------------------- retries (policy)
/// First retry after a shed. The original prototype used a fixed 10 s; here the
/// wait doubles with every re-trip so a stuck overload cannot oscillate forever.
constexpr uint16_t kBackoffBaseS = 30;
constexpr uint16_t kBackoffMaxS = 1800;
/// A shed counts as a "re-trip" if it happens this soon after the socket was restored.
constexpr uint16_t kRetripWindowS = 120;
/// Strikes are forgiven after the socket has stayed on this long.
constexpr uint16_t kStableOnS = 600;
/// This many re-trips in a row locks the socket out until the user acknowledges.
constexpr uint8_t kMaxStrikes = 3;

// ---------------------------------------------------------------- sensor health
/// Consecutive invalid windows before entering fail-safe (100 ms each).
constexpr uint8_t kFaultEnterWindows = 5;
/// Consecutive valid windows before leaving fail-safe.
constexpr uint8_t kFaultExitWindows = 20;

}  // namespace tuning
}  // namespace sxb
