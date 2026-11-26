---
title: "Feature 008: Phase 1 Xbox bench control"
summary: B1 takes the parent's Xbox controller as a second steering command source and commands forward, off and reverse through two relays driving a small bench motor, with LB as hold-to-enable for propulsion, the Jeep's rear motors disconnected; draft awaiting the owner's review.
category: Feature Specs
audience: Developers
tags: [xbox, parent-remote, propulsion, relays, steering, bench, phase-1]
order: 8
---

# Feature 008: Phase 1 Xbox bench control

**Status:** Draft, 2026-11-20; steering-only slice built 2026-11-21 (D18); the owner answered Q1 to Q7 the same day (D10 to D16), and decided the Jeep's motors
will be driven by the RoboClaw 2x30A (received 2026-11-20, earlier than expected), steering first (D17); **awaiting the owner's review**.
Nothing is built, flashed or switched. The owner
finishes the wiring first; firmware follows only after this spec is accepted and Step 0 is recorded.
**Progress:** [log](../progress/008-phase-1-xbox-bench-control.md).
**Requirements:** R7, R8, R13, R14, R15, R16, R19 (modified for Phase 1, see [Changes](#changes-to-existing-behavior)),
R20, R27.

**In one sentence:** with the Jeep's rear motors disconnected, the owner holds LB and pushes the left stick to run a
small bench motor forward or in reverse through two relays, and steers the Jeep's front wheels with the right stick,
the lower potentiometer closing the steering loop and the upper one shown for monitoring only.

**Scope:**

| # | Delivers | Priority |
| --- | --- | --- |
| S1 | The Xbox controller connected to B1 over Bluetooth LE: left stick, right stick and LB read, with a freshness check on the controller's input | P1 |
| S2 | An explicit steering command source on B1: **HAND TEST** (the upper potentiometer requests, as in TP-010) or **XBOX** (the right stick requests). The lower potentiometer is the actual position in both; in XBOX the upper potentiometer is monitor-only | P1 |
| S3 | Drive logic: left stick forward, off or reverse (on or off, with a neutral deadband); LB held enables propulsion; LB released, stale controller input or a B1 restart drops drive; re-arming needs the left stick centered and a fresh LB press; forward straight to reverse drops drive and waits the bench reversal delay | P1 |
| S4 | Two relay outputs (forward, reverse) to a small bench motor through two changeover relays, released whenever B1 is in reset, booting or unpowered | P1 |
| S5 | Host tests of the drive logic and the source selection, in the style of the steering loop core's tests | P1 |
| S6 | The CrowPanel shows the command source, the controller link, LB, the left stick, the drive state and the relay outputs | P2 |
| S7 | [TP-011](../test-procedures/TP-011-phase-1-xbox-bench-control.md): the relay board and bench motor characterized, then the bench check of every rule above | P1 |

**Not in scope:**

- The Jeep's rear motors: they stay disconnected for all of Phase 1. The relay H-bridge is for the small bench motor
  only (owner, D1).
- The Jeep's traction hardware. Relays, the RoboClaw 2x30A or something else: an open decision (Q9). The RoboClaw is
  deferred, not dropped.
- Standstill detection on the Jeep (a wheel speed sensor or anything else): an open design decision (Q8), needed
  before the Jeep's motors are connected.
- Proportional throttle, the accelerator pedal, the stock forward and reverse selector and the factory control
  harness: not used in Phase 1 (D2).
- Driving by the child, or anyone in the seat. Phase 1 is rider-free, as every test so far ([R7](../requirements.md#r7---rider-free-testing)).
- Controller buttons other than LB and B (the latching stop, D14).
- The phone dashboard (Feature 006) and the telemetry bridge.
- Changes to the TP-010 steering loop firmware (`1f913af`): it stays as reviewed; Phase 1 is a separate build.

## Acceptance scenarios

- **S1.1** Given the controller paired and on, when the owner moves either stick or presses LB, then B1 reports the
  new values within one control period of their arrival.
- **S1.2** Given the controller connected, when it is switched off, its battery is pulled, or it is carried out of
  range, then drive drops within the freshness timeout chosen from E2 (D11), counted from the last fresh report to
  the drive relay's contact opening.
- **S1.3** Given the controller still connected as far as Bluetooth shows, when its reports stop, then drive drops
  within the same timeout.
- **S2.1** Given B1 just reset, then the command source is HAND TEST, the steering loop is OFF with no servo pulses,
  and drive is dropped with both relays released.
- **S2.2** Given the source HAND TEST and the loop running, when the right stick moves, then nothing changes; the
  upper potentiometer alone sets the request.
- **S2.3** Given the source XBOX and the loop running, when the steering wheel is turned, then the request does not
  change and the CrowPanel shows the upper potentiometer's reading as monitor-only; when the right stick moves, the
  request follows it and the lower potentiometer reports the actual position.
- **S2.4** Given the loop running or drive enabled, when someone tries to change the source, then it is refused.
- **S2.5** Given the source XBOX with the loop running, when the controller's input goes stale, then the steering
  loop holds its pulse (never toward center) and drive drops; when the controller returns, steering stays held
  until an explicit START (D13).
- **S2.6** Given steering OFF and drive dropped, when the owner selects a source, then nothing moves: no servo pulses,
  both relays released (D10).
- **S3.1** Given drive dropped and the left stick centered, when the owner presses LB and then pushes the stick up,
  then the forward relay closes; down, the reverse relay; inside the deadband, both are released.
- **S3.2** Given drive running, when LB is released, then both relays release within one control period.
- **S3.3** Given drive dropped by LB release, stale input, a restart or a cleared B stop, when LB is pressed again
  with the stick off center, then nothing runs; only the stick centered (within ±15 %) and then a fresh LB press
  re-arm it (D12).
- **S3.4** Given drive running forward, when the stick goes straight to reverse, then both relays release, the
  CrowPanel shows REVERSAL DELAY, and the reverse relay closes only after the bench reversal delay (2 s) has passed
  with LB still held and the stick still in reverse.
- **S3.5** Given LB released, when the right stick moves in XBOX, then the steering still follows it (D6).
- **S3.6** Given a steering fault latched or a calibration open, when LB is pressed and the stick pushed, then drive
  stays dropped ([R15](../requirements.md#r15---no-propulsion-after-an-unresolved-sensor-fault),
  [R16](../requirements.md#r16---no-propulsion-during-calibration)).
- **S3.7** Given drive running and the steering loop running, when B is pressed, then drive drops and steering holds
  its pulse, and both stay latched: LB, the left stick and the right stick do nothing. When the stop is cleared on
  the CrowPanel, drive stays dropped until the stick is centered and LB pressed afresh, and steering stays held until
  START (D14).
- **S4.1** Given the relay board wired to B1, when B1 is reset, held in reset, booting, unpowered, or running before
  its firmware has set its outputs, then neither relay closes.
- **S4.2** Given drive dropped by any cause, then the bench motor's terminals are both on supply minus: it brakes, and
  its stopping time is recorded.
- **S5.1** Given the host tests, when they run in the gate, then every scenario of S2 and S3 has at least one check
  and they pass.
- **S6.1** Given the CrowPanel on its STEERING LOOP tab, then it shows the source, the controller link with the age of
  its last input, LB, the left stick, the drive state and the two relay outputs, each updating within 0.5 s.
- **S7.1** Given TP-011 reviewed for the built revision, when it is run, then every step passes or its failure is
  recorded.

## Changes to existing behavior

| Existing behavior | Change | Owner page |
| --- | --- | --- |
| Propulsion through the RoboClaw 2x30A (SD6, R21) | Deferred: Phase 1 drives only a bench motor through relays; the Jeep's traction hardware is open (Q9) | [Architecture](../system/01-architecture.md) |
| The child's pedal propels under supervision (SD12) | Not in Phase 1: no pedal, no rider | [Architecture](../system/01-architecture.md) |
| The parent's commands have authority only with LB held (R19) | Modified for Phase 1: steering follows the right stick with LB released (D6); propulsion still needs LB | [Requirements](../requirements.md#r19---parent-remote-with-deadman) |
| Feature 007 D12: the stock drive system stays | Superseded for Phase 1: the stock selector, pedal and factory harness are not used (D2) | [Feature 007](007-bench-steering-loop.md) |
| The steering loop's request is always the upper potentiometer (Feature 007) | Modified: the request comes from the selected source, HAND TEST or XBOX (D3) | [Feature 007](007-bench-steering-loop.md) |
| A parent stop withdraws the propulsion permit (R20) | Extended for Phase 1: B also holds the steering, latched until cleared on the CrowPanel (D14) | [Requirements](../requirements.md#r20---parent-stop) |
| Stationary means drive off for at least 2 s *proposed* | Unchanged, but Phase 1 calls its 2 s wait the **bench reversal delay**: a delay, not standstill detection | [Architecture: control authority](../system/01-architecture.md#control-authority) |

## Decisions taken at review

Decisions by the owner, 2026-11-20, before the first review of this draft.

| # | Decision | Where |
| --- | --- | --- |
| D1 | Propulsion in Phase 1 is a small bench motor through a relay H-bridge. The Jeep's rear motors stay disconnected; its traction hardware stays open; the RoboClaw is deferred | [Not in scope](#feature-008-phase-1-xbox-bench-control) |
| D2 | The stock battery powers Phase 1; the stock forward and reverse selector, the pedal and the factory control harness are not used | [Design](#design) |
| D3 | The steering command source is explicit. HAND TEST (TP-010): the upper potentiometer supplies the request and the front wheels are moved by hand to check the lower potentiometer. XBOX: the right stick supplies the request, the lower potentiometer reports the actual position, the upper is monitor-only | [Source selection](#source-selection) |
| D4 | The left stick commands forward, off or reverse; drive is on or off, with a neutral deadband around center | [Drive logic](#drive-logic) |
| D5 | LB is hold-to-enable for propulsion. Releasing it, losing fresh controller input or restarting B1 drops drive. Re-arming needs the left stick centered and a fresh LB press | [Drive logic](#drive-logic) |
| D6 | Steering is available with LB released | [Source selection](#source-selection) |
| D7 | A direct forward-to-reverse command drops drive first. On the bench, the opposite direction waits a **bench reversal delay** of 2 s, and the bench motor's observed stopping time is recorded. Standstill detection for the Jeep is an open design decision (Q8) | [Drive logic](#drive-logic) |
| D8 | The relay board (four channels, JQC3F-05VDC-C relays) drives the bench motor with two channels. Its JD-VCC jumper is present; its electrical configuration is unverified (E3) | [Relay outputs](#relay-outputs) |
| D9 | GPIO14 stays the planned servo signal pin. The servo is not connected to B1 until its documented signal requirements are identified or the proposed interface is reviewed ([TP-010 wiring](../test-procedures/TP-010-bench-steering-loop.md#wiring)) | [Design](#design) |
| D10 | Q1: the source is selected on the CrowPanel, and changes only with steering OFF and drive dropped. A reset selects HAND TEST with both outputs disabled (no servo pulses, both relays released). Selecting a source alone never starts motion | [Source selection](#source-selection) |
| D11 | Q2: 500 ms is a proposed bench ceiling, not the timeout. The time from the last fresh controller report to the drive relay dropping is measured, including reports stopping while Bluetooth still appears connected, and the timeout is chosen from those results before any powered drive test | [Controller link](#controller-link) |
| D12 | Q3: the left stick engages at 50 %, drops below 35 %, and counts as centered within ±15 %. After a stop or a link loss, re-arming needs the stick centered and a fresh LB press | [Drive logic](#drive-logic) |
| D13 | Q4: after a controller loss, steering resumes only on an explicit START | [Source selection](#source-selection) |
| D14 | Q5: B is a latching stop for both propulsion and powered steering: drive drops and the steering loop holds its pulse (never toward center). Releasing LB drops propulsion only, so steering stays available while stationary. Clearing the B stop leaves drive off until it is deliberately re-armed, and steering held until START | [Drive logic](#drive-logic) |
| D15 | Q6, Q7: the relay configuration, the bench motor's current and the fuse stay open pending measurement. The relay H-bridge is for the small bench motor only | [Relay outputs](#relay-outputs) |
| D16 | TP-011's order: Part A, the standalone electrical checks, can run now; the controller link's timing is collected with a diagnostic build and the bench motor disconnected (Part B), and those results settle Q2 before any powered drive test | [Step 0](#design-exit-criteria-step-0) |
| D17 | The Jeep's rear motors will be driven by the RoboClaw 2x30A (BasicMicro item IMC413, received 2026-11-20), not by the relay board (answers Q9). Steering is finished first (TP-010); propulsion with the RoboClaw follows. The relay board stays off the Jeep's motors; whether the relay bench-motor work of this spec continues, or this spec is revised for the RoboClaw, is for the owner to say | [Not in scope](#feature-008-phase-1-xbox-bench-control) |
| D18 | Owner, 2026-11-21: **a steering-only slice first, now**, to feel the steering from a controller (with the speed setting of Feature 007 D28 to D30); propulsion, relays and drive logic wait. Owner chose to skip the separate diagnostic build: link timing is logged as the slice runs. Controller: Xbox Series X\|S. Built into `steer-loop` (Feature 007's firmware): the controller over BLE with the MIT library `XboxSeriesXControllerESP32_asukiaaa` 1.1.3 (NimBLE-Arduino 2.5.2; interface read from its source: `Core::begin/onLoop/isConnected/getReceiveNotificationAt`, `xboxNotif.joyRHori` 0..65535, `btnB`), in its own task on core 0 because its connect blocks; the control loop reads a snapshot. Source WHEEL or XBOX (`O`), only with the loop OFF (D10); in XBOX the right stick is the request (5 % deadband, limited by the max travel) and the upper pot is shown only (D3); no report for 0.5 s while steering holds the pulse, never toward center, and only START resumes (D11 proposed value, D13); B latches HOLD whatever the source (D14). CrowPanel: SETTINGS has STEERING SOURCE with the controller's state; STEERING LOOP labels the request's source | [Source selection](#source-selection) |
| D19 | Owner, 2026-11-21: **a pairing area in SETTINGS, and the controller vibrates when it connects.** B1 stores the paired controller's address in NVS and connects only to it; with none stored (first boot after this build, or after PAIR NEW) it accepts only a controller in pairing mode (pair button held until the logo flashes fast) and stores that one. PAIR NEW (`G`, confirmed on the CrowPanel) forgets the address and bonds; B1 refuses it while the Xbox controller is steering. On every connection B1 sends a short double rumble (HID output report, library `writeHIDReport`). B1 reports `I,xbox_ctrl,PAIRING\|CONNECTED <address> <battery>%\|NOT_CONNECTED <address>`; the bench service passes it to the CrowPanel as Q field 27 | [Source selection](#source-selection) |
| D20 | Owner, 2026-11-21 (bench): START was refused "no fresh report" with the stick held at full left and the link up. **The controller sends a report only when something changes**, so report age cannot be the check. Changed: the controller is fresh while its BLE link is up (the controller task stamps each pass; no link, or a stuck task, for 0.5 s while steering latches HOLD, never toward center, as D11/D13); a lost radio link is noticed after the connection's supervision timeout, which B1 now reports (`I,xbox_link`). Owner wants **LB held to steer**, as an optional setting, and **configurable buttons**: SETTINGS gains a CONTROLLER page with STEER WITH (right or left stick), ENABLE (off, LB, RB, LT, RT; a trigger counts at half pressed) and STOP (B, A, X, Y). Default right stick, LB, B. Enable released: the request is where the wheels are, so the wheels stay put (no HOLD, no START needed when it is held again). Mapping `M,boot,id,code` (stick*100 + enable*10 + stop), only with the loop OFF, kept by the bench service and resent like the speed | [Source selection](#source-selection) |
| D21 | Owner, 2026-11-21: **a controller button to clear a HOLD** when it gets stuck. A mappable RESUME button (OFF, A, X, Y, Menu; default A; never the stop button) does what START does, from HOLD only: it continues from where the servo is, never toward center, and is refused where START is (a sensor fault, no link); also refused while the stop button is held or the enable button is released. One resume per press; B1 logs each (`I,event,controller resume -> ...`). Replaces D13's "only START resumes" for the controller. Mapping code becomes resume*1000 + stick*100 + enable*10 + stop (default 1010); the bench service keeps it as `buttons` | [Source selection](#source-selection) |

## Why

The owner wants to steer and drive the Jeep from the Xbox controller, the parent's remote in the system
specification, before any drive hardware is committed. Phase 1 proves the control rules (which source steers, when
propulsion is allowed, how it drops, how it re-arms, how it reverses) on a bench motor that cannot hurt anyone, so the
rules are settled before the Jeep's traction hardware is chosen.

Without it, the first time these rules met hardware would be with the Jeep's motors, and a wrong re-arm or a relay
closing during boot would move the vehicle.

## What the person sees

1. The owner switches the Jeep's 12 V branch on and plugs B1 and the CrowPanel in. The CrowPanel's STEERING LOOP tab
   shows SOURCE: HAND TEST, steering OFF, DRIVE: DROPPED (restart), both relays released.
2. The owner switches the controller on. The tab shows CONTROLLER: CONNECTED, the input age in milliseconds, LB
   released, left stick 0 %.
3. With steering OFF and drive dropped, the owner taps SOURCE: XBOX. The tab now labels the upper potentiometer
   MONITOR ONLY and shows the right stick as REQUESTED.
4. The owner centers the right stick and the front wheels and presses START. The right stick steers; the lower
   potentiometer shows where the wheels are. LB is not needed for steering.
5. The owner centers the left stick and presses LB: DRIVE: ARMED. Holding LB and pushing up: FORWARD, the forward
   relay clicks and the bench motor runs. Releasing LB: DRIVE: DROPPED (LB released), the motor brakes to a stop.
6. Pressing LB again with the stick still pushed up: nothing; the tab says CENTER THE LEFT STICK. Centered, then LB
   pressed afresh: ARMED again.
7. Holding LB and moving the stick straight from up to down: the motor stops, REVERSAL DELAY counts 2 s, then REVERSE.
8. Switching the controller off while driving: DRIVE: DROPPED (controller lost), steering HOLD - FAULT; both stay
   until the controller is back and the owner re-arms and presses START.
9. Pressing B at any time: DRIVE: DROPPED (STOP) and steering HOLD - STOP; nothing drives or steers. The owner clears
   the stop on the CrowPanel; drive stays dropped until the left stick is centered and LB pressed afresh, and steering
   stays held until START.

## Design

### Data

No new stored data. The source is not stored: after every reset it is HAND TEST. Calibrations are Feature 005's and
Feature 007's, unchanged.

### Backend

The firmware layers on B1, in a new build `experiments/phase1-xbox/` that reuses the steering loop core
(`experiments/steer-loop/lib/steerloop/`) unchanged:

#### Controller link

A Bluetooth LE HID host on B1 reads the Xbox Wireless Controller. The stack is a **contract to confirm** in E1
([Hardware interfaces: parent remote](../system/02-hardware-interfaces.md#parent-remote)); the candidate is
Bluepad32. Input is **fresh** while the last report is younger than the freshness timeout, which is set from E2's
measurements, at most the 500 ms bench ceiling unless they say otherwise (D11). A connection that Bluetooth still
shows as open does not make input fresh.

#### Source selection

- Two sources: HAND TEST (request = upper potentiometer) and XBOX (request = right stick X, after a center deadband,
  scaled to ±100 % of the lower potentiometer's calibrated range).
- The source is selected on the CrowPanel and changes only while the steering loop is OFF and drive is dropped
  (D10). After every reset it is HAND TEST with both outputs disabled: no servo pulses, both relays released.
  Selecting a source never starts motion: steering still needs START, drive still needs arming.
- In XBOX, steering does not need LB (D6). START from OFF needs the right stick and the lower potentiometer within
  15 % of center, as TP-010 needs both potentiometers centered.
- Stale controller input in XBOX: the steering loop goes to HOLD with its pulse kept, never toward center
  ([R13](../requirements.md#r13---no-automatic-centering-on-a-fault)); only an explicit START resumes it, with the
  right stick and the lower potentiometer within 15 % of center (D13).
- A released right stick springs to center and so requests center. That is the parent's command, given only while
  the input is fresh.

#### Drive logic

A pure C++ state machine in a new library `lib/drivelogic/`, tested on the host like the steering loop core. States:
DROPPED (with a reason), ARMED, FORWARD, REVERSE, REVERSAL DELAY.

| From | Condition | To |
| --- | --- | --- |
| Any | LB released, input stale, a steering fault latched or a calibration open | DROPPED, both relays released |
| Any | B pressed | DROPPED (STOP), latched; the steering loop goes to HOLD with its pulse kept. Nothing drives or steers until the stop is cleared on the CrowPanel |
| DROPPED (STOP) | Stop cleared on the CrowPanel | DROPPED; re-arming as below; steering stays held until START |
| After reset | | DROPPED (restart) |
| DROPPED | Left stick centered (within ±15 %), then a fresh LB press with input fresh | ARMED |
| ARMED | Stick at +50 % or more | FORWARD (forward relay only) |
| ARMED | Stick at −50 % or more | REVERSE (reverse relay only) |
| FORWARD or REVERSE | Stick back below 35 % | ARMED, both released |
| FORWARD | Stick at −50 % or more without settling in neutral | REVERSAL DELAY, both released |
| REVERSAL DELAY | 2 s elapsed with LB held and the stick still in reverse | REVERSE |
| REVERSAL DELAY | Stick back in neutral | ARMED |

The same applies from REVERSE to forward. ARMED after any stop in neutral: going from neutral to the opposite
direction also waits the bench reversal delay if the last direction ran within the last 2 s. The 2 s is a delay,
not a measurement: E4 records the bench motor's actual stopping time.

#### Relay outputs

- Forward on GPIO10, reverse on GPIO11 (*proposed*: free in the
  [pin assignment](../system/02-hardware-interfaces.md#pin-assignment) and not boot-strapping pins; checked on B1's
  silkscreen).
- The firmware never closes both. The wiring makes both closed harmless anyway: both motor terminals on plus.
- The idle level and the input configuration (active low or high, JD-VCC jumper in or out, VCC from 3.3 V or 5 V)
  stay open until E3 has measured them (D15). The firmware writes the released level before it makes the pin an output.
- Wiring and its brake behavior: [TP-010, wire by wire](../test-procedures/TP-010-bench-steering-loop.md#wire-by-wire),
  rows RL1 to RL4. Both relays released puts both motor terminals on supply minus, so drive dropping **brakes** the
  bench motor; it never coasts with this wiring.

### Interface

The CrowPanel's STEERING LOOP tab gains (S6, P2): SOURCE (HAND TEST or XBOX, a selector usable only while OFF and
dropped), CONTROLLER (connected or lost, input age), LB, LEFT STICK, DRIVE (state and the reason of the last drop),
FWD and REV relay indicators, and MONITOR ONLY on the upper potentiometer in XBOX. The CrowPanel stays a display and
requester: it does not command drive.

### Permissions

No users or roles. Authority on B1: steering from the selected source; propulsion only with LB held, fresh input, no
fault and no calibration open.

### Migration and rollback

Rollback is reflashing B1 with `steer-loop` `1f913af` (TP-010) or the read-only bench firmware `7d4ec6f`. The relay
board and bench motor are unplugged.

## Open questions

| # | Question | Recommended answer | Who decides |
| --- | --- | --- | --- |
| Q1 | How is the steering command source selected? | Answered: D10 | Owner |
| Q2 | What is the controller freshness timeout? | Answered: D11 (the timeout itself is set from E2) | Owner, after E2 |
| Q3 | What are the stick thresholds? | Answered: D12 | Owner |
| Q4 | After the controller is lost and found again, does steering resume by itself? | Answered: D13 | Owner |
| Q5 | Is there a stop button? | Answered: D14 | Owner |
| Q6 | How is the relay board configured? | Open pending E3's measurements; no configuration assumed (D15) | Owner, after E3 |
| Q7 | Which bench motor, on what supply? | Open pending E4's measurements: the motor's current and the fuse (D15) | Owner |
| Q8 | How will the Jeep detect standstill before reversing? | Open. A Hall wheel-speed sensor is a candidate; its design must tell a stopped wheel from a disconnected sensor (for example a sensor whose output range shows a broken wire, or a plausibility check that drive running with no pulses is a fault). Decided before the Jeep's motors are connected | Owner |
| Q9 | What drives the Jeep's rear motors? | Answered: D17, the RoboClaw 2x30A. Its packet serial protocol and serial timeout are contracts to confirm from its manual before any code | Owner |

## Design exit criteria (Step 0)

| # | Experiment | Passes when | Result |
| --- | --- | --- | --- |
| E1 | TP-011 Part B, diagnostic build `xbox-diag`, bench motor disconnected: pair the controller with B1; read both sticks and LB for 30 min, including periods with LB held and the sticks still | The stack is confirmed for the ESP32-S3 and this controller from its documentation; every change reported; no disconnection; whether reports arrive while nothing moves is recorded | Pending |
| E2 | TP-011 Part B: the time from the last fresh report to the drive relay's contact opening (sensed on a spare GPIO), five times each for the controller switched off, its battery pulled, out of range, and reports stopping while Bluetooth still appears connected | The worst case of each recorded; the owner sets the freshness timeout from them (D11) before Part D | Pending |
| E3 | TP-011 Part A, the relay board alone with a 5 V supply and a jumper: input polarity, the JD-VCC configuration, closing and fully releasing from 3.3 V, the state with inputs floating, coil current. Then Part B: the state through B1's reset, boot and power-off | The relay never closes with its input floating, with B1 in reset, booting or unpowered; a configuration that closes reliably and releases fully from B1's levels is found | Pending |
| E4 | TP-011 Part A, the bench motor alone: its voltage, running and stall current, and its stopping time with the relay wiring (braking) and unplugged (coasting) | The relay path's rating is above the stall current; the stopping time is recorded; the bench reversal delay is at least twice the braking stop time, or it is raised | Pending |

No implementation begins until every criterion has a recorded result.

## Verification plan

| Scenario | How it is proven | Where | Result |
| --- | --- | --- | --- |
| S1.1 | E1; TP-011 step 11 | TP-011 | Pending |
| S1.2 | E2; TP-011 steps 12 and 26 | TP-011 | Pending |
| S1.3 | E2; TP-011 step 12 (d) | TP-011 | Pending |
| S2.1 | Host test; TP-011 steps 14 and 28 | `experiments/phase1-xbox/test/host/`; TP-011 | Pending |
| S2.2 | Host test; TP-011 step 15 | Same | Pending |
| S2.3 | Host test; TP-011 step 17 | Same | Pending |
| S2.4 | Host test; TP-011 step 16 | Same | Pending |
| S2.5 | Host test; TP-011 steps 26 and 27 | Same | Pending |
| S2.6 | Host test; TP-011 step 16 | Same | Pending |
| S3.1 | Host test of every transition; TP-011 steps 19 and 20 | Same | Pending |
| S3.2 | Host test; TP-011 step 21 | Same | Pending |
| S3.3 | Host test of every drop reason followed by re-arm; TP-011 steps 22, 25 and 27 | Same | Pending |
| S3.4 | Host test of the reversal delay, both directions and through neutral; TP-011 step 23 | Same | Pending |
| S3.5 | Host test; TP-011 step 17 (LB not held) | Same | Pending |
| S3.6 | Host test; TP-011 step 24 | Same | Pending |
| S3.7 | Host test of the latched stop and its clearing; TP-011 step 25 | Same | Pending |
| S4.1 | E3; TP-011 steps 10, 14, 28, 29 and 30 | TP-011 | Pending |
| S4.2 | E4; TP-011 steps 7, 8 and 21 | TP-011 | Pending |
| S5.1 | `python3 -m unittest discover -s test`, in the gate | `test/` | Pending |
| S6.1 | TP-011, with the CrowPanel, throughout Parts C to E | TP-011 | Pending |
| S7.1 | TP-011 run record | TP-011 | Pending |

**Not tested:** the Jeep's rear motors (disconnected), any rider, the Jeep's standstill detection (Q8) and its
traction hardware (Q9), radio interference beyond the bench, and battery endurance.

## Implementation sequence

| Step | Delivers | Depends on |
| --- | --- | --- |
| 0 | TP-011 Part A: E3's first half and E4 (no firmware). Then the diagnostic build `xbox-diag`, reviewed, and TP-011 Part B: E1, E2 and E3's second half, bench motor disconnected; the owner sets the freshness timeout | The owner's wiring; this spec accepted |
| 1 | `lib/drivelogic/` and the source selection, with host tests | 0 |
| 2 | B1 firmware `experiments/phase1-xbox/`, built | 1 |
| 3 | The bench service and CrowPanel showing S6 | 2 |
| 4 | TP-011 reviewed for the built revision, then run | 3 |

## Implementation record

Not started.
