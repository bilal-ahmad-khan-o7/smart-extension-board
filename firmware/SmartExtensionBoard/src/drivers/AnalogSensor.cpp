#include "AnalogSensor.h"

namespace sxb {

void AnalogSensor::begin(uint8_t pin, SenseMode mode, uint16_t windowMs, uint16_t sampleIntervalUs) {
  pin_ = pin;
  mode_ = mode;
  windowUs_ = static_cast<uint32_t>(windowMs) * 1000UL;
  intervalUs_ = sampleIntervalUs ? sampleIntervalUs : 500;
  started_ = false;
  pinMode(pin_, INPUT);
}

bool AnalogSensor::poll(uint32_t nowUs) {
  if (!started_) {
    started_ = true;
    windowStartUs_ = nowUs;
    nextSampleUs_ = nowUs;
    acc_.reset();
  }

  if (static_cast<int32_t>(nowUs - nextSampleUs_) >= 0) {
    acc_.add(static_cast<uint16_t>(analogRead(pin_)));
    nextSampleUs_ += intervalUs_;
    // Something blocked loop() for a while (LCD, serial): resynchronise.
    if (static_cast<int32_t>(nowUs - nextSampleUs_) > static_cast<int32_t>(4 * intervalUs_)) {
      nextSampleUs_ = nowUs + intervalUs_;
    }
  }

  if (nowUs - windowStartUs_ < windowUs_) return false;

  last_ = acc_;
  acc_.reset();
  windowStartUs_ += windowUs_;
  if (nowUs - windowStartUs_ >= windowUs_) windowStartUs_ = nowUs;
  return true;
}

SignalStats AnalogSensor::measureBlocking(uint16_t ms, void (*idle)()) {
  SignalStats st;
  const uint32_t start = millis();
  while (millis() - start < ms && st.count() < SignalStats::kMaxSamples) {
    st.add(static_cast<uint16_t>(analogRead(pin_)));
    delayMicroseconds(static_cast<unsigned int>(intervalUs_));
    if (idle) idle();
  }
  return st;
}

}  // namespace sxb
