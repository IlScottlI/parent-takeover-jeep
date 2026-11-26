---
title: "Feature 006: Bench web dashboard for the laptop and an offline phone"
summary: The bench service serves a local dashboard so the CrowPanel, a laptop browser and an Android phone with no internet show the same live steering sensor state and calibration, with read-only browsers by default, one commissioning holder at a time across all interfaces, and calibration requests only; bench only, built at the owner's direction on 2026-11-18.
category: Feature Specs
audience: Developers
tags: [dashboard, web, android, offline, calibration, bench]
order: 6
---

# Feature 006: Bench web dashboard for the laptop and an offline phone

**Status:** **Set aside by the owner, 2026-11-19** ("I tried the phone dashboard and decided to drop the phone from the
steering workflow"; [Feature 007](007-bench-steering-loop.md), D1). It still runs and is read-only for the steering
loop. Draft, 2026-11-18, built the same day at the owner's direction (software only, no further approval
needed). Decisions marked *assumed* await the owner's review. Run under
[TP-009](../test-procedures/TP-009-bench-web-dashboard.md).
**Progress:** [log](../progress/006-bench-web-dashboard.md).
**Requirements:** R7, R8, R17, R30, R32, R33.

**In one sentence:** the owner turns the steering potentiometer and watches the same live position on the CrowPanel,
a laptop browser and an Android phone on a laptop hotspot with no internet, and can calibrate from any one of them
after deliberately entering bench commissioning mode.

**Scope:**

| # | Delivers | Priority |
| --- | --- | --- |
| S1 | A local dashboard served by the bench bridge: upper sensor position, raw, voltage, filtered value, stability, signal; lower sensor state; requested vs actual and error; module and link diagnostics; recent activity from every interface | P1 |
| S2 | Live updates at 10 Hz to every connected browser, with stale and lost-connection indications | P1 |
| S3 | Calibration from a browser (capture, save, start over, cancel, clear) through the same calibration service as the CrowPanel | P1 |
| S4 | Read-only by default; one commissioning lease across browsers, the CrowPanel and the terminal keys; duplicate request ids ignored | P1 |
| S5 | No internet dependency: every asset served by the laptop; a hotspot script giving the phone a fixed address | P1 |
| S6 | A repeatable start, stop and status script | P2 |

**Not in scope:**

- Any request other than calibration; any actuation or propulsion. The bridge has no write path to B1.
- REPLACE SENSOR from a browser; it stays on the CrowPanel.
- An installed offline app (service worker): browsers allow one only over HTTPS or on localhost, and the dashboard
  is useless without the laptop anyway; a home-screen shortcut works.
- Access control beyond the lease (no passwords): the dashboard listens on the laptop's networks; the firewall rule
  admits only the hotspot and the home network.
- Changes to the CrowPanel firmware; it keeps `cee08da`.

## Acceptance scenarios

- **S1.1** Given the service running, when a browser opens the dashboard, then it shows BENCH ONLY, the upper sensor's
  live values, the lower sensor NOT INSTALLED, the comparison with reasons, and the modules.
- **S2.1** Given two browsers open, when the knob turns, then both show the new reading within 0.3 s.
- **S2.2** Given B1 stops reporting, when a browser is open, then it shows NO DATA - B1 and STALE values, and a
  capture is refused.
- **S2.3** Given the service stops, when a browser is open, then it shows NO DATA - SERVICE and clears values; when
  the service starts again, the browser recovers by itself with the current state.
- **S3.1** Given a browser in commissioning mode, when it captures three valid points and saves, then every interface
  shows the saved profile, and it survives a restart of the service.
- **S4.1** Given a new browser, when it sends a calibration request, then it is refused (read-only).
- **S4.2** Given one browser holds commissioning mode, when another browser or the CrowPanel requests, then it is
  refused with the holder's name.
- **S4.3** Given the same request id sent many times at once, when the service receives them, then it executes one.
- **S4.4** Given the holder's page closes, when 15 s pass, then the lease ends.
- **S4.5** Given anything other than a calibration request, when it is posted, then it is rejected.
- **S5.1** Given the served pages, when they load, then nothing is requested from another origin.
- **S6.1** Given the boards plugged in, when the owner runs `bench.sh start`, then the service runs in the background with the saved calibration and the addresses are printed; `status` summarizes it and `stop` ends it cleanly.

## Changes to existing behavior

| Existing behavior | Change | Owner page |
| --- | --- | --- |
| CrowPanel and terminal requests always accepted (Feature 005) | Modified: refused while a browser holds commissioning mode | [TP-009](../test-procedures/TP-009-bench-web-dashboard.md) |
| The bridge is started by hand in a terminal | Modified: `bench.sh start` runs it in the background with the dashboard on port 8094 | [TP-009](../test-procedures/TP-009-bench-web-dashboard.md) |

## Decisions taken at review

