/**
 * @file Format.h
 * @brief Column-aligned printing helpers for the console.
 */
#pragma once

#include <Arduino.h>

namespace sxb {
namespace fmt {

void fixed(Print& out, float value, uint8_t decimals, uint8_t width = 0);
void padded(Print& out, const char* text, uint8_t width);
void padded(Print& out, const __FlashStringHelper* text, uint8_t width);
void clock(Print& out, uint16_t minuteOfDay);
void spaces(Print& out, uint8_t n);

}  // namespace fmt
}  // namespace sxb
