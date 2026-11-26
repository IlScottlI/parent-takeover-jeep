---
title: Test procedures
summary: Where the reviewed procedures for every bench, wheels-up and ground test live, how one is written and reviewed, and the rule that nothing is flashed or actuated without one.
category: Test Procedures
audience: Developers
tags: [testing, procedures, safety, review]
order: 20
---

# Test procedures

A test procedure (TP) is the written plan for one hardware step: what is connected, what must be true before
starting, each step with its expected result, and when to stop. The rule it enforces is
[R8](../requirements.md#r8---reviewed-procedures-before-hardware): no firmware is flashed to any board of the system
and no actuator is commanded except under a TP the owner has reviewed, for the firmware revision being run. The gate
is described in [Verification](../system/04-verification.md#test-procedure-gate).

## Writing one

1. Copy [the template](_template.md) to `TP-NNN-<name>.md` with the next free number. Numbers are never reused.
2. Fill every section. A step without an expected result is not a step.
3. Leave the status **Draft** and ask the owner to review it.

## Review

The owner reads the TP, corrects it, and changes its status line to **Reviewed** with the date and the firmware
revision it covers. Only then may it run. When the firmware revision changes, the revision line is updated and the
owner re-confirms it before the next run.

## Recording a run

The run is recorded in the feature's progress log: the TP number, the firmware revision, the result of each step, any
deviation, and where captures and recordings are kept. Large captures stay outside the repository.

## Procedures

| TP | For | Status |
| --- | --- | --- |
| [TP-001](TP-001-vehicle-controller-bring-up.md) | Feature 003, E2: flash the non-actuating bench firmware to B1 and confirm it boots | Reviewed 2026-11-17; **passed** 2026-11-17 |
| [TP-002](TP-002-potentiometer-adc-bench.md) | Feature 003, E3 (first part): a potentiometer on B1's ADC, read in the bench monitor | Reviewed 2026-11-17, bench only |
| [TP-003](TP-003-live-sensor-visualization.md) | Owner's bench experiment: B1's potentiometer live on the CrowPanel through a one-way workstation bridge | Approved and run 2026-11-17; working, partly outstanding |
| [TP-008](TP-008-touchscreen-steering-calibration.md) | Feature 005: steering sensor calibration from the CrowPanel touchscreen | Authorized 2026-11-18; run 1 in progress (profile #1 saved by touch) |
| [TP-009](TP-009-bench-web-dashboard.md) | Feature 006: the bench dashboard on the laptop and an offline Android phone | Authorized 2026-11-18; first phone use 2026-11-18, partial; **set aside** by the owner 2026-11-19 |
| [TP-010](TP-010-bench-steering-loop.md) | Feature 007: the bench steering loop with the servo, the lower potentiometer closing the loop | **Draft, awaiting the owner's review**; nothing flashed |
| [TP-011](TP-011-phase-1-xbox-bench-control.md) | Feature 008: Phase 1 Xbox control, the relay board and a small bench motor, the Jeep's rear motors disconnected | **Draft, awaiting the owner's review**; Part A needs no firmware; the rest needs firmware not yet built |

Feature 003 reserves TP-004 to TP-007 for its own steps. TP-003, TP-008, TP-009 and TP-010 are the owner's bench
experiments.

## Next bench session

The bench is left as it was: B1 running `7d4ec6f` with the kit potentiometer wired (no pull-down, no capacitor); the
CrowPanel running `cee08da` (Feature 005); both on the workstation's USB; the upper sensor's saved profile in
`~/.local/share/powerwheels-bench/`. To resume:

1. Plug both boards in. If the udev rule is not installed, grant access after each plug-in:
   `sudo setfacl -m u:$USER:rw /dev/ttyUSB0 /dev/ttyUSB1`.
2. From the repository root: `bash tools/bench/bench.sh start`. It finds both boards, starts the bench service in the
   background and prints the dashboard addresses; the CrowPanel shows LIVE within 2 s. `bash tools/bench/bench.sh
   status` and `stop` do what they say. For the phone with no internet, see [TP-009](TP-009-bench-web-dashboard.md).

**Priority since 2026-11-19 (owner):** the steering loop, [TP-010](TP-010-bench-steering-loop.md), once the owner has
reviewed it and chosen the servo supply. It adds the lower potentiometer on GPIO2 and the servo on GPIO14 (horn free,
separate supply); the drive motors, motor controller and vehicle battery stay disconnected. The work below is not
dropped, but comes after it.

Before TP-010, in order, with no actuator, motor, motor controller or vehicle battery connected:

| # | Procedure | Remaining work |
| --- | --- | --- |
| 1 | TP-002 run 1a | Step 2 (note where saturation starts), formal step 3 (60 s still), steps 4 to 8 (refused capture, captures, position, reversed and failed validations), step 10, step 11 without the pull-down |
| 2 | TP-003 | Steps 6, 8, 9 on the display alongside TP-002, then 10 to 15: stop and restart the bridge, unplug and replug B1, B1 reset, open wiper, 10-minute run with the display's memory figures |
| 3 | TP-002 run 1b | USB unplugged: fit the 47 kΩ pull-down; repeat step 3, then steps 9 and 11 (the RK18 broken-ground characterization) |
| 4 | TP-002 run 1c (proposed) | Fit the 0.1 µF capacitor (+ to GPIO1); repeat step 3 to measure the filter's effect on noise |
| 5 | TP-002 variant B | When the steering potentiometers arrive: the full procedure with the proposed circuit |

