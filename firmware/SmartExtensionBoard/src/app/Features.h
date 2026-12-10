/**
 * @file Features.h
 * @brief Build profiles: what is compiled in for each controller.
 *
 * The control core (load manager, overload model, learning, ToD, inverter
 * mode, fail-safe) is identical on every board. What differs is the user
 * interface around it, because an ATmega328P has 32 KB of flash and 2 KB of
 * RAM, and its floating-point maths is emulated in software.
 *
 *   FULL (default; Arduino UNO R4 Minima / WiFi - the reference board)
 *     16x2 LCD, DS3231 RTC, complete serial console, AC-RMS sensing option.
 *
 *   LITE (selected automatically on Arduino UNO R3 / ATmega328P)
 *     No LCD or RTC (set the clock with `time`), and a smaller console.
 *     Buzzer, button, relay LEDs, event log and JSON telemetry
 *     (tools/live_monitor.py) remain, so the board is still fully demonstrable.
 *
 * Force a profile by defining SXB_LITE to 0 or 1 before this header is included.
 */
#pragma once

#if !defined(SXB_LITE)
#if defined(__AVR_ATmega328P__)
#define SXB_LITE 1
#else
#define SXB_LITE 0
#endif
#endif

namespace sxb {
namespace feature {

constexpr bool kLite = SXB_LITE != 0;
constexpr bool kLcd = !kLite;
constexpr bool kRtc = !kLite;
constexpr bool kAcSensing = !kLite;

}  // namespace feature
}  // namespace sxb
