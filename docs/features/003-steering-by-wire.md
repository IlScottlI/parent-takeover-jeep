---
title: "Feature 003: Steering by wire"
summary: The first functional milestone; the steering wheel steers the front wheels through the vehicle controller and the servo, calibrated from the maintenance console, with validation, safe start, tracking supervision and fault reactions; draft.
category: Feature Specs
audience: Developers
tags: [steering, calibration, faults, authority, firmware]
order: 3
---

# Feature 003: Steering by wire

**Status:** Draft, 2026-11-17. Written with [Feature 002](002-system-specification.md); reviewed after it. No product
code starts before this spec is accepted and Step 0 is recorded. Step 0's hardware experiments use throwaway
experiment firmware and run only under reviewed TP-001, TP-002 and TP-004.
**Note, 2026-11-19:** the owner directed that the lower (feedback) potentiometer closes the steering loop
([Feature 007](007-bench-steering-loop.md), D2). That replaces Feature 002 Q4's recommendation; this spec's "not in
scope: an outer position loop" is to be revised at its review.
**Progress:** [log](../progress/003-steering-by-wire.md).
**Requirements:** R8, R9, R10, R11, R12, R13, R14, R15, R16, R17, R18, R23, R25, R26, R27, R30, R31, R32.

**In one sentence:** with the vehicle on a stand and its motors disconnected, turning the steering wheel turns the
front wheels through the vehicle controller and the steering servo, calibrated from the maintenance console, and every
steering fault holds the steering instead of driving it to center.

**Scope:**

