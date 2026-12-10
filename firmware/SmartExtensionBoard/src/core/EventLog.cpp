#include "EventLog.h"

namespace sxb {

void EventLog::push(uint32_t timeMs, EventType type, uint8_t socket, int16_t value) {
  Event& e = buffer_[head_];
  e.timeMs = timeMs;
  e.type = type;
  e.socket = socket;
  e.value = value;
  head_ = static_cast<uint8_t>((head_ + 1) % kCapacity);
  if (size_ < kCapacity) ++size_;

  const uint8_t t = static_cast<uint8_t>(type);
  if (t < static_cast<uint8_t>(EventType::Count) && totals_[t] < 0xFFFF) ++totals_[t];

  if (listener_) listener_(e, context_);
}

const Event& EventLog::at(uint8_t index) const {
  // Oldest entry sits at head_ once the buffer has wrapped.
  const uint8_t start = (size_ < kCapacity) ? 0 : head_;
  return buffer_[(start + index) % kCapacity];
}

uint16_t EventLog::count(EventType type) const {
  const uint8_t t = static_cast<uint8_t>(type);
  return t < static_cast<uint8_t>(EventType::Count) ? totals_[t] : 0;
}

void EventLog::clear() {
  head_ = 0;
  size_ = 0;
  for (uint8_t i = 0; i < static_cast<uint8_t>(EventType::Count); ++i) totals_[i] = 0;
}

int16_t toCentiAmps(float amps) {
  float c = amps * 100.0f;
  if (c > 32767.0f) return 32767;
  if (c < -32768.0f) return -32768;
  return static_cast<int16_t>(c >= 0.0f ? c + 0.5f : c - 0.5f);
}

}  // namespace sxb
