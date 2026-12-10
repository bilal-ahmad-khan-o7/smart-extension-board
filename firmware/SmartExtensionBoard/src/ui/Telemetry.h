/**
 * @file Telemetry.h
 * @brief One JSON object per line on the serial port, for logging or plotting on a PC.
 *
 *   {"t":123.4,"i":0.823,"b":1.00,"v":12.0,"lv":0,"h":0.00,"src":0,"tb":3,
 *    "sim":0,"st":[4,4,6,4],"d":[0.15,0.00,0.35,0.30],"wh":3.21}
 *
 *   t  uptime s        i  total current A     b  active budget A
 *   v  supply V        lv overload level      h  heat (0..1 = shed point)
 *   src 0 grid/1 inv   tb tariff band         sim virtual loads active
 *   st socket states   d  estimated draw A    wh energy since boot
 *
 * Console replies never start with '{', so a host can tell the two apart.
 */
#pragma once

#include <Arduino.h>

namespace sxb {

class App;

namespace telemetry {

void emit(Print& out, const App& app, uint32_t nowMs);

}  // namespace telemetry
}  // namespace sxb
