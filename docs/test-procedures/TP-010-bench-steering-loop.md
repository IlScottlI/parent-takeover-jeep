---
title: "TP-010: Bench steering loop with the servo, the lower potentiometer closing the loop"
summary: Wire both potentiometers mounted on the Jeep and the steering servo to B1, flash the steering loop firmware and the display, calibrate both sensors on the CrowPanel, then prove with the servo horn free that the servo moves toward the requested angle and stops only when the lower potentiometer agrees, left, right and center, without hunting, and that every fault holds.
category: Test Procedures
audience: Developers
tags: [testing, procedure, bench, servo, steering, closed-loop]
order: 10
---

# TP-010: Bench steering loop with the servo, the lower potentiometer closing the loop

**Status:** Draft, 2026-11-19, revised the same day for the servo mounted on the Jeep (Feature 007 D10 to D12), and
2026-11-20 for both potentiometers mounted on the Jeep, the wire-by-wire table, the steering command source and
the servo signal interface (a buffer; the servo's signal level undocumented, established as the Wiring notes say;
**the interface pending the owner's review**), and the buffer checked through B1's boot and reset (steps 3a, 3b),
**Part A (steps 1 to 5) approved by the owner on 2026-11-20 for B1 `1f913af` and CrowPanel `84c9737`**, to start once
the owner confirms the unpowered wiring checks pass; the servo stays unpowered. **Part B awaits the owner's review**.
No board is flashed and the servo is not powered until
the owner has reviewed this procedure for the firmware revisions below
([R8](../requirements.md#r8---reviewed-procedures-before-hardware)).
**Feature:** [Feature 007](../features/007-bench-steering-loop.md). **Level:** Bench level on the vehicle: the servo on its
Jeep bracket with its horn unscrewed from the tie rod, so nothing is attached to it; wheels off the ground, drive motors
unplugged, nobody in the seat ([testing rule 2](../system/03-safety.md#testing-rules)).
**Firmware revisions:** B1 `steer-loop` `1f913af` (`experiments/steer-loop/`); CrowPanel `bench-display` `84c9737`
(`experiments/bench-display/`). Bench service: `tools/bench/` at the same commit or later.

## Purpose

The owner's bench test, before anything goes on the Jeep:

1. Both potentiometers centered; turn the upper one slightly right: the actual angle still reads center and the servo
   moves the way that steers right.
2. Hold the upper still and move the lower by hand: when actual reaches requested within a small tolerance, the servo
   stops and stays steady. The lower potentiometer is what closes the loop.
3. Repeat to the left, then request center: it settles each time without hunting.

## Setup

| Item | State |
| --- | --- |
| Steering command source | **HAND TEST** ([Feature 008](../features/008-phase-1-xbox-bench-control.md) D3): the upper potentiometer supplies the request; the owner moves the front wheels by hand to check the lower potentiometer's feedback. No Xbox controller is involved; the `steer-loop` firmware has no other source |
| B1 | On the workstation's USB (CH340 connector), as in [TP-008](TP-008-touchscreen-steering-calibration.md) |
| CrowPanel | On the workstation's USB |
| Upper potentiometer | Tokyo Cosmos RV24YN20S B103 (marked on the part, owner 2026-11-20), mounted on the steering column, wired as below to GPIO1. Turned by the steering wheel |
| Lower potentiometer | Tokyo Cosmos RV24YN20S B103 (Feature 007 D13), mounted on top of the knuckle, wired as below to GPIO2. Turned by turning the front wheels by hand (the horn is free, so nothing else turns them) |
| Servo | DSServo DS51150 on its bracket on the Jeep, **its horn unscrewed from the tie rod** (one screw) so nothing is attached to it; a tape flag on the horn to show its direction |
| Servo supply | The Jeep's 12 V battery through the servo's own branch (the white pair labeled POS and NEG): a 7.5 A inline fuse at the battery, a switch within the owner's reach (the emergency stop), then a regulator. **Either** the owner's step-down module (diymore 20 A 300 W CC CV, 6 to 40 V in, 1.2 to 36 V out) **set to 11.5 V**, **or** a buck-boost module set to 12.0 V. Taken at the battery, **not** from the pedal switch, the forward and reverse shifter or the speed switch (the shifter swaps polarity in reverse). The servo is rated **10 to 12.6 V**: never straight from the battery, which rests near 12.8 V charged and reaches about 14.4 V on charge. A step-down module only lowers voltage: below about 1 V over its setting its output follows the battery down, so its setting must be one it can actually reach from the battery (see the preconditions) |
| Jeep | Front wheels off the ground; both drive motors unplugged at their gearboxes; nobody in the seat; no hands on the steering wheel; the battery charger unplugged |
| Motor controller | None connected. Phase 1 does not use the stock forward and reverse selector, pedal or factory control harness (owner, 2026-11-20); the relay board is **not** connected during this procedure |

### Wiring

Unplug both USB cables and keep the servo supply off while wiring.

```text
Upper and lower potentiometers, Tokyo Cosmos RV24YN20S B103 (terminals numbered 1, 2, 3 on the case), wired the same
  B1 3V3 ──────────── terminal 3                       (red)
  B1 GND ──────────── terminal 1                       (black)
  terminal 2 (wiper) ──[1 kΩ]── B1 GPIO1 (upper) or GPIO2 (lower)   (green)
  B1 GND ──── spare (white) and shield, at the B1 end only

Servo signal: GPIO14, through a 5 V buffer (proposed; see the note below)
  B1 GPIO14 ──┬── buffer input A (one gate of an SN74AHCT125)
              └──[10 kΩ]── B1 GND          (pull-down: the buffer outputs low while B1 resets)
  buffer VCC ── B1 5V    buffer GND ── B1 GND    that gate's /OE ── B1 GND
  buffer output Y ──[330 Ω]── servo white (signal)
  unused gates: inputs to GND, /OE to 5V

Servo power (never from B1, never straight from the battery)
  battery + ──[fuse 7.5 A]──[switch]── regulator IN+     regulator OUT+ (11.5 V step-down or 12.0 V buck-boost) ── servo + (red)
  battery − ────────────────────────── regulator IN−     regulator OUT− ── servo − (black or brown) ── B1 GND
                                                                          (one common ground wire)
```

- Read the servo's own wire colors from its label or datasheet; the usual order is signal (orange, yellow or white),
  plus (red), minus (black or brown).
- The servo's plus wire must never touch B1's 3V3 or 5V pins.
- The ground between the supply's minus and B1's GND is required: without it the pulse has no reference.
- **The servo interface is pending the owner's review, and the servo's signal level is unknown.** No DSServo
  datasheet was found (searched 2026-11-20); resellers' listings give the pulse range (500 to 2500 µs) and frame rate
  (50 to 330 Hz) but no signal voltage, and disagree even on the supply voltage. The buffer protects the ESP32 side:
  B1's pin only ever drives a logic input, and the servo's signal wire never reaches GPIO14. It does **not** settle
  what voltage the servo accepts.
- **How the servo's signal-level limit is established**, in this order, before the servo is connected:
  1. Ask DSServo, and the seller, in writing for the signal input's specification: the highest and lowest valid
     high level, and its input resistance. If they answer, the buffer's supply is chosen inside that range, and the
     answer and its source are recorded in [Hardware interfaces](../system/02-hardware-interfaces.md#steering-servo).
  2. If no limit is documented, the owner decides explicitly, as an accepted risk, which level to try, lowest first:
     **3.3 V** pulses, from an SN74AHC125 (not AHCT) powered from B1's 3V3 (TI's datasheet: input high above 2.1 V
     at a 3 V supply), a level no higher than B1's own; and only if the servo does not respond to that, **5 V** from
     the SN74AHCT125 above, the level hobby servo receivers commonly send. The chosen part replaces the buffer in the
     diagram; nothing else changes.
  3. Either way, TP-010 step 7 is the first proof that the servo responds at that level, and steps 8 to 13 that it
     follows across the window.
- Each potentiometer's cable on the Jeep is a shielded four-wire cable (an old USB cable): red to terminal 3, black to
  terminal 1, green to terminal 2 (the wiper), white spare. The shield and the spare white go to B1 GND at the B1 end
  only; at the potentiometer end they are cut back and insulated. Each cable is labeled UPPER or LOWER at both ends.

### Wire by wire

What can be terminated now, and what waits on a measurement. Pins are the documented ones
([Hardware interfaces: pin assignment](../system/02-hardware-interfaces.md#pin-assignment)); GPIO10 and GPIO11 for the
relays are new proposals, free in that table and not boot-strapping pins. **No servo setup has run yet**: the servo
has never been powered, so its model, voltage and pin come from the purchase listing and the design, not from a
working bench.

| # | Wire | From | To | State | Before terminating |
| --- | --- | --- | --- | --- | --- |
| P1 | Upper red | Upper terminal 3 | B1 3V3 | Pot end done | B1 end now. Measured 2026-11-20: red to black 9.82 kΩ, unchanged lock to lock |
| P2 | Upper black | Upper terminal 1 | B1 GND | Pot end done | B1 end now |
| P3 | Upper green (wiper) | Upper terminal 2 | 1 kΩ, then B1 GPIO1 | Pot end done | B1 end now. Measured 2026-11-20, green to black: 5.79 and 8.40 kΩ at the two stops, a span of 2.61 kΩ, about 26.6 % of the 9.82 kΩ track; steady while wiggling the cable. Not yet known: which stop is left, the straight-ahead reading, the coupling ratio and the steering angle |
| P4 | Upper white (spare), shield | Insulated at the pot | B1 GND | Pot end done | B1 end now |
| P5 | Lower red, black, white, shield | Lower terminals 3, 1, spare | B1 3V3, GND, GND | Pot end done | **Waits for the lower sweep**: red to black about 10 kΩ, constant lock to lock |
| P6 | Lower green (wiper) | Lower terminal 2 | 1 kΩ, then B1 GPIO2 | Pot end done | **Waits for the lower sweep**: green to black changes smoothly lock to lock, by at least 0.5 kΩ (the 5 % calibration minimum); about 0.9 kΩ expected for ±13° |
| S1 | Servo white (signal) | Servo | Buffer output through 330 Ω; the buffer's input on B1 GPIO14 (the planned signal pin), 10 kΩ from GPIO14 to B1 GND | **Pending review.** The buffer can be fitted once the owner has reviewed the interface and the level has been chosen as in the [Wiring](#wiring) notes | **Unknown:** the servo's acceptable signal voltage (not documented), and that white is the signal wire (read the label). The servo is connected only after the level is established, the buffer's output is checked through B1's boot and reset (steps 3a and 3b), the label is checked, and step 6's screening measurement |
| S2 | Servo red (+) | Servo | Regulator OUT+ | Connector can be prepared | **Waits for the regulator's setting**, made and measured with the servo unplugged as the preconditions say. The servo's rating, 10 to 12.6 V, is from the listing; the unit's label is checked first |
| S3 | Servo black (−) | Servo | Regulator OUT− | Connector can be prepared | **Waits for** a meter check that the regulator's OUT− is joined to its IN− (a plain buck module normally is; if not, the ground below must be planned again) |
| S4 | Common ground | Regulator OUT− | B1 GND | After S3 | One wire, 22 AWG or heavier |
| S5 | Servo branch + | Battery + | 7.5 A fuse, switch, regulator IN+ (14 AWG) | Fuse holder and switch can be fitted now | **Waits for** the battery voltage at rest (M8). Taken at the battery, never from the stock selector or pedal wiring |
| S6 | Servo branch − | Battery − | Regulator IN− (14 AWG) | Can be fitted now | |
| RL1 | Relay board VCC, GND | B1 | Relay board | **Do not terminate** | JD-VCC jumper present (owner's photograph), electrical configuration unverified. **Unknown:** whether the inputs are optocoupled and active low, whether they work from 3.3 V, and where the 5 V coil supply comes from (two coils draw about 0.15 A). Characterized without B1 in [TP-011](TP-011-phase-1-xbox-bench-control.md) Part A |
| RL2 | Relay IN1 (forward) | B1 GPIO10 *proposed* | Relay board IN1 | **Do not terminate** | As RL1, plus its **power-up state**: the relay must stay released while B1 resets and boots and before the firmware drives the pin. Not connected during this procedure |
| RL3 | Relay IN2 (reverse) | B1 GPIO11 *proposed* | Relay board IN2 | **Do not terminate** | As RL2 |
| RL4 | Relay contacts, bench motor | Bench supply + (fused) to NO1 and NO2; bench supply − to NC1 and NC2; COM1 to motor terminal A; COM2 to motor terminal B | | **Do not terminate** | **Unknown:** the bench motor's voltage and current, and the fuse sized for it. Not connected during this procedure |
| RL5 | Relay contacts, Jeep rear motors | | | **Not planned yet** | Battery voltage, the motors' starting and stall current (both motors together if they share a relay pair), and a DC motor-load rating for the whole switching path: contacts, board traces, screw terminals, wire and fuse. The relays' 10 A at 30 VDC is a resistive rating; a motor's starting current is several times its running current |

## Preconditions

- [ ] The servo's own label read and photographed: it must read DSSERVO 150 Kg, Dc10~12.6V, as in the purchase
      listing. If it reads anything else, or is missing, stop here.
- [ ] Battery voltage at rest recorded (Feature 007 M8). Regulator set with the servo unplugged, measured at the servo
      connector; then the branch switch off and the servo plugged in. **The step-down module** (6 to 40 V in): before
      connecting it, turn its voltage adjuster fully down (many turns; most go down counterclockwise, check by
      watching the output) and its current adjuster fully up. Fed from the battery, turn the voltage up slowly to
      **11.5 V**. Then turn it a little down and back: the output must follow both ways. If the output stops rising
      before 11.5 V, or does not move when the adjuster turns, the module is following the battery, not regulating,
      and its real setting is unknown: turn it back down until the output follows again, and record the highest
      setting at which it still follows. Never keep turning up past where the output stops rising: that setting
      would pass straight through to the servo when the battery is higher. **A buck-boost module**: set to 12.0 V.
- [ ] The servo signal interface reviewed by the owner, and the signal level established as the [Wiring](#wiring)
      notes say: documented by DSServo or the seller, or chosen by the owner as an accepted risk, lowest level first.
- [ ] The horn's screw out of the tie rod; the horn's sweep clear of the tie rod, the bracket, wires and hands.
- [ ] Front wheels off the ground; both drive motors unplugged; nobody in the seat; the charger unplugged.
- [ ] Both potentiometers checked with a meter at the B1 end of their cables, unpowered, with left and right identified
      from the driver's seat: red to black, then green to black at the left lock, straight ahead and the right lock.
      Expected: red to black about 10 kΩ and constant; green to black changing smoothly, by at least 0.5 kΩ from lock
      to lock, with straight ahead near the middle of the two (calibration refuses a center in the outer quarter of
      the range); steady while the cable is wiggled. Upper: 9.82 kΩ; 5.79 and 8.40 kΩ at the two stops (2026-11-20);
      which stop is left and the straight-ahead reading still to record. Lower: to do.
- [ ] Wiring checked against the diagram with the USB cables unplugged: GPIO1, GPIO2 and GPIO14 found by their
      silkscreen labels on B1; the pull-down measured between GPIO14 and GND (about 10 kΩ); the servo's plus not
      connected to B1; the regulator's OUT− joined to its IN− (wire S3); nothing connected to GPIO10 or GPIO11.
- [ ] `python3 -m unittest discover -s test` passes, including `test_steer_loop_core` and `test_b1link`.
- [ ] The calibration file backed up: `cp -a ~/.local/share/powerwheels-bench ~/bench-logs/$(date +%F)-tp010-calibration-backup`.

## Steps

Part A: servo supply **off**.

| # | Action | Expected result | Result |
| --- | --- | --- | --- |
| 1 | `bash tools/bench/bench.sh stop`; plug in both USB cables | Ports appear; nothing else runs on them | |
| 2 | Flash B1: `cd experiments/steer-loop && pio run -t upload --upload-port <B1 port>`; flash the CrowPanel: `cd experiments/bench-display && pio run -t upload --upload-port <CrowPanel port>` (ports from `ls /dev/serial/by-path/`) | Both report a verified write; revisions `1f913af` and `84c9737`, not `-dirty` | |
| 3 | `bash tools/bench/bench.sh start`; open the CrowPanel's STEERING LOOP tab | B1 identity `steer-loop`, boot id; CrowPanel tab reads STEERING LOOP; servo state OFF - no pulses; pulse `--` | |
| 3a | Servo **not** connected to the buffer. Measure the buffer's output Y to GND (a logic analyzer on GPIO14 and Y if one is available; otherwise a meter, with MIN/MAX capture if it has it): hold B1's reset button 5 s; release it and let it boot; reset it 5 more times; unplug B1's USB; plug it back in | Y stays at 0 V throughout: no pulse while B1 is held in reset, booting, starting with the loop OFF, or unpowered. A meter cannot see a glitch shorter than its sampling; record which instrument was used. Any high reading is an abort | |
| 3b | Servo still not connected. Both potentiometers centered; START; then SERVO OFF | ON TARGET, pulse 1500 µs: Y shows 1500 µs pulses at 50 Hz with the chosen level (a meter reads the average: about 7.5 % of the level, 0.25 V for 3.3 V or 0.38 V for 5 V). SERVO OFF: back to 0 V | |
| 4 | STEERING CALIBRATION tab: select the lower sensor; REPLACE SENSOR, choose Tokyo Cosmos RV24YN20S B103. Turn the front wheels by hand to the left lock: FULL LEFT; straight ahead: CENTER; the right lock: FULL RIGHT; SAVE. Then the upper sensor the same way with the steering wheel: REPLACE SENSOR (the same part), left stop, straight ahead, right stop, SAVE | Each capture accepted only when still; saved profiles for both sensors. Ranges: the upper about 27 % of full scale (from its meter readings), the lower about 9 % expected; both above the 5 % minimum (Feature 007 D16) | |
| 5 | STEERING LOOP tab; turn the steering wheel and then the front wheels lock to lock and back to straight ahead | REQUESTED follows the steering wheel, ACTUAL the front wheels; with both still for 10 s neither wanders by more than 1 %; "calibration in B1" equals "saved" within 2 s; the state stays OFF | |

Part B: servo supply **on**, horn free, hands clear of the horn from here on.

| # | Action | Expected result | Result |
| --- | --- | --- | --- |
| 6 | With the servo's signal wire **not** connected to the buffer, switch the servo supply on; measure the signal wire to GND (a screening check, not proof of compatibility); then supply off, connect the signal wire (S1), supply on with the loop OFF; watch 10 s | Signal wire under 0.5 V with nothing driving it; **abort** if it reads above 5 V. Then the horn does not move (no pulses). Record: limp (turns freely by a light touch only after the supply is off again) or holding. **Abort** if it moves | |
| 7 | Turn the steering wheel about a third of the way right and press START; then put the steering wheel and the front wheels straight (both within 15 %), press START and confirm | First: REFUSED, center both pots first. Then: ON TARGET, pulse 1500 µs. The horn may move once to its 1500 µs position; record whether it did | |
| 8 | **Owner's step 1.** Turn the steering wheel slowly to about +40 % (about 6° right) and hold it | REQUESTED about +40 %, ACTUAL about 0, state MOVING RIGHT, pulse rising; the horn turns steadily. Record its direction seen from the horn side (clockwise or counterclockwise): this is "steer right" | |
| 9 | **Owner's step 2.** Keep the steering wheel still; turn the front wheels slowly by hand toward +40 % (about 5° right) | Nothing changes until ACTUAL is within 4 % of REQUESTED; then ON TARGET, the pulse stops changing and the horn stops. Watch 10 s: no movement, no buzzing hunt | |
| 10 | Turn the front wheels about 15 % past the request, then back | Past it: MOVING LEFT, the horn reverses. Back within 4 %: ON TARGET, steady | |
| 11 | **Owner's step 3, left.** Steering wheel to about −40 %, hold; then bring the front wheels to it | MOVING LEFT, horn turning the other way; ON TARGET when within 4 %, steady 10 s | |
| 12 | **Owner's step 3, center.** Steering wheel straight, hold; then bring the front wheels straight | The servo moves back toward center; ON TARGET within 4 % of 0, steady 10 s; the state does not flick between ON TARGET and MOVING | |
| 13 | Steering wheel to about +20 %; do not touch the front wheels; wait up to 10 s | MOVING RIGHT until the pulse reaches 1900 µs, then AT PULSE LIMIT and the horn stops: only the lower potentiometer can end the movement short of the window. Record the horn's angle from its 1500 µs position (protractor or a photograph square to the horn). Then steering wheel to about −20 %: record the angle at 1100 µs. These give degrees per µs for the vehicle pulse window (Feature 007 M5) | |
| 14 | HOLD; wait 5 s; START | HOLD (by you), pulse unchanged, horn still. START: continues from the held pulse with no jump | |
| 15 | STEERING CALIBRATION tab: tap any capture button | REFUSED: the servo loop is not OFF; tap SERVO OFF first | |
| 16 | With the loop ON TARGET near center, touch a jumper from B1's GPIO2 header pin to a GND pin (the 1 kΩ protects the potentiometer), then remove it. The front wheels cannot be turned fast enough by hand to trip the jump check, and their locks keep the lower inside its range | HOLD - FAULT, reason LOWER_INVALID or LOWER_STEP; the pulse stays where it was, not toward 1500; the horn stops. Jumper removed: still HOLD until START | |
| 17 | START (centered), turn the steering wheel to +40 % so it is MOVING; then `bash tools/bench/bench.sh stop` on the workstation | The horn stops at once (HOLD sent at stop). Then `bench.sh start`: opening B1's port restarts B1 (RK19); the loop comes back OFF, no pulses. Record what the horn did when pulses stopped (RK2) | |
| 18 | START (centered), then SERVO OFF; then switch the servo supply off | Pulses stop; record the horn's behavior (limp, holds, moves); supply off | |

## Abort

Switch the servo supply off, then `bench.sh stop`, and record what happened, if:

- the horn moves while the loop is OFF, or at any time it is not expected to;
- the horn turns the opposite way from the state shown on the CrowPanel, or keeps moving at ON TARGET;
- the servo buzzes or gets hot, the regulator gets hot, or the fuse blows;
- any value on the CrowPanel does not match the potentiometer positions.

## Evidence

- `~/bench-logs/<date>-bench/bridge-*-loop.csv`: every loop line (state, reason, pulse, requested, actual, error,
  calibration, lower raw) at 20 Hz; `bridge-*-events.log`: every command, answer, state change and calibration sent.
- Photographs of the servo label and the wiring; the horn direction for "steer right" (step 8).
- Record the run below and in the [Feature 007 progress log](../progress/007-bench-steering-loop.md).

## Rework after the B1 failure (2026-11-20)

B1 failed at 22:24 on 2026-11-20 (it no longer powers on; the owner reports it got hot); the cause is unknown. The
work restarts on a spare from the same three-pack, one physical step at a time, the owner reporting each observation
before the next powered test. **Draft, awaiting the owner's review** for spare MAC 58:e6:c5:74:2d:ac and firmware
`servo-center` `0e71384` (`experiments/servo-center/`), console `tools/bench/servo_console.py`. Wiring reference: the
Jeep Steering Wiring guide (owner's artifact) and [Wiring](#wiring) above.

**servo-center** drives GPIO14 low at boot; it sends 1500 µs pulses at 50 Hz only after the exact console line
`ENABLE CENTER`, stops on `OFF` or by itself after 20 s, has no control loop, and reports both potentiometers every
200 ms (`S,<ms>,<ON|OFF>,<pulse>,<off_in_ms>,<upper_raw>,<lower_raw>`). `0e71384` has no other position. The R4 build
(2026-11-21, not yet flashed) adds the shaft potentiometer on GPIO8 as a seventh value and the last commanded pulse as
an eighth, and accepts `MOVE <µs>` only after a center since boot, only one 50 µs step from the last pulse, and only
within 1400 to 1600 µs; anything else is refused and changes nothing.

### R1: the spare over USB only (harness and servo disconnected)

| # | Action | Expected result | Result |
| --- | --- | --- | --- |
| R1.1 | Firmware source, binaries and calibration preserved before any change | Copies with checksums | **Done** 23:02: `~/bench-logs/2026-11-20-preserve-before-spare/` (repo `73e3c65`, clean; `steer-loop` `1f913af` and `bench-display` `84c9737` images; calibration upper #8 666 / 1166 / 1665, lower #7 2437 / 2011 / 1746) |
| R1.2 | Bench service stopped; spare alone on USB; `esptool flash_id` | Chip answers | **Pass** 23:03: `/dev/ttyUSB0` (1a86:7522); ESP32-S3 (QFN56) rev v0.2, 8 MB PSRAM, 16 MB quad flash (0x46/0x4018), MAC 58:e6:c5:74:2d:ac; boots its own flash (`POWERON`, `SPI_FAST_FLASH_BOOT`) |
| R1.3 | Full flash backup in 1 MB pieces at 115200, then `verify_flash` | `verify OK` | **Pass** 23:26 to 23:3x: all 16 pieces on the first try; `verify OK (digest matched)`; `~/hardware-backups/spare-582dac/2026-11-20-spare-582dac-factory-firmware-full-flash.bin`, 16,777,216 bytes, SHA-256 `b35320ba32f4349da641620f54d7c60ea56e57c120dfa51b55fb2000fff7c043` |

### R2: one fixed position, horn removed

| # | Power | Action | Expected result | Result |
| --- | --- | --- | --- | --- |
| R2.1 | Servo branch ON, **no board in the breakout**, USB unplugged | Meter DC volts, black on a breakout GND: red on 3V3, 5V, 1, 2 and 14 in turn | **0 V on every one.** Any voltage: branch OFF, stop: a servo-side wire reaches B1's pins | **Pass** (owner, 2026-11-20 about 23:15): 0 V at 3V3, 5V, 1, 2 and 14, branch ON, servo unplugged, no board |
| R2.2 | Branch ON, servo unplugged | HW-920 adjuster turned down until the output clearly falls, then up to 11.5 V (or 0.2 V under the highest value it follows), as the [preconditions](#preconditions) say | Output follows the adjuster both ways; never above 12.6 V; record input and output | **Paused** (owner, 2026-11-20): input 12.78 V, output 11.16 V, servo unplugged; turning W104 (CV) gave no measurable change. The output is 1.62 V under the input and does not follow the adjuster, so the module is passing the battery through less its headroom; its real setting is unknown and may be higher. Servo branch left OFF. Not passed: the servo stays disconnected until the setting is found by turning down until the output falls, or the module is replaced by a buck-boost |
| R2.3 | Branch OFF | Continuity: HW-920 IN− to OUT−; HW-920 OUT− to a breakout GND terminal (the common ground) | Both beep | |
| R2.4 | Branch OFF | Servo plug: red to OUT+, black to OUT−. Then branch ON and measure at the servo plug, red probe on red | +11.x V (positive). Negative: branch OFF, swap | |
| R2.5 | Branch OFF | Signal path as the owner chose (buffer, level shifter, or 1 kΩ in series with clamp diodes), 10 kΩ from terminal 14 to GND; servo white **not yet connected** | Terminal 14 to GND about 10 kΩ; servo white connects only to the series resistor | **Part 1 pass** (owner, 2026-11-21): pigtail built (1 kΩ in series, 10 kΩ to ground), checked off the board: yellow (to terminal 14) to the bare tip (servo white side) **0.993 kΩ**, yellow to black (to GND) **9.96 kΩ**, black to the bare tip **10.95 kΩ**; 0.993 + 9.96 = 10.95, so nothing else in the path. Part 2 open: land yellow on 14 and black on GND, then 14 to GND about 10 kΩ |
| R2.6 | Branch OFF | **Horn taken off the servo spline**; a tape flag on the bare spline | The output shaft turns nothing | |
| R2.7 | USB only, board out of the breakout | Flash `servo-center` `0e71384` | `Hash of data verified`; `I,fw_rev,0e71384`; `S` lines say `OFF` | **Pass** (owner's OK for pot readings only, servo unplugged, branch OFF, no ENABLE CENTER): MAC 58:e6:c5:74:2d:ac, four regions at 460800 each `Hash of data verified`; `I,fw_rev,0e71384`, `output OFF at boot`; `S,…,OFF,-,-,…` with the inputs floating (board out of the breakout) |
| R2.8 | USB unplugged, then the board into the breakout, then USB | Console started; watch 10 s | `S,…,OFF,-,-,…`; upper about 1166 and lower about 2011 with the wheel and wheels straight | **Pass** 23:32 (after reseating the spare; the first insertion at 23:30 read nothing, upper about 377 and lower about 40 as with the board out). Output OFF throughout. Rough center reference at 23:34:50, owner: steering wheel just straightened, front wheels mostly straight: **upper 1108** (1106 to 1110), **lower 2108** (2104 to 2110), steady since 23:33:55. Against the saved centers: upper 1154 (U#3) and 1166 (U#8), 46 to 58 counts lower; lower 2117 (L#4, hand) 9 counts lower, 2011 (L#7, after the servo pushed) 97 higher. The spare's ADC may differ from B1's by a few tens of counts, so the locks decide (R3) |
| R2.8a | Branch OFF, servo unplugged, output OFF | Each control to its stops in turn, read on the spare (2 s means) | Each sensor moves alone; ranges compared with the saved calibrations | **Done** 23:35 to 23:38. Upper: left 710, right 1706, range 996 (U#3 and U#8: 666 / 1665, range 999): range unchanged, both ends about 42 counts higher. Lower: left 2516, right **1813**, range 703 (L#4 by hand: 2519 / 1673, range 846; L#7: 2437 / 1746, range 691): left and center match L#4, the right end stops 140 counts (17 % of the range) short. Each control moved only its own sensor (the other within 2 to 3 counts). Output OFF throughout. Repeat of the lower locks, pushed firmly (23:41 to 23:43): left **2592** (gives 76 counts beyond the normal push), right **1816** (no give; normal 1813 to 1818). The right end is a hard stop about 143 counts inside the original hand calibration (L#4 1673); the left end yields under force. Owner: the horn was off for all of these; with it on, the wheels stop earlier turning right. Marker line across knuckle, hose and pot shaft stayed aligned through slow right sweeps (23:44 to 23:51): the pot follows the knuckle. Over about ten sweeps the right end read 1803 to 1821 every time (repeatable within about 1 % of the range); the left end 2497 to 2614 depending on force. The 20:30 hand value (1673, board B1) could not be reproduced; today's horn-off measurements on the spare are taken as the reference and the earlier profiles as superseded |
| R2.8b | Branch OFF, servo unplugged, horn off, output OFF | True straight-ahead set by the owner (front wheels aligned with a straightedge, steering wheel at its straight position); hands off | Both readings steady; each center well inside its range | **Done** 23:53: upper **1269** (1267 to 1270), 56 % of the way from its left stop; lower **2141** (2136 to 2145), 53 % from its left lock. Both inside the 25 % center margin. The earlier by-eye center (upper 1108) was about 16 % of the range off |

**Proposed calibration on the spare (horn off), not saved:** upper left 710, center 1269, right 1706 (range 996, 24 % of
full scale); lower left 2516 (normal push; up to about 2600 under force), center 2141, right 1813 (hard stop; range 703,
17 % of full scale). Directions (corrected by the owner): the upper reading increases toward the right (710 at the left stop, 1706 at the right); the lower decreases toward the right (2516 at the left lock, 1813 at the right). To be saved through the steering firmware and the
CrowPanel after the owner approves the values; the saved file still holds U#8 / L#7 from B1.

| R2.9 | Branch ON, servo white still unconnected | White wire to GND, servo powered | Under 0.5 V | |
| R2.10 | Branch OFF, white connected; branch ON; pulses still OFF | Watch 10 s; then touch-test B1, HW-920 and servo | The spline does not move; nothing warm | |
| R2.11 | Branch ON | Owner says go; the agent sends `ENABLE CENTER`; watch until the 20 s auto-off | The spline turns to one position within about 2 s and **stays there**; no continuous buzzing; `I,event,pulses OFF by the 20000 ms limit`. Then touch-test again | |

**Cut servo power (branch switch OFF) and report** if the spline keeps turning, oscillates, buzzes continuously, or
anything gets warm, smells or smokes; or if any reading differs from the expected result.

### R4: servo shaft response (shaft potentiometer), horn off

**Draft, awaiting the owner's review** for the build to be named at flashing (`servo-center` with `MOVE`, and
`bench-display` with the SERVO TEST tab). Purpose: learn what a longer pulse does to the bare output spline, in
counts and in direction, before the servo drives the linkage. R4.1 to R4.4 run with the servo **unplugged** and its
power branch OFF, so they need only B1, the CrowPanel and the shaft pot's wiring. R4.5 onward need R2.2 passed, the
signal pigtail built and checked (R2.5), and R2.9 to R2.11 passed.

The bench shaft potentiometer is a spare development pot, coupled to the output spline as a bench instrument only:
red to 3V3, black to GND (left row, beside 3V3), green through 1 kΩ to terminal 8 (GPIO8, free in the
[pin assignment](../system/02-hardware-interfaces.md#pin-assignment)). Its body is held by a bracket so only its
shaft turns, the shafts are in line, and the coupling is flexible and can slip, because the servo's full travel is
unknown and the pot has end stops. As built (owner, 2026-11-21): the pot's body is clamped by its nut to a bent
aluminium bracket under the servo, and a heat-shrink sleeve over the spline and the pot shaft is the coupling, a
friction grip that turns the pot and slips well before the servo could harm the pot or the bracket. A slip shifts
the reading's zero, so readings are relative to the starting reading: draw one pen line across the spline, the sleeve
and the pot shaft before R4.8 and check it is unbroken at R4.11; a move-back that does not return to the starting
reading within a few counts (R4.10) also means a slip.

Run with `bash tools/bench/bench.sh servo` instead of the bench service (it stops the bench service; `bench.sh stop`
stops either). On the CrowPanel, the **SERVO TEST** tab:

- **STEERING WHEEL / FRONT WHEELS / SERVO SHAFT** choose which raw reading is shown large. Display only: nothing is
  sent, and the steering loop's feedback (the lower pot, in B1's steering firmware) is unchanged. With firmware that
  does not send the seventh value the shaft view reads *Shaft reading unavailable*.
- **CENTER 1500 us** (confirmed in a dialog) sends `ENABLE CENTER`. **SERVO OFF** sends `OFF`, at once, always.
- **POT CONNECTED AND HELD STEADY** records the starting shaft reading; refused unless pulses are ON and the reading
  has been steady (within 8 counts, at least five reports) for a full second since the last center or clear. It never
  moves anything.
- **The starting reading is cleared**, and both TEST MOVE buttons go grey, by SERVO OFF, by B1 stopping its pulses
  for any reason (its own 20 s limit included), by CENTER, by B1 restarting or its reports pausing for more than
  0.6 s, and by the CrowPanel restarting or going silent for 3 s. A new one takes a fresh second of readings and a new
  tap; readings alone never record it.
- **TEST MOVE −50 us / +50 us**: one step from the last pulse, only while pulses are ON, the reading is current and
  steady, and a starting reading is held; one at a time. B1 itself refuses a MOVE while its pulses are OFF, so a move
  never restarts them. Each move is recorded with the previous and new pulse, the shaft reading before and after (after: once steady, or marked NOT
  SETTLED after 4 s or if the pulses stop), and the signed change in counts.
- **CLOCKWISE / COUNTERCLOCKWISE / NOT SEEN** records, for the latest finished move, the rotation seen **looking at the
  spline end**. The summary line states what a longer pulse did so far.
- Every request and reading is logged in `~/bench-logs/<date>-servo-test/` (events, readings CSV, moves JSONL). If the
  CrowPanel goes silent for 3 s with pulses on, and when the bridge stops, it sends `OFF`; it never sends a center by
  itself.
- **If the PC side dies outright** (the bridge killed, the USB serial link lost with B1 still powered), nothing more
  is sent and B1 stops its own pulses **20 s after the last CENTER or TEST MOVE**: a timer in its main loop, needing
  no message from the PC. Until then the spline holds its last commanded position; it does not move further. R4.4
  checks with a multimeter that the pulses stop with the bridge gone.

| # | Power | Action | Expected result | Result |
| --- | --- | --- | --- | --- |
| R4.1 | USB only | Flash the R4 builds of `servo-center` (B1) and `bench-display` (CrowPanel), each with the owner's OK | `Hash of data verified`; B1 `I,fw_rev,<rev>` and `I,moves,…`; the CrowPanel shows four tabs | **Pass** (owner's OK, 2026-11-21 15:46): bench service stopped; B1 MAC 58:e6:c5:74:2d:ac and the CrowPanel MAC 94:a9:90:e9:53:70, four regions each `Hash of data verified`, the `d83f8d0` images as built (no rebuild). Servo test bridge `d83f8d0` started 15:47:19: B1 `fw_rev d83f8d0`, servo-center, reset POWERON, pulses OFF; CrowPanel online `d83f8d0`. Four tabs to be confirmed by the owner |
| R4.2 | Servo **unplugged**, branch OFF; shaft pot wired, **loose** (not coupled) | `bench.sh servo`; SERVO TEST tab; select SERVO SHAFT; turn the loose pot's shaft slowly by hand end to end, then let it rest. Then select STEERING WHEEL and FRONT WHEELS in turn | The link chip says SERVO TEST LIVE; the large reading follows the pot's shaft across its range and reads STEADY at rest; the other two views follow their controls; choosing a view sends nothing (no request in the events log) | |
| R4.3 | Servo unplugged, branch OFF; pot loose, resting untouched | CENTER, confirm; wait a second; POT CONNECTED AND HELD STEADY; check both TEST MOVE buttons are lit and **do not tap them**; SERVO OFF | After the tap: starting reading recorded, both TEST MOVE buttons on. After SERVO OFF: pulses OFF, starting reading *not recorded*, both TEST MOVE buttons grey; the events log shows the starting reading cleared (OFF); B1 received only `ENABLE CENTER` and `OFF` | |
| R4.4 | Servo unplugged, branch OFF; multimeter on DC volts, black on GND, red on terminal 14 | Owner reads the meter (pulses OFF). CENTER, confirm; owner reads the meter. The agent stops the servo bridge abruptly (`kill -9` of the PID in `~/bench-logs/servo-bench.pid`); owner watches the meter and reads it again. Then `bench.sh servo` again | About 0 V with pulses OFF; a small positive reading with pulses ON (a few tenths of a volt; the exact value depends on the meter); back to about 0 V with no bridge running. Each reading is logged as the meter shows it; exact pulse timing is not required. A return at once rather than after a while means closing the port restarted B1; logged, not a failure | |
| R4.5 | Branch OFF | Plug the servo in, horn off the spline, shaft pot still loose | Nothing moves (pulses OFF: restarting the bridge in R4.4 restarted B1) | |
| R4.6 | Branch ON, pot detached, horn off | CENTER, confirm; watch | The spline turns to one position and stays; pulses OFF after 20 s; nothing warm | |
| R4.7 | Branch OFF | Center the pot's shaft, couple it to the spline, bracket its body; turn nothing | The shaft view reads near mid-scale (about 2000) and STEADY | |
| R4.8 | Branch ON | CENTER again (puts the spline back at 1500 µs if coupling moved it); wait a second; POT CONNECTED AND HELD STEADY | Starting reading recorded; nothing moves; TEST MOVE buttons turn on. The next move must follow within 20 s or B1's limit stops the pulses and the reading is cleared | **Pass** 15:53:54 to 15:54:00 (pot already coupled; R4.6 and R4.7 not run separately): CENTER from the loop's last 1900 µs, shaft 2117 → 1775 within about 1 s, steady; starting reading 1779 at 1500 µs; nothing moved |
| R4.9 | Branch ON | TEST MOVE +50 us; watch the spline; tap the rotation seen | A small turn (a few degrees), settled; change in counts recorded with its sign; rotation recorded | Counts **pass**, rotation **not recorded**: moves 1 to 5 all settled within about 1 s; longer pulse = counts UP every time (1500→1550 +96) |
| R4.10 | Branch ON | TEST MOVE −50 us (back to 1500), then +50 us once more; record each rotation | Each change about equal and opposite; the summary states counts UP or DOWN and the rotation for a longer pulse, consistently | Counts: 1500→1450 −35, 1450→1500 +70, 1500→1550 +96, 1550→1500 −84, 1500→1450 −73 (mean size 72, 81 without the first). Back at 1500 the reading was 1775, 1809, 1825, 1819: a spread of 50 counts (backlash, sleeve wind-up or slip). Rotation **not recorded** |
| R4.11 | Branch ON | SERVO OFF | Pulses OFF; starting reading shows *not recorded*; both TEST MOVE buttons grey | |
| R4.12 | Branch OFF | Branch OFF | Spline still; touch-test B1, HW-920 and servo | |
| R4.13 | Branch ON, horn off, shaft pot coupled by its sleeve; the owner at the bench with SERVO OFF and the branch switch in reach; CrowPanel on SERVO TEST | Owner's OK (2026-11-21, window 500 to 2500 µs): flash `servo-center` with the 500..2500 µs MOVE window; restart the servo test bridge; the agent writes `SWEEP` into `servo-sweep.cmd`. The bridge centers at 1500 µs, then steps 50 µs at a time, each held until the shaft reading is steady (about 1 s): up until the wiper stops (a step moves the shaft under 20 counts), the reading comes within 100 counts of 0 or 4095, or 2500 µs; one step back at once; back to 1500 µs; the same downward to 500 µs; back to 1500 µs; OFF. It ends at once with OFF if a step moves the shaft 20 counts the wrong way, the shaft is not steady within 4 s, B1 does not apply a step within 1 s, the pulses stop, B1's reports stop, SERVO OFF is pressed or the CrowPanel goes silent for 3 s. The CrowPanel's own buttons are refused while it runs (SERVO OFF excepted) | Each direction ends with its pulse, shaft reading and reason; every step logged (`moves.jsonl`, `sweep_step`); back at 1500 µs and pulses OFF at the end. Then pen line checked, touch-test servo and HW-920 | **Run** 16:05:45 to 16:06:15 (B1 `ed48d87`, bridge `servo-test-160530-*`), ended normally: centered 1500 µs shaft 1818. Up: +96, +77, +41, +36, +10 (stopped at 1750 µs, last moving 1700, shaft 2078). Down from 1500: −78, −107, −109, −100, −87, −25, −2 (stopped at 1150 µs, last moving 1200, shaft 1185). Back at 1500 µs the reading was 1693 after the up leg and 1863 after the down leg (1818 at the start): about 125 to 170 counts (9 to 12°) lost on each leg, so the sleeve slipped or wound up; the owner reports the kit pot turns only about 100° or less, so 1185 and 2078 are probably the pot's own end stops (mid-scale readings do not rule that out), with the sleeve slipping there as designed; either way the range found is the pot's or the coupling's, not the servo's travel. Pulses OFF at the end. Pen line and touch-test: owner to report |

Stop at once with SERVO OFF and the branch switch if the spline turns more than a small step, keeps turning, the pot
reaches an end stop or the coupling slips, or anything gets warm. Any move larger than one step, outside 1400 to
1600 µs other than the R4.13 sweep (500 to 2500 µs), or the steering loop, is not part of R4.

### R5: servo on the tie rod, linkage response (front-wheel pot)

**Draft, awaiting the owner's review** for `servo-center` with steps of up to 50 µs (the build is named at flashing).
Purpose: learn which way a longer pulse turns the front wheels and how far one step turns them, before the steering
loop drives the linkage. Needs R4.8 to R4.10 (the servo responds and settles). R2.2 (the servo supply setting) is still
open: the owner runs the servo on the HW-920 as it is, and touch-tests the servo and the HW-920 after each row.

The linkage sweep, started from the PC only (`LINK <left> <right> <straight>` in `servo-sweep.cmd`, with the readings
from R5.1): center at 1500 µs, then 10 µs steps, each held until the front-wheel reading is steady, up and then down,
back to 1500 µs after each direction, then OFF. A direction ends when a further step could bring the wheels within 80
counts (about 3°) of a lock, assuming a step can move them at least 100 counts and at least half again the largest step
seen; when 50 µs of steps move the wheels less than 10 counts; or at the steering loop's bench window (1100 to 1900 µs).
It ends at once with OFF, never a move to center, if the wheels come within 40 counts of a lock, a step moves them 20
counts the wrong way, the reading is not steady in 4 s, B1 does not apply a step, the pulses or B1's reports stop, the
CrowPanel goes silent for 3 s or SERVO OFF is pressed. It starts only with the wheels within 80 counts of straight
ahead. While it runs the CrowPanel's buttons other than SERVO OFF are refused; FRONT WHEELS shows the reading.

| # | Power | Action | Expected result | Result |
| --- | --- | --- | --- | --- |
| R5.1 | Branch OFF, pulses OFF, horn off | Owner pushes the front wheels by hand to the left lock (hold 3 s), the right lock (hold 3 s), then straight ahead with a straightedge (hold 3 s); the agent reads the front-wheel pot from the readings log | Three steady readings; straight at least 25 % of the range from either lock; compared with R2.8a/R2.8b (2516, 1813, 2141) | **Pass** 16:51 to 16:52 (owner, on the CrowPanel's calibration tab with B1 on `steer-loop` `1f913af`, horn off): saved as lower profile **#9: left 2555, center 2174, right 1845** (range 710; center 54 % from the left lock). Captures: right 1847 then 1845; left 2536 then 2555 (the left lock gives about 20 counts). About 35 counts above R2.8a/b throughout (sensor remounted). For R5.5 the inner values are used: left 2536, right 1847 |
| R5.2 | USB only for B1 | Flash `servo-center` with steps of up to 50 µs, with the owner's OK | `Hash of data verified`; `I,moves,MOVE <us>: up to 50 us …` | **Pass** (owner's OK, 2026-11-21 16:21): B1 MAC 58:e6:c5:74:2d:ac, four regions `Hash of data verified`; bridge `d31642d` started 16:21:35, B1 `fw_rev d31642d`, POWERON, pulses OFF; CrowPanel stays `d83f8d0` |
| R5.3 | Branch ON, horn off | CENTER on the CrowPanel; then branch OFF (the spline stays at its 1500 µs position) | The spline turns to its 1500 µs position and stops | |
| R5.4 | Branch OFF | Remove the shaft pot and sleeve if they hold the spline. Front wheels straight (FRONT WHEELS within 20 of the R5.1 straight reading); fit a **metal clamping horn** that matches the servo's spline (the plastic horn's splines stripped, 2026-11-21) on the spline at the nearest tooth, tighten its clamp and centre screw, and connect it to the tie rod; move nothing else. Check by hand that nothing binds | Front wheels still straight with the horn on; horn screw tight | |
| R5.5 | Branch ON, hands clear of the wheels, tie rod and horn; front wheels off the floor (owner: lifted) | The agent writes `LINK <left> <right> <straight>`; owner watches with SERVO OFF and the branch switch in reach | Sweep done without an early end; the summary states which way a longer pulse turns the wheels (against the steering loop's `dir +1`, longer = right), counts per 10 µs each way, and where and why each direction ended; back at 1500 µs and pulses OFF | **Pass** 16:56:03 to 16:57:44 (`servo-test-165317-*`), done without an early end, pulses OFF. Horn fitted with the spline at 1500 µs and the wheels moved a few degrees to meet a tooth: at 1500 µs the wheels read 2262 (about 90 counts, 3°, left of straight), so the sweep was given 2265 as its starting reference (the lock guard used 2536 and 1847). **A longer pulse turns the wheels LEFT: the opposite of the steering loop's `dir +1`.** Rate about 0.85 counts per µs (about 0.03° per µs; 10 µs ≈ 0.3°). Up to 1610 µs (2358), down to 1210 µs (2020), each ended by the lock margin. Reversal dead band about 40 to 50 µs (1.5 to 2°): at 1500 µs the reading was 2262, 2311 from above, 2250 from below. Straight ahead (2174) at about 1360 to 1420 µs. By the rate, full left about 1820 µs and full right about 1010 µs, the latter below the loop's 1100 µs window end (estimates) |
| R5.6 | Branch OFF | Touch-test servo, HW-920 and linkage; check the horn screw | Nothing warm; horn tight | |

Stop at once with SERVO OFF and the branch switch if the wheels approach a lock, anything binds, creaks or slips, the
servo buzzes continuously, or anything gets warm.

### R6: closed-loop steering on the linkage (direction −1, stall protection)

**Draft, awaiting the owner's review** for `steer-loop` with `linkageConfig()` (Feature 007 D17 to D19; the revision is
named at flashing). Nothing in R6 runs until the owner has reviewed the firmware change and this section. Needs R5.5
(the direction and rates) with the horn on the same tooth; if the horn has been refitted, repeat R5.5 first and update
`linkageConfig()`. Front wheels lifted throughout; hands clear of the wheels, tie rod and horn whenever the branch is ON.

What the build does differently: a longer pulse is taken to turn the wheels left; START from OFF begins at 1390 µs;
the pulse stays within 1020 to 1810 µs; the request is clamped to 90 % each way. While pushing one way, 60 µs of pulse
travel is allowed for slack, then 60 µs more (or 1 s) without the wheels moving 3 % toward the request is a stall: the
pulse backs off 30 µs past where the wheels last moved and the loop stops pushing that way, keeps running, and is free
the other way. The CrowPanel shows AT PULSE LIMIT with reason STALL; the note says to turn the steering wheel back. A
wrong direction would also end as a stall within about 120 µs of pulse, since the wheels would move away from the
request.

| # | Power | Action | Expected result | Result |
| --- | --- | --- | --- | --- |
| R6.1 | USB only | Owner reviews the firmware change (`lib/steerloop`, host tests) and this section | Accepted, or changes requested | **Accepted** (owner, 2026-11-21 17:17: "go ahead and implement, I'm standing by to test"); the five review points were not answered one by one, so the values stand as built in `3bb0c1a` |
| R6.2 | USB only | Flash `steer-loop` (the reviewed revision), with the owner's OK; `bench.sh start` | `Hash of data verified`; identity `dir -1`, `start 1390 us`, `window 1020..1810 us`, `request limit 90 %`, `stall,on` | **Pass** 17:17 to 17:18: B1 MAC 58:e6:c5:74:2d:ac, four regions `Hash of data verified`; identity read off the port: `fw_rev 3bb0c1a`, `start 1390 us; window 1020..1810 us; dir -1`, `request limit 90 %`, `stall,on; slack 60 us; then 60 us or 1000 ms without 3.0 % movement; relief 30 us`, loop OFF. Bench service `3bb0c1a` (`bridge-171845-*`): U#8/L#9 loaded; requested +0.0 %, actual −20.2 % (the servo was left at 1500 µs by R5.5) |
| R6.2a | USB only | Flash `bench-display` with the jog buttons (D20), and `steer-loop` with MANUAL jog, each with the owner's OK; `bench.sh start` | `Hash of data verified`; B1 identity also shows `I,jog,0.85 counts/us; stop after 30 us without movement; limit 920..1910 us`; CrowPanel shows ◀ LEFT / RIGHT ▶ on both steering tabs | **Pass** (owner's OK, 2026-11-21 17:35): B1 MAC 58:e6:c5:74:2d:ac and CrowPanel MAC 94:a9:90:e9:53:70 flashed `46af803`, every region `Hash of data verified`; B1 identity `fw_rev 46af803`, `dir -1`, `stall,on`, `jog,0.85 counts/us; stop after 30 us without movement; limit 920..1910 us`; bench service started 17:36:16, U#8/L#9 loaded, loop OFF, actual −18.2 %; CrowPanel online `46af803` |
| R6.2b | Branch ON, wheels lifted, hands clear | STEERING LOOP tab: tap RIGHT ▶ 5 us, confirm JOG; then RIGHT ▶ 25 us taps until FRONT WHEELS (actual) reads near 0 % | The servo takes hold without a jump (the wheels move at most a hair); each tap moves the wheels a little; state JOG - manual; no STOP FOUND | |
| R6.2c | **Servo fuse out** (the servo turns freely; powered it is nearly impossible to turn), loop OFF | STEERING CALIBRATION tab, lower sensor: push the front wheels by hand to the left lock, wait for STABLE, FULL LEFT; to the right lock, FULL RIGHT; straight with a straightedge, CENTER; SAVE. The bench service gives B1 the new calibration (B1 OFF) | Three steady captures; validation passes; saved as a new lower profile; B1 shows the new calibration. This is the safe working range: jogs stay 25 counts inside it | **Pass** 18:05 to 18:06 (owner, fuse out, horn connected): lower **#10: left 2507, center 2266, right 1929**; B1 loaded U#8/L#10 at 18:06:05; owner confirms 2266 is straight with the straightedge |
| R6.2d | Fuse in, wheels lifted, hands clear | Jog to fine-tune straight ahead (5 µs taps; the first jog confirmed), then capture CENTER again and SAVE; SERVO OFF (the servo still holds: D21) | No jump at the first jog; JOG - STOP, if any, eases off; a jog toward a lock is refused 25 counts inside it; the new center saved; B1 takes it once OFF | |
| R6.3 | Branch ON, steering wheel and wheels near center | START on the CrowPanel, confirm | Wheels stay near straight (they were within 15 %); ON TARGET | **Pass** 19:10:27 (B1 `17d2fde`, U#12/L#14, refitted horn): START took hold at 1476 µs (estimated), corrected to 1537 µs, ON TARGET at +3 % within a second; no jump. (Earlier 18:12:16 on `2681213` with the first horn: also pass) |
| R6.4 | Branch ON | Turn the steering wheel slowly about a quarter right, then a quarter left | **The wheels turn the same way as the steering wheel** and stop near it; no STALL. Wheels going the other way: SERVO OFF at once | **Pass**: steering wheel right gave a shorter pulse and the wheels went right; left, the wheels went left (18:12 first horn, and 19:10 refitted horn) |
| R6.5 | Branch ON | Steering wheel to each of its own stops, slowly, and back | Wheels reach about 90 % each way and stop short of the locks; ON TARGET; no STALL; no hunting | **Pass** 19:10:30 to 19:11:23 (refitted horn): repeated swings right to the 60 % limit (wheels 54 to 59 %, pulse about 1240 µs) and left to about −45 % (pulse up to 1685 µs), many reversals; no STALL, no fault, no limit, the pulse always inside 1150..1800 µs; the pulse moves at up to 150 µs/s, so a quick full swing takes about 3 s. (18:14 first horn: stopped, see the log) |
| R6.6 | Branch ON | Owner places a wooden block against one front tyre (hands clear of the tyre once placed), then turns the steering wheel toward the block | STALL within about a second of the tyre meeting the block; the push eases (the servo stops straining); steering the other way works at once and clears STALL; remove the block | |
| R6.7 | Branch ON | HOLD, then SERVO OFF; branch OFF | Pulse held, then OFF; touch-test servo, HW-920 and linkage; horn screw and pinch bolt tight | |

**This servo holds its position when the pulses stop (Feature 007 D21):** SERVO OFF stops the pulses but does not
release the servo; if it is straining against a stop, jog the other way (it eases off) or pull the servo fuse / branch
switch, which is the real stop. Stop at once with SERVO OFF and the branch switch if the wheels turn opposite to the steering wheel, keep moving with
the steering wheel still, buzz continuously, reach a lock, or anything binds, slips or gets warm.

### R7: servo center and fitting the horn

**Draft, awaiting the owner's review** for `steer-loop` with CENTER (D23) and `bench-display` with the SERVO tab (the
revisions are named at flashing). Until then the servo is centered with `servo-center` and the servo test bridge (the
SERVO TEST view's CENTER 1500 us), as on 2026-11-21 18:27.

| # | Power | Action | Expected result | Result |
| --- | --- | --- | --- | --- |
| R7.1 | Fuse out: take out the horn's centre screw, loosen the pinch bolt, pull the horn off; then fuse in, hands clear | SERVO MAINTENANCE tab: CENTER SERVO, confirm | The spline turns to 1500 µs and holds; state HELD 1500 us; the servo bar's marker on the center mark | |
| R7.2 | | SERVO OFF; pull the servo fuse | State OFF; the spline now turns freely (do not twist it) | |
| R7.3 | Fuse out | Front wheels straight (straightedge); horn on the nearest tooth, arm about 90° to the tie-rod link; centre screw and pinch bolt tight; link connected without moving the wheels; a pen line across the horn hub and the spline | Horn tight; wheels still straight | |
| R7.4 | Fuse out | STEERING CALIBRATION tab: capture CENTER (front wheels), SAVE | New lower profile; its center is straight with the horn on | |
| R7.5 | Fuse in, wheels lifted, hands clear | The linkage sweep (R5.5) with the new calibration, then `linkageConfig()` updated (start relation, window inside the dead-center zones) and reviewed | Range measured both ways; no dead-center zone inside the window | **Pass** 18:54:33 to 18:56:24 (horn refitted at 1500 µs, lower #14; first attempt 18:39 ended early on the reading's ±10-count wander, fixed in `9200dfd`): 1500 µs at 2305; up to 1670 µs (2423, +0.69 counts/µs), down to 1220 µs (2037, 0.96 counts/µs), both ended by the lock margin; slack about 60 µs; no dead zone inside. `linkageConfig()` set from it (D25): window 1150..1800 µs, request limit 60 %, start 2305 at 1500 µs |

## After this procedure

Phase 1, Xbox control with a bench motor, is specified in
[Feature 008](../features/008-phase-1-xbox-bench-control.md) and tested in
[TP-011](TP-011-phase-1-xbox-bench-control.md), which needs this procedure passed first.

## Run record

### Run 1, 2026-11-20, Part A only (servo unpowered)

**Part A result: PASS** (steps 1 to 5), 2026-11-20 20:57. Part B not run: it waits for the owner's review, the regulator
setting and the servo signal interface.

Owner present at the Jeep; agent at the workstation. Wiring: as the Wiring section, except that whether the 1 kΩ
series resistors are fitted was not confirmed (the owner said "go" after being asked). Unpowered wiring checks: passed
(owner). Preconditions not met for Part B: regulator, servo signal interface.

| # | Result |
| --- | --- |
| 1 | **Pass.** Old bench service (PID 1039071) stopped; B1 `ttyUSB0` (1a86:7522), CrowPanel `ttyUSB1` (1a86:7523); port access granted by the owner |
| 2 | **Pass.** B1: MAC 58:e6:c5:74:37:40, four regions written at 460800 baud, each `Hash of data verified`. CrowPanel: MAC 94:a9:90:e9:53:70, four regions, each `Hash of data verified`. Images embed `1f913af` and `84c9737`, not `-dirty` |
| 3 | **Pass.** Bench service `9fd8b74` started 20:06:40; B1 `steer-loop` `1f913af` online, boot 837f, loop OFF, pulse none; CrowPanel `84c9737` online. Log `~/bench-logs/2026-11-20-bench/bridge-200640.*` |
| 4 | **Pass** (after the holds and the green-wire swap below). Held at 20:07: both inputs read about 165 to 170 mV at rest. B1 was unplugged at about 20:08:25 and back at 20:10:29 (boot 4ea5); the owner had reseated the wiring, and both inputs then read in range (upper about 1130, lower about 2110 at straight ahead). Captures by the owner: upper 2466 / 2101 / 1745 saved as profile #2 at 20:12, then cleared; upper again 661 / 1166 / 1714 (valid, not saved); lower 2521 / 2128 / 1701 (valid; SAVE refused twice: no sensor part recorded). Upper's second range, 1053 counts (about 26 % of full scale), matches its meter span (26.6 %); the first upper capture's range resembles the lower's. The owner then reported that, with the greens as first landed, the steering wheel moved the lower reading and the front wheels the upper; the greens were swapped. **Terminal identity verified 20:25 to 20:26** (both channels sampled at 5 Hz, `~/bench-logs/2026-11-20-bench/tp010-terminal-id-2026-11-20.csv`): steering wheel only, GPIO1 swept 665 to 1680 while GPIO2 stayed within 5 counts; front wheels only, GPIO2 swept 1685 to 2509 while GPIO1 moved at most 13 counts (about 1.3 % of its range) and settled within 2. Still periods: both within 2 to 7 counts. GPIO1 = steering wheel (requested), GPIO2 = front wheels (actual): no mapping change. Final: both set to Tokyo Cosmos RV24YN20S B103 by REPLACE SENSOR (20:29); upper profile #3, left 666, center 1154, right 1665 (span 999 counts, 24.4 % of full scale; center 49 % from the left); lower profile #4, left 2519, center 2117, right 1673 (span 846, 20.7 %; center 48 %). Sent to B1 at 20:30:12: `P id 1 -> calibration loaded`, B1 holds U#3/L#4 = saved. B1's requested and actual agree with the saved points applied to the same raw readings within 0.6 % (upper raw 1146: −1.6 % expected, −1.1 to −1.9 % from B1; lower raw 1964: +34.5 % expected, +33.9 to +35.0 % from B1) |
| 5 | **Pass.** 5a, steering wheel only (20:49:50 to 20:50:10): REQUESTED −99.7 % at the left stop to +100.0 % at the right, back to +2.4 %; ACTUAL mean +34.33 % before and +34.35 % after, within its still band throughout. Still for 4 min before (20:45:40 to 20:49:45): 1 s means of REQUESTED within 0.40 %, of ACTUAL within 0.89 %; single 20 Hz samples peak to peak 2.6 % and 4.6 % (standard deviation 0.32 % and 0.53 %). State OFF throughout, no pulses. 5b, front wheels only (20:54:05 to 20:54:24): ACTUAL 1 s means −97.3 % at the left lock to +96.5 % at the right, back to −4.2 %; REQUESTED 1 s means +2.44 % before, dipping to +0.7 % while the wheels were held at each lock, +1.57 % after (correlation with ACTUAL 0.2: a dip at both locks, not a following, so most likely the body or column shifting under hand force, about 0.1 to 0.2° at the steering wheel). 5c, both still, hands off (20:54:25 to 20:56:51): over the last 10 s the 1 s means of REQUESTED stayed within 0.24 % and of ACTUAL within 0.44 %; the worst of any 10 s window in those 2.5 min was 0.37 % and 0.71 %, all under 1 %. "Calibration in B1" equalled "saved" (U#3/L#4) from 20:30:12. State OFF and no pulse throughout Part A |

### Run 1 continued, 2026-11-20 22:01 to 22:04: servo powered with the horn attached to the tie rod

Not a Part B run: the servo was powered and started from the CrowPanel with its horn connected to the steering linkage
(Part B requires the horn unscrewed, RK21), before the gate items were reported. Recorded as found, from B1's own loop
reports (`bridge-200640-loop.csv`, 20 Hz).

| START | What B1 did | What the steering did |
| --- | --- | --- |
| 22:01:02 (REQ −2 %, ACT +4 %) | Pulse 1500 µs at once (the fixed start pulse); error +50 to +78 % so TRACKING, pulse raised at the full 150 µs/s to the 1900 µs limit by 22:01:05.5, held there | ACTUAL fell to about −63 % within 0.2 s of the first pulse (the sweep left) and stayed between −50 % and −80 % as the pulse rose; never moved toward 0 |
| 22:02:16 (REQ +1 %, ACT +2 %) | Same: 1500 µs, then up to 1900 µs in 3 s; the owner then turned the steering wheel left and the pulse came back down to 1434 to 1884 µs | ACTUAL about −57 % to −81 % throughout, including at 1434 µs |
| 22:03:02 (REQ −1 %, ACT −2 %) | Same, then at the 1900 µs limit for 35 s until OFF at 22:03:40 | ACTUAL −40 % to −86 %, about −52 % for the last 25 s |

Findings: (1) the fixed 1500 µs start pulse corresponds to the wheels at about −60 % (left), not straight ahead: that is
the sweep; (2) B1 saw the mismatch every time and commanded a longer pulse (the firmware's assumed "steer right",
`SERVO_DIR=1`), and the steering did not come toward the request, so either a longer pulse steers left on this mounting
or the servo was blocked; the horn-free step 8 decides which; (3) with the servo powered, ACTUAL jumped by 10 to 25 %
between consecutive reports, against 4.6 % peak to peak unpowered; (4) no fault latched: the no-progress check is off in
the bench configuration. B1 does not measure the servo's current, so a stall at the limit is not detected.