| # | Delivers | Priority |
| --- | --- | --- |
| S1 | The firmware project: a framework-free core with host tests in `bash tools/ci.sh` and CI, and an ESP32-S3 build | P1 |
| S2 | Acquisition and validation of the steering input sensor, the steering feedback sensor and the sensor rail | P1 |
| S3 | Calibration from the maintenance console: left, center and right for the input sensor, and for the servo with the feedback sensor by restricted service jog, validated before an atomic commit; the console uses the request set of the [cluster link](../system/01-architecture.md#cluster-link) | P1 |
| S4 | The steering command: the map from input to servo, limits, deadband and rate limit | P1 |
| S5 | Safe start | P1 |
| S6 | Tracking supervision | P1 |
| S7 | The fault manager: latching, the steering reactions, acknowledgement from the console, the propulsion permit as an output | P1 |
| S8 | The drive authority arbiter with the Rider and Maintenance sources and a simulated Parent source, with link supervision | P1 |
| S9 | Telemetry and the event log on the maintenance console | P2 |
| S10 | Battery and servo supply voltage monitoring | P2 |
| S11 | Test procedures TP-001, TP-002 and TP-004 to TP-007, each reviewed before its step runs (TP-003 is the owner's separate live sensor visualization experiment) | P1 |

**Not in scope:**

- Propulsion of any kind. The motor controller and pedal are not connected, and the drive motors are unplugged for
  every test of this feature. The propulsion permit is computed and reported, never wired (Feature 006).
- The parent remote over Bluetooth LE. The arbiter is built and tested against a simulated parent source (Feature 005).
- Arming and supervised driving (SD12). With no parent remote the vehicle is never armed, so the propulsion permit is
  always withdrawn in this feature (Feature 005).
- A real accelerator pedal and a measured vehicle speed. The pedal is absent by configuration and stationary is
  defined without motion sensing (see [Stubs in this feature](#stubs-in-this-feature)); Feature 006 replaces both.
- The telemetry bridge, the instrument cluster and calibration from the display (Features 007 and 008). The console
  calibration uses the same core session the display will use.
- An outer position loop on the feedback sensor (Feature 002 Q4).
- Speed-dependent steering, steering feel or force feedback.
- Ground tests and any rider.
- Over-the-air updates and Wi-Fi.

## Acceptance scenarios

- **S1.1** Given a clean clone, when `bash tools/ci.sh` runs, then the host tests of the core run and pass and the
  ESP32-S3 firmware compiles, without any board attached.
- **S1.2** Given the core sources, when they are searched for framework includes, then none includes Arduino, ESP-IDF
  or FreeRTOS headers.
- **S2.1** Given each wiring fault of the [potentiometer circuit](../system/02-hardware-interfaces.md#potentiometers)
  applied to either sensor, when it persists for the debounce count, then a sensor fault for that sensor latches.
- **S2.2** Given a sensor at rest with the noise measured in E3, when samples are processed for 10 minutes, then no
  fault is raised.
- **S2.3** Given a reading that jumps further between two control periods than the mechanism can move, when it is
  processed, then an implausible-step fault latches.
- **S2.4** Given the sensor rail outside its threshold, when it persists for the debounce count, then a rail fault
  latches; given the rail within its threshold but sagging, then the wiper readings, divided by the rail, do not
  change.
- **S3.1** Given an open calibration session, when the operator captures left, center and right for the input sensor
  while holding the wheel still, then each point is accepted only after it has been stable for the capture window.
- **S3.2** Given an open `linkage` session with the service interlock in SERVICE, when the operator jogs the servo to
  the left limit, wheels straight and the right limit and captures each, then each capture stores the servo pulse and
  the feedback reading together.
- **S3.3** Given captured points in the wrong order, too small a span, a center outside its margin, a point outside
  the electrical band, inconsistent directions, or a pulse outside the servo's range, when the operator asks for the
  review, then each failed rule is named, a provisional calibration is refused, and the previous calibration stays
  active.
- **S3.4** Given a provisional calibration that passed the automatic direction check and an operator's Yes, when the
  operator commits, then the new calibration is written to the slot not in use, read back, verified and only then
  made active; without the passed check and the Yes, the commit is refused.
- **S3.5** Given a commit interrupted by power loss at any point, when the vehicle controller boots, then the previous
  calibration is the one loaded.
- **S3.6** Given the propulsion permit granted, the vehicle not stationary or the deadman held, when a calibration
  session is requested, then it is refused with the reason; while a session is open, the permit stays withdrawn.
- **S3.7** Given a committed calibration that maps the held command to a different pulse, when it becomes active, then
  the command is re-seeded from the measured position and the servo does not move.
- **S3.8** Given a `servo_setup` session, when `service.horn_removed` is received, then it is logged and nothing moves
  and nothing is switched on; a jog before it is refused; the first accepted jog after it, under every R31
  condition, switches the servo on at the installation pulse.
- **S3.9** Given the service interlock in DRIVE, its contacts disagreeing, the deadman held, the vehicle not
  stationary or no session open, when a jog is requested, then it is refused with the reason and nothing moves; given
  a jog request repeated with the same request id, then the servo moves only once; given a jog while another movement
  is outstanding, then it is refused, not queued.
- **S3.10** Given an open session, when a request arrives with another session's id, an id not above the last
  accepted one (other than an exact repeat), from the requester that does not own the session (other than
  `cal.abort`), or from a stale requester, then it is refused and logged; when the owner's heartbeat goes stale, the
  session ends as [Ending a session](../system/01-architecture.md#ending-a-session) says, and returning
  communication resumes nothing.
- **S3.11** Given a provisional calibration, when direction verification runs and the feedback moves away from the
  provisional side the steering wheel is turned toward, or the operator answers No, or the link goes stale, then
  nothing new is activated, a calibration verification fault latches and the propulsion permit stays withdrawn.
- **S3.12** Given a `linkage` session with no valid calibration, when jogs would leave the provisional travel window
  or the servo's range, or bring the feedback reading within 3 % of its electrical end, then they are refused; when a
  large jog moves the feedback reading by less than the minimum or in the opposite direction from previous jogs, then
  an uncalibrated tracking fault latches and the servo is switched off.
- **S3.13** Given a session with a valid calibration, when jogs would go past the active calibration's limits plus
  its margin, then they are refused.
- **S4.1** Given a valid calibration, when the input sensor moves from left to right, then the servo command moves
  monotonically from the left limit to the right limit, less the margin, and the center maps to the calibrated center
  within the deadband.
- **S4.2** Given a step of the input from left to right, when it is processed, then the command reaches the right
  limit no faster than the rate limit.
- **S5.1** Given a valid calibration, when the vehicle controller powers up with the wheels anywhere in their range,
  then no pulse is sent until the feedback sensor is valid, the first pulse corresponds to the measured position, and
  the servo does not move at power-up.
- **S5.2** Given no valid calibration, when the vehicle controller boots, then no pulse is sent, the servo supply stays
  off, a calibration fault latches and only a calibration session is accepted.
- **S5.3** Given a valid start with the steering wheel turned away from where the wheels point, when the vehicle
  controller reaches Standby, then the drive authority is None, the wheels do not move, and they follow only after
  the steering wheel is turned to within the pickup tolerance.
- **S6.1** Given a command the servo cannot follow (blocked linkage, servo supply off), when the error exceeds the
  tolerance for longer than the time limit, then a tracking fault latches and the command is set to the measured
  position and held.
- **S6.2** Given the servo supply lost and then restored, with a supply fault and a tracking fault latched, when the
  supply returns, then the command is the measured position (the tracking reaction takes precedence) and the servo
  does not jump.
- **S7.1** Given any fault in the [fault reaction table](../system/03-safety.md#fault-reactions) that applies to
  steering, when it latches, then the steering command equals the last valid command or the measured position, as the
  table says, and is not the center unless that was already the held value.
- **S7.2** Given a latched fault, when its condition is still present or has been gone for less than 1 s, then an
  acknowledgement is refused; once the rules are met, the acknowledgement clears it and is logged.
- **S7.3** Given any latched fault, when the propulsion permit is evaluated, then it is withdrawn.
- **S8.1** Given the simulated parent source with the deadman held and fresh data, when the arbiter runs, then Parent
  has authority over Rider and the steering slews to the parent's command at the rate limit; releasing the deadman
  sets authority to None with the steering held until the child engages by pickup.
- **S8.2** Given the simulated parent source with the deadman held, when its data becomes older than its timeout,
  then authority goes to None, a link fault latches and the steering holds.
- **S8.3** Given a request from the console to grant authority or the propulsion permit, when it is processed, then
  it is refused; no requester can change authority except by opening or closing a calibration session under its rules.
- **S8.4** Given authority None with the steering held, when the child's input comes within the pickup tolerance,
  then Rider gains authority and the steering follows with no jump; given a steering input sensor fault, then Rider
  never engages.
- **S8.5** Given an open calibration session, when the simulated parent presses the deadman, then the session is
  aborted, the previous calibration is kept and Parent gains authority.
- **S9.1** Given the console connected, when telemetry is enabled, then it shows both sensor readings, the command,
  the measured position, the vehicle state, the drive authority, latched faults and both supply voltages at least
  10 times per second.
- **S9.2** Given faults, clears, authority changes, commits and resets have happened, including a reset, when the event
  log is read from the console, then each appears with its time and reason.
- **S10.1** Given the servo supply voltage outside its threshold, when it persists for the debounce count, then a
  supply fault latches with the steering held; given the battery voltage outside its threshold, then a battery fault
  latches with the steering unchanged; in both cases the propulsion permit is withdrawn.
- **S10.2** Given the steering wiring on the vehicle, when it is inspected, then the servo supply and logic supply
  branches each have a fuse sized for their wiring.
- **S11.1** Given any step that flashes a board or commands the servo, when it is about to run, then its test
  procedure exists with status Reviewed and a firmware revision that matches the build.

## Changes to existing behavior

None. This is the first firmware.

## Decisions taken at review

| # | Decision | Where |
| --- | --- | --- |
| D1 | The owner authorized Step 0 bench work on E2 and E3 before this spec is accepted, to start on steering input on 2026-11-17: non-actuating bench firmware in `experiments/bench/` and the bench monitor in `tools/bench/`, each hardware step only under a reviewed TP-001 or TP-002, with the ESP32 and a potentiometer only. Product code still waits for acceptance. Owner, 2026-11-17 | [Design exit criteria](#design-exit-criteria-step-0) |
| D2 | B1, a Lonely Binary ESP32-S3 N16R8, is the vehicle controller (SD19). Owner, 2026-11-17 | [Hardware inventory](../system/07-hardware-inventory.md) |

## Why

Steering is the part of the vehicle a child depends on most and the part that can be proven completely without any
propulsion. Building it first, on a stand, gives the arbiter, the fault manager and the calibration the rest of the
system will rely on, and it does so where a mistake moves a wheel in the air, not a vehicle.

## What the person sees

On the bench and then on the vehicle, with the drive motors unplugged and the drive wheels off the ground:

1. The owner switches on the main switch. The maintenance console prints the boot reason, `STATE Boot`, then either
   `STATE Standby` with the loaded calibration or `FAULT CAL_INVALID`.
2. The owner types `cal start`. The console checks the interlocks and answers `CAL open` or refuses with a reason.
3. The console prompts `Turn the steering wheel fully LEFT and hold, then type cap`. On `cap` it waits until the reading
   is stable and prints the captured value, then does the same for CENTER and RIGHT.
4. The owner turns the service key to SERVICE; the console shows `SERVICE` (with the drive motors still unplugged,
   as the procedure requires). The console prompts `Jog the wheels to the LEFT limit`. The owner presses `,` and `.` for small steps and `<` and
   `>` for larger ones, watching the wheels, stops just short of the mechanical stop and types `cap`. Then CENTER,
   with the wheels straight, then RIGHT.
5. The owner types `cal review`. The console prints each validation rule with pass or fail. When all pass, the
   owner types `cal provisional`, then `cal verify`, turns the steering wheel left and right and watches the wheels;
   the console prints the automatic check's result and asks `Did the wheels turn the same way? (yes/no)`. After
   `yes`, the owner types `cal commit`; the console prints `CAL committed` and the new generation. Any failure names
   its reason and keeps the old calibration.
6. The console prints `AUTH None, turn the steering wheel to match the wheels`. The owner turns the steering wheel
   until it matches; the console prints `AUTH Rider` and from then on the front wheels follow, with the telemetry
   showing the input, the command and the measured position agreeing.
7. The owner unplugs the input sensor. The console prints `FAULT INPUT_SENSOR_INVALID`, the wheels stay where they
   were, and `ack` is refused until the sensor is plugged back in and has been valid for 1 s.

## Design

### Firmware layout

| Path | Holds |
| --- | --- |
| `firmware/platformio.ini` | Environments `vehicle` (ESP32-S3 N16R8) and `native` (host tests) |
| `firmware/lib/core/` | The framework-free core, one module per responsibility below |
| `firmware/src/` | Adapters and the application loop |
| `firmware/test/` | Unity host tests, one folder per core module |

Core modules, named once and used everywhere: `SignalValidator`, `CalibrationSession`, `CalibrationStore`,
`SteeringMap`, `CommandShaper`, `TrackingSupervisor`, `FaultManager`, `AuthorityArbiter`, `LinkSupervisor`,
`EventLog`, `SupplyMonitor`. Each takes the current time as an argument.

### Data

The calibration record holds: format version, generation number, for each sensor the left, center and right readings
and the direction, the servo pulse at left, center and right, and a CRC-32. `CalibrationStore` keeps two slots and
loads the valid slot with the higher generation. On the vehicle the slots are non-volatile storage entries; in host
tests they are an in-memory store that can be told to fail at any write.

### Values

Starting values, *proposed* until confirmed by Step 0 and the fixture tests:

| Value | Starting value | Confirmed by |
| --- | --- | --- |
| Control period | 10 ms | E2 |
| Sensor debounce | 3 consecutive periods | E3 |
| Capture window | 50 samples (0.5 s) within 1 % of full scale peak to peak | E3 |
| Minimum span | 40 % of the electrical band for the input sensor, 30 % for the feedback sensor | E6 |
| Center margin | Center at least 25 % of the span from either end | E6 |
| Limit margin | 3 % of the span inside each calibrated limit | Step 5 |
| Deadband | ±2 % of the span around center | Step 5 |
| Rate limit | Full left to full right in no less than 1.0 s | E4 |
| Tracking tolerance | 10 % of the span, for longer than 500 ms | E4, step 5 |
| Parent source timeout (simulated) | 200 ms | Feature 005 |
| Sensor fault detection time | 30 ms target, including the open-wiper case | E3 |
| Pickup tolerance | 3 % of the span | Step 5 |
| Stationary hold time | Propulsion permit withdrawn and command zero for 2 s | Feature 006 |
| Jog steps | 5 µs small, 25 µs large, one step per request, at the rate limit | Step 4 |

### Stubs in this feature

Three inputs the system specification relies on do not exist yet in full. Each is replaced in Feature 006 and is visible as a
stub in telemetry:

- **Pedal.** No pedal is configured, so the "pedal reads released" condition of fault clearing and arming is met by
  configuration. A host test proves that with a pedal configured the condition is evaluated for real.
- **Service interlock.** The two contacts are read from a bench key switch. The contactor that cuts propulsion
  arrives in Feature 006; until then the drive motors are unplugged, which every test procedure of this feature
  requires.
- **Stationary.** Without motion sensing, stationary means only that the propulsion permit has been withdrawn and the
  propulsion command zero for the hold time. In this feature the drive motors are unplugged as well.

### Calibration validation

Before commit, `CalibrationSession` checks, and reports each by name:

1. Every point was captured stable.
2. Left, center and right are in a strictly monotonic order for each sensor and for the servo pulses.
3. Each sensor's span is at least its minimum span.
4. Center is inside its margin.
5. Every reading is inside the sensor's electrical band and every pulse is inside the servo's confirmed range.
6. The servo pulse and the feedback reading move in a consistent direction across the three points; the input
   sensor's direction is recorded so that its left maps to the linkage's left.

Software cannot know that the wheels point left when the operator says left, so a calibration that passes review
becomes **provisional** and is committed only after direction verification: an automatic check that the feedback
moves toward the side the steering wheel is turned to, and the operator's visual Yes (S3.4, S3.11).

### First calibration

The stages are owned by [Calibration procedures](../system/01-architecture.md#calibration-procedures):

1. **Servo setup**, horn removed. A `servo_setup` session records the horn-removed confirmation (which moves and
   enables nothing), then, under every R31 condition, jogs the unloaded servo to establish its response, direction
   and installation pulse. The session ends with the servo switched off.
2. **Linkage reconnection**, main switch off, by hand under the procedure: horn fitted at the installation position
   with the wheels straight, linkage connected. Nobody touches the linkage with the servo powered.
3. **Linkage calibration**, review, provisional calibration, direction verification and final commit, in a `linkage`
   session, with the movement bounds and the uncalibrated movement check of
   [Service movement](../system/01-architecture.md#service-movement) (S3.12).

A corrupt calibration on the vehicle repeats stage 3 if the servo setup record is intact; if it is not, stages 1 and 2
too. Every later calibration starts from the measured position mapped through the previous calibration, inside its
limits plus the margin (S3.13).

### Commissioning view

Until the instrument cluster carries it, the commissioning view of this feature
([R32](../requirements.md#r32---visual-commissioning-feedback)) is the bench monitor in `tools/bench/`, extended in
step 3 to show both sensors raw and calibrated, the command against the measured position, the tracking error, the
servo command and the vehicle state, authority and faults.

### Interface

The maintenance console commands: `help`, `status`, `tele on|off`, `log`, `cal start servo` or `cal start linkage`,
`horn off`, `cap`, `,` `.` `<` `>` while jogging, `cal review`, `cal provisional`, `cal verify`, `yes` or `no`,
`cal commit`, `cal abort`, `ack`. Every command answers with one line beginning `OK` or `REFUSED <reason>`. The
console is a requester under the [cluster link](../system/01-architecture.md#cluster-link) rules: the console tool
numbers its requests and sends a heartbeat every 200 ms while a session is open, so a closed or frozen terminal ends
the session.

### Permissions

The maintenance console is a requester. It can open and close a calibration session and acknowledge faults under the
rules; it cannot grant authority or the propulsion permit.

### Migration and rollback

No earlier firmware exists. Rollback is reflashing the previous revision under its reviewed test procedure; the
calibration record carries a format version so an older firmware refuses a newer record rather than misreading it.

## Open questions

| # | Question | Recommended answer | Who decides |
| --- | --- | --- | --- |
| Q1 | How many degrees does the steering wheel turn lock to lock, and what is the input potentiometer's electrical angle? | Hard stops at about ±135° on the steering wheel, inside a potentiometer of at least 300°; E6 measures both | Owner |
| Q2 | Which installation pulse does servo setup use? | 1500 µs, or the center pulse E1 confirms; the horn is fitted at it with the power removed, as in [First calibration](#first-calibration) | Owner |
| Q3 | Are the starting values above acceptable as starting points? | Yes; each is confirmed or replaced by the experiment named beside it, and the change is recorded as a decision | Owner |
| Q4 | Should the event log survive a reset? | Yes: a RAM ring of 256 entries, with faults, clears, commits and boot reasons also kept in a bounded non-volatile ring of 64, since the most important entries describe resets | Owner |
| Q5 | What bench equipment is available? | A current-limited bench supply for the servo and a logic analyzer for E4; if there is no logic analyzer, an oscilloscope or a second ESP32 capturing pulse timing | Owner |
| Q6 | What ballast mass should E5 use? | The expected rider's mass, as ballast; the owner supplies the number and it is not recorded with a name | Owner |

## Design exit criteria (Step 0)

| # | Experiment | Passes when | Result |
| --- | --- | --- | --- |
| E1 | Confirm the servo contract from the servo's label and the manufacturer's datasheet; no power applied | Supply voltage range, stall current, pulse range, travel and frame rate recorded with their source; servo supply chosen (Feature 002 Q5) | Partly, 2026-11-19: 10 to 12.6 V and 270° travel from the purchase listing and its label photo (Feature 007); stall current, pulse range and frame rate still to confirm; servo supply not yet chosen |
| E2 | Identify the exact ESP32-S3 N16R8 board and its schematic; build an empty firmware with PSRAM enabled; flash the bare board under TP-001 | Board identified; proposed pins confirmed free or the table revised; build and boot succeed with PSRAM reported | Partly done 2026-11-17: board identified (ESP32-S3 rev v0.2, 16 MB flash, 8 MB PSRAM); bench firmware built and booted with PSRAM under TP-001, which passed. Still open: checking the proposed pins against the Lonely Binary board's schematic |
| E3 | Potentiometer circuit on a test board with the proposed resistors, under TP-002; no servo | Noise at rest under 0.5 % of span peak to peak after filtering; both ends inside the usable ADC range; each wiring fault in the table reads out of band; an open wiper is detected within 30 ms with the command moving at most 2 % of span before it latches | Pending |
| E4 | Servo on a fixture with the horn free, under TP-004: pulse pin through power-up, reset, brownout and watchdog; servo behavior when pulses stop; servo speed; servo supply voltage during a brief stall against a fixture stop | No pulse appears before firmware sends one; the servo supply enable stays off through reset and boot; behavior on pulse loss recorded and the fault reactions still hold; lock-to-lock time measured; supply stays above the servo's minimum | Pending |
| E5 | Static steering effort with ballast, on a hard floor and on grass, measured with a spring scale at the servo horn radius; no electronics | Required torque at most half the servo's confirmed torque at the chosen supply voltage | Pending |
| E6 | Mechanical ranges: steering wheel rotation against the input potentiometer's angle; feedback potentiometer travel between the steering limits; coupling type | Steering wheel hard stops at least 10° inside the potentiometer's ends; feedback potentiometer uses at least half its angle without reaching an end; both couplings positive | Pending |

No implementation begins until every criterion has a recorded result. A failed criterion changes the design here
before the build.

## Verification plan

| Scenario | How it is proven | Where | Result |
| --- | --- | --- | --- |
| S1.1 | `bash tools/ci.sh` locally and in CI | CI run | Pending |
| S1.2 | A gate check that fails on a framework include under `firmware/lib/core/` | `tools/ci.sh` | Pending |
| S2.1 | Host tests per wiring fault and sensor; bench under TP-005 by disconnecting each wire | `firmware/test/test_signal_validator/`, TP-005 | Pending |
| S2.2 | Host test with recorded E3 noise; bench soak under TP-005 | Same | Pending |
| S2.3 | Host test | `firmware/test/test_signal_validator/` | Pending |
| S2.4 | Host test; bench with an adjustable sensor rail under TP-005 | `firmware/test/test_signal_validator/`, TP-005 | Pending |
| S3.1 | Host test with moving and still captures; bench under TP-005 | `firmware/test/test_calibration_session/`, TP-005 | Pending |
| S3.2 | Fixture under TP-006; wheels-up under TP-007 | TP-006, TP-007 | Pending |
| S3.3 | Host test per validation rule | `firmware/test/test_calibration_session/` | Pending |
| S3.4 | Host test of slot alternation, read-back, and refusal without a passed verification | `firmware/test/test_calibration_store/` | Pending |
| S3.5 | Host test failing the store at every write; bench power cut during commit under TP-006 | Same, TP-006 | Pending |
| S3.6 | Host test of the interlock | `firmware/test/test_authority_arbiter/` | Pending |
| S3.7 | Host test; fixture under TP-006, watching the servo at commit | `firmware/test/test_calibration_session/`, TP-006 | Pending |
| S3.8 | Host test; fixture under TP-006 | `firmware/test/test_calibration_session/`, TP-006 | Pending |
| S3.9 | Host test of every refusal and of request id replay; fixture with the bench key switch under TP-006 | `firmware/test/test_authority_arbiter/`, TP-006 | Pending |
| S3.10 | Host tests per rule: wrong session, stale or lower id, non-owner, stale requester, abort from either, no resumption after recovery | `firmware/test/test_request_gate/` | Pending |
| S3.11 | Host tests of each verification failure; fixture under TP-006 with a reversed provisional set | `firmware/test/test_calibration_session/`, TP-006 | Pending |
| S3.12 | Host tests of the bounds and the uncalibrated movement check; fixture under TP-006 with the linkage stand-in disconnected | `firmware/test/test_calibration_session/`, TP-006 | Pending |
| S3.13 | Host test | `firmware/test/test_calibration_session/` | Pending |
| S4.1 | Host test; wheels-up under TP-007 | `firmware/test/test_steering_map/`, TP-007 | Pending |
| S4.2 | Host test | `firmware/test/test_command_shaper/` | Pending |
| S5.1 | Host test; fixture under TP-006 with the logic analyzer from power-up | `firmware/test/test_safe_start/`, TP-006 | Pending |
| S5.2 | Host test; bench with the calibration erased under TP-006 | Same | Pending |
| S5.3 | Host test; wheels-up under TP-007, powering up with the steering wheel turned | `firmware/test/test_safe_start/`, TP-007 | Pending |
| S6.1 | Host test; fixture with the horn blocked briefly under TP-006; wheels-up with the servo supply switched off under TP-007 | `firmware/test/test_tracking_supervisor/`, TP-006, TP-007 | Pending |
| S6.2 | Host test; fixture with the bench supply switched off and on under TP-006 | `firmware/test/test_tracking_supervisor/`, TP-006 | Pending |
| S7.1 | Host test over every steering fault, asserting the held value is never a jump to center | `firmware/test/test_fault_manager/` | Pending |
| S7.2 | Host test; wheels-up under TP-007 | Same, TP-007 | Pending |
| S7.3 | Host test of the permit truth table | `firmware/test/test_fault_manager/` | Pending |
| S8.1 | Host test with the simulated parent source | `firmware/test/test_authority_arbiter/` | Pending |
| S8.2 | Host test with the simulated source going stale | `firmware/test/test_link_supervisor/` | Pending |
| S8.3 | Host test of every console request | `firmware/test/test_authority_arbiter/` | Pending |
| S8.4 | Host test; wheels-up under TP-007 | `firmware/test/test_authority_arbiter/`, TP-007 | Pending |
| S8.5 | Host test with the simulated parent source | `firmware/test/test_authority_arbiter/` | Pending |
| S9.1 | Bench under TP-005 | TP-005 | Pending |
| S9.2 | Host test of the ring buffers; bench across a reset under TP-006 | `firmware/test/test_event_log/`, TP-006 | Pending |
| S10.1 | Host test; bench with an adjustable supply under TP-006 | `firmware/test/test_supply_monitor/`, TP-006 | Pending |
| S10.2 | Inspection, recorded as a step of TP-007 | TP-007 | Pending |
| S11.1 | Inspection of each TP's status and revision before its run, recorded in the progress log | `docs/test-procedures/`, progress log | Pending |

**Not tested:** behavior with a rider, on the ground, or with propulsion; the real parent remote; the display. Those
belong to later features.

## Implementation sequence

| Step | Delivers | Depends on |
| --- | --- | --- |
| 0 | E1 to E6 run and recorded; TP-001, TP-002 and TP-004 reviewed before E2 to E4 | Spec accepted |
| 1 | The firmware project: core library skeleton, Unity host tests in `tools/ci.sh` and CI, the ESP32-S3 build; no hardware | 0 |
| 2 | Every core module with its host tests, covering the automated test matrix rows for this feature; no hardware | 1 |
| 3 | Non-actuating firmware on the bench under TP-005: sensors, validation, console, telemetry, event log; servo pulse pin held low and the servo disconnected | 2 |
| 4 | Servo on the fixture under TP-006: safe start, following, rate limit, hold, tracking fault, calibration by jogging, power loss during commit | 3 |
| 5 | On the vehicle, wheels up, motors unplugged, under TP-007: servo installation, first calibration, steering acceptance, fault injection by unplugging each sensor and switching off the servo supply | 4 |

## Implementation record

Empty until the build.
