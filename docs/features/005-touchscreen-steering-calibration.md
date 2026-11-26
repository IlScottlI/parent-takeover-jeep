---
title: "Feature 005: Touchscreen steering sensor calibration (bench)"
summary: Calibrate the upper (steering wheel) and lower (tie rod) steering sensors independently from the CrowPanel touchscreen through a bench calibration service on the workstation, with live diagnostics, refused captures, validation before save, persistence, recalibration, sensor replacement and a requested versus actual comparison; bench only, built at the owner's direction on 2026-11-18.
category: Feature Specs
audience: Developers
tags: [steering, calibration, touchscreen, crowpanel, bench, sensors]
order: 5
---

# Feature 005: Touchscreen steering sensor calibration (bench)

**Status:** Draft, 2026-11-18, built the same day at the owner's direction ("implement and deploy the calibration
interface now ... without introducing unnecessary approval checkpoints"). The decisions below marked *assumed* are
the agent's, made while building, and await the owner's review. Run under
[TP-008](../test-procedures/TP-008-touchscreen-steering-calibration.md).
**Progress:** [log](../progress/005-touchscreen-steering-calibration.md).
**Requirements:** R7, R8, R13, R17, R30, R32.

**In one sentence:** at the bench, the owner calibrates each steering sensor's FULL LEFT, CENTER and FULL RIGHT by
touching the CrowPanel, sees every capture checked and every refusal explained, saves a validated calibration that
survives restarts, and compares requested and actual steering positions in percent, with no terminal interaction.

**Scope:**

| # | Delivers | Priority |
| --- | --- | --- |
| S1 | A STEERING CALIBRATION screen on the CrowPanel with both sensors, each selectable, showing raw ADC, voltage, filtered value, stability, signal (saturation) state, calibration state, identity and live position | P1 |
| S2 | Guided three-point capture by large touch buttons; the bench calibration service makes the capture, and refuses it while the signal moves, is saturated, has no current reading, or the sensor is not installed | P1 |
| S3 | Validation of order, range (span) and separation (center margin) before save; an invalid set is refused and the previous calibration kept; individual points can be recaptured; START OVER, CANCEL DRAFT, CLEAR SAVED | P1 |
| S4 | Persistence of each sensor's saved profile with its sensor, input channel and fitted part, restored after restarting the bridge, the CrowPanel or B1; a damaged or mismatched file is rejected, never used | P1 |
| S5 | REPLACE SENSOR: the owner declares the part now fitted, which clears that sensor's calibration so the new one is commissioned | P1 |
| S6 | A COMPARE screen: requested angle (upper), actual angle (lower) and steering error, in percent of calibrated range, withheld with a reason when either is unavailable | P2 |
| S7 | Two-way bench link: the display sends heartbeats and requests; the bridge answers each request once; the terminal keys stay as a diagnostic fallback | P1 |

**Not in scope:**

- Reading the lower sensor. Its input (GPIO2) is not wired and B1's bench firmware `7d4ec6f` does not read it; it
  shows NOT INSTALLED until a later B1 firmware and TP add it.
- Calibration on B1. On the vehicle the vehicle controller owns calibration and stores it (R17, Feature 003); this
  bench service on the workstation is a stand-in for commissioning the sensors and the screen.
- Degrees. Positions are percent of each sensor's calibrated range until the steering geometry is measured.
- Any steering actuation, servo, motor or propulsion. Calibration enables nothing.
- Detecting a replaced potentiometer automatically. Replacement is declared by the owner.
- Variant B (the Tokyo Cosmos part and the proposed circuit); TP-002 variant B stays pending.
- The instrument cluster application (Feature 004), which stays simulated-only.

## Acceptance scenarios

- **S1.1** Given the bridge and the display running, when the owner opens STEERING CALIBRATION, then both sensors are
  shown, the upper with live raw, voltage, filtered value, stability and signal state, the lower as NOT INSTALLED with
  its reason.
- **S2.1** Given the knob turning, when the owner taps a capture button, then the service refuses (signal MOVING) and
  nothing is captured.
