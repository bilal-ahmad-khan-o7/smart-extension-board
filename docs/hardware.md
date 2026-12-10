# Hardware

The demonstration board is a **low-voltage (12 V DC) working model**: four 12 V loads stand in for a fridge, a geyser, a pump and a Wi-Fi router/TV. A mains version needs proper isolation, fusing, an enclosure and certified parts; this repository does not describe one.

![Wiring of the demonstration board](img/wiring.drawio.svg)

## Parts

| Part | Notes |
|---|---|
| Arduino UNO R4 Minima or UNO R4 WiFi | the supported board (FULL build). The UNO R3's LITE build does not currently compile. |
| ACS712 current sensor module, 5 A (ACS712-05B) | in series with all sockets, so it measures the board's total current. The 20 A and 30 A versions work too: `cal sensor 20` or `cal sensor 30`. |
| 4-channel relay module | one channel per socket. The tested module energises on HIGH; for a module marked "low level trigger" set `kRelayActiveHigh = false`. |
| 16x2 LCD with a PCF8574 I2C backpack | addresses 0x27 and 0x3F are both probed. FULL build only. |
| DS3231 real-time clock module | keeps the time for the Time-of-Day windows. FULL build only; without it, set the clock with `time HH:MM`. |
| Active buzzer module | overload warning beeps |
| Push button | short press: next LCD page; long press (1.5 s): acknowledge lockouts |
| Switch | stands in for "the house is on inverter": a real board would use an opto-isolated mains-presence detector |
| 12 V DC supply and four 12 V loads | the loads stand in for the appliances (a small fan or DC motor for the fridge, a resistive load for the geyser, a 12 V DC pump, a router or similar for the Wi-Fi socket) |
| Optional: 22 k / 10 k voltage divider | 12 V rail to A1, for measured power and energy. Off by default (`kHasVoltageSense`); the nominal 12 V is used instead. |

## Pins

All pins are defined in [`firmware/SmartExtensionBoard/src/app/BoardConfig.h`](../firmware/SmartExtensionBoard/src/app/BoardConfig.h); change that file when the wiring changes.

| Pin | Connected to |
|---|---|
| D7, D6, D5, D4 | relay inputs IN1 to IN4, for sockets S1 to S4 |
| A0 | ACS712 output |
| A1 | optional voltage divider |
| D2 | push button to GND (internal pull-up) |
| D3 | inverter switch to GND (internal pull-up); closed = on inverter |
| D8 | active buzzer |
| SDA, SCL | LCD backpack and DS3231 (I2C) |
| built-in LED | status |

Fewer relays fitted? Remove entries from `kRelayPins`, or disable a socket at run time with `set <n> enabled off`. Up to six sockets are supported.

## Sockets on the demonstration board

| Socket | Name | Appliance class | Expected current | Behaviour |
|---|---|---|---:|---|
| S1 | Fridge | compressor | 0.15 A | 3-minute restart delay; may displace others after 30 minutes off |
| S2 | Geyser | heater | 0.40 A | shed first (priority 8); deferred in the peak window and on inverter |
| S3 | Pump | motor | 0.35 A | 2 s start-up surge allowance; deferrable |
| S4 | WiFi-TV | electronics | 0.30 A | essential: never shed |

The budget is 1.0 A on mains and 0.6 A on inverter. Everything here can be changed over the serial console and saved with `save`; see the README for the commands.

## Calibration

- **Zero.** At every boot, with all relays open, the firmware measures the ACS712's zero-current output. It must read within 60 counts of mid-scale, or the board reports a wiring fault. `cal zero` repeats the measurement; switch the appliances off at their own switches first.
- **Gain.** With a load of at least 0.3 A running, measure the current with a multimeter and enter it: for example `cal amps 0.52`. A sensor fitted the wrong way round still works, because the sign is kept.
- **Voltage** (only with the divider fitted): `cal volts <V>` with the voltage a multimeter shows.

Then `save` to keep the calibration in EEPROM.
