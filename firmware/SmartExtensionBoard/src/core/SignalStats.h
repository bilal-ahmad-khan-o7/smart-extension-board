/**
 * @file SignalStats.h
 * @brief Exact mean / AC-RMS of a window of raw ADC samples.
 *
 * Used by the analog sensor driver for both modes:
 *   - DC (12 V demo): mean of the window, then subtract the zero offset;
 *   - AC (mains variant): RMS of the AC component. Using
 *     N*sum(x^2) - (sum x)^2 removes the ACS712's Vcc/2 offset without a
 *     separate calibration, and integer maths keeps it exact.
 * For 50 Hz mains the window should be a whole number of 20 ms cycles.
 */
#pragma once

#include <math.h>
#include <stdint.h>

namespace sxb {

class SignalStats {
 public:
  /// Window length is capped so the 32-bit sums cannot overflow for 10-bit samples.
  static constexpr uint16_t kMaxSamples = 4000;

  void reset() {
    n_ = 0;
    sum_ = 0;
    sumSq_ = 0;
    min_ = 0xFFFF;
    max_ = 0;
  }

  bool add(uint16_t sample) {
    if (n_ >= kMaxSamples) return false;
    ++n_;
    sum_ += sample;
    sumSq_ += static_cast<uint32_t>(sample) * sample;
    if (sample < min_) min_ = sample;
    if (sample > max_) max_ = sample;
    return true;
  }

  uint16_t count() const { return n_; }
  // Not named min()/max(): Arduino defines those as macros.
  uint16_t lowest() const { return n_ ? min_ : 0; }
  uint16_t highest() const { return max_; }

  float mean() const { return n_ ? static_cast<float>(sum_) / n_ : 0.0f; }

  /// RMS of the signal with its mean removed (i.e. the AC component), in counts.
  float acRms() const {
    if (n_ < 2) return 0.0f;
    const uint64_t a = static_cast<uint64_t>(n_) * sumSq_;
    const uint64_t b = static_cast<uint64_t>(sum_) * sum_;
    if (a <= b) return 0.0f;
    return sqrtf(static_cast<float>(a - b)) / n_;
  }

 private:
  uint16_t n_ = 0;
  uint32_t sum_ = 0;
  uint32_t sumSq_ = 0;
  uint16_t min_ = 0xFFFF;
  uint16_t max_ = 0;
};

}  // namespace sxb
