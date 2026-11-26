---
title: "TP-002: Potentiometer ADC bench"
summary: Read a potentiometer on the vehicle controller board B1 with the non-actuating bench firmware; measure noise, check stability detection and calibration in the bench monitor, and show wiring faults; ESP32 and potentiometer only.
category: Test Procedures
audience: Developers
tags: [testing, procedure, feature-003, adc, potentiometer]
order: 2
---

# TP-002: Potentiometer ADC bench

**Status:** Reviewed by the owner, 2026-11-17, for bench experimentation only, to run after TP-001 passes; variant A
with a kit potentiometer first, variant B when the steering potentiometers arrive. Corrections the owner asked for at
approval are applied below: the GPIO7 rail-sense precondition, checks of parts, pinout, ADC configuration and wiring
before power, and the RK18 broken-ground characterization. **Variant A does not qualify the final steering sensor
design, and no result of this procedure approves the circuit for powered vehicle operation.**
**Feature:** [Feature 003](../features/003-steering-by-wire.md), Step 0, the first part of experiment E3. **Level:**
Bench, no actuator.
**Firmware revision:** `7d4ec6f`, the same image as [TP-001](TP-001-vehicle-controller-bring-up.md); this procedure
flashes nothing.

## Purpose

Start E3 today with a substitute potentiometer from the owner's electronics kit, since the steering potentiometers
arrive on 2026-11-18:

- see raw ADC, voltage, calibrated position and stability in the bench monitor;
- measure the noise at rest;
- check that the stability rule refuses a capture while the knob moves;
- capture left, center and right and see the validation and the position;
- show what an open wiper and an open supply look like.

The same procedure is run again with a steering potentiometer when it arrives (variant B, below). E3 passes only on
that run, with the real part and the proposed circuit.

## Setup

| Item | State |
| --- | --- |
| Rider | Not applicable: bench only |
| Board | B1, running the TP-001 image, on the bench |
| Wired to B1 | One potentiometer and the passive parts below. Nothing else |
| Servo, motors, motor controller, battery | None connected or nearby |
| Power | USB only, on B1's UART connector |
| Instruments | The bench monitor; a multimeter if available |

### Parts

| Part | Variant A (kit, today) | Variant B (steering potentiometer) |
| --- | --- | --- |
| Potentiometer | Kit potentiometer, linear (marked B, for example B10K), 5 to 50 kΩ; record its marking | The steering potentiometer, 10 kΩ linear |
| Top end resistor, 3V3 to the potentiometer | None (wire), or 1.5 kΩ if the kit has one | 1.5 kΩ |
| Bottom end resistor, potentiometer to GND | None (wire), or 470 Ω if the kit has one | 470 Ω |
| Series resistor, wiper to GPIO1 | 1 kΩ to 4.7 kΩ, always fitted: it protects the pin from a wiring mistake | 3.3 kΩ |
| Capacitor, GPIO1 to GND | 100 nF if the kit has one | 100 nF |
| Pull-down, GPIO1 to GND | 47 kΩ if the kit has one; without it the open-wiper step is skipped | 47 kΩ |
| Rail sense, optional | Two equal resistors (for example 10 kΩ and 10 kΩ) from 3V3 to GND, midpoint to GPIO7 | The same |

Record every value actually used; a substitute within about 30 % is fine for variant A.

### Wiring

```text
3V3 ──[top R or wire]── potentiometer end 1
                         potentiometer wiper ──[series R]──┬── GPIO1
                                                           ├──[100 nF]── GND
                                                           └──[47 kΩ]─── GND
GND ──[bottom R or wire]── potentiometer end 2

optional: 3V3 ──[10 kΩ]──┬──[10 kΩ]── GND
                         └── GPIO7
```

Use B1's own 3V3 and GND pins, read from the board's silkscreen. Never use the 5V pin.

## Preconditions

- [ ] This procedure's status is Reviewed.
- [ ] TP-001 has passed on B1 and B1 runs firmware `7d4ec6f`.
- [ ] **USB is unplugged** while wiring. Every wiring change in the steps below is made with USB unplugged.
- [ ] With USB unplugged, the multimeter (if available) reads more than 1 kΩ between 3V3 and GND, so the
      wiring has no short.
- [ ] Part values checked before wiring: each resistor by its color code or a multimeter, the capacitor by its
      marking, and the potentiometer's marking (B = linear) recorded.
- [ ] Potentiometer pinout checked with the multimeter, USB unplugged: the resistance between the two outer pins is
      fixed (the track), and the resistance from the middle pin (the wiper) to either outer pin changes as the knob
      turns. Record which outer pin goes to 3V3.
- [ ] The ADC configuration is the one firmware `7d4ec6f` prints at start: GPIO1 and GPIO7, 12-bit, 11 dB.
- [ ] Wiring checked against the diagram before USB is plugged in: the wiper reaches GPIO1 only through the series
      resistor; GPIO7 connects only to the midpoint of the rail-sense divider, if that is fitted; nothing else is
      connected to any pin.

