/**
 * @file TextFormat.h
 * @brief Tiny, allocation-free number formatting and parsing.
 *
 * printf("%f") is not available on AVR and strtod()/dtostrf() differ between
 * Arduino cores, so the console and LCD use these portable helpers instead.
 */
#pragma once

#include <stddef.h>
#include <stdint.h>

namespace sxb {
namespace text {

/**
 * Write `value` with `decimals` digits after the point (0-3), right-aligned
 * in `width` characters (0 = no padding). Always NUL-terminates.
 * @return number of characters written (excluding the terminator).
 */
uint8_t formatFixed(char* out, size_t capacity, float value, uint8_t decimals, uint8_t width = 0);

/// "HH:MM" for a minute-of-day value. `out` needs 6 bytes.
void formatClock(char* out, uint16_t minuteOfDay);

/// Parse a plain decimal such as "1.25", "-0.5", "3". Rejects trailing junk.
bool parseDecimal(const char* s, float& out);

/// Parse an unsigned integer. Rejects trailing junk and overflow.
bool parseUnsigned(const char* s, uint32_t& out);

/// Parse "HH:MM" (24 h) into minutes after midnight.
bool parseClock(const char* s, uint16_t& minuteOfDay);

/// Parse "HH:MM-HH:MM" into a window.
bool parseClockRange(const char* s, uint16_t& startMin, uint16_t& endMin);

/// Parse on/off/1/0/yes/no/true/false.
bool parseBool(const char* s, bool& out);

/// ASCII case-insensitive equality.
bool equalsIgnoreCase(const char* a, const char* b);

}  // namespace text
}  // namespace sxb
