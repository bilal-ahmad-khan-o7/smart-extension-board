#include "Platform.h"

#if defined(ARDUINO_ARCH_AVR)
#include <avr/wdt.h>
#elif defined(ARDUINO_ARCH_RENESAS)
#include <WDT.h>
#endif

namespace sxb {
namespace platform {

void watchdogStart() {
#if defined(ARDUINO_ARCH_AVR)
  wdt_enable(WDTO_2S);
#elif defined(ARDUINO_ARCH_RENESAS)
  WDT.begin(2000);
#endif
}

void watchdogKick() {
#if defined(ARDUINO_ARCH_AVR)
  wdt_reset();
#elif defined(ARDUINO_ARCH_RENESAS)
  WDT.refresh();
#endif
}

#if defined(__AVR__)
extern "C" char* __brkval;
extern "C" char __heap_start;
#endif

int freeMemory() {
#if defined(__AVR__)
  char top;
  return static_cast<int>(&top - (__brkval ? __brkval : &__heap_start));
#else
  return -1;
#endif
}

const __FlashStringHelper* boardName() {
#if defined(ARDUINO_AVR_UNO)
  return F("Arduino UNO R3 (ATmega328P)");
#elif defined(ARDUINO_UNOR4_WIFI)
  return F("Arduino UNO R4 WiFi (RA4M1)");
#elif defined(ARDUINO_UNOR4_MINIMA)
  return F("Arduino UNO R4 Minima (RA4M1)");
#else
  return F("Arduino-compatible board");
#endif
}

}  // namespace platform
}  // namespace sxb
