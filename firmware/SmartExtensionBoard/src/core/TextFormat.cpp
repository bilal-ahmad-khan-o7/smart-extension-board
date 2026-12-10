#include "TextFormat.h"

namespace sxb {
namespace text {

namespace {

char lower(char c) { return (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c; }

bool isDigit(char c) { return c >= '0' && c <= '9'; }

}  // namespace

uint8_t formatFixed(char* out, size_t capacity, float value, uint8_t decimals, uint8_t width) {
  if (capacity == 0) return 0;
  if (decimals > 3) decimals = 3;

  char tmp[16];
  uint8_t n = 0;
  bool negative = value < 0.0f;
  if (!(value == value)) {  // NaN
    tmp[n++] = 'n';
    tmp[n++] = 'a';
    tmp[n++] = 'n';
    negative = false;
  } else {
    if (negative) value = -value;
    uint32_t scale = 1;
    for (uint8_t i = 0; i < decimals; ++i) scale *= 10;
    if (value > 999999.0f) value = 999999.0f;
    uint32_t scaled = static_cast<uint32_t>(value * scale + 0.5f);
    if (scaled == 0) negative = false;  // no "-0.00"

    // Digits are produced least-significant first, then reversed.
    uint8_t digits = 0;
    do {
      if (decimals && digits == decimals) tmp[n++] = '.';
      tmp[n++] = static_cast<char>('0' + scaled % 10);
      scaled /= 10;
      ++digits;
    } while (scaled || digits <= decimals);
  }
  if (negative) tmp[n++] = '-';

  size_t written = 0;
  const uint8_t pad = (width > n) ? static_cast<uint8_t>(width - n) : 0;
  for (uint8_t i = 0; i < pad && written + 1 < capacity; ++i) out[written++] = ' ';
  for (uint8_t i = 0; i < n && written + 1 < capacity; ++i) out[written++] = tmp[n - 1 - i];
  out[written] = '\0';
  return static_cast<uint8_t>(written);
}

void formatClock(char* out, uint16_t minuteOfDay) {
  const uint8_t h = static_cast<uint8_t>((minuteOfDay / 60) % 24);
  const uint8_t m = static_cast<uint8_t>(minuteOfDay % 60);
  out[0] = static_cast<char>('0' + h / 10);
  out[1] = static_cast<char>('0' + h % 10);
  out[2] = ':';
  out[3] = static_cast<char>('0' + m / 10);
  out[4] = static_cast<char>('0' + m % 10);
  out[5] = '\0';
}

bool parseDecimal(const char* s, float& out) {
  if (!s || !*s) return false;
  bool negative = false;
  if (*s == '-' || *s == '+') negative = (*s++ == '-');
  float value = 0.0f;
  bool anyDigit = false;
  while (isDigit(*s)) {
    value = value * 10.0f + static_cast<float>(*s++ - '0');
    anyDigit = true;
  }
  if (*s == '.') {
    ++s;
    float place = 0.1f;
    while (isDigit(*s)) {
      value += place * static_cast<float>(*s++ - '0');
      place *= 0.1f;
      anyDigit = true;
    }
  }
  if (!anyDigit || *s != '\0') return false;
  out = negative ? -value : value;
  return true;
}

bool parseUnsigned(const char* s, uint32_t& out) {
  if (!s || !*s) return false;
  uint32_t v = 0;
  while (*s) {
    if (!isDigit(*s)) return false;
    const uint32_t next = v * 10UL + static_cast<uint32_t>(*s++ - '0');
    if (next < v) return false;
    v = next;
  }
  out = v;
  return true;
}

namespace {

// Parses "HH:MM" at s; on success advances s past it.
bool parseClockAt(const char*& s, uint16_t& minuteOfDay) {
  uint16_t h = 0;
  uint8_t hd = 0;
  while (isDigit(*s) && hd < 2) { h = static_cast<uint16_t>(h * 10 + (*s++ - '0')); ++hd; }
  if (hd == 0 || *s != ':') return false;
  ++s;
  uint16_t m = 0;
  uint8_t md = 0;
  while (isDigit(*s) && md < 2) { m = static_cast<uint16_t>(m * 10 + (*s++ - '0')); ++md; }
  if (md != 2 || h > 23 || m > 59) return false;
  minuteOfDay = static_cast<uint16_t>(h * 60 + m);
  return true;
}

}  // namespace

bool parseClock(const char* s, uint16_t& minuteOfDay) {
  if (!s) return false;
  uint16_t v;
  if (!parseClockAt(s, v) || *s != '\0') return false;
  minuteOfDay = v;
  return true;
}

bool parseClockRange(const char* s, uint16_t& startMin, uint16_t& endMin) {
  if (!s) return false;
  uint16_t a, b;
  if (!parseClockAt(s, a) || *s != '-') return false;
  ++s;
  if (!parseClockAt(s, b) || *s != '\0') return false;
  startMin = a;
  endMin = b;
  return true;
}

bool equalsIgnoreCase(const char* a, const char* b) {
  if (!a || !b) return false;
  while (*a && *b) {
    if (lower(*a++) != lower(*b++)) return false;
  }
  return *a == *b;
}

bool parseBool(const char* s, bool& out) {
  if (equalsIgnoreCase(s, "on") || equalsIgnoreCase(s, "1") || equalsIgnoreCase(s, "yes") ||
      equalsIgnoreCase(s, "true")) {
    out = true;
    return true;
  }
  if (equalsIgnoreCase(s, "off") || equalsIgnoreCase(s, "0") || equalsIgnoreCase(s, "no") ||
      equalsIgnoreCase(s, "false")) {
    out = false;
    return true;
  }
  return false;
}

}  // namespace text
}  // namespace sxb
