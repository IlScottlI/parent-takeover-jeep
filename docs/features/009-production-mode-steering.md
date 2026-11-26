---
title: "Feature 009: Production mode, steering slice"
summary: A production mode on B1 in which the rider's steering wheel steers by default and the parent's Xbox View button toggles drive authority to the controller (LB held to move), built and tested rider-free with propulsion at zero; draft, deferred until the motor controller is wired.
category: Feature Specs
audience: Developers
tags: [production-mode, drive-authority, xbox, steering, pickup, parent-remote]
order: 9
---

# Feature 009: Production mode, steering slice

**Status:** Draft, 2026-11-21; the owner answered the four framing questions the same day (D1 to D4). **Deferred**
(owner, 2026-11-21) until the motor controller is wired into the system; Q1 to Q8 wait until then. Nothing is built or
flashed for this feature. **Update 2026-11-22 (D7):** the View toggle is pulled forward into the bench firmware
as a source toggle, without a separate production mode.
**Progress:** [log](../progress/009-production-mode-steering.md).
**Requirements:** R7, R8, R10, R13, R14, R19 (modified, see [Changes](#changes-to-existing-behavior)), R20, R22 (pedal
reading only), R23, R27, R32.

**In one sentence:** with the vehicle on its stand and nobody in the seat, the owner puts B1 in **production mode**,
the steering wheel steers the front wheels as the rider would, and a press of the Xbox controller's **View** button
hands the steering to the controller (moving only while LB is held) and a second press hands it back to the steering
wheel, which takes over only once it matches where the wheels are.

This is the first of two production-mode features. **Feature 010** adds propulsion: the RoboClaw 2x30A, the
accelerator pedal driving the rear motors, the parent's trigger, arming and the propulsion permit (D3). Until then,
propulsion is commanded to zero and the rear motors stay disconnected. Update 2026-11-21: the owner put the motor
controller first, so [Feature 010](010-bench-propulsion-roboclaw.md) became bench propulsion from the Xbox left stick;
the pedal driving the motors, rider authority and the permit move to this feature or a later one when it resumes.

**Scope:**

| # | Delivers | Priority |
| --- | --- | --- |
| S1 | **Production mode** on B1, entered and left from the CrowPanel with the loop OFF. Entering it starts the servo where it already is, with drive authority **None** | P1 |
| S2 | **Drive authority** arbiter in the steering core: exactly one of **Rider**, **Parent** or **None**. Rider is the steering wheel (upper potentiometer); Parent is the Xbox controller's mapped stick | P1 |
| S3 | **View toggle**: a View press with a healthy link moves authority to Parent; a second press returns it to None. Parent authority is latched, not held | P1 |
| S4 | **LB to move** in Parent: the stick steers only while LB is held (Feature 008 D20); LB released holds the steering where it is and keeps Parent authority | P1 |
| S5 | **Pickup**: from None, the rider engages only when the steering wheel is within the pickup tolerance of where the wheels are; until then turning it moves nothing. Nothing slews the wheels toward the steering wheel | P1 |
| S6 | Link supervision in production mode: link lost under Parent holds the steering (latched); link lost under Rider leaves the rider steering and shows the loss | P1 |
| S7 | Parent stop (B) and resume (A) in production mode, as decided in Q1 and Q2 | P1 |
| S8 | Host tests of the arbiter, every transition, pickup and link loss, in the style of `test/host/test_steerloop.cpp` | P1 |
| S9 | The CrowPanel shows the mode, the drive authority, what the rider must do to pick up, the link, LB and a latched stop; the controller rumbles on each authority change | P2 |
| S10 | The accelerator pedal read and shown (raw and percent) on the CrowPanel, never used to move anything, after E3 confirms its output range | P2 |
| S11 | TP-012 (written in step 5): the wheels-up bench check of every rule above, rider-free | P1 |

**Not in scope:**

- **Propulsion of any kind**: the RoboClaw, the rear motors (they stay disconnected), the pedal moving the car, the
  parent's trigger, arming and the propulsion permit. All in Feature 010 (D3).
- **Any rider.** No one sits in the seat for any test of this feature, and nothing here authorizes a ride
  ([Safety](../system/03-safety.md#prototype-status), [R7](../requirements.md#r7---rider-free-testing)). A ride needs
  its own spec, reviewed procedures and an explicit go decision from the owner.
- Running without the bench PC: calibration and settings still come from the bench service, and losing it still
  holds the steering (Feature 007's link check). Calibration stored in B1, and the telemetry bridge, come later.
- Production mode surviving a B1 restart: B1 always boots OFF in bench mode (Q8).
- The service interlock, speed limits, battery monitoring and the event log of the system specification.
- Buttons beyond View, LB, B and A, and remapping View (it is fixed, D1).
- Changes to bench mode: the STEERING LOOP tab's START, HOLD, SERVO OFF, the source selection and jogging stay as
  they are for bench work.

## Acceptance scenarios

- **S1.1** Given B1 OFF in bench mode with a calibration, when the owner selects PRODUCTION on the CrowPanel, then
  the servo starts at the pulse for where the wheels are (no movement), the mode reads PRODUCTION and the authority
  NONE.
- **S1.2** Given production mode, when the owner selects BENCH or SERVO OFF, then pulses stop and the mode reads
  BENCH, loop OFF; the servo holds where it is (Feature 007 D21).
- **S1.3** Given the loop not OFF, when PRODUCTION is selected, then B1 refuses it with a reason.
- **S2.1** Given production mode, then the drive authority is exactly one of RIDER, PARENT or NONE at every report.
- **S3.1** Given authority NONE or RIDER and the controller connected, when View is pressed, then authority becomes
  PARENT within one control period, and the steering holds where it is until LB is held.
- **S3.2** Given authority PARENT, when View is pressed, then authority becomes NONE and the steering holds; the
  rider must pick up.
- **S3.3** Given the controller not connected, when nothing is pressed, then authority cannot become PARENT.
- **S4.1** Given PARENT with LB held, when the stick moves, then the wheels follow at the steering speed setting.
- **S4.2** Given PARENT, when LB is released mid-turn, then the wheels stop where they are and authority stays PARENT.
- **S5.1** Given NONE with the steering wheel more than the pickup tolerance from the wheels, when the steering wheel
  is turned away from them, then nothing moves and the CrowPanel says which way to turn it.
- **S5.2** Given NONE, when the steering wheel comes within the pickup tolerance, then authority becomes RIDER and the
  wheels follow from where they are, with no jump.
- **S5.3** Given NONE or RIDER with the steering wheel sensor invalid, then the rider cannot engage (or loses
  authority, holding); the parent can still take over with View.
- **S6.1** Given PARENT, when the controller's link is lost, then the steering holds where it is, latched (reason
  CONTROLLER), within the link timeout plus the connection's supervision timeout (3 s measured on 2026-11-21).
- **S6.2** Given RIDER, when the controller's link is lost, then the rider keeps steering and the CrowPanel shows
  the link lost.
- **S7.1** Given production mode, when B is pressed, then the stop latches as decided in Q1, and clears as decided in
  Q2.
- **S8.1** Given the gate, then the host tests of S2 to S7 pass.
- **S9.1** Given any authority change, then the CrowPanel shows the new authority within 0.5 s and the controller
  rumbles the pattern decided in Q4.
- **S10.1** Given the pedal connected through its divider, when it is pressed from released to full, then the
  CrowPanel shows the raw reading and 0 to 100 %, and nothing moves.
- **S11.1** Given TP-012 reviewed for the built revision, then its run record shows every scenario above.

## Changes to existing behavior

| Existing behavior | Change | Owner page |
| --- | --- | --- |
| Parent authority only while the deadman (LB) is held; release hands back to None (R19, architecture transitions) | Modified (D2): View toggles Parent authority on and off; LB held is what lets the parent's stick move the wheels; LB released holds without handing back | [Architecture: transitions](../system/01-architecture.md#transitions), [R19](../requirements.md#r19---parent-remote-with-deadman) |
| A change to Parent slews to the parent's command at the rate limit | Modified: Parent starts by holding where the wheels are; the stick moves them only with LB held, at the steering speed | [Architecture: transitions](../system/01-architecture.md#transitions) |
| The steering source is chosen on the CrowPanel (Feature 008 D10) | Unchanged in bench mode; in production mode the drive authority replaces it | [Feature 008](008-phase-1-xbox-bench-control.md) |
| B latches HOLD of the steering (Feature 008 D14) | Unchanged in bench mode; production mode follows Q1 | [Feature 008](008-phase-1-xbox-bench-control.md) |

The architecture and R19 are updated in this feature's pull request once the decisions are final.

## Decisions taken at review

| # | Decision | Where |
| --- | --- | --- |
| D1 | Owner, 2026-11-21: the "minus" button is the controller's **View** button (two overlapping squares, left of the Xbox button); it toggles Xbox drive. It is not remappable | [S3](#acceptance-scenarios) |
| D2 | Owner, 2026-11-21: **toggle plus LB to move.** View latches Parent authority; in Parent, LB must be held for the stick to move the wheels; LB released holds the steering and keeps Parent authority (no handback); link loss in Parent holds | [Changes](#changes-to-existing-behavior) |
| D3 | Owner, 2026-11-21: **steering first, then motors.** This feature is steering, authority and the View toggle, with the pedal read and shown and propulsion at zero; Feature 010 adds the RoboClaw and pedal propulsion once its protocol, serial timeout and E-stop are confirmed from its manual. All wheels-up and rider-free | [Scope](#feature-009-production-mode-steering-slice) |
| D4 | Owner, 2026-11-21: **supervised rider driving** (SD12): in Feature 010 the rider's pedal propels only while the parent's controller is connected and the vehicle was armed from it; losing the link stops propulsion while the rider keeps steering. In this feature it shapes S6.2 | [S6](#acceptance-scenarios) |
| D5 | Owner, 2026-11-21: **the pedal first**, while the rest of this feature waits for the motor controller: wire the pedal (installed, three wires) to B1 and check its readings on a CrowPanel tab. S10 is pulled forward with E3: B1 reads GPIO4 (ADC1) at 1 kHz and reports it as an `F` line every 50 ms (report only, nothing acts on it); the bench service logs it (`-pedal.csv`) and sends the CrowPanel an `N` line; a **PEDAL** tab shows the pin voltage, raw counts, a 0 to 3.3 V bar, a floating-input and ADC-limit warning, and the lowest and highest seen since RESET with the position between them. The signal is connected only through the divider chosen from E3 | [S10](#acceptance-scenarios) |
| D6 | Owner, 2026-11-21: the pedal divider is **10 kΩ series and 22 kΩ to ground**, soldered and heat-shrunk. It keeps full press at 2.53 V. It does not hold a 5 V fault to 3.1 V (3.44 V); this is kept for the bench (assumed until the owner says otherwise) because the 10 kΩ limits the current. Swapping the 22 kΩ for 15 kΩ would cap a 5 V fault at 3.0 V and full press at about 2.2 V, if ever wanted | [E3](#design-exit-criteria-step-0) |
| D7 | Owner, 2026-11-22: **the View button toggles now** between Xbox drive and steering wheel (and pedal, once propulsion exists) control. Built into `steer-loop` as a toggle of the existing steering source (Feature 008), with no separate production mode or None authority: each View press flips WHEEL ↔ XBOX at any time except jogging (MANUAL), and to WHEEL is refused while the steering wheel's sensor is invalid. Into XBOX the wheels stay where they are until the enable button (LB) is held (D2, Feature 008 D20). Back to WHEEL with the servo driven is a **pickup** (S5): the wheels stay put until the steering wheel is within **3 %** of them (Q3's recommendation; E2 not yet run), only while running (not in HOLD), and nothing slews them toward it; the CrowPanel says which way to turn it (L line field 24, Q field 35). With the loop OFF the toggle only selects, as the CrowPanel's selector does. Rumble (Q4): one long into XBOX, two short back to WHEEL, three short at pickup. B, A, link loss and the CrowPanel's source selector are unchanged. The source is still not stored: a reset is WHEEL. View is the library's `btnSelect` (E1 confirms on hardware: B1 logs `I,event,View -> ...` on each press) | [S3](#acceptance-scenarios), [S5](#acceptance-scenarios) |
| D8 | Owner, 2026-11-22: it is a **control source**, not a steering source: it will carry the throttle too (the kid's pedal or the parent's controller, Feature 010), and it must **change on the fly**, because the point is a supervised kid's vehicle: the toddler drives, and when he goes wild the parent presses View and has full control, with the kid's steering wheel and pedal doing nothing. Built: the CrowPanel's SETTINGS page reads **CONTROL SOURCE** with **KID: WHEEL + PEDAL** and **PARENT: XBOX**, usable at any time except jogging (was: loop OFF only, Feature 008 S2.4 and D10, superseded here); the CrowPanel and View share one rule in B1 (`Loop::setSource`): to Xbox refused with the servo driven and no controller link; to the kid refused with the steering wheel's sensor invalid, and with the servo driven it is the D7 pickup. In simulation the servo pulse stops changing in the period View is pressed (0 µs afterwards) while the kid keeps swinging lock to lock. The protocol keeps `O,WHEEL|XBOX`. When propulsion lands, the pedal must obey the same source: in XBOX it commands nothing | [S3](#acceptance-scenarios) |

## Why

The bench work proved the steering loop, the Xbox controller and its mapping. The vehicle's purpose is a child
driving with a parent able to take over at any moment, so the next step is the authority model itself: who steers,
how the parent takes over and hands back, and what happens when the link fails. Doing it with steering only, wheels
up and the motors disconnected, proves the takeover and handback rules before anything can move the vehicle.

Without this, the bench firmware has only an operator-chosen source and START/HOLD from the CrowPanel, which is not
how anyone would drive the vehicle.

## What the person sees

1. The owner has the Jeep on its stand, front wheels free, rear motors disconnected, nobody in the seat, the fuse in.
2. On the CrowPanel's STEERING LOOP tab, with the loop OFF, the owner selects **PRODUCTION**. The servo starts where
   it is; the tab shows **PRODUCTION · AUTHORITY: NONE** and "Turn the steering wheel to the RIGHT to take over" (or
   LEFT, or "Steering wheel matches: taking over").
3. The owner turns the steering wheel toward where the wheels point. When it matches within the pickup tolerance,
   the authority reads **RIDER** and the front wheels follow the steering wheel.
4. The parent presses **View** on the controller. The controller rumbles (Q4); the authority reads **PARENT**; the
   wheels hold. Turning the steering wheel now moves nothing.
5. The parent holds **LB** and moves the stick: the wheels follow. Releasing LB stops them where they are.
6. The parent presses **View** again. The authority reads **NONE** and the CrowPanel says which way to turn the
   steering wheel; the rider picks up as in step 3.
7. With PARENT, the parent switches the controller off: the steering holds, the CrowPanel shows **HOLD · CONTROLLER**;
   after reconnecting, the parent continues as Q7 decides.
8. The owner selects **BENCH** (or SERVO OFF): pulses stop, mode BENCH, loop OFF.

## Design

### Data

The settings file of the bench service is unchanged. No calibration change. Production mode is not stored (Q8).

### Backend

- **Steering core** (`experiments/steer-loop/lib/steerloop/`): an `Authority` enum (None, Rider, Parent) and a
  production flag in `Loop`, so the arbiter is host-tested with the plant models that already exist. In production
  mode the request is: Rider, the upper potentiometer; Parent, the mapped stick while the enable button is held, else
  where the wheels are (Feature 008 D20); None, where the wheels are. Pickup compares the upper potentiometer with the
  lower one in percent. The View press is an edge on a new `Pad::view` field.
- **B1 firmware** (`experiments/steer-loop/src/main.cpp`): reads View (`btnSelect` in the controller library,
  confirmed in E1), a new command `D,boot,id,BENCH|PRODUCTION`, rumble patterns on authority changes, and the
  pedal on GPIO4 (ADC1) after E3.
- **L line**: gains the mode, the authority and the pedal reading.
- **Bench service**: forwards MODE from the CrowPanel as `D`. The Q line is already near the CrowPanel's 250-character
  limit, so the production state goes to the CrowPanel on a new line of its own rather than more Q fields.

### Interface

- **STEERING LOOP tab**: a BENCH / PRODUCTION selector, enabled only with the loop OFF; in production mode, the
  authority, the pickup prompt, the link, LB and a latched stop replace START and the source label. HOLD and SERVO OFF
  stay.
- **SETTINGS → CONTROLLER**: the View button is listed as "View: toggle Xbox drive (production mode)"; it is not
  remappable (D1).
- **Commissioning view** (R32): the pedal's raw reading and percent on the STEERING LOOP tab.

### Permissions

Production mode is entered only from the CrowPanel, with the loop OFF and a calibration in B1. View toggles authority
only in production mode. Nothing on the CrowPanel moves the wheels in production mode except through the authority
rules.

### Migration and rollback

Bench mode is unchanged and is what B1 boots into. Rolling back is flashing the previous revision; nothing is stored.

## Open questions

| # | Question | Recommended answer | Who decides |
| --- | --- | --- | --- |
| Q1 | What does B (stop) do in production mode? | Latch **STOP**: propulsion withdrawn (none yet, but Feature 010 relies on it), and the steering **keeps following the authority**, as the system specification says, so a rider is never left without steering. Bench mode keeps Feature 008 D14 (B holds the steering) | Owner |
| Q2 | How is a production-mode stop cleared? | The parent presses **A with LB held** (Feature 008 D21's resume), only when B is released; or the CrowPanel's START. In Feature 010 it will also need the pedal released and the vehicle stationary | Owner |
| Q3 | What is the pickup tolerance? | **3 %** of the calibrated range (proposed SD16), confirmed by E2 against the steering wheel's noise | Owner, after E2 |
| Q4 | Which rumble patterns mark authority changes? | **One long** (0.4 s) when the parent takes over; **two short** when it hands back (NONE); **three short** when the rider picks up. The connect buzz stays two short | Owner |
| Q5 | Where is production mode selected? | On the **STEERING LOOP** tab, a BENCH / PRODUCTION selector, loop OFF only | Owner |
| Q6 | Can the parent take over while a stop is latched? | **Yes**: View still moves authority to Parent (the parent may need to steer away from something); the stop stays latched until cleared | Owner |
| Q7 | After the link is lost under Parent and the controller reconnects, what happens? | The steering stays held (latched CONTROLLER). The parent presses **A with LB** to continue as Parent, or **View** to hand back to None (rider pickup). It never resumes by itself (Feature 008 D13) | Owner |
| Q8 | Does production mode survive a B1 restart? | **No**: B1 boots OFF in bench mode; production is re-entered from the CrowPanel. Revisit when B1 runs without the bench PC | Owner |

## Design exit criteria (Step 0)

| # | Experiment | Passes when | Result |
| --- | --- | --- | --- |
| E1 | With a short diagnostic line added to the current B1 firmware (`I,xbox_btn,...` on each button change), press View, Menu, Share, A, B, X, Y, LB, RB once each | View is confirmed as the library's `btnSelect` and no other press sets it; every press is reported once | **View confirmed 2026-11-22** on `ca806fd` (log `bridge-012226`): 13 View presses 02:15:16 to 02:15:28, each reported once and each toggling the source; every hand-back picked up at once (steering wheel and wheels both near center). The other buttons were not walked through one by one |
| E2 | From the bench logs, the steering wheel potentiometer's noise at rest, in percent of the calibrated range, over 60 s, at three positions (left, center, right) | Peak-to-peak noise is at most a third of the pickup tolerance (1 % for 3 %); otherwise the tolerance or the filtering changes | Pending |
| E3 | The pedal alone, not connected to B1: its supply voltage, its output released and fully pressed, its wire colours, measured with a multimeter (TP-012 Part A) | The output range is recorded and a divider is chosen that keeps the ADC input at or below 3.1 V at full press with margin; S10 waits for this | **Done 2026-11-21.** The pedal is powered from B1's 5 V and GND; green is the signal. The owner fitted a 10 kΩ (green to GPIO4) and 22 kΩ (GPIO4 to GND) divider, ratio 0.6875, and measured at the divider junction: released **0.582 V**, fully pressed **2.53 V** (pedal output about 0.85 to 3.68 V). Full press is 0.57 V under the 3.1 V limit. B1 then read 563 to 565 mV released and 2655 to 2661 mV pressed, with 1 to 2 mV of noise. A pedal fault to the full 5 V would put 3.44 V on the pin, which is above the 3.1 V limit but below the ESP32-S3's 3.6 V absolute maximum, and the 10 kΩ resistor limits the current to well under 1 mA (D6) |

No implementation begins until every criterion has a recorded result. E3 gates S10 only.

## Verification plan

| Scenario | How it is proven | Where | Result |
| --- | --- | --- | --- |
| S1.1 | Host test of mode entry at the measured position; TP-012 | `experiments/steer-loop/test/host/test_steerloop.cpp`; TP-012 | Pending |
| S1.2 | Host test of leaving production mode; TP-012 | Same | Pending |
| S1.3 | Host test of the refusal; TP-012 | Same | Pending |
| S2.1 | Host test: authority over long random event sequences is always one of three | Same | Pending |
| S3.1 | Host test of View from NONE and RIDER; TP-012 | Same | Pending |
| S3.2 | Host test of View from PARENT; TP-012 | Same | Pending |
| S3.3 | Host test with no link; TP-012 with the controller off | Same | Pending |
| S4.1 | Host test with the `Refitted` plant; TP-012 | Same | Pending |
| S4.2 | Host test: LB released mid-turn; TP-012 | Same | Pending |
| S5.1 | Host test of pickup refused from both sides; TP-012 | Same | Pending |
| S5.2 | Host test of pickup without a jump; TP-012 | Same | Pending |
| S5.3 | Host test with the upper sensor invalid; TP-012 with the steering wheel pot unplugged | Same | Pending |
| S6.1 | Host test; TP-012 with the controller switched off, timed | Same | Pending |
| S6.2 | Host test; TP-012 | Same | Pending |
| S7.1 | Host tests after Q1 and Q2; TP-012 | Same | Pending |
| S8.1 | `bash tools/ci.sh` | Gate | Pending |
| S9.1 | Bench-service tests of the new CrowPanel line; TP-012 | `test/test_b1link.py`; TP-012 | Pending |
| S10.1 | E3; TP-012 | TP-012 | Bench check 2026-11-21: the reading follows the pedal, 0.56 to 2.66 V, on the PEDAL tab and in `-pedal.csv`, with nothing commanded to B1; TP-012 not yet written |
| S11.1 | TP-012 run record | TP-012 | Pending |

**Not tested:** propulsion, any rider, running without the bench PC, radio range beyond the bench, and battery
endurance.

## Implementation sequence

| Step | Delivers | Depends on |
| --- | --- | --- |
| 0 | E1 (diagnostic line), E2 (from logs), E3 (multimeter) | This spec accepted |
| 1 | Steering core: production mode, authority arbiter, pickup, View toggle, link and stop rules, with host tests | 0 |
| 2 | B1 firmware: `D` command, View, rumble patterns, L line | 1 |
| 3 | Bench service and CrowPanel: MODE, the production line, the STEERING LOOP tab | 2 |
| 4 | Pedal reading and its commissioning view | E3 |
| 5 | TP-012 written for the built revision, reviewed, run | 3 |

## Implementation record

Not started.
