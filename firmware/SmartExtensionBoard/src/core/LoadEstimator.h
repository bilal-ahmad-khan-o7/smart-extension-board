/**
 * @file LoadEstimator.h
 * @brief Per-socket current estimation from a single current sensor.
 *
 * The board measures only the *total* current (one ACS712 in the common
 * feed). It still needs to know roughly what each socket draws, to decide
 * *which* socket to shed and whether a shed socket will fit back in.
 *
 * Two cheap observations make that possible:
 *
 *  1. SwitchLearner: the controller knows exactly when it opens or closes a
 *     relay. The step in total current right after its own switching event
 *     is that socket's draw. Learned values are smoothed with an EMA.
 *
 *  2. StepDetector: a step that the controller did *not* cause means the user
 *     operated an appliance's own switch. LoadManager matches the step
 *     against the learned currents to guess which socket it was.
 *
 * This is a deliberately simple form of non-intrusive load monitoring: it
 * works when appliances have reasonably distinct currents, and the shedding
 * logic always falls back to measuring if a guess is wrong.
 */
#pragma once

#include <stdint.h>

namespace sxb {

struct LearnResult {
  uint8_t socket;
  bool turnedOn;
  float deltaA;  ///< magnitude of the current step (>= 0)
};

class SwitchLearner {
 public:
  /**
   * Start measuring the effect of one switching event.
   * @param preA      total current just before the relay changed
   * @param startMs   when to start averaging (after the surge / relay release)
   * @param windowMs  how long to average for
   */
  void arm(uint8_t socket, bool turnedOn, float preA, uint32_t startMs, uint16_t windowMs);
  void cancel() { busy_ = false; }
  bool busy() const { return busy_; }
  uint8_t socket() const { return socket_; }

  /** Feed every measurement window. Returns true once, when a result is ready. */
  bool feed(float currentA, uint32_t nowMs, LearnResult& out);

 private:
  bool busy_ = false;
  bool turnedOn_ = false;
  uint8_t socket_ = 0;
  uint16_t windowMs_ = 0;
  uint16_t samples_ = 0;
  uint32_t startMs_ = 0;
  float preA_ = 0.0f;
  float sumA_ = 0.0f;
};

class StepDetector {
 public:
  StepDetector(float thresholdA, uint8_t confirmWindows)
      : thresholdA_(thresholdA), confirm_(confirmWindows) {}

  /// Accept `levelA` as the new reference (after the controller itself switched).
  void rebase(float levelA);

  /**
   * Feed every measurement window.
   * @param quiet false while the controller's own switching is still settling;
   *              the reference then simply follows the measurement.
   * @return true when a confirmed step was detected; `stepA` is signed.
   */
  bool feed(float currentA, bool quiet, float& stepA);

  float reference() const { return refA_; }
  /// True while a possible step is being confirmed: the picture is not clear yet.
  bool pending() const { return pendingCount_ > 0; }

 private:
  float thresholdA_;
  uint8_t confirm_;
  float refA_ = 0.0f;
  float pendingSumA_ = 0.0f;
  uint8_t pendingCount_ = 0;
  int8_t pendingSign_ = 0;
  bool hasRef_ = false;
};

}  // namespace sxb
