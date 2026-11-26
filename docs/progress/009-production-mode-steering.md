---
title: "Feature 009 progress: Production mode, steering slice"
summary: Where Feature 009 stands, what has been verified, and what is waiting on a decision.
category: Progress
audience: Developers
tags: [progress, feature-009]
order: 9
---

# Feature 009 progress: Production mode, steering slice

**Status:** spec drafted; **deferred** by the owner until the motor controller is wired into the system, except the
View toggle (D7), built 2026-11-22.
**Updated:** 2026-11-22, by Claude. **Branch:** `feature/002-system-specification`. **Spec:** [Feature 009](../features/009-production-mode-steering.md).
**Time so far:** spec drafting, 2026-11-21.

## Steps

| # | Step | State | Started | Finished | Time | Evidence |
| --- | --- | --- | --- | --- | --- | --- |
| 0 | Design exit criteria E1 to E3 | In progress | 2026-11-21 | | | E3 done (D6); E1 and E2 pending |
| 1 | Steering core: production mode, authority, pickup, View, link and stop rules, host tests | Not started | | | | |
| 2 | B1 firmware: `D` command, View, rumble, L line | Not started | | | | |
| 3 | Bench service and CrowPanel | Not started | | | | |
| 4 | Pedal reading and commissioning view (D5) | Done | 2026-11-21 | 2026-11-21 | | B1 `F` line, bench service `N` line and pedal CSV, CrowPanel PEDAL tab; E3 recorded; on the bench the reading is 563 to 565 mV released and 2655 to 2661 mV pressed |
| 5 | TP-012 written, reviewed, run | Not started | | | | |

## Waiting on a decision

- Q1 to Q8 of the spec, the owner, once the motor controller is wired; each has a recommended answer.

## Verification

| Suite or check | Result | When |
| --- | --- | --- |

## Log

- 2026-11-21 Owner: start production mode; the onboard user drives, and the Xbox "minus" button toggles to Xbox drive. Owner answered four framing questions: View button (D1), toggle plus LB to move (D2), steering first then motors in Feature 010 (D3), supervised rider driving (D4). Spec drafted with Q1 to Q8.
- 2026-11-21 Owner: hold off on this feature until the motor controller is wired into the system. Status: the RoboClaw is not installed; the variable (Hall) accelerator pedal is installed, with three wires.
- 2026-11-21 Owner: wire the pedal to the board first and check its inputs, maybe on a tab (D5). Built: B1 reads GPIO4 and reports `F`; bench service logs `-pedal.csv` and sends `N`; CrowPanel PEDAL tab. Bench-service tests pass (pedal parse, N line, pedal reaches the CrowPanel and nothing is sent to B1 for it). Waiting on E3: the owner's multimeter readings, then the divider.
- 2026-11-21 Owner wired the pedal: 5 V and GND from B1, green through a 10 kΩ / 22 kΩ divider to GPIO4, soldered and heat-shrunk. Multimeter at the junction: 0.582 V released, 2.53 V pressed. B1 log `bridge-215429-pedal.csv`: 563 to 565 mV released and 2655 to 2661 mV pressed, 1 to 2 mV of noise, n=50 per window. E3 is done and step 4 is done (D6). While the wiring was being done (22:17 and 23:12) the ADC read full scale (4095) for a few seconds, so the pin was above about 3.1 V for a moment, probably from a probe or the bare junction. B1 still reads correctly. A 5 V fault would give 3.44 V; it is kept for the bench, assumed until the owner decides (D6).
- 2026-11-22 Owner: make the left View button a toggle between Xbox drive and steering wheel / pedal control (D7). Built in `steer-loop`: `Pad::view` (`btnSelect`), `Loop::toggleSource` with pickup back to the wheel (3 %), rumble patterns, L field `pickup`; bench service and Q field 35; CrowPanel shows "Steering wheel: turn LEFT/RIGHT to pick up". Host tests: 4 new (toggle, hold until LB, pickup without a jump and not in HOLD, refusals); mutation checks (instant pickup, pickup in HOLD) fail them. Not flashed.
- 2026-11-22 Owner: call it the control source (it will carry the throttle too) and make it change on the fly: the toddler drives, the parent hits View and takes full control (D8). Rescanned first: shared tree at `09cf3ae` is the newest (D35 to D37 from the other session), no propulsion code yet. Built: `Loop::setSource` on the fly with View's rules, CrowPanel CONTROL SOURCE (KID: WHEEL + PEDAL / PARENT: XBOX) enabled except while jogging. Host tests: takeover mid-swing (0 µs of pulse movement after View while the steering wheel swings lock to lock), CrowPanel on-the-fly refusals. Not flashed.
- 2026-11-22 01:22 With the other session's go and B1 OFF: its bench service (PID 2923317, clean 09cf3ae worktree) stopped; B1 flashed `steer-loop` `ca806fd` (MAC 58:e6:c5:74:2d:ac) and the CrowPanel `bench-display` `ca806fd`, every region `Hash of data verified`; bench service `ca806fd` PID 2933240 from the shared tree (`bridge-012226`), U#12/L#15, speed 2000 and travel 100 % resent, ends at 380/380, loop OFF, source WHEEL, controller CONNECTED 100 %, pickup `-`. View not yet pressed on hardware (E1 pending).
- 2026-11-22 02:15 Owner on the Jeep (CrowPanel now mounted in the dash): View works. 13 presses 02:15:16 to 02:15:28, all OK, toggling KID/XBOX while running; each hand-back picked up at once. 02:15:41 the controller dropped out while on XBOX: HOLD CONTROLLER at 1481 µs, wheels held (as designed). Reconnected 02:17:57; View in HOLD went to the kid with pickup pending (L); dropped again 02:21:55 (cause not known: switched off, asleep or range). E1 recorded for View.
