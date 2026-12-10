/**
 * @file Names.h
 * @brief Human-readable names for the core enums (kept in flash, not RAM).
 */
#pragma once

#include <Arduino.h>

#include "../core/EventLog.h"
#include "../core/Types.h"

namespace sxb {
namespace names {

const __FlashStringHelper* appliance(ApplianceClass c);  ///< "heater"
bool parseAppliance(const char* text, ApplianceClass& out);

const __FlashStringHelper* state(SocketState s);       ///< 4 chars, e.g. "SHED"
const __FlashStringHelper* stateShort(SocketState s);  ///< 2 chars, e.g. "SH"
const __FlashStringHelper* mode(SocketMode m);         ///< "auto" / "on" / "off"
const __FlashStringHelper* tariff(TariffBand b);       ///< 4 chars, e.g. "PEAK"
const __FlashStringHelper* supply(SupplySource s);     ///< "GRID" / "INVT"
const __FlashStringHelper* level(OverloadLevel l);     ///< "NORMAL" ...
const __FlashStringHelper* event(EventType e);         ///< "SHED" ...

/// Case-insensitive compare of a RAM string with a flash string.
bool equals(const char* ram, const __FlashStringHelper* flash);
/// Copy a flash string into RAM; returns its length.
uint8_t copy(char* dst, uint8_t capacity, const __FlashStringHelper* src);

}  // namespace names
}  // namespace sxb
