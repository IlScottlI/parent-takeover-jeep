---
title: Safety
summary: The prototype's safety status, the testing rules, the hazard list, what the vehicle does on every fault, the interlocks, and how a fault is cleared.
category: System
audience: Developers
tags: [system, safety, hazards, faults, interlocks, testing]
order: 13
---

# Safety

## Prototype status

This vehicle is an **experimental prototype**. It is not designed, built or tested to any safety standard, and it is
not safety-certified ([R6](../requirements.md#r6---experimental-prototype-status)). The measures on this page reduce
risk during development; they do not make the vehicle safe for a rider.

No document in this repository authorizes a child or any other person to ride the vehicle. Rider use needs its own
specification, its own reviewed test procedures and an explicit go decision from the owner, none of which is part of
the initial release ([Plan](05-plan.md#after-the-initial-release)).

## Testing rules

These rules apply to every test in the initial release
([R7](../requirements.md#r7---rider-free-testing), [R8](../requirements.md#r8---reviewed-procedures-before-hardware)).

1. **No rider, ever.** The seat is empty or carries inert ballast.
2. **Fixture first.** A new actuator behavior is first tested on a bench fixture, not on the vehicle: the servo on a
   test stand with nothing attached to its horn, or with the feedback potentiometer only.
3. **Wheels up next.** On the vehicle, the drive wheels are off the ground on a stand that cannot tip or walk, and the
   front wheels can turn freely through full lock.
4. **Ground last.** Ground tests come only after the parent remote and propulsion have passed wheels-up, in a
   closed, flat, empty area, at the lowest speed limit, with ballast in the seat.
5. **Reviewed procedure.** No firmware is flashed to the vehicle controller or any other board of the system, and no
   actuator is commanded, until the feature's spec is accepted and the test procedure for that step has been reviewed
   by the owner ([Verification](04-verification.md#test-procedure-gate)).
6. **A hand on the main switch.** During every powered test on the vehicle, one person is within reach of the main
   switch and does nothing else. In Feature 003 propulsion is physically disconnected.
7. **Hands out of the linkage.** Nobody's hands are in the steering linkage or near the servo horn while the servo
   supply is on.

## Hazards

| # | Hazard | Main causes | Mitigations | Requirements |
| --- | --- | --- | --- | --- |
| H1 | Unintended propulsion | Pedal fault, stuck input, firmware error, motor controller misconfigured | Pedal band check, pedal released at arming, propulsion permit, serial timeout in the motor controller, latched faults | R15, R21, R22 |
| H2 | Propulsion does not stop when asked | Lost link, vehicle controller hang, wrong E-stop wiring | Parent stop, deadman, serial timeout, watchdog, main switch | R19, R20, R21 |
| H3 | Unintended steering motion | Servo pulse during boot or reset, first command far from the actual position, calibration error | Pull-down on the pulse pin, no pulses before calibration and feedback are valid, first command equals the measured position, rate limit | R13, R14, R18 |
| H4 | Steering stops responding while moving | Sensor fault, servo stall, servo supply loss | Fault detection stops propulsion; steering holds rather than centering | R11, R12, R13, R15 |
| H5 | Steering in the wrong direction | Calibration error, sensor wired reversed | Calibration validates direction consistency; a provisional calibration must pass automatic and visual direction verification before it is committed | R17, R31 |
| H6 | Pinching or crushing at the linkage | 15 N·m servo moving unexpectedly | Guarding, hands-out rule, servo supply off until valid, rate limit | R7, R14 |
| H7 | Wiring overheating or fire | Short circuit, servo stall current, motor current | Fuse per branch, wire gauge sized for each fuse | R26 |
| H8 | Parent cannot stop the vehicle | Radio loss, controller battery flat | Link loss stops propulsion; supervised driving needs a live link | R19, R23 |
| H9 | Sudden steering jump when authority changes | Different command from the new source | A change to Parent slews at the rate limit; the child engages only by pickup | R10, R18 |
| H10 | Display shows old information as current | Bridge link loss | Stale marking; the display has no authority | R23, R24 |
| H11 | Servo overheats in a long stall | Steering against an obstacle | Tracking fault holds at the measured position, so the servo stops pushing | R12, R13 |
| H12 | Steering moves because of a display request | A repeated, delayed, reordered or forged request; a link lost during a movement; a confirmation mistaken for permission | Closed request list, session binding, increasing request ids, no queue in the bridge, one outstanding bounded movement, wired request path, heartbeat abort, no resumption after recovery, service interlock, no confirmation authorizes movement | R30, R31 |
| H13 | Someone is at the linkage during a service movement | Service work on the vehicle | Service interlock, rider-free procedure, hands-out rule, linkage connected only with power removed, small bounded steps | R7, R31 |
| H14 | A display shows a calibration state that is not true | Link lost after a commit was sent | "Communication lost — vehicle state unknown" until the vehicle controller confirms the state and calibration generation | R24, R30 |

## Fault reactions

A fault is **latched** when detected: it stays active until its condition is gone and it is acknowledged
([Clearing a fault](#clearing-a-fault)). While any fault is latched, the propulsion permit is withdrawn and propulsion is
commanded to zero.

**No fault reaction drives the steering to center**
([R13](../requirements.md#r13---no-automatic-centering-on-a-fault)). "Hold" means the steering servo keeps receiving
the last valid steering command. While a valid calibration is active, the servo supply is never switched off as a
fault reaction. When no valid calibration is active (at boot with a missing or corrupt calibration, and during servo
setup or a first linkage calibration), no hold command can be computed, so the reaction is to stop the pulses and
switch the servo supply off. That is the only case, and it is not centering.

When several faults are latched at once, "set the command to the measured position" takes precedence over "hold the
last valid command". Whenever the servo may not be where its command says (the servo supply recovered, a tracking
fault cleared, a calibration was committed, a session ended, the vehicle controller restarted), the command is
**re-seeded** from the measured position under the active calibration before anything moves it. With no active
calibration there is nothing to re-seed, and the servo stays off.

| Fault | Detected by | Steering reaction | Propulsion |
| --- | --- | --- | --- |
| Steering input sensor invalid | Band, step, sensor rail | Hold the last valid command. The parent may steer, not propel, with the deadman held (*proposed*, Feature 002 Q3); releasing the deadman returns to None and hold | Withdrawn |
| Steering feedback sensor invalid | Band, step, sensor rail | Hold the last valid command | Withdrawn |
| Tracking fault: the measured position does not follow the command | Feedback against command, beyond tolerance for longer than a time limit | Set the command to the measured position at detection, then hold it | Withdrawn |
| Servo supply out of range | Servo supply voltage | Hold the last valid command; if a tracking fault follows, it takes precedence; on recovery, re-seed from the measured position | Withdrawn |
| Sensor 3.3 V rail out of range | Rail voltage | Hold the last valid command | Withdrawn |
| Calibration missing or corrupt at boot | Stored checksum and validation | No servo pulses, servo supply off; only the [calibration procedures](01-architecture.md#calibration-procedures) are possible, starting with servo setup with the horn removed if no servo setup record exists | Withdrawn |
| Calibration verification failed | Automatic direction check, operator's No, timeout or lost link during direction verification | As [Ending a session](01-architecture.md#ending-a-session) says: re-seed under the previous calibration and hold, or servo off if there is none. Nothing new is activated | Withdrawn until resolved and acknowledged |
| Uncalibrated tracking fault | Feedback against the expected movement during servo setup or a first linkage calibration | Pulses stop and the servo supply is switched off (no calibration exists to hold with) | Withdrawn |
| Parent remote link lost while the parent had authority | Report age, connection event | Hold the last valid command | Withdrawn |
| Parent remote link lost during supervised child driving | Same | Unchanged: the child keeps steering while the vehicle stops (*proposed*, SD12) | Withdrawn |
| Parent stop pressed | Button | Unchanged: follows the source with authority | Withdrawn |
| Accelerator pedal invalid | Band | Unchanged | Withdrawn |
| Motor controller not responding | Missing or bad acknowledgements | Unchanged | Withdrawn; the motor controller's own serial timeout also stops the motors |
| Battery under-voltage | Battery voltage | Unchanged | Withdrawn |
| Telemetry bridge link lost | Heartbeat age | Unchanged outside a session. A session the cluster owns is aborted and ends as [Ending a session](01-architecture.md#ending-a-session) says | Unchanged outside a session; logged |
| Service interlock contacts disagree | Both contacts open or both closed for longer than the transit debounce (100 ms *proposed*, the time the key takes between positions) | Hold the last valid command; no service movement; an open session is aborted | Withdrawn |
| Vehicle controller reset or watchdog | Boot reason | Servo pulses stop during the reset; after boot, the [safe start](#safe-start) rules apply | Withdrawn at boot |

## Interlocks

| Interlock | Rule |
| --- | --- |
| Calibration | A calibration session can open only while the propulsion permit is withdrawn, the vehicle is [stationary](01-architecture.md#control-authority) and the deadman is not held; propulsion stays withdrawn until the session is closed ([R16](../requirements.md#r16---no-propulsion-during-calibration)) |
| Pedal at arming | The vehicle cannot be armed while the pedal reads anything but released |
| Unresolved sensor fault | Propulsion cannot be permitted while a sensor fault is latched ([R15](../requirements.md#r15---no-propulsion-after-an-unresolved-sensor-fault)) |
| Service movement | A jog step, switching the servo on inside a session, and direction verification are accepted only inside a calibration or service session, with the service interlock in SERVICE (from Feature 006 also with the propulsion contactor confirmed open), the vehicle stationary, the deadman not held and the owning requester's link fresh, inside the bounds of [Service movement](01-architecture.md#service-movement) ([R31](../requirements.md#r31---restricted-service-movement)) |
| No bypass | No request, confirmation (the horn-removed confirmation included), calibration state or recovery of communication authorizes a movement by itself or bypasses an interlock. Recovery never resumes an interrupted operation |
| Display | Nothing received from the telemetry bridge can grant authority or the propulsion permit, or cause an actuator to move except as an accepted R31 service movement ([R9](../requirements.md#r9---the-vehicle-controller-holds-all-authority)) |

## Safe start

At power-up or after any reset the vehicle controller
([R14](../requirements.md#r14---safe-start)):

1. Keeps the servo pulse pin low and the servo supply off.
2. Loads the calibration and checks it. A missing or corrupt calibration latches a fault and stops here.
3. Reads the steering feedback sensor until it is valid and stable.
4. Switches the servo supply on and sends, as the first command, the pulse that corresponds to the **measured**
   position, so the servo does not move.
5. Waits with drive authority None, holding the measured position. The child engages by pickup and the parent by
   the deadman; nothing moves the wheels toward the steering wheel on its own.
6. Stays in Standby with the propulsion permit withdrawn until it is armed.

## Clearing a fault

A latched fault clears only when all of these hold (*proposed*, Feature 002 Q8):

1. Its condition has been absent for at least 1 s.
2. The vehicle is [stationary](01-architecture.md#control-authority).
3. The accelerator pedal reads released.
4. Someone acknowledges it: the parent with a button combination on the parent remote, or the maintenance console or
   instrument cluster as a request the vehicle controller checks against rules 1 to 3.

Every fault, every clear and the acknowledging source are recorded in the event log
([R25](../requirements.md#r25---event-log)).