## Steps

`PORT` is B1's port. `MON` is `~/.venvs/powerwheels/bin/python tools/bench/pot_monitor.py --port PORT --log <file outside the repository>`, adding `--rail-divider 2.0` when the rail sense is fitted.

| # | Action | Expected result | Result |
| --- | --- | --- | --- |
| 1 | Plug in USB; start `MON` | Identity line with fw `7d4ec6f`; live values; no NO DATA | |
| 2 | Turn the knob slowly end to end and back | Raw ADC follows smoothly. Variant A without end resistors: SATURATED at one or both ends (expected, the ADC reads up to about 3.1 V). Variant B: never saturated, about 0.13 V to 2.86 V | |
| 3 | Set the knob mid-travel and leave it untouched for 60 s | STABLE; record p-p (counts and % of full scale) and sd from the screen, and keep the log | |
| 4 | Turn the knob continuously and press `l` | UNSTABLE while turning; `refused: not stable` | |
| 5 | Hold near one end but clear of saturation, press `l`; mid, press `c`; near the other end, press `r` | Each `captured ...`; validation shows order, span and center margin pass; position reads about −100, 0 and +100 at those points | |
| 6 | Turn the knob across its range | Position moves monotonically between −100 and +100; BEYOND LIMIT only outside the captured ends | |
| 7 | Press `x`, capture right at the left end, left at the right end, and center | Valid (the direction is recorded), and position is now negative toward the end captured as left | |
| 8 | Press `x`, capture left and right with center close to left | Center margin FAIL; no position shown | |
| 9 | Pull-down fitted only. Unplug USB, disconnect the wiper from the series resistor, plug USB in | Raw ADC falls near 0: SATURATED LOW. Reconnect with USB unplugged | |
| 10 | Unplug USB, disconnect the 3V3 lead to the potentiometer, plug USB in | Raw ADC near 0: SATURATED LOW (variant B: below the band). Reconnect with USB unplugged | |
| 11 | RK18 characterization. Unplug USB, disconnect the GND lead to the potentiometer, plug USB in. With the monitor running, record the raw value and band state with the knob near the left end, at mid-travel and near the right end (turning the knob is not a wiring change). Repeat without the pull-down if the kit allows. The moment of disconnection is not observed live, because wiring never changes with power on; the jump it would cause is computed from these readings and the normal readings of step 2 | Without a pull-down: near full scale, SATURATED HIGH. With the 47 kΩ pull-down: record the raw value at each knob position; it may stay below saturation, which is the known weakness RK18 this step measures. Reconnect with USB unplugged | |

## Run 1, variant A (2026-11-17)

**Parts used** (owner, 2026-11-17): B10K linear potentiometer with three leads; 1 kΩ series resistor; 47 kΩ pull-down;
no filter capacitor, by the owner's choice, to measure the unfiltered noise first (the kit's 0.1 µF capacitors are
electrolytic, so polarized); rail sense not fitted in this run (two 10 kΩ available for it later); breadboard and
jumpers; B1 mounted on a pin breakout board with labeled connections.

