---
title: "TP-008: Touchscreen steering sensor calibration"
summary: Calibrate the upper steering sensor (TP-002 variant A kit potentiometer on B1 GPIO1) entirely from the CrowPanel touchscreen through the bench calibration service, and prove refusals, validation, persistence, recalibration, sensor replacement and link loss; the lower sensor shows NOT INSTALLED; bench only, no actuator.
category: Test Procedures
audience: Developers
tags: [testing, procedure, bench, calibration, touchscreen, crowpanel, steering-sensor]
order: 8
---

# TP-008: Touchscreen steering sensor calibration

**Status:** Authorized by the owner 2026-11-18 for implementation, flashing the CrowPanel and running, without further
approval gates ("Proceed with implementation, testing, flashing and bridge updates without introducing unnecessary
approval checkpoints. Retain essential hardware safety checks."). The owner reviews this record after the run.
**Numbering:** written as TP-004 on 2026-11-18 and renumbered TP-008 the same evening, because Feature 003 reserves TP-004 to TP-007. Firmware `cee08da` and its `platformio.ini` still say TP-004 in their comments; the bench log folder is `~/bench-logs/2026-11-18-tp004/`.
**Feature:** [Feature 005](../features/005-touchscreen-steering-calibration.md). Serves
[R17](../requirements.md#r17---guided-calibration-with-validation-before-commit) (bench stand-in),
[R30](../requirements.md#r30---the-cluster-link-only-carries-requests-upstream) (bench stand-in) and
[R32](../requirements.md#r32---visual-commissioning-feedback). **Level:** Bench, no actuator.

## Revisions

| Part | Revision | Built or run with |
| --- | --- | --- |
| CrowPanel bench display firmware | The `experiments/bench-display` revision recorded in the [run record](#run-record) | `~/.venvs/powerwheels/bin/pio run -d experiments/bench-display -e bench-display` |
| Bench bridge and calibration service | `tools/bench/bench_bridge.py`, `calservice.py`, `displayframe.py` at the same commit | `bench_bridge.py --b1 PORT_B1 --display PORT_IC --headless --log ... --cal-file ...` |
| B1 bench firmware | `7d4ec6f`, flashed by TP-001; **not reflashed** | |

## Purpose

Do the complete TP-002 variant A calibration from the 7-inch touchscreen, with no terminal interaction by the owner:

- capture FULL LEFT, CENTER and FULL RIGHT of the upper steering sensor by touch, and see each capture made by the
  bench calibration service, not by the display;
- see captures refused while the knob moves, at a saturated end, and with no reading;
- see validation (order, range, separation) and a refused save of an invalid set, with the previous calibration kept;
- save, and see the saved calibration restored after restarting the bridge, the CrowPanel and B1;
- recapture one point, start over, clear, and declare a replaced sensor;
- see the lower sensor as NOT INSTALLED, refused, and never calibrated by calibrating the upper one;
- see the comparison screen withhold the steering error while the lower sensor is not installed.

## Setup

| Item | State |
| --- | --- |
| Rider | Not applicable: bench only |
| B1 | Firmware `7d4ec6f`, USB to the workstation; the kit B10K potentiometer on GPIO1 as in TP-002 run 1a (no capacitor, no pull-down, no series resistor since 2026-11-17) |
| CrowPanel | USB to the workstation; flashed by this procedure |
| Lower steering sensor | Not wired. B1's bench firmware does not read GPIO2 |
| Servo, motors, motor controller, battery | None connected or nearby |
| Bench calibration service | The bench bridge on the workstation, run headless by the agent; calibration file `~/.local/share/powerwheels-bench/steering-calibration.json`, history next to it |

## Preconditions

- [ ] TP-003's CrowPanel backup still matches its recorded SHA-256 (the way back to a known image).
- [ ] esptool `flash_id` on `PORT_IC` shows MAC suffix E9:53:70 (the CrowPanel), not B1's 74:37:40, before uploading.
- [ ] B1 is not flashed by this procedure.
- [ ] No other bridge holds either port (the bridge opens both ports exclusively).

## Steps

The owner's actions are physical: turning the knob, touching the screen, unplugging and replugging USB. The agent
starts, stops and restarts the bridge and reads its event log.

| # | Action | Expected result | Result |
| --- | --- | --- | --- |
| 1 | Build and upload to `PORT_IC` | `Hash of data verified`; panel restarts | |
| 2 | Start the bridge headless | Event log: display online, its boot id, firmware and touch controller address (5D or 14) | |
| 3 | Look at the CrowPanel | STEERING CALIBRATION tab; chip LIVE; upper sensor card NOT CALIBRATED with live raw value; lower sensor card NOT INSTALLED with the reason | |
| 4 | Touch the tabs COMPARE, MODULES, STEERING CALIBRATION | Each page shows; the heartbeat reports the screen | |
| 5 | Select the lower sensor; tap FULL LEFT | REFUSED: lower sensor is NOT INSTALLED; nothing captured | |
| 6 | Select the upper sensor; turn the knob continuously and tap FULL LEFT | REFUSED: signal MOVING; button flashes amber; nothing captured | |
| 7 | Turn fully against an end stop (saturated in variant A); hold; tap the matching button | REFUSED: signal SATURATED; back off | |
| 8 | Near (not at) the left end, hold still until STABLE; tap FULL LEFT | Captured, value shown on the button; guidance moves to CENTER | |
| 9 | Mid-travel, hold, tap CENTER; near the right end, hold, tap FULL RIGHT | Captured; validation line all ticks; position shows a blue PREVIEW | |
| 10 | Turn through the range | Preview runs about −100 % at the left point, 0 at center, +100 % at the right point; BEYOND CAPTURED outside | |
| 11 | Tap SAVE CALIBRATION | Saved profile #n; card CALIBRATED (SAVED) #n; position SAVED (green) | |
| 12 | Turn through the range again | −100 / 0 / +100 at the captured points, monotonic; record the readings | |
| 13 | Agent restarts the bridge | Same profile restored; position unchanged | |
| 14 | Unplug and replug the CrowPanel USB | Display shows NO DATA, then comes back with the same saved profile | |
| 15 | Unplug B1's USB for 10 s, then replug | NO DATA - B1; a capture tapped meanwhile is REFUSED (no current reading); after replug the saved calibration still applies | |
| 16 | Recapture one point: hold near the left end, tap FULL LEFT | RECALIBRATING; only that point changes (new); SAVE makes profile #n+1 | |
| 17 | START OVER; capture CENTER close to FULL LEFT and FULL RIGHT; tap SAVE | REFUSED: separation (center margin) fails; previous calibration kept and still in use | |
| 18 | CANCEL DRAFT | Back to the saved profile | |
| 19 | COMPARE tab | Requested angle shows the upper position; actual and error show "--" with NOT INSTALLED | |
| 20 | REPLACE SENSOR, choose the kit part, confirm | Upper calibration cleared (NOT CALIBRATED), lower unaffected; history records sensor_replaced | |
| 21 | Calibrate again (steps 8, 9, 11) | Saved profile; ready for the next session | |

## Abort

Unplug the USB cable at once and record what happened if:

- B1 restarts or disconnects when nothing was changed;
- any part gets warm;
- the display shows a calibrated position the knob does not match, or a capture is made that was not requested.

## Evidence

The bridge's reading log, event log, the calibration file and its history stay outside the repository under
`~/bench-logs/2026-11-18-tp004/` and `~/.local/share/powerwheels-bench/`. The run is recorded below and in the
[Feature 005 progress log](../progress/005-touchscreen-steering-calibration.md).

## Run record

### Run 1, 2026-11-18 (kit B10K, TP-002 variant A)

CrowPanel firmware `cee08da`; bridge `cee08da` from 19:54:52, then `9e26292` (Feature 006, same calibration service)
from 20:18:34. Evidence: `~/bench-logs/2026-11-18-tp004/bridge-195452*` and `~/bench-logs/2026-11-18-bench/`; the
calibration file and its history as saved at 19:57 are copied to `~/bench-logs/2026-11-18-tp004/calibration-backup/`.

| Step | Result | Evidence |
| --- | --- | --- |
| 1 Flash | **Pass**: `flash_id` MAC 94:a9:90:e9:53:70; `Hash of data verified` ×4; flash 21.3 % | 19:54 |
| 2 Bridge and display | **Pass**: display online 19:54:54, boot 144f, firmware cee08da, touch controller at 0x5D | events log |
| 3 Calibration screen | **Pass** as reported by the owner's use; upper live, lower NOT INSTALLED (heartbeats and C lines) | events log |
| 4 Tabs | **Partly observed**: the panel reported screen COMPARE in 29 of the 10-second status lines, so touch changes screens; MODULES not observed in a status line | events log |
| 5 to 7 Refusals by touch | Not run by touch yet (refusal by the service is proven by unit tests and, through a browser, by Feature 006's checks) | |
| 8, 9 Captures | **Pass**: first attempt 19:56:17 to 19:56:33 captured FULL LEFT 3719, FULL RIGHT 165 and CENTER 918 (the knob was not at center, so the set would fail separation); the owner tapped CLEAR SAVED at 19:56:51, which discarded the draft. Second attempt: FULL RIGHT 27 (19:57:09), FULL LEFT 3904 (19:57:19), CENTER 2353 (19:57:36), "valid, tap SAVE" | events log |
| 11 Save | **Pass**: 19:57:38 saved profile #1 (left 3904, center 2353, right 27; range 94.7 %, separation 40 / 60 %) | calibration file, history |
| 12 Sweep | Not recorded as a sweep; at rest the position read +0.2 to +0.3 % SAVED for 20 minutes | events log |
| 13 Bridge restart | **Pass**: the bridge was replaced at 20:18:34 by the Feature 006 build; profile #1 restored, display back online 20:18:36 (boot 8245) | `~/bench-logs/2026-11-18-bench/bridge-201834-events.log` |
| 10, 14 to 21 | Outstanding | |

**Observation.** FULL RIGHT 27 is 19 counts above the saturation margin (8 counts): in variant A, without end
resistors, the right end stop is within 0.7 % of the ADC's floor. Capture accepted it as designed; variant B's end
resistors keep both ends away from the rails.
