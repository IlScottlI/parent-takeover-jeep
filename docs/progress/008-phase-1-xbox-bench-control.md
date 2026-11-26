---
title: "Feature 008 progress: Phase 1 Xbox bench control"
summary: Where Feature 008 stands, what has been verified, and what is waiting on a decision.
category: Progress
audience: Developers
tags: [progress, feature-008]
order: 8
---

# Feature 008 progress: Phase 1 Xbox bench control

**Status:** Spec and TP-011 drafted; waiting for the owner's review. The owner finishes the wiring first. Nothing
built, flashed or switched.
**Updated:** 2026-11-20 17:40 EST, by the agent. **Branch:** `feature/002-system-specification` (local). **Spec:** [Feature 008](../features/008-phase-1-xbox-bench-control.md).
**Time so far:** about 20 minutes of drafting, 2026-11-20.

## Steps

| # | Step | State | Started | Finished | Time | Evidence |
| --- | --- | --- | --- | --- | --- | --- |
| 0 | Design exit criteria E1 to E4 | Not started | | | | |
| 1 | Drive logic and source selection, host tests | Not started | | | | |
| 2 | B1 firmware `experiments/phase1-xbox/`, built | Not started | | | | |
| 3 | Bench service and CrowPanel display | Not started | | | | |
| 4 | TP-011 reviewed and run | Not started | | | | |

## Waiting on a decision

- The owner reviews the revised spec (Q1 to Q7 answered as D10 to D16); Q6 and Q7 wait on TP-011 Part A's
  measurements; Q8 (Jeep standstill detection) and Q9 (Jeep traction hardware) stay open by the owner's choice.
- The owner reviews TP-011 Part A, which needs no firmware.

## Verification

| Suite or check | Result | When |
| --- | --- | --- |
| `python3 tools/check_record.py` | 0 errors, 0 warnings | 2026-11-20 17:35 |
| `bash tools/ci.sh` | FAILED: one bench service test, a race found the same day, not from this feature (Feature 007 log) | 2026-11-20 17:35 |
| `bash tools/ci.sh` | Gate passed after the race fix `9fd8b74` | 2026-11-20 |

## Log

