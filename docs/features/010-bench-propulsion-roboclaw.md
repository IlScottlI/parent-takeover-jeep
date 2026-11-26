---
title: "Feature 010: Bench propulsion through the RoboClaw"
summary: The rear motors driven wheels-up through the RoboClaw 2x30A over packet serial from B1, with the Xbox left stick forward and back, LB held, a 20 % duty cap, the RoboClaw's serial timeout as the fail-safe and a MOTORS commissioning tab; accepted.
category: Feature Specs
audience: Developers
tags: [propulsion, roboclaw, motor-controller, xbox, packet-serial, wheels-up]
order: 10
---

# Feature 010: Bench propulsion through the RoboClaw

**Status:** Accepted by the owner 2026-11-22 (Q3 to Q8 take their recommended answers). Step 1 done (the RoboClaw is
set up, E2); Step 2 in progress: the logic link is wired and B1's read-only link is built.
**Progress:** [log](../progress/010-bench-propulsion-roboclaw.md).
**Requirements:** R7, R8, R19, R20, R21, R23, R26 (battery voltage read through the RoboClaw), R27, R32.

**In one sentence:** with the Jeep on its stand, the rear wheels off the ground and nobody in the seat, the owner arms
the motors on the CrowPanel, holds LB on the Xbox controller and pushes the **left stick forward or back**, and the rear
wheels turn forward or in reverse, never above the **duty cap (20 %)**, stopping when LB is released, when B is pressed,
when the controller's link is lost, when the steering loop holds, or, if B1 itself stops talking, by the RoboClaw's own
**serial timeout**.

This feature is propulsion from the parent's controller only. Feature 009 (production mode: the rider's steering wheel
and pedal, the View toggle) stays deferred and builds on this one; the pedal stays display-only here.

**Scope:**

| # | Delivers | Priority |
| --- | --- | --- |
| S1 | **Hardware readiness**, done by the owner before any motor lead is connected: a main cut-off switch in the RoboClaw's battery positive with the regen diode across it, the fuse, wire gauge, the logic link (B1 GPIO17 to S1, S2 to GPIO10, GND) and M1 = left rear, M2 = right rear | P1 |
| S2 | **RoboClaw set up once** for packet serial, address 0x80, 115200 baud, saved to its memory, from the bench PC over USB (E2) | P1 |
| S3 | **Packet serial driver** in a host-tested library (`lib/roboclaw`): packet building, CRC16, the 0xFF acknowledgement, read replies with CRC, a 10 ms recovery after an error, and counters of timeouts and CRC errors | P1 |
| S4 | **Safety settings written and checked by B1** at every boot and after every RoboClaw reset: serial timeout, main battery minimum and maximum, current limit per motor. Each write must be acknowledged; propulsion is refused until all are | P1 |
| S5 | **Telemetry**: B1 reads firmware version, battery voltage, both motor currents, temperature and the status bits at 10 Hz and reports them as an `M` line (D8) | P1 |
| S6 | **Propulsion core** in the host-tested steering library: arming, the left stick's vertical axis to a signed duty with a deadband, the duty cap, a ramp, and every stop rule (S7) | P1 |
| S7 | **Stop rules**: LB released (duty 0, stays armed); B pressed, controller link lost, steering loop not LIVE and running, RoboClaw not answering or reporting an error, battery out of range, or a settings check failing (duty 0 and disarmed). Re-arming only from the CrowPanel with the stick centred and LB released | P1 |
| S8 | **Duty command every 20 ms** while B1 runs (zero when not driving), so the serial timeout trips only when B1 stops | P1 |
| S9 | **MOTORS tab** on the CrowPanel (commissioning view, R32): RoboClaw link, version, battery, currents, temperature, decoded status, settings checked, ARM and DISARM, armed state and the reason it is not, stick and duty bars, and the duty cap. The same data in the web state and a `-motors.csv` log | P1 |
| S10 | **Duty cap setting** in SETTINGS, 5 to 50 % in steps of 5, default 20 % (D2), stored with the other bench settings | P2 |
| S11 | Host tests of the driver and the propulsion core; bench-service tests of the new lines and commands | P1 |
| S12 | TP-013 (written in step 6): the wheels-up check of every scenario below, rider-free | P1 |

**Not in scope:**

