# Smart Extension Board

[![CI](https://github.com/bilal-ahmad-khan-o7/smart-extension-board/actions/workflows/ci.yml/badge.svg)](https://github.com/bilal-ahmad-khan-o7/smart-extension-board/actions/workflows/ci.yml)
[![License: MIT](https://img.shields.io/badge/license-MIT-blue.svg)](LICENSE)

An Arduino-based extension board ("spike guard") that measures the total current it supplies and keeps it inside a budget by switching individual sockets. It acts before the MCB, fuse or home inverter trips, and it does so the way a household would: the geyser waits, the Wi-Fi router never goes off. This repository is a low-voltage (12 V DC) working model.

- **Knows what each socket feeds:** a fridge, geyser, pump, router and so on. Each appliance class has its own priority, start-up surge allowance and restart delay.
- **Inverse-time overload detection,** like an MCB's thermal trip: a small overload is tolerated longer than a large one, start-up surges pass, and warning beeps give the user time to act.
- **Sheds the fewest, least important sockets that are actually drawing,** and brings them back one at a time when they fit, with a back-off that doubles on every re-trip.
- **Fridge-aware:** a compressor waits out its restart delay after a power cut, and one that has been off too long may displace lower-priority loads.
- **Inverter and tariff aware:** a smaller budget while the house is on inverter backup, deferral of geyser and pump in the evening peak, and a timed "boost" that overrides both.
- **Learns each socket's current** from a single sensor, by watching the step when a relay switches.
- **Serial console, 16x2 LCD, EEPROM settings,** a watchdog, and a fail-safe that keeps only essential sockets on if the sensor reading becomes implausible.

![An evening on the simulated board](docs/img/evening_scenario.drawio.svg)

The figure is the real firmware core running a scripted evening on a simulated board (`host/scenario/`): a power cut, an overloading pump, the peak-tariff window and an inverter outage.

## Hardware

An Arduino UNO R4 (Minima or WiFi), an ACS712 current sensor in series with all sockets, a 4-channel relay module, a 16x2 I2C LCD, a DS3231 clock, a buzzer, a push button and a switch that stands in for "house is on inverter". The wiring, pin table and calibration are in [docs/hardware.md](docs/hardware.md).

| Build profile | Board | What it includes |
|---|---|---|
| **FULL** (default) | Arduino UNO R4 Minima / WiFi | everything: LCD, RTC, full console, optional AC-RMS sensing |
| LITE (automatic) | Arduino UNO R3 (ATmega328P) | **does not currently compile.** Meant to run the same control core without the LCD, RTC and part of the console, within 32 KB of flash and 2 KB of RAM |

## Getting started

1. Open `firmware/SmartExtensionBoard/SmartExtensionBoard.ino` in the Arduino IDE. No extra libraries are needed: the LCD and RTC drivers are part of the project.
2. Select the board (UNO R4 Minima or UNO R4 WiFi) and upload.
3. Open the Serial Monitor at **115200 baud** with **Newline**, and type `help`.

The board starts at demo speed (`speed 10`: policy timers run 10 times faster, so a 3-minute fridge delay takes 18 s). Use `speed 1` for real time, and `save` to keep changes in EEPROM.

### Console commands

| Command | What it does |
|---|---|
| `status`, `sockets` | load, budget, clock, and the socket table |
| `on <n> [minutes]`, `off <n>`, `auto <n>` | force a socket on (with minutes: a timed boost), keep it off, or return it to automatic control |
| `ack` | clear lockouts (same as a long button press) |
| `set <n> <field> <value>` | configure a socket: `name`, `class`, `prio`, `rated`, `essential`, `defer`, `enabled` |
| `budget [grid\|inverter <amps>]` | show or set the load budgets |
| `grace <seconds>` | time tolerated at 120 % load (FULL) |
| `supply auto\|grid\|inverter` | override the mains/inverter input |
| `time <HH:MM>`, `tod ...` | set the clock; Time-of-Day peak and solar windows (FULL) |
| `speed <1-60>` | demo time-scale for the policy timers |
| `cal ...` | sensor calibration: `zero`, `amps <A>`, `volts <V>`, `sensor 5\|20\|30` |
| `sim ...` | virtual loads, for demonstrating without appliances |
| `log`, `telemetry on\|off` | recent events (FULL); one JSON line every 0.5 s |
| `save`, `load`, `defaults` | store, reload (FULL) or reset the settings |

The push button cycles through the LCD pages with a short press and acknowledges lockouts with a long press (1.5 s).

## How it works

Every 100 ms the firmware averages 200 current samples and hands one measurement to the `LoadManager`, which decides the state of every relay. The overload detector integrates (I/I<sub>budget</sub>)² − 1 like the thermal element of an MCB, so the time allowed depends on how far over the budget the load is. [docs/design.md](docs/design.md) covers the architecture, the socket state machine, the overload model and the shedding and restoring rules.

## Tests on a PC

Everything under `firmware/.../src/core/` is plain C++ with no Arduino dependency, so the control logic is unit-tested on a PC against a simulated board (`host/BoardSim`). The tests also run in CI on every push.

```bash
bash host/build.sh --scenario
```

```powershell
powershell -ExecutionPolicy Bypass -File host\build.ps1 -Scenario
```

Either command builds and runs the 32 unit tests, then runs the evening scenario and writes `host/build/evening_scenario.csv`. Both need `g++` (C++14).

## Repository layout

| Path | Contents |
|---|---|
| `firmware/SmartExtensionBoard/` | the Arduino sketch; `src/` holds `app/`, `core/`, `drivers/`, `hal/`, `storage/` and `ui/` |
| `host/` | the simulated board, unit tests, the evening scenario, and the build scripts |
| `docs/` | hardware and design notes; `docs/img/` holds the figures (draw.io: open them in draw.io to edit) |

## License

MIT; see [LICENSE](LICENSE).