- 2026-11-20 Owner asked for the Phase 1 Xbox spec and bench procedure: stock battery; the stock selector and pedal skipped; the RoboClaw deferred; the relay H-bridge for the small bench motor only; the Jeep traction hardware open; steering command source explicit (HAND TEST: the upper potentiometer requests; XBOX: the right stick requests, the lower is actual, the upper monitor-only); left stick forward, off, reverse; LB enables propulsion; steering available with LB released; the 2 s wait called the bench reversal delay with the bench motor's stopping time recorded; Jeep standstill detection an open design decision, a Hall sensor a candidate that must tell a stopped wheel from a disconnected sensor; the relay board's JD-VCC jumper present, its configuration unverified. Recorded as D1 to D9; spec and TP-011 drafted.
- 2026-11-20 Owner answered Q1 to Q7, recorded as D10 to D16: source selected on the CrowPanel only with steering OFF and drive dropped, reset to HAND TEST with both outputs disabled, selecting never moves anything; 500 ms a bench ceiling only, the timeout chosen from measurements of last fresh report to relay drop, including reports stopping while Bluetooth still shows connected; thresholds 50 %, 35 %, ±15 %, centered stick and fresh LB after any stop or loss; explicit START after controller loss; B a latching stop for propulsion and powered steering (steering holds its pulse), LB release drops propulsion only, clearing B leaves drive off until re-armed; relay configuration, motor current and fuse open pending measurement. TP-011 re-sequenced: Part A standalone now; Part B a diagnostic build with the bench motor disconnected and the relay contact sensed on a spare GPIO, to set the timeout before any powered drive test; Parts C to E after. New scenarios S1.3, S2.6 and S3.7.
- 2026-11-20 Owner's photographs. Relay board: input header GND, IN1 to IN4, VCC; the jumper is fitted across JD-VCC and VCC; four four-pin packages that appear to be optocouplers, transistors Q1 to Q4, diodes D1 to D4 across the coils, indicator LEDs IN1 to IN4; no trigger-level (H/L) jumper seen; relays marked 10A 250VAC, 10A 30VDC, 10A 125VAC, 10A 28VDC; three screw terminals per relay (K1 to K4). Input polarity, 3.3 V behavior and which terminal is NO, COM and NC are still to be measured in TP-011 Part A. Both rear drive motors seen disconnected, their leads free. A three-wire cable labeled "throttle pedal" (red, black, green) is run; Phase 1 does not use the pedal (D2). Nothing connected or powered.
- 2026-11-20 Owner wants the first phase to control the car. Asked what the relay board should switch, given its 10 A DC rating against the rear motors' starting and stall current; owner: steering only for the first days, until the RoboClaw 2x30A arrives on Monday 2026-11-23. Recorded as D17 (answers Q9). Relay board stays off the Jeep's motors. Open: whether the relay bench-motor plan continues or the spec is revised for the RoboClaw.
- 2026-11-20 Owner: the RoboClaw 2x30A arrived early (BasicMicro, item IMC413, still in its bag). Plan: finish the steering first, then the rest of the vehicle with the RoboClaw. Before any RoboClaw wiring or code: this spec revised for it (it is written around the relay board), its packet serial protocol, serial timeout and E-stop inputs confirmed from the BasicMicro manual for its firmware version, and a reviewed procedure (R8).
- 2026-11-21 20:0x Owner: drive the steering with the Xbox controller to see how it handles (why the speed is adjustable). Feature 008's spec already plans it; owner chose a steering-only slice and to skip the separate diagnostic build (D18). Controller: Xbox Series X|S. Built into `steer-loop`: BLE via asukiaaa/XboxSeriesXControllerESP32 1.1.3 + NimBLE-Arduino 2.5.2 (interface read from source; compiled against espressif32 6.9.0), controller task on core 0; source WHEEL/XBOX (O, loop OFF only); right stick request with 5 % deadband; 0.5 s stale -> HOLD (CONTROLLER); B -> HOLD (B_STOP); bench service forwards SOURCE and shows the source and controller state; CrowPanel SETTINGS STEERING SOURCE. Host tests 1511 checks (5 new Xbox tests); bench-service test for SOURCE. TP-011 Part S drafted.
- 2026-11-21 20:1x Both boards flashed `ac031cc` (every region verified): B1 identity `I,xbox,...`, status lines every 50 ms with the controller task scanning (111 in 6 s), source WHEEL, controller NONE; bench service PID 2733738, kept settings resent. Next: TP-011 Part S with the owner.
- 2026-11-21 Owner: a pairing area in SETTINGS, and a buzz when the controller connects (D19). Built: B1 keeps the paired address in NVS, connects only to it, accepts only a controller in pairing mode when none is stored; `G` (PAIR NEW) forgets it; double rumble on each connection; `I,xbox_ctrl` status. Bench service forwards PAIR and carries the status (Q field 27); CrowPanel SETTINGS has CONTROLLER PAIRING with a confirmed PAIR NEW button. Both firmwares build; bench-service tests pass (new pairing test).
- 2026-11-21 Owner's photo: START REFUSED "no fresh report from the Xbox controller" with the stick held at -100 % and the link up: the controller reports only on change. D20: freshness is now the BLE link (task heartbeat), B1 reports the supervision timeout; enable button (default LB) and a CONTROLLER settings page for stick, enable and stop buttons (`M`). Host tests 1540 checks, 0 failures (3 new); bench-service tests pass (new mapping test).
- 2026-11-21 20:13 The bench service stopped itself (HOLD sent to B1 first) on a Q line of 254 characters: the pairing field (c9f449d) plus a long STALL note passed the display's 250. Fixed: the note is cut to the room left and the address is shortened to its last two bytes; a test checks every field at its longest.
- 2026-11-21 Owner: a button to reset the HOLD (D21). RESUME button (default A) acts as START from HOLD only, with the enable held and the stop released. CrowPanel CONTROLLER page has a fourth row. Host tests 1590 checks, 0 failures (test_resume_button_clears_a_hold); bench-service tests pass.
