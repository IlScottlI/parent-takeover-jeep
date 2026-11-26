---
title: "TP-003: Live sensor visualization"
summary: Show B1's potentiometer readings live on the CrowPanel V3.0 through a temporary one-way workstation bridge, with live diagnostics and module health, and prove stale-data handling, recovery and the absence of any command path; bench only.
category: Test Procedures
audience: Developers
tags: [testing, procedure, bench, visualization, module-health, crowpanel]
order: 3
---

# TP-003: Live sensor visualization

**Status:** Approved by the owner 2026-11-17 for flashing and running, with no further approval gates for this bench
experiment. Run the same evening: **live visualization working and verified by the owner**; several acceptance
scenarios are still outstanding (see [Run record](#run-record)).
**Feature:** none. This is the owner's bench experiment, separate from Feature 004, which stays simulated-only. It
serves [R32](../requirements.md#r32---visual-commissioning-feedback) and, for the bench,
[R33](../requirements.md#r33---module-health-diagnostics). **Level:** Bench, no actuator.

## Revisions

| Part | Revision | Built or run with |
| --- | --- | --- |
| CrowPanel bench display firmware | **`f69e348`** (`experiments/bench-display/`), after `787bb2c` and `eee15c4` in the same run (see [Run record](#run-record)) | `~/.venvs/powerwheels/bin/pio run -d experiments/bench-display -e bench-display` |
| Workstation bench bridge | `b004b7d` in the run; later revisions add a line-buffered log, corrected key help and `resume_bench.sh` (`tools/bench/`) | `bash tools/bench/resume_bench.sh` |
| B1 bench firmware | `7d4ec6f`, flashed by TP-001; not reflashed here | |

A change to any of these revisions needs this table updated and the owner's re-confirmation before the run.

## Purpose

Turn the potentiometer wired to B1 and watch the reading move on the 7-inch display, live, with its diagnostics and the
health of every module in the path:

```text
potentiometer -> B1 (bench firmware) -> USB -> workstation bench bridge -> USB -> CrowPanel (bench display)
```

The workstation bridge is temporary. It is not the B2 telemetry bridge, and the display labels it so. It owns B1's
port and never writes to it; the display receives and never sends a command. Nothing in this procedure can move
anything, and nothing in it validates the potentiometer circuit, the display or the vehicle for use.

## Hardware compatibility

| Item | Value | Source |
| --- | --- | --- |
| Display | Elecrow CrowPanel 7.0-inch ESP32-S3 HMI, DIS08070H, **hardware V3.0** | Owner, from the PCB silkscreen, 2026-11-17, with photographs kept by the owner |
| Chip | ESP32-S3 (QFN56) rev v0.2, 4 MB quad flash, 8 MB embedded PSRAM, MAC suffix E9:53:70 | esptool `flash_id`, 2026-11-17 ([inventory](../system/07-hardware-inventory.md#identification)) |
| Build settings | Quad flash, octal PSRAM (`qio_opi`), 4 MB, `huge_app.csv` (3 MB application) | Elecrow's V3.0 PlatformIO example and board file |
| RGB panel | Data pins 15, 7, 6, 5, 4, 9, 46, 3, 8, 16, 1, 14, 21, 47, 48, 45; DE 41, VSYNC 40, HSYNC 39, PCLK 0; HSYNC porches 40, 48, 40; VSYNC porches 1, 31, 13; polarities 0; PCLK active negative | Elecrow's V3.0 example `LVGL_Arduino7.0.ino` ([repository](https://github.com/Elecrow-RD/CrowPanel-7.0-HMI-ESP32-Display-800x480)) |
| Pixel clock, draw buffer, flush | **15 MHz**; one 51,200-byte LVGL draw buffer in internal RAM; `pushImageDMA` | Elecrow's older V3.0 example `crowpanel-esp32-7.0.ino`, same LovyanGFX generation. The newer example's 24 MHz with PSRAM draw buffers streaked on this firmware (run 1) |
| Panel reset | PCA9557 I/O expander at I2C 0x18 on GPIO19 and GPIO20: all outputs, IO0 and IO1 low, 20 ms, IO0 high, 100 ms, IO1 input | Same example and Elecrow's bundled PCA9557 library |
| Backlight | GPIO2 driven high | Same example |
| Touch | GT911 present but **not started**; the bench display takes no input | Design choice for this procedure |
| Serial | UART0 through the panel's CH340, 115200 baud | The board's USB port |
| Earlier working project | The `crowpanel7` touch-test project on the owner's MacBook Air | **Cross-check pending**: to be compared once the owner enables read-only access; any difference changes the firmware revision and returns this procedure for review |

**Differences from Elecrow's example**, kept deliberately and to be watched in step 3: this firmware uses the upstream
libraries the rest of the project uses (Arduino-ESP32 2.0.17 via PlatformIO `espressif32@6.9.0`, LovyanGFX 1.1.16,
LVGL 9.2.2) where Elecrow's example uses Arduino-ESP32 3.3.8, LovyanGFX 1.2.25 and LVGL 9.1.0; and it renders in
partial strips copied into LovyanGFX's frame buffer, where Elecrow's example renders whole frames into buffers it
swaps at VSYNC with a function the upstream library does not have. The panel settings themselves are Elecrow's,
unchanged. A wrong setting shows as stripes, colors swapped or a rolling image, which is an abort condition.

## Backup and restoration

| Item | Value |
| --- | --- |
| What is on the CrowPanel now | The touch-test application from the earlier work. **Not factory firmware** |
| Backup | `~/hardware-backups/crowpanel-instrument-cluster/2026-11-17-crowpanel-touch-test-app-full-flash.bin`, 4,194,304 bytes |
| SHA-256 | `323047894e0f99e80df2b7bcd77af3df5a102571e830d53d21b63d852dbcbdca` |
| Verified | Yes, 2026-11-17, esptool `verify_flash`: `verify OK (digest matched)` |
| Factory firmware | Not backed up on this workstation; whether a copy exists on the MacBook Air is part of the pending cross-check |

**Restore** the touch-test application (a flash, covered by this procedure's review), from the repository root:

```bash
~/.venvs/powerwheels/bin/esptool.py --port PORT_IC write_flash 0 \
  ~/hardware-backups/crowpanel-instrument-cluster/2026-11-17-crowpanel-touch-test-app-full-flash.bin
~/.venvs/powerwheels/bin/esptool.py --port PORT_IC verify_flash 0 \
  ~/hardware-backups/crowpanel-instrument-cluster/2026-11-17-crowpanel-touch-test-app-full-flash.bin
```

If the panel ever fails to start or to accept an upload, its ROM bootloader is still reachable: hold BOOT while
plugging in USB, then run the restore. The ROM bootloader cannot be overwritten by an application flash.

## Communication and data freshness

**Direction.** B1 to the bridge, then the bridge to the display. The bridge never writes to B1 (its B1 reader has no
write path, checked in the gate). The display transmits only its boot log, which the bridge reads and discards.

**Lines from the bridge to the display.** ASCII, one per line, ending in `*` and two hex digits: the XOR of every
character before the `*`. The display drops any line whose checksum, field count or length (over 255 bytes) is wrong,
and counts it as bad.

| Line | Rate | Carries |
| --- | --- | --- |
| `P` reading | 20 per second | Sequence number; age of B1's latest reading; raw ADC mean, min and max of its 50 ms window; millivolts; rail (if wired); bench position in tenths of a percent, or `-` when not calibrated; stable; peak-to-peak noise; standard deviation; signal state; B1's update rate; min and max observed this session; calibration state (NOT_CALIBRATED or BENCH_CAL_HOST_ONLY) |
| `M` module | Once per second per module | Module id, state, firmware, uptime, age, rate, errors, restarts, reset reason; `-` for anything not observed |

**Freshness rules on the display.**

| Condition | Display |
| --- | --- |
| No `P` line received since start | WAITING FOR BRIDGE; values `--` |
| Last `P` line more than 500 ms ago | NO DATA - BRIDGE (red); amber stale banner; every value `--`; gauge hidden; the graph stops |
| `P` lines arriving but B1's reading older than 500 ms | NO DATA - B1 (amber); the same stale treatment |
| Fresh data again | LIVE (green) on the next valid line, with no restart |

Old readings are never shown as current. Bench calibration lives only in the bridge's memory: quitting the bridge
discards it, and the display returns to RAW - not calibrated.

## Module health indicators

| Module | Shown as | State rules | Fields |
| --- | --- | --- | --- |
| B1 vehicle controller (bench firmware) | Observed by the bridge | ONLINE: reading at most 500 ms old. STALE: up to 3 s. OFFLINE: older, or its port is gone. UNKNOWN: nothing received yet | Firmware revision and reset reason from B1's identity lines; uptime from B1's clock; age; rate; malformed lines; restarts (B1's clock going back) |
| Workstation bench bridge (temporary, not B2) | Reported by the bridge about itself | ONLINE while it sends | Bridge revision, uptime, lines per second, display port errors |
| B2 telemetry bridge | Fixed | NOT INSTALLED: not part of this test; raises no fault | none |
| CrowPanel (this display) | Measured locally | ONLINE | Firmware revision, uptime, good and bad lines, free internal heap, free PSRAM, LVGL memory use |

On the display, a module whose `M` line has not arrived for 3 s is shown UNKNOWN, not with its last values. These
indicators report what is observed; none of them says the system is healthy or safe.

## Resource use

| Resource | At build (`787bb2c`) | At run |
| --- | --- | --- |
| Application flash | 683,149 of 3,145,728 bytes (21.7 %) | |
| Internal RAM, static | 218,316 of 327,680 bytes (66.6 %), of which 196,608 is LVGL's memory pool | Free heap and minimum free heap from the boot log and the module row, recorded in step 3 and after step 15 |
| PSRAM | LovyanGFX frame buffer 768,000 bytes and two LVGL draw buffers of 76,800 bytes, about 0.9 MB of 8 MB | Free PSRAM recorded in steps 3 and 15 |
| LVGL memory pool | | Use in percent, recorded in steps 3 and 15; it must not grow steadily over step 15 |

## Acceptance scenarios

| # | Scenario | Step |
| --- | --- | --- |
| 1 | The reading updates visibly as the potentiometer turns | 5 |
| 2 | Left, center and right correspond to the captured bench calibration | 8 |
| 3 | Raw ADC and voltage on the display agree with the bridge's terminal | 6 |
| 4 | Stability responds to movement and stillness | 7 |
| 5 | Saturation and detectable sensor faults are shown | 9, 13 |
| 6 | Stale data is identified when readings stop | 10, 12 |
| 7 | The display recovers when valid communication resumes | 11, 12, 14 |
| 8 | Stale measurements are not presented as current | 10, 12 |
| 9 | The display cannot issue vehicle-control commands | 16 |
| 10 | Module health shows each module's observed state through bridge loss, B1 loss, B1 restart and recovery, with B2 not installed and no fault for it | 4, 10 to 14 |

## Run record

Run on 2026-11-17 with the owner at the bench. Evidence in `~/bench-logs/2026-11-17-tp003/` (bridge logs, boot logs,
two videos), hashed in `~/bench-logs/MANIFEST-2026-11-17.sha256`.

**Preconditions at the run.** The owner approved flashing and waived the remaining gates for this bench experiment:
TP-002 had passed step 1 only (not steps 1 to 5), and the MacBook Air cross-check had not been done. Confirmed before
flashing: the CrowPanel backup's SHA-256 matched the verified record; `flash_id` showed the CrowPanel's MAC; revisions
clean; hardware V3.0.

| Run | Display firmware | Result |
| --- | --- | --- |
| 1 | `787bb2c` (24 MHz, PSRAM draw buffers, `pushImage`) | Flashed, `Hash of data verified` ×4; booted (heap 160 KB, PSRAM 7.46 MB free). Data reached the display (LIVE chip, raw about 1369 readable) but the image had heavy horizontal streaks and smearing: **abort** under this procedure. Owner's video kept |
| 2 | `eee15c4` (15 MHz, internal-RAM draw buffer, `pushImageDMA`, receive buffer sized before start) | Clean, steady image: title, LIVE, raw 1359, 1175 mV, STABLE, 0.49 % p-p, 20.0 Hz, NOT_CALIBRATED, gauge. Two layout defects: module rows overlapped, long values clipped. Owner's video kept |
| 3 | `f69e348` (layout fix) | **Working.** The owner turned the potentiometer and confirmed the gauge, raw ADC, voltage and stability respond correctly on the display. The bridge ran 921 s at 20.0 lines/s, largest gap 0.06 s, raw covering 0 to 4095 (0 to 3179 mV) |

**Resource use at run 3** (`f69e348` boot log): free internal heap 108,784 bytes (minimum 103,656) after the internal
draw buffer; free PSRAM 7,617,835 bytes. Build: flash 21.7 %, static internal RAM 66.6 %.

| # | Scenario | State |
| --- | --- | --- |
| 1 | Reading updates visibly as the potentiometer turns | **Verified** (owner, run 3; video run 2; logs) |
| 2 | Left, center, right match the bench calibration | Outstanding: no captures made |
| 3 | Display agrees with the bridge terminal | **Verified at one point**: 1359 and 1175 mV on both (run 2 video frame and bridge screen); comparison at three positions outstanding |
| 4 | Stability responds to movement and stillness | **Verified** (owner; video shows MOVING and STABLE) |
| 5 | Saturation and detectable faults shown | Partly: the logs show both ends saturating (0 and 4095); the owner did not report the red SATURATED state; the open-wiper fault is outstanding |
| 6 | Stale data identified when readings stop | Outstanding as a deliberate step (the bridge was stopped twice for reflashing, unobserved) |
| 7 | Recovery when communication resumes | Outstanding as a deliberate step |
| 8 | Stale measurements not shown as current | Outstanding as a deliberate step |
| 9 | No command path from the display | **Verified by inspection**: the gate's `test/test_display_frame.py` passes; the bridge never writes to B1 |
| 10 | Module health through loss, restart and recovery | Partly: modules shown with observed states (owner, run 3); loss, B1 restart and recovery not yet exercised |

Steps not yet run: 6 (three-point comparison), 8 (captures), 9 (red SATURATED observed), 10 to 15, and the step 3
memory figures from the display's own row after a long run.

## Setup

| Item | State |
| --- | --- |
| Rider | Not applicable: bench only |
| B1 | Running `7d4ec6f` after TP-001, wired to the kit potentiometer as in TP-002 variant A, USB to the workstation on its UART connector |
| CrowPanel | On the bench, USB to the workstation; nothing else connected to it |
| Links between boards | None. The two boards share nothing but the workstation's USB |
| Servo, motors, motor controller, battery | None connected or nearby |

## Preconditions

- [ ] This procedure's status is Reviewed for the revisions above.
- [ ] TP-001 passed on B1; TP-002 steps 1 to 5 passed with the kit potentiometer.
- [ ] The CrowPanel backup above is verified, and the restore commands have been read.
- [ ] esptool `flash_id` on `PORT_IC` shows MAC suffix E9:53:70 (the CrowPanel), not B1's 74:37:40.
- [ ] `git status --short experiments/bench-display tools/bench` prints nothing, and `git log -1 --format=%h --
      experiments/bench-display` prints `787bb2c`.
- [ ] The MacBook Air cross-check is recorded, or the owner has decided to proceed without it.

## Steps

`PORT_B1` and `PORT_IC` are found with `ls -l /dev/serial/by-id/` and confirmed by MAC suffix. `BRIDGE` is
`~/.venvs/powerwheels/bin/python tools/bench/bench_bridge.py --b1 PORT_B1 --display PORT_IC --log <file outside the
repository>`.

| # | Action | Expected result | Result |
| --- | --- | --- | --- |
| 1 | `~/.venvs/powerwheels/bin/pio run -d experiments/bench-display -e bench-display` | SUCCESS; flash 21.7 %, RAM 66.6 % | |
| 2 | `~/.venvs/powerwheels/bin/pio run -d experiments/bench-display -e bench-display -t upload --upload-port PORT_IC` | Written, `Hash of data verified`, panel restarts | |
| 3 | Look at the display with no bridge running; record the boot log's free heap and PSRAM from `--raw` capture if taken | A clean image with no stripes or color errors; title and the no-actuators line; WAITING FOR BRIDGE; values `--`; B1 and bridge UNKNOWN; B2 NOT INSTALLED; the display ONLINE, firmware `787bb2c`, with heap, PSRAM and LVGL figures | |
| 4 | Start `BRIDGE` | B1 restarts once as the bridge opens its port (RK19, found in TP-001; expected and recorded, not a fault of this procedure): its reset reason reads POWERON. Within 2 s: LIVE, about 20 Hz; B1 ONLINE with firmware `7d4ec6f`; the bridge ONLINE; the gauge shows the raw reading with "RAW - not calibrated" and no percentage | |
| 5 | Turn the knob slowly end to end | Gauge, raw value and graph follow without visible lag; observed min and max widen | |
| 6 | Hold the knob still at three positions; compare the display with the bridge terminal | Raw ADC and voltage agree within one update | |
| 7 | Hold still, then turn continuously | STABLE when still, MOVING while turning | |
| 8 | In the bridge terminal capture `l`, `c`, `r` as in TP-002 step 5 | BENCH_CAL_HOST_ONLY and a percentage; about −100, 0 and +100 at the captured points; BEYOND CAPTURED LIMIT outside them | |
| 9 | Turn to each end (variant A without end resistors) | SATURATED in red at an end that saturates | |
| 10 | Quit the bridge (`q`) | Within 0.5 s: NO DATA - BRIDGE, stale banner, every value `--`; within 3 s the B1 and bridge rows show UNKNOWN | |
| 11 | Start `BRIDGE` again | B1 restarts once as its port opens (RK19); then LIVE without touching the display; RAW - not calibrated (bench calibration was discarded) | |
| 12 | Unplug B1's USB for 5 s, then plug it back | NO DATA - B1 while the bridge row stays ONLINE; B1 STALE, then OFFLINE; on reconnection LIVE and B1 ONLINE, restarts counted | |
| 13 | Unplug B1's USB, make the TP-002 step 9 open-wiper change, plug USB in | SATURATED LOW in red. Undo the change with USB unplugged | |
| 14 | Press B1's RST button | A brief NO DATA - B1, then LIVE; restarts up by one; reset reason shown | |
| 15 | Leave everything running 10 minutes; then record heap, PSRAM and LVGL figures from the display | No NO DATA except where caused; bad lines at or near 0; heap and LVGL use steady | |
| 16 | Inspection: `test/test_display_frame.py` passes in the gate (no write path from the bridge to B1; no serial output from the display after boot). Touch the screen | Gate passes; touching does nothing | |

## Abort

Unplug both USB cables and record what happened if:

- either board gets warm;
- the display shows stripes, swapped colors or a rolling image for more than a few seconds;
- the upload fails; do not retry more than once, then restore from the backup or stop and report;
- B1 restarts at any time other than when the bridge opens its port (the one restart per opening is expected, RK19);
- anything happens that the expected results do not describe.

## Evidence

The bridge log, the boot-log capture, photographs or a short video of steps 3 to 14, and notes stay outside the
repository. The [Feature 003 progress log](../progress/003-steering-by-wire.md) records, under TP-003, each step's
result, the revisions, the resource figures and where the evidence is kept.