| # | Decision | Where |
| --- | --- | --- |
| D1 | Owner, 2026-11-18: the bench bridge stays the single authority; browsers never reach B1; read-only by default; deliberate entry into bench commissioning mode | [Design](#design) |
| D2 | *Assumed:* live state by Server-Sent Events and requests by JSON POST, from the Python standard library, instead of WebSocket: one-way updates are all the page needs, and no third-party package is added | [Design](#design) |
| D3 | *Assumed:* one lease for the whole bench. A browser holds it until it exits, stops sending keepalives for 15 s, or makes no request for 5 min; while held, the CrowPanel and terminal keys are refused; a browser cannot take it within 30 s of CrowPanel use | [Design](#design) |
| D4 | *Assumed:* a page load is a new client; a reload must enter commissioning mode again (recovery never resumes an operation, R30) | [Design](#design) |
| D5 | *Assumed:* port 8094 on all of the laptop's addresses; the phone's offline network is the laptop's NetworkManager hotspot at 10.42.0.1 | [Design](#design) |

## Why

The owner wants to see the steering sensor from the laptop and the phone as well as the CrowPanel, at the bench and
away from any internet, without a second source of truth or a second way to calibrate that could conflict.

## What the person sees

1. `bash tools/bench/bench.sh start` prints the addresses. The laptop opens `http://localhost:8094`; the phone, on the
   laptop's `PW-BENCH` hotspot, opens `http://10.42.0.1:8094`.
2. Both show BENCH ONLY, a LIVE chip, READ-ONLY, the upper sensor's position and diagnostics, the lower sensor NOT
   INSTALLED, requested vs actual, modules and the activity list. Turning the knob moves all of them and the CrowPanel.
3. "Enter bench commissioning" asks for confirmation; the device then shows COMMISSIONING (this device) and the
   calibration buttons enable; the others show READ-ONLY, held by that device.
4. Captures, refusals and saves appear as they do on the CrowPanel, and in every interface's activity list.
5. If the service or B1 stops, a red banner or NO DATA chip appears and the values clear; they come back by themselves.

## Design

`tools/bench/webdash.py`: `Commissioning` (the lease), the snapshot of both sensors, the comparison and the modules,
a `Hub` between the bridge's main loop and the HTTP threads, and the HTTP server (`/`, five static files from an
explicit list, `/api/stream`, `/api/state`, `POST /api/commission`, `POST /api/request`). The main loop executes
queued requests one at a time with the calibration service, publishes a fresh snapshot, and only then releases the
answers. The page sets a Content-Security-Policy that allows its own origin only. Requests must be JSON (a cross-site
form cannot post one), at most 4 KB, with a command from {CAP, SAVE, RESTART, CANCEL, CLEAR}.

`tools/bench/web/`: one page, plain JavaScript, no libraries. `tools/bench/bench.sh` and `tools/bench/hotspot.sh`.

## Open questions

| # | Question | Recommended answer | Who decides |
| --- | --- | --- | --- |
| Q1 | Should entering commissioning mode from a browser need a code shown on the CrowPanel? | Not for the bench; reconsider before anything can move | Owner |

## Design exit criteria (Step 0)

| # | Experiment | Passes when | Result |
| --- | --- | --- | --- |
| E1 | The page's JavaScript in a real browser engine against a test bridge | Read-only, enter, refused capture, three captures, save, stale B1 and lost service all shown | Pass, 2026-11-18, headless Chrome driven over its debugging protocol (progress log) |

## Verification plan

| Scenario | How it is proven | Where | Result |
| --- | --- | --- | --- |
| S1.1 | Integration test; headless Chrome screenshots at 412 and 1280 px | `test/test_webdash.py` | Pass |
| S2.1 | Integration test with two event streams | `test/test_webdash.py` | Pass |
| S2.2 | Integration test (B1 feed stopped) | `test/test_webdash.py` | Pass |
| S2.3 | Headless Chrome with the service stopped; TP-009 step 14 | progress log, [TP-009](../test-procedures/TP-009-bench-web-dashboard.md) | Pass (automated) |
| S3.1 | Integration test incl. service restart; headless Chrome | `test/test_webdash.py` | Pass |
| S4.1 | Integration test | `test/test_webdash.py` | Pass |
| S4.2 | Integration test (second browser and the CrowPanel) | `test/test_webdash.py` | Pass |
| S4.3 | Integration test, eight concurrent posts | `test/test_webdash.py` | Pass |
| S4.4 | Unit test of the lease | `test/test_webdash.py` | Pass |
| S4.5 | Integration test | `test/test_webdash.py` | Pass |
| S5.1 | Integration test of the served files and headers | `test/test_webdash.py` | Pass |
| S6.1 | Run on the bench: `bench.sh start` replaced the running bridge, profile #1 restored; `status` output | progress log | Pass |

**Not tested automatically:** the Android phone over the hotspot and the firewall rule (TP-009 with the owner).

## Implementation sequence

| Step | Delivers | Depends on |
| --- | --- | --- |
| 1 | `webdash.py`, bridge integration, page, tests | |
| 2 | `bench.sh`, `hotspot.sh`, headless Chrome check | 1 |
| 3 | TP-009 with the phone | 2 |

## Implementation record

See the [progress log](../progress/006-bench-web-dashboard.md).
