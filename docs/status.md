---
title: Status
summary: What is verified to work in this repository now, with the evidence for each line, kept apart from what is planned.
category: General
audience: Developers
tags: [status, verified, evidence]
order: 4
---

# Status

This page lists what is verified to work now. A line is added or changed in the same pull request that verifies it.
What is planned lives in the specs under [features/](features/), never here.

## Verified

| Area | State | Evidence |
| --- | --- | --- |
| Record check | Verified 2026-09-28 | `test/test_check_record.py`, 35 passed, 0 failed |
| Gate | Verified 2026-09-28 | `bash tools/ci.sh` passed: record check 0 errors, 58 tests, 5 scripts parse |
| Guard hook | Verified 2026-09-28 as a script | 15 commands blocked and 15 let through, `test/test_scripts.py` |
| Session status hook | Verified 2026-09-28 as a script | Open feature printed, released feature skipped, `test/test_scripts.py` |
| Naming script | Verified 2026-09-28 | Names once, refuses a second run, record check passes afterwards |
| Doctor script | Verified 2026-09-28 | Passes with the plugin, fails without it and prints the fix |
| Gate workflow on GitHub | Verified 2026-09-28 | Passed on the first push to `main` |
| Public clone | Verified 2026-09-28 | An anonymous clone passes the gate, 58 tests, and can be named |
| Live potentiometer visualization on the CrowPanel (bench) | Verified 2026-11-17, partly | TP-003 run 3: the owner turned the potentiometer on B1 and saw gauge, raw ADC, voltage and stability follow on the 7-inch display through the one-way workstation bridge, 20 lines/s; stale handling, calibration and fault display not yet exercised |
| B1 bring-up | Verified 2026-11-17 | TP-001 passed: non-actuating bench firmware `7d4ec6f` boots on B1 with 16 MB flash and 8 MB PSRAM; restarts and a 20-minute run clean |

## Not verified

| Area | Why | What would verify it |
| --- | --- | --- |
| Commands, subagents and hooks in a session started from a fresh clone | The scripts and files are tested; a session loading them is not | Clone, open in Claude Code, run `/spec` on a small idea |
| The plugin installing from the private skills repository on another machine | Needs a second account with access | `bash tools/doctor.sh` on that machine |

## Application

Experiment firmware runs on the Jeep: the steering loop, the Xbox controller and propulsion through the RoboClaw
(Features [007](features/007-bench-steering-loop.md) to [010](features/010-bench-propulsion-roboclaw.md)). The Jeep
first drove under drive-by-wire on 2026-11-22, with the parent on the Xbox controller. None of those features has
passed its verification gate yet, so none is listed as verified above; what each one has shown, with its evidence, is
in its [progress log](progress/README.md). How the built system works is in
[Theory of operation](system/09-theory-of-operation.md). The system specification is still under review in
[Feature 002](features/002-system-specification.md), and the product firmware ([Feature 003](features/003-steering-by-wire.md))
is not started.
