---
title: "Feature 002 progress: system specification"
summary: Where Feature 002 stands, what has been verified, and what is waiting on a decision.
category: Progress
audience: Developers
tags: [progress, feature-002]
order: 2
---

# Feature 002 progress: system specification

**Status:** Step 1 done and revised after the owner's review of 2026-11-17; waiting for the owner's answers to Q1 to
Q10 and the final review of SD17 and SD18 (Q11, Q12).
**Updated:** 2026-11-17 18:53 EST, by the agent. **Branch:** `feature/002-system-specification`. **Spec:** [Feature 002](../features/002-system-specification.md).
**Time so far:** one working session on 2026-11-17; start times were not recorded.

## Steps

| # | Step | State | Started | Finished | Time | Evidence |
| --- | --- | --- | --- | --- | --- | --- |
| 0 | Design exit criteria | Done | 2026-11-17 | 2026-11-17 | 0 | None for a documentation feature; see the spec |
| 1 | System pages, requirements, TP template, agent instructions, Feature 003 draft | Done | 2026-11-17 | 2026-11-17 17:50 | not recorded | `bash tools/ci.sh` result below |
| 2 | Owner review round | Not started | | | | |
| 3 | Accepted and carried in one pull request | Not started | | | | |

## Waiting on a decision

- Q1 to Q12 in [Feature 002](../features/002-system-specification.md#open-questions), each with a recommended answer.
  The owner decides. The most consequential are Q1 (supervised driving and handback), Q3 (parent steering during an
  input fault) and Q6 (why the telemetry bridge exists, which decides its link to the cluster).

## Verification

| Suite or check | Result | When |
| --- | --- | --- |
| Independent spec review (general-purpose agent, spec-review checklist) | 15 findings, all confirmed and fixed; most severe: the first-calibration bootstrap could pulse the servo to center with the linkage attached | 2026-11-17 17:57 EST |
| `bash tools/ci.sh` | Passed: record check 0 errors, 57 tool tests passed and 1 skipped, 5 scripts parse | 2026-11-17 17:57 EST |

## Log

Entries before 17:50 carry the date only; their times were not recorded.

- 2026-11-17 Repository `powerwheels-parent-takeover` created, private, from the spec-driven starter template;
  named with `tools/new-project.sh`; boundary rule adapted to a private repository; commit `d07d29c` on `main`.
- 2026-11-17 Gate failed once after naming: `test_s7_1_the_project_is_named_once` cannot pass in a named copy
  (1 failure of 58). The test is now skipped when `.starter-named` exists; gate passed. The same fault exists in the
  starter itself and should be fixed there.
- 2026-11-17 Owner's brief received: hardware, architecture and ten development requirements. Recorded as SD1
  to SD11 and R6 to R29.
- 2026-11-17 Datasheet search: servo listings disagree on supply voltage (9 to 12.6 V, 10 to 12.6 V, 6 to
  8.4 V); RoboClaw E-stop inputs are active low with pull-ups; ESP32 to Xbox Bluetooth LE stability has public
  problem reports. Each recorded as a contract to confirm and a risk (RK1, RK7, RK9).
- 2026-11-17 17:50 Draft complete: `docs/system/` 01 to 06, requirements R6 to R29, test procedure template, Feature
  003 draft. Waiting for the owner's review.
- 2026-11-17 17:57 EST Independent review returned 15 findings. Fixes: pickup rule for child engagement (SD16, Q10), servo pulses
  without a calibration only with the horn removed and confirmed, stationary defined, parent deadman aborts a
  calibration session, fault precedence and re-seeding, sensor rail measured through a divider, 47 kΩ wiper
  pull-down with step-based open-wiper detection, servo supply enable pull-down, Feature 003 stubs for pedal and
  stationary, new scenarios S2.4, S3.7, S3.8, S5.3, S6.2, S8.4, S8.5, S10.2. Gate passed. Waiting for the owner.
- 2026-11-17 18:14 EST Owner approved Feature 004 (instrument cluster UI on simulated data) and asked for the bridge's return path to
  be documented for review. Added: [cluster link](../system/01-architecture.md#cluster-link) (SD17, R30), service
  interlock (SD18, R31), inputs still to be chosen (speed, direction selector), H12, H13, RK14 to RK17, Q11 and Q12.
  The authority value Child is renamed Rider. Planned features renumbered: 004 is the cluster UI, the old 004 to 009
  are now 005 to 010. Feature 003 gains the service interlock for its console jog (S3.9).
- 2026-11-17 18:53 EST Owner's review applied to the system specification: R31 widened to every service movement and renamed
  "Restricted service movement"; R30 gains session binding, increasing ids, no bridge queue and no resumption; new R32
  (visual commissioning feedback, SD20) and R33 (module health, SD21); architecture gains the one-way-to-two-way
  explanation, Calibration procedures (servo setup, linkage reconnection with power removed, linkage calibration,
  provisional calibration, direction verification, final commit), Service movement bounds, Ending a session, and
  Module registry and health; safety gains the no-bypass interlock, the servo-off reaction when no calibration is
  active, H14, and the interlock transit debounce; the verification matrix gets corrected feature numbers and rows for
  the cluster link and module health; the plan gains commissioning views. SD17 and SD18 stay proposed pending final
  review. The link from 02-hardware-interfaces to R31 must change to the new anchor.
- 2026-11-22 Owner answered Q6: the spare ESP32-S3 (same board as B1) becomes the telemetry bridge, wired UART to B1 and wireless to the CrowPanel, both display and bridge on 5 V USB from the logic buck; reason: B1's radio stays for the Xbox controller. Q11 left for the bridge feature. Noted: using the spare as the bridge leaves no spare B1.
