---
title: "Feature 005 progress: touchscreen steering sensor calibration"
summary: Where Feature 005 stands, what has been verified, and what is waiting on a decision.
category: Progress
audience: Developers
tags: [progress, feature-005]
order: 5
---

# Feature 005 progress: touchscreen steering sensor calibration

**Status:** Step 4, the TP-008 run with the owner at the bench. The CrowPanel runs `cee08da`; the bridge runs headless.
**Updated:** 2026-11-18 19:56 EST, by the agent. **Branch:** `feature/002-system-specification` (local). **Spec:** [Feature 005](../features/005-touchscreen-steering-calibration.md).
**Time so far:** about 25 minutes, from the owner's request (about 19:30 EST, not recorded exactly) to 19:56 EST.

## Steps

| # | Step | State | Started | Finished | Time | Evidence |
| --- | --- | --- | --- | --- | --- | --- |
| 1 | Calibration service and line formats, with tests | Done | not recorded | not recorded | | `test/test_cal_service.py`, 21 tests pass |
| 2 | Bridge integration, headless mode | Done | not recorded | 19:47 | | Smoke run with simulated B1 and a pseudo-terminal display: lower refused, captures, invalid save refused, repeated id ignored |
| 3 | CrowPanel firmware, build, flash | Done | not recorded | 19:54 | | Build SUCCESS, flash 21.3 %, RAM 67.1 %, no warnings in main.cpp; `flash_id` MAC 94:a9:90:e9:53:70; upload `Hash of data verified` ×4; firmware `cee08da` |
| 4 | TP-008 run with the owner | In progress | 19:54 | | | `~/bench-logs/2026-11-18-tp004/bridge-195452*`; profile #1 saved by touch 19:57:38; see the TP-008 run record |

## Waiting on a decision

- Q1 and Q2 in the spec, and decisions D3 to D8 (assumed), for the owner's review after the run.

## Verification

| Suite or check | Result | When |
| --- | --- | --- |
| `python3 -m unittest discover -s test` | 112 tests, OK (1 skipped) | 2026-11-18, before 19:47 |
| `bash tools/ci.sh` | gate: passed | 2026-11-18, commit `cee08da` |

## Log

- 2026-11-18 19:30 Owner changed the priority to touchscreen calibration of two sensors, kit B10K on GPIO1 as the upper sensor, lower NOT INSTALLED; implementation, flashing and bridge updates authorized without further gates.
- 2026-11-18 (time not recorded) Touch settings confirmed from Elecrow's V3.0 examples (GT911 on I2C 19/20, TAMC_GT911 1.0.2, ROTATION_NORMAL, mapped 800..0); the lower sensor's input is GPIO2 in the system pin assignment, not read by B1's bench firmware.
- 2026-11-18 (time not recorded) CrowPanel backup SHA-256 matches its record (323047894e0f...).
- 2026-11-18 19:47 Smoke run of the bridge with a simulated B1 and a pseudo-terminal display passed.
- 2026-11-18 19:54 TP-008 step 1: `flash_id` showed the CrowPanel's MAC; firmware `cee08da` uploaded and verified.
- 2026-11-18 19:54:52 TP-008 step 2: bridge `cee08da` started headless (PID 1022625); 19:54:54 display online, boot 144f, firmware cee08da, touch controller at 0x5D; 19:55:02 B1 ONLINE, upper raw 2057 STABLE, UNCALIBRATED; lower NOT_INSTALLED.
- 2026-11-18 19:57:38 TP-008: owner saved profile #1 by touch (left 3904, center 2353, right 27) after discarding a first set whose center was off-center.
- 2026-11-18 20:18:34 Bridge replaced by Feature 006's build (same calibration service); profile #1 restored (TP-008 step 13).
- 2026-11-18 (about 20:24) TP-004 renumbered TP-008: Feature 003 reserves TP-004 to TP-007.
