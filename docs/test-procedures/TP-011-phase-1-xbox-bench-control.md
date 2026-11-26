---
title: "TP-011: Phase 1 Xbox bench control with a bench motor"
summary: Characterize the relay board and the small bench motor without B1, then measure the controller link with a diagnostic build and the motor disconnected to settle the freshness timeout, and only then check on the Jeep, its rear motors disconnected, that the Xbox controller steers through the selected source and drives the bench motor forward, off and reverse only under LB, and that release, the B stop, controller loss, reversal and restart behave as Feature 008 says.
category: Test Procedures
audience: Developers
tags: [testing, procedure, feature-008, xbox, relays, bench-motor]
order: 11
---

# TP-011: Phase 1 Xbox bench control with a bench motor

**Status:** Draft, 2026-11-20, revised the same day for the owner's decisions D10 to D16, **awaiting the owner's
review**. Part A uses no firmware and may be reviewed and run on its own now. Part B needs a diagnostic build, and
Parts C to E the Phase 1 build; neither exists yet, and each part is reviewed again for its revision before anything
is flashed ([R8](../requirements.md#r8---reviewed-procedures-before-hardware)).
**Feature:** [Feature 008](../features/008-phase-1-xbox-bench-control.md): Step 0 (Parts A and B) and step 4 (Parts
C to E).
**Level:** Bench level on the vehicle: the Jeep's rear motors disconnected throughout; the servo horn unscrewed from
the tie rod as in [TP-010](TP-010-bench-steering-loop.md); front wheels off the ground; nobody in the seat. The small
bench motor is connected to the relays **only in Parts A and D**.
**Firmware revisions:** Part A: none. Part B: B1 `xbox-diag`, not built. Parts C to E: B1 `phase1-xbox` and the
CrowPanel, not built.

## Purpose

| Part | Proves | Feature 008 |
| --- | --- | --- |
| A | The relay board and the bench motor on their own: configuration, currents, braking and stopping time | E3 (first half), E4 |
| B | The relay board's state through B1's reset, boot and power-off; the controller link's stability and the time from the last fresh report to the drive relay dropping. Its results set the freshness timeout (Q2) **before** any powered drive test | E1, E2, E3 (second half) |
| C | The steering command source | S2.1 to S2.6, S3.5 |
| D | Drive with the bench motor, the B stop | S3.1 to S3.4, S3.6, S3.7, S4.2 |
| E | Controller loss and restarts | S1.2, S2.5, S4.1 |

## Setup

| Item | State |
| --- | --- |
| Rider | None. Seat empty |
| Jeep rear motors | **Disconnected** at their gearboxes for the whole procedure |
| Bench motor | Clamped to the bench, a tape flag on its shaft, nothing attached; on the relays as in [TP-010 RL4](TP-010-bench-steering-loop.md#wire-by-wire) in Parts A and D only |
| Bench motor supply | The stock battery through the bench motor's own fuse (chosen in step 6) and a switch within reach (the emergency stop) |
| Relay board | Four channels, JQC3F-05VDC-C relays; channel 1 forward, channel 2 reverse, channels 3 and 4 unconnected. From the owner's photographs: input header GND, IN1 to IN4, VCC; jumper fitted across JD-VCC and VCC; parts that appear to be optocouplers, and diodes across the coils; no trigger-level jumper seen. Electrical configuration unverified until Part A |
| Contact sense (Part B only) | Channel 1's COM to B1 3V3 and its NO to B1 GPIO12 (*proposed*, a free pin), with 10 kΩ from GPIO12 to GND, so B1 logs the moment the contact actually opens. Removed before Part D |
| Steering | As TP-010: the servo on its bracket with the horn free, its supply through fuse, switch and the 12.0 V regulator; the lower potentiometer on GPIO2, the upper on GPIO1. Parts C to E only, and only once TP-010 has passed |
| Instruments | Multimeter with a 10 A range (or a clamp meter), a 5 V bench supply or a USB 5 V lead, a jumper wire, a phone for video, a closed metal box (a cookie tin) large enough for the controller |

## Preconditions

- [ ] Feature 008 accepted by the owner; this procedure reviewed for the part about to run and its revision.
- [ ] Jeep rear motors disconnected; front wheels off the ground; nobody in the seat; the charger unplugged.
- [ ] Bench motor clamped; hands, hair and cables clear of its shaft.
- [ ] Nothing of the relay board connected to B1 until Part A has passed.
- [ ] Before Part C: TP-010 passed, so the steering loop is known good before a second source is added.
- [ ] Before Part D: the freshness timeout (Q2) set by the owner from Part B's measurements and recorded in Feature
      008.

## Steps

### Part A: relay board and bench motor, no B1, no firmware (E3 first half, E4)

| # | Action | Expected result | Result |
| --- | --- | --- | --- |
| 1 | Photograph both sides of the relay board. Record the silkscreen at the input header (VCC, GND, IN1 to IN4), the JD-VCC jumper, any H/L trigger jumpers, and whether there are optocouplers next to the inputs | Configuration recorded: optocoupled or not, trigger level marked or not | |
| 2 | Jumper in as found. 5 V to VCC and GND. Leave IN1 open, then jumper IN1 to GND, then IN1 to 5 V | Record for each: relay clicks or not, its LED on or off. Gives the input polarity and the floating-input state | |
| 3 | Measure the coil supply current with one relay closed, then two | Recorded; about 0.07 A per coil expected | |
| 4 | The 3.3 V test: try the input side powered from a 3.3 V source with the jumper removed and JD-VCC on 5 V, and any other configuration step 2 suggests; drive IN1 with 3.3 V and 0 V from a jumper | For each configuration tried: does the relay close at the active level and release **fully** at the other (a clean click both ways, the LED fully off)? Recorded; no configuration is chosen here (Q6 stays open until Part B) | |
| 5 | Bench motor straight on its supply, no relays: record its label, the supply voltage, the running current with nothing attached | Recorded | |
| 6 | Stall current: hold the shaft stalled for under 1 s with the meter in line (10 A range); or record why not | Recorded. The owner chooses the fuse from it (Q7) | |
| 6a | Board unpowered: with the meter on continuity, find each relay's three terminals: COM has continuity to NC with the relay released and to neither of the others' terminals; NO is open. Then, with the relay energized as in step 4, COM to NO closes and COM to NC opens. Label NO, COM and NC on K1 and K2 | Labeled from measurement, not from the silkscreen | |
| 7 | Bench motor on the relays (RL4), relays driven by jumper in a configuration that worked in step 4: forward, released, reverse, released, both closed | Forward and reverse turn opposite ways; released and both closed: the motor stops and brakes (turn the shaft by hand: it resists). Record which way is "forward" | |
| 8 | Stopping time, video: run forward, release; then run forward and pull the motor's lead off the relays (coast). Count frames from release to the flag stopping | Braking and coasting stopping times recorded. The bench reversal delay (2 s) is at least twice the braking time, or the owner raises it | |

Then disconnect the bench motor from the relays.

### Part B: controller link and relay timing, diagnostic build, bench motor disconnected (E1, E2, E3 second half)

The diagnostic build `xbox-diag` reads the controller and drives only the forward relay: closed while LB is held and
the left stick is up, released when either stops or the input is older than a candidate timeout of 500 ms. It logs
each controller report, each write to the relay pin and each change of the contact sense, all in microseconds since
boot. Relay board wired to B1 as Part A found; bench motor **disconnected**; servo not connected.

| # | Action | Expected result | Result |
| --- | --- | --- | --- |
| 9 | Fit the contact sense; flash B1 with `xbox-diag` (revision recorded at review) | Verified write | |
| 10 | Watch both relays and the contact sense while: B1's reset button is held 5 s; released (boot); reset 5 times; USB unplugged; plugged in again | Neither relay clicks or lights at any moment; the contact sense never logs a closure. Any click is an abort | |
| 11 | Pair the controller; leave it 30 min, touching the sticks now and then, with periods of LB held and the sticks still | No disconnection; every change logged. Record whether reports arrive while nothing moves, and how often | |
| 12 | With LB held and the stick up (relay closed), make reports stop, five times each: (a) the controller switched off; (b) its battery pulled; (c) carried out of range; (d) **reports stop while Bluetooth still appears connected**: the controller shut in the metal box (and, if step 11 found that it sends nothing while the sticks are still, simply holding still) | For each: the time from the last fresh report to the contact opening, from the log; and whether and when B1 saw a disconnection. Recorded as the worst of five per case | |
| 13 | The owner sets the freshness timeout (Q2) from step 12, at most the 500 ms bench ceiling unless the measurements say otherwise, and records it in Feature 008 | Recorded before Part D | |

Then remove the contact sense.

### Part C: steering command source, `phase1-xbox`, servo supply on, bench motor supply off

| # | Action | Expected result | Result |
| --- | --- | --- | --- |
| 14 | Flash B1 and the CrowPanel with the reviewed revisions; start the bench service | SOURCE: HAND TEST; steering OFF, pulse `--`; DRIVE: DROPPED (restart); FWD and REV released; no relay click during boot (S2.1) | |
| 15 | START (both potentiometers centered); turn the steering wheel; move the right stick | The request follows the steering wheel; the right stick changes nothing (S2.2) | |
| 16 | Try SOURCE: XBOX while steering is running; then SERVO OFF and select XBOX; wait 10 s | First: REFUSED (S2.4). Then XBOX selected and **nothing moves**: no pulses, both relays released, the horn still (S2.6) | |
| 17 | Right stick and front wheels centered; START. Move the right stick right, then turn the steering wheel. LB not held throughout | The servo moves for the right stick; the steering wheel changes only the MONITOR ONLY reading (S2.3, S3.5) | |
| 18 | Bring the front wheels by hand toward the request (horn free) | ON TARGET within 4 %, steady: the lower potentiometer closes the loop | |

### Part D: drive with the bench motor

Bench motor connected to the relays and its supply **on**; hands clear of the shaft.

| # | Action | Expected result | Result |
| --- | --- | --- | --- |
| 19 | Left stick centered, LB pressed and held | ARMED; motor still | |
| 20 | Left stick up to 50 % or more; back below 35 %; down to −50 % or more; back to center | FORWARD, the step 7 forward way; ARMED, stops; REVERSE, the other way; ARMED (S3.1) | |
| 21 | Running forward, release LB | DROPPED (LB released) at once; motor brakes; steering unaffected (S3.2) | |
| 22 | Press LB again with the stick still up | Nothing; CENTER THE LEFT STICK. Center it (within ±15 %), press LB afresh: ARMED (S3.3) | |
| 23 | Running forward, move the stick straight to full down and hold it with LB | Both relays release, REVERSAL DELAY 2 s, then REVERSE; the motor had stopped before reversing (compare step 8) (S3.4) | |
| 24 | With a calibration open on the CrowPanel, LB and stick up; then, calibration closed, a steering fault (jumper GPIO2 to GND, as TP-010 step 16), LB and stick up | Drive stays DROPPED both times (S3.6) | |
| 25 | START steering; drive forward and move the right stick; press **B**. Then: LB and stick up; move the right stick; clear the stop on the CrowPanel; LB and stick up again; center the stick and press LB afresh; START | B: DROPPED (STOP) and steering HOLD - STOP, pulse kept, the horn still. While latched, nothing drives or steers. After clearing: drive still dropped and steering still held, until the stick is centered and LB pressed afresh (ARMED) and START is pressed (S3.7) | |

### Part E: controller loss and restarts

| # | Action | Expected result | Result |
| --- | --- | --- | --- |
| 26 | Driving forward with XBOX steering, switch the controller off | DROPPED (controller lost) within the timeout set in step 13; steering HOLD - FAULT, pulse kept, not toward center (S1.2, S2.5) | |
| 27 | Controller back on | Still dropped and held: center, fresh LB, and START needed (S2.5, S3.3) | |
| 28 | Driving forward, press B1's reset button | Relays release at once and stay released through the boot; after boot HAND TEST, OFF, DROPPED (restart) (S4.1) | |
| 29 | Driving forward, `bash tools/bench/bench.sh stop`, then start (opening B1's port restarts B1, RK19) | As step 28 | |
| 30 | Driving forward, unplug B1's USB (B1 unpowered) | Relays release; the motor brakes | |
| 31 | SERVO OFF; servo supply off; bench motor supply off | All off | |

### Part S: steering-only slice (D18), `steer-loop` with the Xbox controller

Front wheels lifted, hands clear, the servo fuse within reach (the servo holds without pulses, Feature 007 D21). The
Jeep's rear motors disconnected.

| # | Action | Expected result | Result |
| --- | --- | --- | --- |
| S.1 | Controller on, hold its pair button until the Xbox logo flashes fast | B1 logs `Xbox controller connected`; SETTINGS: "Xbox controller: CONNECTED, reporting" | |
| S.2 | Loop OFF: SETTINGS, STEERING SOURCE: XBOX CONTROLLER | XBOX highlighted; STEERING LOOP's requested angle reads "Xbox right stick"; nothing moves | |
| S.3 | Right stick centered: START; then push the stick **slightly right** | The REQUESTED angle goes positive and the **wheels turn right** (if they turn left, B or SERVO OFF: the stick's direction is to be swapped) | |
| S.4 | Full right, full left, flicks; try speeds on SETTINGS | Wheels follow to the max travel each way; no hunting; a quick swing at 1200 about a second | |
| S.5 | B | HOLD (B_STOP), servo held; START needs B released | |
| S.6 | Switch the controller off while steering | Within about 0.5 s HOLD (CONTROLLER), servo held, never to center; START refused until it reports again | |
| S.7 | SERVO OFF; source back to STEERING WHEEL; pull the fuse when done | | |

## Abort

Switch the bench motor supply and the servo supply off, then `bench.sh stop`, and record what happened, if:

- a relay closes when the procedure does not command it, or during a reset or boot;
- the bench motor runs without LB held, or keeps running after LB is released, B is pressed or the controller is lost;
- the motor reverses without the reversal delay;
- the steering moves toward center on a fault, a stop or a lost controller;
- a relay, the board, the wiring, the fuse or the motor gets hot, smokes or arcs visibly.

## Evidence

- Photographs of the relay board (step 1); the readings of steps 3 to 6; the stopping-time videos (step 8).
- The `xbox-diag` log of Part B, with the step 12 timings worked out from it.
- `~/bench-logs/<date>-bench/`: the bridge logs with the source, drive state, LB, sticks, input age and relay outputs.
- The run record below and the [Feature 008 progress log](../progress/008-phase-1-xbox-bench-control.md).

## Run record

Not run.