- **S2.2** Given the knob against an end stop (saturated), when the owner taps a capture button, then it is refused.
- **S2.3** Given B1 not reporting, when the owner taps a capture button, then it is refused (no current reading).
- **S2.4** Given the lower sensor selected, when the owner taps a capture button, then it is refused (NOT INSTALLED).
- **S2.5** Given the knob held still and clear of saturation, when the owner taps a capture button, then the service
  captures the filtered value and the button shows it.
- **S3.1** Given three points that fail order, range or separation, when the owner taps SAVE, then it is refused with
  the failing rule and the previous calibration stays in use.
- **S3.2** Given a saved calibration, when the owner recaptures one point and saves, then only that point changes and
  a new profile number is saved.
- **S4.1** Given a saved calibration, when the bridge, the CrowPanel or B1 restarts, then the same profile is in use.
- **S4.2** Given a calibration file that is damaged, altered or saved for another channel or part, when the bridge
  starts, then the sensor shows SAVED DATA REJECTED and no position.
- **S5.1** Given a saved calibration, when the owner declares a replaced sensor, then that sensor's calibration is
  cleared, the other sensor is unaffected, and the history records it.
- **S6.1** Given only the upper sensor calibrated, when the owner opens COMPARE, then the requested angle shows and the
  actual angle and the error show "--" with the reason.
- **S7.1** Given a request repeated with the same id, when the bridge receives it, then it is not executed twice.
- **S7.2** Given the bridge stopped, when the owner taps a button, then the display reports no answer within 2 s and
  shows NO DATA FROM THE BENCH SERVICE.

## Changes to existing behavior

| Existing behavior | Change | Owner page |
| --- | --- | --- |
| TP-003 bench display: one-way, no touch, one live screen | Modified: two-way with touch; the live screen is replaced by the calibration, compare and modules screens | [TP-003](../test-procedures/TP-003-live-sensor-visualization.md) |
| Bench bridge: calibration by terminal keys, held in memory only | Modified: calibration by touch through the calibration service, saved on the workstation; keys remain as a fallback; headless mode | [TP-008](../test-procedures/TP-008-touchscreen-steering-calibration.md) |
| Capture value: the latest 50 ms average | Modified: the mean of the last ten 50 ms averages (the windows the stability rule judges) | This page |

## Decisions taken at review

