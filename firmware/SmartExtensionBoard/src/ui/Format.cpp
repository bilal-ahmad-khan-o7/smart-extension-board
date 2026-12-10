#include "Format.h"

#include <string.h>

#include "../core/TextFormat.h"
#include "Names.h"

namespace sxb {
namespace fmt {

void spaces(Print& out, uint8_t n) {
  while (n--) out.write(' ');
}

void fixed(Print& out, float value, uint8_t decimals, uint8_t width) {
  char buf[16];
  text::formatFixed(buf, sizeof buf, value, decimals, width);
  out.print(buf);
}

void padded(Print& out, const char* text, uint8_t width) {
  const size_t n = strlen(text);
  out.print(text);
  if (n < width) spaces(out, static_cast<uint8_t>(width - n));
}

void padded(Print& out, const __FlashStringHelper* text, uint8_t width) {
  char buf[24];
  names::copy(buf, sizeof buf, text);
  padded(out, buf, width);
}

void clock(Print& out, uint16_t minuteOfDay) {
  char buf[6];
  text::formatClock(buf, minuteOfDay);
  out.print(buf);
}

}  // namespace fmt
}  // namespace sxb
