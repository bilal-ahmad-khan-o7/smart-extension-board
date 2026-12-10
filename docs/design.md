# Design

## Architecture

![Firmware layers and the host-side build](img/architecture.drawio.svg)

- **Wiring vs behaviour.** How the board is wired lives in `app/BoardConfig.h` and needs a recompile. How it behaves (budgets, sockets, priorities, Time-of-Day windows) lives in `core/Settings`, is edited over the serial console, and is saved to EEPROM with a CRC-16.
- **A portable core.** `core/` is plain C++ with no Arduino dependency. The same sources are compiled on a PC in `host/`, around a simulated board, for the unit tests and the evening scenario.
- **Build profiles.** `app/Features.h` selects FULL on the UNO R4 and LITE on the UNO R3. The control core is identical in both; LITE drops the LCD, the RTC and part of the console, aiming at the R3's 32 KB of flash and 2 KB of RAM. The LITE build does not currently compile, so the UNO R4 is the supported board.
- **The sketch is tiny.** `SmartExtensionBoard.ino` only calls `App::setup()` and `App::loop()`.

## The control step

Every 100 ms (five 50 Hz mains cycles) `App`:

1. averages 200 current samples and checks them: readings near either ADC rail mean a disconnected, shorted or clipping sensor;
2. passes the measurement, the supply source (mains or inverter) and the tariff band to `LoadManager::update()`;
3. copies the decided relay states to the relays, and updates the LCD, the buzzer and the optional JSON telemetry;
4. kicks the watchdog (2 s timeout).

## Socket states

![Socket state machine](img/socket_states.drawio.svg)

Each socket is in exactly one state. Only STARTING and ON close its relay.

- **Power-up.** All sockets start in WAITING and come on one at a time, most important first, at least 1.5 s apart. A fridge first waits out its restart delay, because the power may have just come back after a cut.
- **Restoring.** A socket in WAITING, or in SHED after its back-off, is switched on only if its learned current fits within 90 % of the budget. Essential and boosted sockets are restored regardless.
- **Shedding.** On an overload the controller picks the fewest, least important sockets that are actually drawing, to bring the load back under 90 % of the budget. Among equal priorities it prefers sockets that have been on for a while, then bigger loads.
- **Back-off and lockout.** A shed socket waits 30 s before it may return, doubling on every re-trip (up to 30 min). Three re-trips in a row, each within 2 minutes of a restore, lock it out until the user acknowledges. After 10 minutes on, its strikes are forgiven.
- **Starvation.** A fridge that has been shed for longer than 30 minutes may displace lower-priority loads, so food does not warm up.

## Overload detection

![Overload tolerance against load](img/overload_curve.drawio.svg)

`OverloadDetector` keeps a "heat" bucket, like the thermal element of an MCB. Each step adds ((I / I<sub>budget</sub>)² − 1) × Δt, so the bucket fills faster the bigger the overload, and drains when the load is under the budget. The capacity is set so that a 20 % overload lasts exactly the configured grace time (10 s by default). Between "over budget" and "bucket full" the board is in WARNING: it beeps faster and faster, and the LCD counts down to the shed.

A separate instantaneous threshold, 1.5 times the budget, sheds at once (HARD TRIP), like an MCB's magnetic trip. While an appliance is inside its start-up surge window that threshold is raised to 2.4 times the budget, so a pump or fridge starting is not mistaken for a fault.

## Appliance classes

Each socket is told what it feeds; the class sets its defaults. Times are real-world: the demo speed (`speed 10`) divides the policy timers, but not the surge windows.

| Class | Examples | Restart delay | Surge window | Default priority | Deferrable | Essential |
|---|---|---:|---:|---:|:---:|:---:|
| Electronics | router, TV, set-top box, CPAP | | 0.5 s | 1 | | yes |
| Compressor | fridge, AC, water cooler | 180 s | 3 s | 2 | | |
| Lighting | lights, fans | | 0.3 s | 3 | | |
| General | anything else | | 0.5 s | 5 | | |
| Motor | water pump, washing machine, mixer | 10 s | 2 s | 6 | yes | |
| Heater | geyser, immersion rod, iron, kettle | | 0.2 s | 8 | yes | |

Priority 1 is the most important; 9 is shed first. A compressor may also displace lower-priority loads after 30 minutes off. Each class also has a minimum on-time (2 min for a compressor, 1 min for a heater or motor, 30 s for general loads, none for electronics and lighting): between sockets of equal priority, one still inside it is shed last.

## Learning each socket's current

There is only one current sensor, so `LoadEstimator` learns each socket's running current from the step in the total when that socket's relay switches: it waits 200 ms for the relay to release, then averages over 600 ms. A change in the total that no relay caused (an appliance switched by hand) is attributed to the socket whose learned current matches it within 30 %. These estimates decide what fits when restoring and which sockets are worth shedding.

## Time of Day and the inverter

- **Peak tariff** (18:00 to 22:00 by default): deferrable sockets in automatic mode are held off. The clock comes from the DS3231, or from `time HH:MM`.
- **On inverter** (the supply switch closed): the smaller backup budget applies, and deferrable sockets are held off as well.
- **Boost:** `on <n> <minutes>` keeps a socket on despite both, then returns it to automatic control.

## Fail-safe

If the current reading is implausible for 0.5 s (five windows), the board cannot know the load, so it switches off every socket that is not protected (essential or boosted) and reports a sensor fault. After 2 s of plausible readings it returns those sockets to WAITING, and they come back one at a time.

## Telemetry

With `telemetry on`, the board prints one JSON object per line every 0.5 s, for logging or plotting on a PC:

```json
{"t":123.4,"i":0.823,"b":1.00,"v":12.0,"lv":0,"h":0.00,"src":0,"tb":3,"sim":0,"st":[4,4,6,4],"d":[0.15,0.00,0.35,0.30],"wh":3.21}
```

| Key | Meaning |
|---|---|
| `t` | uptime, s |
| `i`, `b`, `v` | total current (A), active budget (A), supply voltage (V) |
| `lv`, `h` | overload level (0 normal, 1 warning, 2 trip, 3 hard trip); heat, 0 to 1 (1 = shed point) |
| `src`, `tb` | supply (0 mains, 1 inverter); tariff band (0 unknown, 1 solar, 2 normal, 3 peak) |
| `sim` | 1 while virtual loads are active |
| `st`, `d` | each socket's state (see `core/Types.h`) and estimated draw (A) |
| `wh` | energy since boot, Wh |