| # | Decision | Where |
| --- | --- | --- |
| D1 | Owner, 2026-11-18: touchscreen calibration is the immediate priority; continue with the kit B10K (TP-002 variant A); terminal keys only as a fallback | [Why](#why) |
| D2 | Owner, 2026-11-18: two independent sensors, upper (steering wheel, requested) and lower (tie rod, actual); never treat one's calibration as the other's; lower NOT INSTALLED until wired | [Design](#design) |
| D3 | *Assumed:* the bench calibration service is the bench bridge on the workstation; it makes every capture and stores calibration in one JSON file with a SHA-256 checksum, written atomically, plus an append-only history | [Data](#data) |
| D4 | *Assumed:* a capture opens a draft that starts from the saved points, so one point can be recaptured; START OVER empties the draft; the saved profile stays in use until a valid draft is saved (R17) | [Backend](#backend) |
| D5 | *Assumed:* the captured value is the mean of the last 0.5 s of 50 ms averages, the same windows the stability rule (0.5 % of full scale) judges | [Backend](#backend) |
| D6 | *Assumed:* validation reuses Feature 003's bench rules: order, range at least 40 % of full scale, center at least 25 % of the span from each end; captures refuse readings within 8 counts of either ADC end | [Backend](#backend) |
| D7 | *Assumed:* the comparison uses saved calibrations only, never a preview | [Interface](#interface) |
| D8 | *Assumed:* the sensor parts offered by REPLACE SENSOR are the kit B10K and the Tokyo Cosmos RV24YN20S B103; a profile is valid only for the part and channel it was saved with | [Data](#data) |

## Why

The owner wants the CrowPanel to be the commissioning interface (R32) and calibration to need no terminal. The
terminal-key calibration of 2026-11-17 could not be confirmed from the bench and was lost when the bridge closed. The
steering needs two sensors with separate calibrations, and the screen must make it impossible to mistake one for the
other, a missing sensor for a centered one, or a calibration for permission to steer.

## What the person sees

1. The CrowPanel opens on STEERING CALIBRATION. A strip reads "BENCH ONLY - no actuators - calibration does not
   enable steering - % of calibrated range, not degrees". The chip at the top right shows LIVE.
2. On the left, two cards: UPPER STEERING SENSOR (steering wheel, requested) and LOWER STEERING SENSOR (tie rod /
   linkage, actual), each with channel, part, calibration state and position. The lower card reads NOT INSTALLED.
3. The selected sensor's panel shows RAW ADC, VOLTAGE, FILTERED (0.5 s), STABILITY, SIGNAL and POSITION, a position
   bar from L to R, and a guidance line ("Step 1 of 3: turn to FULL LEFT ... then tap FULL LEFT").
4. Three large buttons FULL LEFT, CENTER, FULL RIGHT. A tap sends the request; the strip below says "Sent ..." and
   then the service's answer: "Done: Captured FULL LEFT at 3881; next: CENTER" in green, or "REFUSED: FULL LEFT not
   captured: signal MOVING ..." in amber. The button flashes green or amber and shows its captured value.
5. The validation line shows order, range and separation with ticks or crosses. With all three valid, the position
   shows as a blue PREVIEW; SAVE CALIBRATION becomes bright. Saving shows "CALIBRATED (SAVED) #n".
6. START OVER, CANCEL DRAFT, CLEAR SAVED (asks first) and REPLACE SENSOR (asks which part is now fitted, warns that it
   clears this sensor's calibration and that the system cannot detect a replacement) complete the controls.
7. COMPARE shows REQUESTED ANGLE, ACTUAL ANGLE and STEERING ERROR with a note that percentages are not degrees and
   that steering actuation is NOT ENABLED. MODULES shows B1, the bridge, B2 and the CrowPanel itself.

## Design

### Data

- Calibration file: `~/.local/share/powerwheels-bench/steering-calibration.json` (`--cal-file`): schema 1, a label
  saying bench calibration, `next_profile_id`, per sensor its fitted `part_id`, `channel` and saved `profile`
  (profile id, sensor, channel, part, the three points, time, B1 firmware, each capture's value, time and noise),
  and `sha256` over the sensors block. Written to a temporary file, synced and renamed, so a crash leaves the old or
  the new file. An unreadable file is renamed aside when a new calibration is saved.
- History: `steering-calibration-history.jsonl` next to it, one line per saved, cleared or sensor_replaced event.
- On start, a profile is used only if the checksum matches and its sensor, channel and part match the configuration
  and its points pass validation; otherwise the sensor is LOAD_ERROR.

### Backend

`tools/bench/calservice.py`: sensors `upper` (B1 GPIO1, installed) and `lower` (B1 GPIO2, not installed); per sensor
the samples, the draft and the saved profile. `request(requester, id, command, sensor, arg)` executes CAP (L, C, R),
SAVE, RESTART, CANCEL, CLEAR and PART once each, ignoring an id not above the last one from that display boot.
`live()` gives the data state (LIVE, STALE after 500 ms, NO_DATA, NOT_INSTALLED), filtered value, stability, band and
position (PREVIEW from a valid draft, else SAVED). `tools/bench/bench_bridge.py` feeds B1's readings to it, sends the
lines below to the display, executes the display's requests and answers each, logs every request and answer, and runs
headless when started without a terminal.

### Interface

Display lines (checksummed as in TP-003): S (a sensor's live signal, upper at 20 Hz, lower at 2 Hz), C (a sensor's
configuration, calibration and validation, at 2 Hz and after every request), A (the answer to one request), T (the
parts list), M (modules). Display to bridge: H (heartbeat with boot id, firmware, touch controller, screen, selection)
once a second, and K (a request with boot id and increasing request id). The CrowPanel firmware
(`experiments/bench-display`) reads touch from the GT911 as Elecrow's V3.0 examples do.

### Permissions

The bridge has no write path to B1. The display's requests reach only the bridge's calibration service. Nothing in
this feature commands a servo, motor or any output.

### Migration and rollback

The previous display image is f69e348; the CrowPanel touch-test backup remains restorable as in TP-003.

## Open questions

| # | Question | Recommended answer | Who decides |
| --- | --- | --- | --- |
| Q1 | Should the bench calibration move onto B1 (NVS) before the vehicle build? | No: keep it on the workstation for the bench; Feature 003 designs vehicle calibration storage on the vehicle controller | Owner |
| Q2 | Is a single display boot id plus increasing request ids enough request binding for the bench? | Yes for the bench; the vehicle cluster link (SD17) adds sessions and requester binding | Owner |

## Design exit criteria (Step 0)

| # | Experiment | Passes when | Result |
| --- | --- | --- | --- |
| E1 | Touch on the CrowPanel with Elecrow's GT911 settings under LVGL 9.2 | The heartbeat reports the touch controller's address and taps on the tabs change the screen | Pending (TP-008 steps 2 to 4) |

## Verification plan

| Scenario | How it is proven | Where | Result |
| --- | --- | --- | --- |
| S1.1 | TP-008 steps 3, 5 | [TP-008](../test-procedures/TP-008-touchscreen-steering-calibration.md) | Pending |
| S2.1 | Unit test; TP-008 step 6 | `test/test_cal_service.py`, [TP-008](../test-procedures/TP-008-touchscreen-steering-calibration.md) | Pending |
| S2.2 | Unit test; TP-008 step 7 | `test/test_cal_service.py`, [TP-008](../test-procedures/TP-008-touchscreen-steering-calibration.md) | Pending |
| S2.3 | Unit test; TP-008 step 15 | `test/test_cal_service.py`, [TP-008](../test-procedures/TP-008-touchscreen-steering-calibration.md) | Pending |
| S2.4 | Unit test; TP-008 step 5 | `test/test_cal_service.py`, [TP-008](../test-procedures/TP-008-touchscreen-steering-calibration.md) | Pending |
| S2.5 | Unit test; TP-008 steps 8, 9 | `test/test_cal_service.py`, [TP-008](../test-procedures/TP-008-touchscreen-steering-calibration.md) | Pending |
| S3.1 | Unit test; TP-008 step 17 | `test/test_cal_service.py`, [TP-008](../test-procedures/TP-008-touchscreen-steering-calibration.md) | Pending |
| S3.2 | Unit test; TP-008 step 16 | `test/test_cal_service.py`, [TP-008](../test-procedures/TP-008-touchscreen-steering-calibration.md) | Pending |
| S4.1 | Unit test (service restart); TP-008 steps 13 to 15 | `test/test_cal_service.py`, [TP-008](../test-procedures/TP-008-touchscreen-steering-calibration.md) | Pending |
| S4.2 | Unit tests (tampered, corrupt, other channel) | `test/test_cal_service.py` | Pending |
| S5.1 | Unit test; TP-008 step 20 | `test/test_cal_service.py`, [TP-008](../test-procedures/TP-008-touchscreen-steering-calibration.md) | Pending |
| S6.1 | TP-008 step 19 | [TP-008](../test-procedures/TP-008-touchscreen-steering-calibration.md) | Pending |
| S7.1 | Unit test | `test/test_cal_service.py` | Pending |
| S7.2 | TP-008 step 13 (bridge restarted) | [TP-008](../test-procedures/TP-008-touchscreen-steering-calibration.md) | Pending |

**Not tested:** the lower sensor with a real signal (not wired); variant B; the firmware's screens off the hardware.

## Implementation sequence

| Step | Delivers | Depends on |
| --- | --- | --- |
| 1 | Calibration service and line formats, with tests | |
| 2 | Bridge integration, headless mode | 1 |
| 3 | CrowPanel firmware with touch and the three screens; flash (TP-008 step 1) | 2 |
| 4 | TP-008 run with the owner | 3 |

## Implementation record

See the [progress log](../progress/005-touchscreen-steering-calibration.md).
