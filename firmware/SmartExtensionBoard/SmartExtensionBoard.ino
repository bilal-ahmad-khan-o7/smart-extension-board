/*
 * Smart Extension Board - priority-aware load management for Indian homes
 * ------------------------------------------------------------------------
 * A low-voltage working model of an extension board ("spike guard") that
 * measures its total current and keeps it inside a budget by switching
 * individual sockets, instead of letting the MCB, fuse or home inverter trip.
 *
 *   - each socket is told what it feeds (fridge, geyser, pump, router ...)
 *   - inverse-time overload detection with a grace period and warning beeps
 *   - sheds the fewest, least important loads that are actually drawing
 *   - compressor restart delay, staggered start after a power cut
 *   - inverter (backup) budget, Time-of-Day peak deferral, timed boost
 *   - learns each socket's current from a single sensor
 *   - serial console, 16x2 LCD, EEPROM settings, watchdog, fail-safe
 *
 * Wiring: see src/app/BoardConfig.h and docs/hardware.md.
 * Console: Serial Monitor at 115200 baud, "Newline", then type `help`.
 *
 * This file is deliberately tiny: all logic lives in src/.
 */

#include "src/app/App.h"

sxb::App app;

void setup() { app.setup(); }

void loop() { app.loop(); }