**GPIO1 check.** Firmware `7d4ec6f` reads GPIO1 (ADC1 channel 0), 12-bit, 11 dB, and configures no pin as an output
(source at that revision). Lonely Binary's pinout lists GPIO1 on header position R4 as "gpio, adc1, touch", outside its
"pins to leave alone" and with nothing on the board attached to it; the RGB LED is on GPIO48
([learn.lonelybinary.com/pinouts/esp32-s3](https://learn.lonelybinary.com/pinouts/esp32-s3)). No schematic was found;
the bare-pin resistance check before wiring confirms nothing on the board loads GPIO1.

### Measurements before power (owner, 2026-11-17, B1 unplugged)

| Check | Reading | Assessment |
| --- | --- | --- |
| Potentiometer track | 10.87 kΩ | Within 8 to 12 kΩ |
| Wiper to an outer leg | About 0 to 11.10 kΩ across the travel; about 5.6 kΩ at mid-travel | Linear; pinout confirmed |
| Series resistor | 0.978 kΩ | Within 5 % of 1 kΩ |
| Pull-down | 47 kΩ available, **not fitted** in run 1a (owner's choice, for the baseline) | Fitted for run 1b |
| Bare board, GPIO1 to GND / to 3V3 | 10.40 MΩ / 10.41 MΩ | Open: nothing on the board loads GPIO1 |
| Bare board, 3V3 to GND | 0.783 kΩ; 0.789 kΩ with probes reversed; 0.841 kΩ on other 3V3 and GND pins | The board's own unpowered circuitry |
| Wired, 3V3 to GND | 0.798 kΩ | No short; within the bare-board spread |
| Wired, GPIO1 to GND across the travel | 1.720 kΩ at one end, 3.664 kΩ near mid, 0.984 kΩ at the other; repeated, consistent | Matches the expected network (series 1 kΩ, the potentiometer, and the board's own 0.8 kΩ across 3V3 and GND: about 1.7, 3.7 and 1.0 kΩ). Series resistor, wiper path and both potentiometer ends connected |

The precondition "more than 1 kΩ between 3V3 and GND" was written without knowing this board, whose bare 3V3-to-GND
reading is about 0.8 kΩ. **Proposed replacement, awaiting the owner's approval:** record the bare board's 3V3-to-GND
reading before wiring; after wiring it must be at least 0.5 kΩ and not more than about 15 % below the bare-board
reading (the potentiometer in parallel accounts for under 10 %); a reading near 0 Ω is a short, stop. The readings
above meet it.

**Pre-power result:** all checks passed. The owner reviewed the proposed replacement criterion and directed the run to
proceed against it (2026-11-17 21:22 EST).

**Plan.** Run 1a without the pull-down: steps 1 to 8 and 10, and step 11 as the no-pull-down comparison. Run 1b with
the 47 kΩ fitted (USB unplugged): step 3 again, step 9, and step 11 (the RK18 case).

### Run 1a results so far (2026-11-17)

| Step | State | Evidence |
| --- | --- | --- |
| 1 Monitor starts | **Pass**: fw `7d4ec6f`, identity complete, live at 20 lines/s; B1 restarted once on the port opening (RK19) | `~/bench-logs/2026-11-17-tp002/run1a-identity.txt` |
| 2 End-to-end sweep | **Observed, not formally recorded**: during TP-003 the readings covered 0 to 4095 (0 to 3179 mV) and the owner saw the display follow; the saturation start points were not noted | TP-003 bridge logs |
| 3 Noise at rest, 60 s | **Preliminary only** (not the formal step): 43 s still at about 1359 counts before the knob was moved, no pull-down, no capacitor. 50 ms means: standard deviation 0.82 counts, range 14 counts. Individual samples: typically 14 counts peak to peak within a 50 ms window, 95th percentile 22, maximum 72; 98 counts (2.4 % of full scale) over the whole period | `~/bench-logs/2026-11-17-tp003/bridge-run2.csv` |
| 4 Capture refused while moving | Outstanding | |
| 5 to 8 Calibration, position, reversed and failed validation | **Not completed on variant A.** The owner held left (raw about 3830 to 3895), right (about 154 to 187) and center (about 2035 to 2105) at 22:25 to 22:27 and pressed the keys; the capture messages were not read back, and the bench calibration was held in memory only and ended when the bridge closed (2026-11-18 19:28 EST). Moved to variant B | `~/bench-logs/2026-11-17-tp003/bridge-222104.csv` |
| 9 to 11 Wiring faults | Outstanding; 9 and the RK18 part of 11 need run 1b with the 47 kΩ fitted | |

**Overnight hold (variant A, no capacitor, no pull-down, rail not wired).** The bridge kept logging from 2026-11-17 22:32 to 2026-11-18 19:28 EST (20.9 h, 1 506 801 windows of 50 ms, no gap over 0.06 s) with the knob near mid-travel. The owner touched the knob once, at 11:50:35 to 11:51:02, to bring it closer to center (the owner's report, matched in the log: readings 2013 to 2144 for 27 s). Untouched before it (13.3 h): hourly means 2049.3 to 2053.4, a step of about 2.5 counts at about 08:45 with no touch. Untouched after it (7.6 h): 2055.4 settling to 2059.4, then 2057.6. Within any hour the 50 ms means had a standard deviation of 0.9 to 1.6 counts. The stability check (means peak to peak over 0.5 s, limit 20 counts) failed in 7 windows, all during the touch: it never called the untouched knob unstable. Individual samples within 50 ms: median 22 counts peak to peak, 95th percentile 25, maximum 245, quieter than the 60 s baseline taken with the owner at the bench (median 67), so before and after comparisons are to be made in one session under the same conditions.

**Finding for Feature 003.** Single-sample spikes reach 2.4 % of full scale while the 50 ms means move by under 0.4 %.
A stability rule that judges single samples against 1 % of full scale will call a still potentiometer unstable from
time to time; the rule should judge filtered values, and the filter capacitor's effect should be measured in run 1b.
Recorded as a proposed change to Feature 003's capture window, to be settled with the formal step 3 results.

## Results to report for RK18

For each wiring fault in steps 9 to 11, record whether it was detectable by the band check, by saturation, by a jump
between windows, or not at all, and at which knob positions. A broken ground that yields an apparently valid steering
position is an unresolved safety concern; the results feed a proposed circuit change recorded under RK18.

## Abort

Unplug the USB cable at once and record what happened if:

- B1 disconnects from USB or restarts when a step changes nothing (a possible short on 3V3);
- any part gets warm;
- readings behave in a way the expected results do not describe.

## Evidence

The monitor log files and a note of the parts used stay outside the repository. The
[Feature 003 progress log](../progress/003-steering-by-wire.md) records each step's result, the noise figures from
step 3, the parts and where the logs are kept. Variant B's run on 2026-11-18 or later is recorded separately.