- **Any rider, and any ground test.** The rear wheels are off the ground for every powered test of this feature, and
  nothing here authorizes a ride or a ground trial ([Safety](../system/03-safety.md#testing-rules),
  [R7](../requirements.md#r7---rider-free-testing)).
- **The pedal driving the motors**, production mode, the View toggle and rider authority: Feature 009, which builds on
  this feature (D1). The pedal stays display-only.
- A duty cap above 50 %: raising the ceiling needs the ground-trial spec.
- Speed control with encoders, a vehicle speed source and a speedometer (RK15).
- The RoboClaw's E-stop input wired to B1 (GPIO39 to S4). The cut-off switch and the serial timeout are the stops in
  this feature (Q6).
- The service interlock contactor and the keyed switch (SD18), the Milwaukee M18 battery (R29) and battery charging.
- Turning while driving with differential (left and right different) duty: both motors get the same duty.
- Motion Studio settings beyond mode, address and baud (PID, encoders, RC or analog modes).
- Running without the bench PC: arming still comes from the CrowPanel through the bench service.

## Acceptance scenarios

- **S1.1** Given the owner's wiring, when TP-013 Part A is walked through with the motors disconnected, then the cut-off
  switch removes power from the RoboClaw, the regen diode is across it (band toward the battery), the logic link is
  three wires (no 5 V from the RoboClaw header), and each motor pair is labelled M1 left or M2 right.
- **S2.1** Given the RoboClaw connected to the bench PC by USB with its motors disconnected, when the setup script
  runs, then it reads the firmware version and battery voltage, sets packet serial, 0x80 and 115200, saves them and
  reads the version again after the RoboClaw restarts.
- **S3.1** Given the host tests, then the CRC of the manual's example packets matches, a write is accepted only on 0xFF,
  a read with a bad CRC is rejected and counted, and a missing reply times out and is counted.
- **S4.1** Given B1 starting with the RoboClaw powered, then within 2 s B1 reports `settings OK` with the values written,
  or names the setting that was not acknowledged; while not OK, ARM is refused with that reason.
- **S4.2** Given the RoboClaw power-cycled while B1 runs, when the RoboClaw answers again (its reset warning bit set),
  then B1 disarms, writes the settings again and reports them.
- **S5.1** Given the RoboClaw powered, then the MOTORS tab shows its version, a battery voltage within 0.3 V of the
  owner's multimeter, currents, temperature and status, refreshed at least every 0.5 s, and NO REPLY within 1 s of the
  logic link being unplugged.
- **S6.1** Given armed, LB held and the stick pushed fully forward, then the duty rises to the cap (20 %) over the ramp
  time and both rear wheels turn forward; fully back turns both in reverse at the cap.
- **S6.2** Given armed and LB held, when the stick is inside the deadband, then the duty is 0.
- **S6.3** Given armed, LB held and the stick moved from full forward to full back, then the duty ramps down through 0
  before it reverses; it never jumps from forward to reverse.
- **S7.1** Given the wheels turning, when LB is released, then the duty is 0 within one command period (20 ms) and the
  motors stay armed.
- **S7.2** Given the wheels turning, when B is pressed, then the duty is 0 at once, the motors disarm and the steering
  holds (Feature 008 D14); ARM is refused while B is held.
- **S7.3** Given the wheels turning, when the controller is switched off, then the duty is 0 and the motors disarm
  within the link timeout plus the connection's supervision timeout (about 3.1 s, Feature 008 D20).
- **S7.4** Given the wheels turning, when the steering loop holds or stops (any reason), then the duty is 0 and the
  motors disarm at once.
- **S7.5** Given the wheels turning, when B1 is reset (EN button), then the wheels stop within the serial timeout plus
  0.2 s, and after boot the motors are disarmed.
- **S7.6** Given the wheels turning, when the RoboClaw reports an error bit or misses three replies in a row, then the
  duty is 0 and the motors disarm with the reason shown.
- **S7.7** Given disarmed, when ARM is pressed with the stick out of the deadband or LB held, then ARM is refused with
  the reason.
- **S8.1** Given B1 running, then a duty command goes to the RoboClaw at least every 20 ms, armed or not (logged count).
- **S9.1** Given every state above, then the MOTORS tab shows it within 0.5 s, with the reason when not armed.
- **S10.1** Given the duty cap changed in SETTINGS, then it is stored, applies at the next ARM, and values outside 5 to
  50 are refused.
- **S11.1** Given the gate, then the host tests of S3, S6 and S7 and the bench-service tests pass.
- **S12.1** Given TP-013 reviewed for the built revision, then its run record shows every scenario above.

## Changes to existing behavior

| Existing behavior | Change | Owner page |
| --- | --- | --- |
| The rear motors stay disconnected for every test (owner's standing rule since Feature 003) | Modified: they are connected only for TP-013 Part C onward, wheels up, rider-free, after Parts A and B pass | [Safety](../system/03-safety.md#testing-rules) |
| B latches HOLD of the steering (Feature 008 D14) | Extended: B also stops and disarms propulsion | [Feature 008](008-phase-1-xbox-bench-control.md) |
| The left stick's vertical axis is unused | Now the throttle: forward and back (D1). If the steering is mapped to the left stick too, one stick does both | [Feature 008](008-phase-1-xbox-bench-control.md) |
| The pin map proposes GPIO17/18 for the motor controller | Changed by D7: GPIO17 TX to S1, GPIO10 RX from S2 (GPIO18 has no terminal on the carrier) | [Hardware interfaces](../system/02-hardware-interfaces.md#pin-assignment) |
| Motor controller contracts marked "to confirm" (link, serial timeout, E-stop inputs) | Confirmed from the BasicMicro manual (E1) and recorded in the hardware interfaces page in this feature's pull request | [Hardware interfaces](../system/02-hardware-interfaces.md#motor-controller) |

## Decisions taken at review

| # | Decision | Where |
| --- | --- | --- |
| D1 | Owner, 2026-11-21: the **Xbox controller drives the wheels first**, with the **left stick forward for forward and back for reverse**. The pedal waits for production mode (Feature 009) | [Scope](#feature-010-bench-propulsion-through-the-roboclaw) |
| D2 | Owner, 2026-11-21: the **duty cap is 20 %** for the first wheels-up runs, raised later from SETTINGS | [S10](#acceptance-scenarios) |
| D3 | Owner, 2026-11-21: **forward and reverse in the first build**, both on the left stick | [S6](#acceptance-scenarios) |
| D4 | Owner, 2026-11-21: **B1 writes and checks the RoboClaw's safety settings** (serial timeout, battery limits, current limit) at every boot, and refuses propulsion unless they are acknowledged. Only mode, address and baud are set once from the PC (S2), because B1 cannot reach the RoboClaw until they are | [S4](#acceptance-scenarios) |
| D5 | Owner, 2026-11-22: the controller layout is fixed as **left stick forward and back for forward and reverse, right stick left and right for steering** (the default mapping, Feature 008 D20). The throttle obeys the **control source** (Feature 009 D7, D8): with PARENT: XBOX the left stick drives and the kid's pedal commands nothing; with KID: WHEEL + PEDAL the pedal drives (when that lands) and the stick commands nothing. Once the throttle exists, the STEER WITH left-stick mapping option is to be removed or refused, so one stick never does both | [S6](#acceptance-scenarios) |
| D6 | Owner, 2026-11-22: the battery is the **stock 12 V sealed lead-acid** (read 12.7 V by the RoboClaw at rest, E2) and the RoboClaw feed is **14 AWG** behind a **25 A fuse** (corrected by D12: 12 AWG, now 30 A) | [S1](#acceptance-scenarios) |
| D7 | Owner's photo, 2026-11-22: B1's screw-terminal carrier has **no terminal for GPIO18**, so the RoboClaw's reply line (S2) goes to **GPIO10** instead; TX stays on GPIO17. GPIO10 is on the same terminal strip, is not a strapping, flash or PSRAM pin, and has no other use in the pin map; the ESP32-S3 routes UART1 to any GPIO | [S1](#acceptance-scenarios) |
| D8 | Build, 2026-11-22: the telemetry line is **`M`**, not `R`: `R` is already B1's answer to a command. The bench service logs it to `-motors.csv` | [S5](#acceptance-scenarios) |
| D9 | Owner, 2026-11-22, after the first motor runs: **the pedal drives in source KID** (forward only; reverse only from the Xbox for now), the stick in source XBOX, never both. A **MAX POWER** setting (5 to 50 %, step 5, **default 20 %**: a toddler will drive) caps every source. Output tests always run with the motors connected: with open outputs the RoboClaw's current offset reads as regeneration and blocks every decrease in duty | [S7](#acceptance-scenarios) |
| D10 | Wiring found on the stand, 2026-11-22: **M1 = left rear, red on M1A, black on M1B; M2 = right rear, light blue on M2A, orange on M2B**; positive duty drives both wheels forward | [S1](#acceptance-scenarios) |
| D11 | Owner, 2026-11-22: **RB is a boost button**, XBOX source only: while LB is held, RB raises the cap to **BOOST POWER** (a setting, default 100 %). Proposed safeguards: boost ramps up over about 1.5 s and drops back to MAX POWER at once on release; RB alone does nothing; never for the pedal; off if the enable button is mapped to RB. With a 25 A fuse on 14 AWG, the per-motor current limit drops to 12 A (24 A for both) until the feed is upgraded, so a hard boost start is held by the RoboClaw rather than blowing the fuse | [S7](#acceptance-scenarios) |
| D12 | Owner, 2026-11-22: the RoboClaw's feed is **12 AWG** (not 14 as first reported in D6) and the fuse is now **30 A** slow-blow. The per-motor current limit rises from D11's 12 A to **14 A** (28 A for both, under the fuse). Measured wheels-up: about 10 A per motor spinning up at 40 % | [S1](#acceptance-scenarios) |
| D13 | Owner, 2026-11-22: the **fuse rating is a setting** (SETTINGS > DRIVING > FUSE RATING, 10 to 60 A in steps of 5, default 30) so another vehicle's wiring can be entered. B1 derives each motor's current limit as (fuse - 2) / 2 A, within 4..30 A (30 A fuse: 14 A each), writes it to the RoboClaw and reads it back; refused while armed | [S4](#acceptance-scenarios) |
| D14 | Owner, 2026-11-22: a separate **KID MAX POWER** (SETTINGS > DRIVING, 5 to 50 %, default 20 %) caps the pedal, so a toddler can be held lower than the parent; the stick's cap is **PARENT MAX POWER** (the MAX POWER of D9). B1 command E | [S7](#acceptance-scenarios) |
| D15 | Owner, 2026-11-22: the **wire gauge** of the feed is a setting too (SETTINGS > WIRING, 8 to 18 AWG, default 12). The current budget sent to B1 is the lower of the fuse and the wire's rating: 18 AWG 10 A, 16 15 A, 14 20 A, 12 30 A, 10 40 A, 8 55 A (typical short automotive runs, chosen conservatively; to be checked against the wire's own rating). Each motor gets (budget - 2) / 2 A | [S4](#acceptance-scenarios) |
| D16 | Owner, 2026-11-22: the **throttle input is part of the controller mapping** (SETTINGS > CONTROLLER > THROTTLE): left stick (default), right stick, triggers (RT forward, LT back, proportional) or A forward / X back (full cap). It is the fifth digit of the mapping code (throttle*10000 + resume*1000 + stick*100 + enable*10 + stop), changed with the loop OFF. Refused: A / X with A or X stopping or resuming; triggers with LT or RT as the enable button | [S6](#acceptance-scenarios) |
| D17 | Owner, 2026-11-22: the **stock shifter** (two rocker switches pushed by the lever: up forward, down reverse, middle neutral) is reused as an input. Its stock 12 V wiring is removed; one contact pair per switch goes to **B1 GPIO11 (forward) and GPIO12 (reverse)** against GND with internal pull-ups, debounced 30 ms. In KID the pedal drives the way it points (reverse at KID MAX POWER), neutral gives nothing, a shift drops the power until the pedal is released, and both closed is a wiring fault that disarms. **SHIFTER USED / NOT USED** is a setting (PEDAL tab); not used: pedal forward only. Owner 2026-11-22: the shifter's wiring is tabled for after phase one, so the default is **not used**. B1 command D | [S7](#acceptance-scenarios) |
| D18 | Owner, 2026-11-22: a **kid drive screen** on the CrowPanel: full screen, nothing to touch: battery (V and an SLA estimate, smoothed), a power dial (no speed sensor yet), the Jeep from above with its front wheels following the lower sensor, the throttle bar (up forward, down back) and READY / DRIVING / STOPPED. Opened from MOTORS (DRIVE SCREEN); left by holding its top-right corner 3 s. A prototype of Feature 004's Drive page on today's lines | [S9](#acceptance-scenarios) |
| D19 | Owner, 2026-11-22: **parent mode behind a PIN**. The CrowPanel starts on the kid drive screen; the gear in its corner asks for the parent PIN (4 to 6 digits, chosen on first use, kept on the display as a hash; 5 wrong tries lock the pad 60 s) before any other screen. The parent screens lock again with the lock button, DRIVE SCREEN, or after 5 minutes without a touch. `bash tools/bench/bench.sh pin-reset` clears the PIN over the panel's USB cable (Z line), so a reset needs physical access | [S9](#acceptance-scenarios) |
| D20 | Owner, 2026-11-22: for the first drive without the laptop, a **Raspberry Pi 3 rides on the Jeep and runs the bench service** (Raspberry Pi OS Lite 64-bit, key login only, on the home Wi-Fi). B1 and the CrowPanel plug into it by USB as they did into the laptop. `tools/bench/systemd/` installs a service that starts at power-on, waits for both boards and restarts if it stops; `bench.sh start`, `stop` and `pin-reset` use it when it is installed. The planned telemetry bridge (Feature 002 SD15, SD17) replaces it later | [S9](#acceptance-scenarios) |
| D21 | Owner, 2026-11-22: **READY from the Xbox controller**: Menu held 2 s starts the steering loop (the same checks as START) and then arms (the same rules as ARM). One long rumble: armed; three short: refused, with the reason in the event line. B still disarms and holds. Steering and propulsion still come up OFF and disarmed after every power-on |  [S7](#acceptance-scenarios) |
| D22 | Found 2026-11-22: the second value of commands 133 / 134 is the RoboClaw's **regen limit** ("Max Regen"). B1 wrote 0 from `7467642`, so no regenerative current was allowed and every negative current reading raised over-regen and clamped the output on and off (the jerking). B1 now writes it equal to the current limit, as the factory does, and checks it on read-back (`99b0f2e`). A loose 12 V feed wire at the RoboClaw was found and tightened at the same time | [S4](#acceptance-scenarios) |
| D23 | Owner, 2026-11-22: at power-on the wheels may be left turned, and START refused ("center the stick and the wheels"). **READY may start with the wheels off center**: the loop then brings them to the request no faster than 300 us/s until it is first on target, then at the normal steering speed. The request (stick or steering wheel) must still be within 15 % of center; the screen's START keeps the strict check | [S7](#acceptance-scenarios) |
| D24 | Owner, 2026-11-22: kids will leave the steering wheel turned, so **READY starts with the steering wheel anywhere** in source KID: the wheels follow it at the 300 us/s settle speed. In source XBOX the stick must still be released. An invalid sensor (outside its calibrated range) still refuses | [S7](#acceptance-scenarios) |
| D25 | Owner, 2026-11-22: **two boards died with the steering servo pushing beyond its limits for too long**, and on the Pi-powered setup starting the loop sent the steering past its limits. The existing stall guard trusts the front-wheel pot: a reading that jumps (up to 250 counts on the Pi's poor 5 V) looks like movement and keeps resetting it. Two guards that do not trust the sensors: (1) **END_HELD**: tracking with the pulse at a window end for 2 s eases off reliefUs (70 us) and holds; (2) **LOWER_NOISY / UPPER_NOISY**: a pot whose spread within one 10 ms control period exceeds 150 counts in more than 10 of the last 50 periods eases off and holds (healthy: about 40). Neither moves the wheels toward center. The Pi does not power B1 until it is fed from a powered USB hub | [S7](#acceptance-scenarios) |
| D26 | Owner, 2026-11-22: **the code handles a lower supply**. B1 measures its own 3.3 V (GPIO7) and 5 V (GPIO5), each through a 2:1 divider (10 kOhm / 10 kOhm). Pot readings are scaled to a nominal 3.30 V and the pedal to 5.00 V, so a calibration holds on any host; below 3.15 V the steering is refused or eases off and holds (SUPPLY_LOW). A reading outside -25 % / +15 % of nominal is treated as no divider (no correction), so an unconnected pin cannot scale anything. Shown on MOTORS; reported in the M line | [S7](#acceptance-scenarios) |
| D27 | First ground test, 2026-11-22: (a) every START clears the noise history (a stale history from one LOWER_NOISY trip refused every restart); (b) a period's spread leaves out its lowest and highest sample, so one spike is not a jumping pot; the trip event reports the recent spread peaks; (c) D26's correction and SUPPLY_LOW stay off until the dividers are recorded as fitted (`kRailDividerFitted`, `kFiveDividerFitted` in B1's firmware): a floating GPIO7 read a believable 1.5 V and faked a 3.07 V rail; (d) `straightRaw` (the lower pot at 1500 us, used to start the pulse where the servo is) re-measured 2305 -> 2150: the linkage had moved, so every START from OFF began about 200 us right, and on the ground the stall check then held the servo near the right lock for 6 s (19:52:16) | [S7](#acceptance-scenarios) |
| D28 | Mall outing, 2026-11-23, review item 0003 (*proposed*, for the owner's review): **the sensor band is measured in counts from the full calibrated span.** A reading is invalid once it lies more than `bandMarginPct` (20) % of the span between the captured left and right past either captured end, for 3 periods in a row (D31 unchanged). Before, it was 20 % of each half range, so a center recapture (18:51, 1994 to 2081 with left kept at 2340) shrank the left margin to 52 counts: the wheels at the left lock read 2401..2422 under the servo and 2461..2511 by hand, and four LOWER_INVALID holds disarmed propulsion. With calibration #20 the band is now 1440..2490 on the lower sensor and 512..1955 on the upper. Replayed over the whole outing (266,872 logged readings), out-of-band episodes fall from 13 to 1 (the wheels forced by hand to 2511 while already held by B). Broken wires, rails and a sensor reading past the new band still hold the pulse where it is and stop propulsion. The left point of #20 was captured about 120 counts short of the real lock: recapture it at the lock | [S7](#acceptance-scenarios) |

## Why

The motor controller is mounted and powered, and the steering loop, the Xbox controller and its stop are proven on the
bench. Turning the rear wheels is the remaining piece before the vehicle can be driven at all, and it is the most
dangerous one: a motor that runs when it should not (hazard H1) or does not stop when asked (H2). Driving it first from
the parent's controller, wheels up, at a low cap, with every stop shown working, proves the motor path and its stops
before the child's pedal can move anything.

## What the person sees

1. The Jeep is on its stand with the rear wheels off the ground and nobody in the seat. The owner's hand is on the
   cut-off switch.
2. The CrowPanel's **MOTORS** tab shows `ROBOCLAW ONLINE`, the firmware version, the battery (for example `12.6 V`),
   both currents at `0.0 A`, the temperature, `STATUS OK`, `SETTINGS OK`, and `DISARMED: press ARM`.
3. The owner starts the steering loop (STEERING LOOP tab), as today. Propulsion needs the loop LIVE and running.
4. On MOTORS the owner presses **ARM**. With the stick centred and LB released it reads `ARMED · cap 20 %`; otherwise it
   says why not (`centre the left stick`, `release LB`, `steering loop not running`, `controller not connected`).
5. The owner holds **LB** and pushes the **left stick** forward. The duty bar rises to 20 % over about half a second and
   the rear wheels turn forward. Pulling the stick back slows them, through zero, into reverse.
6. Releasing LB stops the wheels at once; the tab stays `ARMED`. Pressing **B** stops them, disarms (`DISARMED: stop
   pressed`) and holds the steering, as B does today.
7. To drive again the owner presses RESUME for the steering (A, as today) and ARM on MOTORS.

## Design

### Hardware (owner, S1)

| Item | Value | Source |
| --- | --- | --- |
| Main battery | The Jeep's stock 12 V battery (sealed lead-acid, 12.7 V at rest, D6); the RoboClaw accepts 6 to 34 V | Datasheet p15 |
| Cut-off | A switch (or contactor) in the battery positive to the RoboClaw, within reach during every test; a diode across it for regenerative current (2 to 10 A, band toward the battery) | Datasheet p7, p10; manual p41 |
| Fuse | Slow-blow, in the battery positive, sized to the wire (25 A on a 14 AWG feed, D6) | Manual p10 |
| Disconnect order | Positive first. The negative is never broken while B1's ground and USB are attached, or the motor current could return through the USB ground | Manual p8, p10 |
| Logic link | B1 GPIO17 (TX) to S1 signal, S2 signal to GPIO10 (RX) (D7), B1 GND to the S1 or S2 header's GND pin. The header's 5 V pin is **not** connected (B1 has its own supply). Direct at 3.3 V: inputs are 5 V tolerant, outputs drive 3.3 V | Datasheet p2, p5; manual p9, p67 |
| Motors | M1A/M1B left rear, M2A/M2B right rear. Never disconnected while turning | Manual p8 |
| Logic battery | None: the RoboClaw's logic runs from the main battery | Datasheet p11 |

### RoboClaw setup (S2)

A script, `tools/roboclaw/setup.py`, talks packet serial to the RoboClaw over its USB port from the bench PC, with the
motors disconnected. It reads the version (21) and battery (24), sets packet serial mode, address 0x80 and 115200 baud
(98, Set Config), saves to memory (94), and reads the version again after the RoboClaw restarts. If the USB port does
not answer on Linux (E2), the same three settings are made once in Motion Studio on a Windows PC. Factory defaults per
the manual: address 0x80, 2400 baud; the factory mode is not documented, so E2 reads it before changing anything.

### B1 firmware

- **`lib/roboclaw`** (pure C++, host-tested): `Packet` builders for commands 14, 21, 24, 34, 49, 57, 82, 90, 133, 134;
  `crc16()` (CCITT, polynomial 0x1021, initial 0, over address, command and data); a transaction state machine on
  UART1 (TX GPIO17, RX GPIO10 through the GPIO matrix, 115200 8N1) with a reply timeout, a 10 ms quiet gap after any error, and counters.
- **Settings written at boot and after a RoboClaw reset** (D4): serial timeout (14) `[Q3: 0.3 s]`; main battery
  minimum and maximum (57) `[Q4: 10.5 V and 15.0 V for a 12 V lead-acid battery]`; current limit M1 and M2 (133, 134)
  `[Q5: 20 A each]`. Each write must return 0xFF. The settings are written to the RoboClaw's working memory, not saved
  (no flash wear on every boot), so a RoboClaw restart loses them; its reset warning bit (0x20000000 in status 90) makes
  B1 write them again before it can arm.
- **Propulsion core** in `lib/steerloop` (beside the steering loop it depends on): `Drive::step(now, pad, loopLive,
  rcHealthy, settingsOk, battOk)` returns a signed duty (−32767 to 32767) and a reason. The stick (`joyLVert`,
  0 to 65535) gives −100 to +100 % with a deadband `[Q7: 10 %]`, scaled to the cap, ramped at `[Q8: 0 to cap in
  0.5 s; any decrease immediate]`. Every rule of S7 is a branch with a host test. B1 sends the duty with command 34
  (both motors) every 20 ms, 0 when not armed.
- **Telemetry**: one read per 20 ms slot, round robin, so each of battery, currents, temperature and status is read at
  10 Hz; the version at boot and after a reset. Reported as
  `M,boot,t_ms,link,batt_dv,m1_ca,m2_ca,temp_dc,status,seen,reads,timeouts,crc_errors,resets,reply_us,reply_us_max`
  every 100 ms (D8; duty, cap, armed and reason join it in Step 4) and an `I,roboclaw,<version>` line.
- **Commands from the PC**: arm, disarm and the duty cap, new letters chosen in the build; the `B1Reader` guard string
  grows with them.

### Bench service and CrowPanel

- `b1link.py` parses the `M` line; `bench_bridge.py` logs `-motors.csv`, adds `motors` to the web state, sends the
  CrowPanel a motors line, and forwards ARM, DISARM and the cap (`DUTY_CAP`, 5 to 50, step 5, default 20, stored in
  `steering-settings.json`).
- The CrowPanel gains a seventh tab, **MOTORS** (the tab row is re-spaced to fit), as S9 and "What the person sees"
  describe, and a duty cap row on SETTINGS → STEERING (renamed DRIVING).

### Permissions

ARM is a request; B1 decides it against S7's rules and answers with the reason. Nothing from the CrowPanel or the web
dashboard can set a duty. The web dashboard stays read-only.

### Migration and rollback

Rolling back is flashing the previous B1 revision (`db4a42a` or later) and unplugging the logic link; the RoboClaw then
stops on its serial timeout and sits idle. The settings saved in the RoboClaw (mode, address, baud) stay.

## Open questions

| # | Question | Recommended answer | Who decides |
| --- | --- | --- | --- |
| Q1 | What is the battery: chemistry, nominal voltage, and the voltage when fully charged? | **Answered, D6:** stock 12 V sealed lead-acid; 12.7 V read at rest | Owner |
| Q2 | Fuse rating and wire gauge in the RoboClaw's battery feed? | **Answered, D6:** 14 AWG feed, 25 A fuse | Owner |
| Q3 | Serial timeout value? | 0.3 s (3 × 100 ms): ten missed commands, short enough to stop wheels-up quickly | Owner |
| Q4 | Main battery cutoffs? | Minimum 10.5 V, maximum 15.0 V for a 12 V lead-acid battery; B1 also refuses ARM below 11.5 V | Owner |
| Q5 | Current limit per motor for the first runs? | 20 A each (the RoboClaw allows 30 A continuous, 60 A peak); raised after TP-013 shows the real current at the cap | Owner |
| Q6 | Wire the RoboClaw E-stop input (S4) to B1 now? | No: it is active low with a pull-up, so a dead B1 would not trip it (RK9). The cut-off switch and the serial timeout are the stops; the E-stop comes with the service interlock | Owner |
| Q7 | Stick deadband? | 10 % of travel, confirmed against the stick's rest noise in E5 | Developer |
| Q8 | Ramp? | 0 to the cap in 0.5 s; a decrease (release, reversal toward zero, stop) is immediate. The RoboClaw's own duty acceleration is read in E2 and set no slower than B1's | Developer |

## Design exit criteria (Step 0)

| # | Experiment | Passes when | Result |
| --- | --- | --- | --- |
| E1 | The RoboClaw contracts from BasicMicro's user manual (Rev 6.0, firmware 4.3.0 and newer) and the 2x30A datasheet (v3.0): packet layout, CRC, acknowledgement, the commands above, serial timeout, battery and current settings, E-stop inputs, logic levels, wiring rules | Each fact this spec uses is cited to a page; anything not documented is listed | **Done 2026-11-21.** Confirmed with page citations (summarized in Design). Not documented: the factory control mode, the serial timeout's factory value, how the motors decelerate when it expires, the default duty acceleration, and whether the 2x30A has a second temperature sensor |
| E2 | Bench PC to the RoboClaw over USB, motors disconnected: read version, battery and the current mode, address and baud; then set packet serial, 0x80, 115200 and save | The version and battery read correctly from Linux, and the settings read back after the restart | **Passed 2026-11-22:** v4.4.8, 12.7 V, factory config `0x0E00`; set and saved `0x00A3`, read back after the reset |
| E3 | B1 to the RoboClaw over UART at 115200, motors disconnected: 3000 battery reads | No CRC errors or timeouts; reply time recorded | **Passed 2026-11-22 11:38** (B1 `88c368f`, motors disconnected): 3023 reads round robin (version, battery, currents, temperature, status) in 61 s, 0 timeouts, 0 CRC errors, never offline; reply time median 1.4 ms, p99 1.9 ms, max 2.2 ms in the 100 ms samples (one 12.3 ms at boot, B1 busy printing its identity, not the RoboClaw). Log `bridge-113719-motors.csv` |
| E4 | Serial timeout, motors disconnected: multimeter across M1A and M1B, B1 commands 20 % then is reset | The voltage falls to 0 within 0.3 s plus 0.2 s (filmed or timed against the log) | **Passed 2026-11-22 12:57** (B1 `cd1e71c`, both motors connected, wheels up): on after 250 ms silent (PWM 6553), **stopped by the timeout** after 1000 ms silent (PWM 0 / 0), **drives again afterwards** (6553 / 6553). Earlier open-output runs (11:52 to 12:04) were invalid: with no load the RoboClaw's current offset reads as regeneration and blocks every decrease. The timeout counts only motor commands, so B1 sends zero duty while idle |
| E5 | The Xbox left stick's vertical axis: which end is forward, rest value and noise, full range | Direction known; rest noise inside half the deadband | **Passed 2026-11-22 13:51** (B1 `77c9010`): forward on the left stick reads positive (`pad.ly` = 32768 - joyLVert); at rest about 2.2 % (most samples), inside the 10 % deadband |

No implementation begins until every criterion has a recorded result, except that E3 to E5 run on the first build of
B1's driver, which commands nothing but zero and test duty with the motors disconnected.

## Verification plan

| Scenario | How it is proven | Where | Result |
| --- | --- | --- | --- |
| S1.1 | TP-013 Part A walk-through, motors disconnected | TP-013 | Pending |
| S2.1 | E2; setup script output | TP-013 Part B | Pending |
| S3.1 | Host tests of `lib/roboclaw` | `test/host/test_roboclaw.cpp` | Pending |
| S4.1 | Host test of the settings sequence; TP-013 Part B | Same | Pending |
| S4.2 | Host test; TP-013 Part B, RoboClaw power-cycled at the cut-off switch | Same | Pending |
| S5.1 | Bench-service test of the `M` line; TP-013 Part B with a multimeter | `test/test_b1link.py`; TP-013 | Pending |
| S6.1 | Host test; TP-013 Part C | `test/host/test_steerloop.cpp`; TP-013 | Pending |
| S6.2 | Host test; TP-013 Part C | Same | Pending |
| S6.3 | Host test; TP-013 Part C with the duty logged | Same | Pending |
| S7.1 | Host test; TP-013 Part C | Same | Pending |
| S7.2 | Host test; TP-013 Part C | Same | Pending |
| S7.3 | Host test; TP-013 Part C, controller switched off, timed | Same | Pending |
| S7.4 | Host test; TP-013 Part C, HOLD on the CrowPanel | Same | Pending |
| S7.5 | E4; TP-013 Part C, EN pressed, timed | TP-013 | Pending |
| S7.6 | Host test with a simulated error and missed replies; TP-013 Part B with the logic link unplugged | Same | Pending |
| S7.7 | Host test; TP-013 Part C | Same | Pending |
| S8.1 | Host test of the scheduler; command count in the log | Same | Pending |
| S9.1 | TP-013, photographs of the MOTORS tab | TP-013 | Pending |
| S10.1 | Bench-service test of `DUTY_CAP` | `test/test_b1link.py` | Pending |
| S11.1 | `bash tools/ci.sh` | Gate | Pending |
| S12.1 | TP-013 run record | TP-013 | Pending |

**Not tested:** anything on the ground, any rider, the pedal driving, duty above 50 %, current near the RoboClaw's
limits, long runs and heating, regenerative braking from speed, and battery endurance.

## Implementation sequence

| Step | Delivers | Depends on |
| --- | --- | --- |
| 0 | E1 (done); the owner's hardware readiness (S1) and answers to Q1 to Q6 | This spec accepted |
| 1 | `tools/roboclaw/setup.py` and E2, motors disconnected | 0 |
| 2 | `lib/roboclaw` with host tests; B1 reads telemetry and writes the settings, commands only zero; E3 and E4 (E4 with a test duty, motors disconnected) | 1 |
| 3 | Propulsion core with host tests; E5 | 2 |
| 4 | B1 integration: arming, stop rules, `M` line duty fields, commands | 3 |
| 5 | Bench service and the CrowPanel MOTORS tab and duty cap | 4 |
| 6 | TP-013 written and reviewed; Parts A and B (motors disconnected), then Part C (motors connected, wheels up) | 5 |

## Implementation record

Empty until the build.
