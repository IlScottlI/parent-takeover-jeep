---
title: "TP-001: Vehicle controller bring-up"
summary: Flash the non-actuating bench firmware to the bare vehicle controller board B1 and confirm it boots with its flash, PSRAM, console and restart behavior as expected; bench, nothing wired to any pin.
category: Test Procedures
audience: Developers
tags: [testing, procedure, feature-003, bring-up, esp32-s3]
order: 1
---

# TP-001: Vehicle controller bring-up

**Status:** Reviewed by the owner, 2026-11-17, for firmware revision `7d4ec6f`, subject to completing the
preconditions below. Scope at approval: bench only, USB power only, nothing attached to any GPIO, no servo, drive
motors, motor controller or vehicle battery. **Run 2026-11-17: PASSED**, all seven steps (results below).
**Feature:** [Feature 003](../features/003-steering-by-wire.md), Step 0, experiment E2. **Level:** Bench, no actuator.
**Firmware revision:** `7d4ec6f` (`experiments/bench/`), built with
`~/.venvs/powerwheels/bin/pio run -d experiments/bench -e bench` from the repository root.

## Purpose

Prove, on the real board, what E2 needs before any steering work: the board is an ESP32-S3 with 16 MB flash and 8 MB
PSRAM, the toolchain's image boots on it, the console works, and the board restarts cleanly. Also prove the path back:
the factory firmware is backed up and verified first.

## Setup

| Item | State |
| --- | --- |
| Rider | Not applicable: bench only, nowhere near the vehicle |
| Board | B1 only, on the bench, on a non-conductive surface |
| Pins | Nothing connected to any pin. No jumper wires |
| Servo, motors, motor controller, battery | None connected or nearby |
| Power | USB only, from the workstation, on B1's UART connector (CH340) |
| Instruments | The workstation; the bench monitor |

## Preconditions

- [ ] This procedure's status is Reviewed for firmware revision `7d4ec6f`.
- [ ] B1's factory flash backup is listed as verified in the [hardware inventory](../system/07-hardware-inventory.md#firmware-backups).
- [ ] esptool `flash_id` on the port shows B1's MAC (58:E6:C5:74:37:40) from the inventory. The owner approved this
      identification by verified MAC in place of a physical label, 2026-11-17.
- [ ] `git log -1 --format=%h -- experiments/bench` prints `7d4ec6f` and `git status --short experiments/bench` prints
      nothing.
- [ ] Only B1 is on the port the commands below name (find it with `ls -l /dev/serial/by-id/`).

## Steps

`PORT` is B1's port, for example `/dev/ttyUSB1`. Commands run from the repository root.

| # | Action | Expected result | Result |
| --- | --- | --- | --- |
| 1 | `~/.venvs/powerwheels/bin/pio run -d experiments/bench -e bench` | `SUCCESS`; RAM about 6 %, flash about 4 % | **Pass.** RAM 5.8 %, flash 4.3 % |
| 2 | `~/.venvs/powerwheels/bin/pio run -d experiments/bench -e bench -t upload --upload-port PORT` | esptool writes the bootloader, partition table and application, reports `Hash of data verified` for each, and resets the board | **Pass.** Four regions written at 460800 baud, each `Hash of data verified` |
| 3 | `~/.venvs/powerwheels/bin/python tools/bench/pot_monitor.py --port PORT --raw`, then type nothing for 5 s | Within 2 s: `I,fw_rev,7d4ec6f`, `I,chip,ESP32-S3 ...`, `I,flash_bytes,16777216`, `I,psram_found,yes`, `I,psram_bytes` above 8,000,000, `I,mac_suffix` matching the inventory, `I,reset_reason,...`; then `D,...` lines about 20 per second | **Pass.** fw `7d4ec6f`; ESP32-S3 rev 0, 2 cores; flash 16,777,216; PSRAM found, 8,386,279; MAC suffix 74:37:40; POWERON; 18.6 lines/s in a window that included boot |
| 4 | Stop the monitor. Press B1's RST button once, start the monitor in raw mode again | The identity lines appear again with a reset reason (record which) | **Pass.** Restart at 20:21:58, reset reason POWERON (how the S3 reports its EN button); data gap 0.55 s during the restart |
| 5 | Start the monitor without `--raw` and press `R` | `software restart requested`, then identity with `reset_reason,SOFTWARE` (press `i` to show it) | **Pass.** `software restart requested`, then `reset_reason,SOFTWARE` |
| 6 | Unplug USB for 5 s and plug it back in; start the monitor | Identity with `reset_reason,POWERON` | **Pass.** Port lost at 20:22:10; B1 booted from USB power (its clock read 12.5 s when the port could be reopened, after the owner restored access); the reopening restarted it again (RK19); POWERON |
| 7 | Leave the monitor running 10 minutes | `D` lines continue without a gap longer than 0.5 s (the monitor never shows NO DATA); no restart appears | **Pass.** 20-minute run: 23,993 lines at 20.0/s, largest gap 0.10 s, no restart after the opening |

The `D` values in this procedure are meaningless, because GPIO1 and GPIO7 are not connected. Only their rate matters.

## Abort

Unplug the USB cable at once and record what happened if:

- the board gets warm to the touch, smells, or shows a light it did not show before;
- the upload fails partway; do not retry more than once, and then stop and report;
- the board restarts on its own repeatedly.

## Restore

Only if the owner decides to return B1 to its factory firmware (this is a flash, covered by this procedure's review):
`~/.venvs/powerwheels/bin/esptool.py --port PORT write_flash 0 <B1 backup file from the inventory>`.

## Findings during the run

Opening B1's CH340 port restarts the board even with DTR and RTS released (RK19). Steps 3 and 5 therefore see a
POWERON identity on every opening; the expected results still hold.

## Deviations

- Steps 3, 5 and 7 used a capture script in place of the monitor's interactive keys (same port settings, same `r`
  command), because the agent's shell has no interactive terminal.
- Step 7 ran before steps 4 and 6, during an earlier watch in which the owner was away.
- After step 6's replug, the port's access permission had to be granted again (`setfacl`), delaying the reopen by
  about 2.5 minutes; the board was running throughout.

## Evidence

The console output of steps 3 to 6 is saved outside the repository; the
[Feature 003 progress log](../progress/003-steering-by-wire.md) records each step's result, the firmware revision and
where the output is kept. The inventory's B1 row gains the identity values the firmware printed.
