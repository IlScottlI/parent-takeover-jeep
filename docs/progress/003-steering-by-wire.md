---
title: "Feature 003 progress: steering by wire"
summary: Where Feature 003 stands, what has been verified, and what is waiting on a decision.
category: Progress
audience: Developers
tags: [progress, feature-003]
order: 3
---

# Feature 003 progress: steering by wire

**Status:** Step 0 in progress. TP-001 passed. TP-003 live visualization working on the bench; TP-002 and TP-003 have
outstanding steps (see the test procedures' next-session plan). No actuator has been connected or commanded.
**Updated:** 2026-11-17 21:53 EST, by the agent. **Branch:** `feature/002-system-specification` (Step 0 work is committed with the specs for now). **Spec:** [Feature 003](../features/003-steering-by-wire.md).
**Time so far:** none on the build; the spec was drafted under Feature 002.

## Steps

| # | Step | State | Started | Finished | Time | Evidence |
| --- | --- | --- | --- | --- | --- | --- |
| 0 | Design exit criteria E1 to E6; TP-001 to TP-003 reviewed | In progress | 2026-11-17 18:25 | | | Experiment firmware `7d4ec6f`; TP-001, TP-002 drafted |
| 1 | Firmware project and host tests in the gate | Not started | | | | |
| 2 | Core modules with host tests | Not started | | | | |
| 3 | Read-only bench firmware under TP-004 | Not started | | | | |
| 4 | Servo on the fixture under TP-005 | Not started | | | | |
| 5 | Wheels-up on the vehicle under TP-006 | Not started | | | | |

## Waiting on a decision

- Review of [TP-003](../test-procedures/TP-003-live-sensor-visualization.md), and the CrowPanel's hardware version from
  its back label (V3.0 expected). The owner decides; recommended: approve once the label reads V3.0.
- Q1 to Q6 in [Feature 003](../features/003-steering-by-wire.md#open-questions), after Feature 002 is accepted.

## Verification

| Suite or check | Result | When |
| --- | --- | --- |
| esptool `flash_id`, B1 and CrowPanel (read only) | B1: ESP32-S3 rev v0.2, 16 MB flash, 8 MB PSRAM. CrowPanel: ESP32-S3 rev v0.2, 4 MB flash, 8 MB PSRAM | 2026-11-17 18:56 EST |
| CrowPanel full-flash backup (touch-test app, not factory) | Read 4 MB at 921600; `verify OK (digest matched)` | 2026-11-17 18:56 EST |
| B1 full-flash backup | Failed twice (corrupt data at 921600 and 460800 baud); rerun in 1 MB pieces with retries, in progress | 2026-11-17 18:56 EST |
| `pio run -d experiments/bench-display` | SUCCESS; RAM 66.6 %, flash 21.7 %; revision `b004b7d` | 2026-11-17 18:56 EST |
| `bash tools/ci.sh` | Passed: record check 0 errors, 89 tests (1 skipped) | 2026-11-17 18:56 EST |
| `pio run -d experiments/bench -e bench` | SUCCESS; RAM 5.8 %, flash 4.3 %; binary embeds revision `7d4ec6f` | 2026-11-17 18:25 EST |
| Bench monitor calculations, `test/test_bench_math.py` | 20 passed, 0 failed | 2026-11-17 18:25 EST |

## Log

- 2026-11-17 17:50 Spec drafted as part of Feature 002, step 1.
- 2026-11-17 18:25 EST Owner decision D1: start Step 0 bench work today with the ESP32 and a kit potentiometer only. B1 assigned as
  the vehicle controller (SD19). Python virtualenv created without sudo (`~/.venvs/powerwheels`: esptool 4.8.1,
  pyserial 3.5, PlatformIO 6.1.16). Experiment firmware and bench monitor committed as `7d4ec6f`; firmware compiles;
  monitor tests pass. TP-001 and TP-002 drafted. While writing TP-002, found that the 47 kΩ pull-down can hide an open
  potentiometer ground inside the band (RK18); TP-002 step 11 measures it. Identification and backups are blocked: this
  session cannot open the serial ports until the owner grants access.
- 2026-11-17 18:56 EST Owner's review: TP-001 approved (flash `7d4ec6f` to B1, bench only, nothing on any GPIO); TP-002 approved for
  bench experimentation after TP-001, variant A first, with corrections applied (GPIO7 precondition, checks before
  power, RK18 characterization). Owner asked for TP-003 (live visualization on the CrowPanel through a one-way
  workstation bridge), R32 and R33. Serial access granted. Both boards identified read-only. CrowPanel backup verified;
  it holds a touch-test app, not factory firmware, and no factory backup exists on this workstation. B1 backup failed
  twice on its CH340 link and is being read in pieces. TP-003 firmware and bridge committed as `b004b7d`; TP-003
  drafted. Feature 003's planned procedures renumbered TP-004 to TP-007.
- 2026-11-17 19:15 EST B1 factory backup verified (`verify OK (digest matched)`, SHA-256 a9792647...). TP-001 started under the owner's
  approval, B1 identified by MAC 58:E6:C5:74:37:40. Preconditions met. Step 1 PASS (SUCCESS, RAM 5.8 %, flash 4.3 %).
  Step 2 PASS (bootloader, partitions, boot app and application each `Hash of data verified`, at 460800). Step 3 PASS:
  fw `7d4ec6f`, ESP32-S3 rev 0, flash 16,777,216, PSRAM found 8,386,279, MAC suffix 74:37:40, 18.6 lines/s. Step 5
  PASS: `software restart requested`, then `reset_reason,SOFTWARE`. Finding: opening B1's CH340 port restarts B1
  (`POWERON`, clock restarting), confirmed twice; recorded as RK19. Deviation: steps 3 and 5 used a capture script in
  place of the monitor's keys (the same port settings and the same `r` command). Steps 4 and 6 wait for the owner;
  step 7 follows. Evidence in `~/bench-logs/2026-11-17-tp001/`.
- 2026-11-17 19:35 EST A 20-minute watch for steps 4 and 6 saw no RST press or power cycle (the owner was away). It does show B1
  stable: 23,993 lines at 20.0 per second, largest gap 0.10 s, no restart after the initial port opening. This meets
  step 7's condition (10 minutes, no gap over 0.5 s, no restart); recorded as step 7's evidence, run before steps 4
  and 6 (an order deviation). TP-001 is complete once steps 4 and 6 are done. TP-003 updated: B1's restart when the
  bridge opens its port is expected (RK19), not an abort.
- 2026-11-17 20:25 EST TP-001 steps 4 and 6 done with the owner at the bench. Step 4: RST at 20:21:58, POWERON, data gap 0.55 s.
  Step 6: port lost at 20:22:10; after replug the port needed `setfacl` again; reopened 20:24:49 with B1 already
  running 12.5 s on USB power; the reopening restarted it (RK19); POWERON. **TP-001 PASSED**, all seven steps.
  Deviations recorded in TP-001. E2 partly done; the pin check against the board schematic remains. Next: TP-002.
- 2026-11-17 20:38 EST TP-002 run 1 (variant A) preparing: parts recorded in TP-002; no filter capacitor and no rail sense for the
  baseline, by the owner's choice. GPIO1 confirmed from the firmware source and Lonely Binary's pinout page (R4, ADC1,
  nothing on board). Wiring with B1 unplugged.
- 2026-11-17 21:14 EST TP-002 run 1a wired (pot to 3V3 and GND, wiper through 0.978 kΩ to GPIO1, no pull-down, no capacitor). Owner's
  checks recorded in TP-002: no short; GPIO1 unloaded (10.4 MΩ). The 1 kΩ 3V3-to-GND criterion was wrong for this
  board (bare 0.78 to 0.84 kΩ); a replacement is proposed and waits for the owner's approval.
- 2026-11-17 21:22 EST TP-002 run 1a pre-power checks passed (GPIO1 to GND 1.720 / 3.664 / 0.984 kΩ across the travel, matching the
  expected network). Owner directed proceeding against the proposed short-check criterion. Powering B1 next.
- 2026-11-17 21:53 EST TP-003 approved by the owner (no further gates) and run. Run 1 (`787bb2c`, 24 MHz): streaks, aborted. Run 2
  (`eee15c4`, 15 MHz, internal draw buffer, DMA flush): clean image, layout defects. Run 3 (`f69e348`): **working**; the
  owner turned the potentiometer and confirmed the gauge, raw ADC, voltage and stability respond on the 7-inch display.
  Bridge 921 s at 20.0 lines/s, gaps under 0.06 s. Display free heap 108,784 B, PSRAM 7.6 MB. TP-002 run 1a: step 1
  passed; preliminary noise from the still period (means sd 0.82 counts; sample spikes to 2.4 % FS). Outstanding items
  listed in TP-002, TP-003 and the next-session plan. Evidence in `~/bench-logs/` with a SHA-256 manifest. Bench left
  configured; `tools/bench/resume_bench.sh` restarts it.

