---
title: "Feature 006 progress: bench web dashboard"
summary: Where Feature 006 stands, what has been verified, and what is waiting on a decision.
category: Progress
audience: Developers
tags: [progress, feature-006]
order: 6
---

# Feature 006 progress: bench web dashboard

**Status:** Steps 1 and 2 done and running on the bench; step 3 (TP-009 with the phone) waits for the owner, who must
add the firewall rule once.
**Updated:** 2026-11-18 20:26 EST, by the agent. **Branch:** `feature/002-system-specification` (local). **Spec:** [Feature 006](../features/006-bench-web-dashboard.md).
**Time so far:** about 1 hour, from the owner's request (about 20:09 EST) to 20:26 EST; individual step times not recorded.

## Steps

| # | Step | State | Started | Finished | Time | Evidence |
| --- | --- | --- | --- | --- | --- | --- |
| 1 | `webdash.py`, bridge integration, page, tests | Done | not recorded | not recorded | | Commit `9e26292`; 125 tests pass; dashboard suite passed 3 more runs in a row |
| 2 | `bench.sh`, `hotspot.sh`, headless Chrome check | Done | not recorded | 20:25 | | Service running as PID 1032494 since 20:18:34 with profile #1 restored; screenshots at 412 and 1280 px; headless Chrome flow (E1) |
| 3 | TP-009 with the phone | Not started | | | | |

## Waiting on a decision

- The owner runs the two `sudo ufw allow` lines in TP-009 once; without them the phone cannot reach port 8094.
- Decisions D2 to D5 (assumed) and Q1, for the owner's review.

## Verification

| Suite or check | Result | When |
| --- | --- | --- |
| `python3 -m unittest discover -s test` | 125 tests OK (1 skipped) | 2026-11-18 20:22 |
| `test_webdash.py` repeated 3 times | OK each time | 2026-11-18, before 20:18 |
| Headless Chrome, page JavaScript against a test bridge (E1) | Read-only (buttons disabled), enter, capture while moving REFUSED, three captures, save profile #1, CrowPanel refused while held, B1 stopped: NO DATA - B1, service stopped: NO DATA - SERVICE with banner and cleared values | 2026-11-18 20:22 |
| Headless Chrome screenshots of the live bench at 412 and 1280 px | Layout correct; found and fixed the LIVE chip's text colour (green on green) | 2026-11-18 20:20 |

## Log

- 2026-11-18 (about 20:09) Owner asked for the same live information on a laptop browser and an offline Android phone, read-only by default, one calibrating interface at a time, no actuation; software changes need no further approval.
- 2026-11-18 (about 20:10) Owner's touchscreen calibration found saved as profile #1 at 19:57 (left 3904, center 2353, right 27); calibration file and history copied to `~/bench-logs/2026-11-18-tp004/calibration-backup/`.
- 2026-11-18 (about 20:12) Laptop findings: Wi-Fi supports AP mode (NetworkManager hotspot at 10.42.0.1); ufw active with input policy DROP, so the phone needs a rule only the owner can add.
- 2026-11-18 (about 20:16) Integration test found answers released up to 100 ms before the snapshot showing their effect; fixed by publishing a snapshot before releasing answers (rule added to the architecture page).
- 2026-11-18 20:18:34 Bench service replaced by `9e26292` through `bench.sh start`; profile #1 restored; CrowPanel online 20:18:36.
- 2026-11-18 (about 20:24) TP-004 renumbered TP-008, because Feature 003 reserves TP-004 to TP-007; this feature's procedure is TP-009.
- 2026-11-18 20:40 A phone on the home Wi-Fi reached the dashboard, so the owner's firewall rule is in place; Python logged a traceback when the phone reset an idle connection (ConnectionResetError, harmless).
- 2026-11-19 (about 16:55) Owner: the dashboard "is working great"; TP-009 partial run recorded (home Wi-Fi, steps 1, 2 and 4 informally). The dashboard server now drops connection-reset and broken-pipe tracebacks; suite 125 tests OK (1 skipped). The running service picks this up at the next `bench.sh start`.
