---
title: Hardware inventory
summary: The boards on hand, the role assigned to each, how each was identified, and where its factory firmware backup is kept.
category: System
audience: Developers
tags: [system, hardware, inventory, boards, backups]
order: 17
---

# Hardware inventory

This page records the physical boards: what each one is, as read from the board itself, and what it is for. It holds
evidence, not design; the interfaces are owned by [Hardware interfaces](02-hardware-interfaces.md).

Boards are told apart by their MAC address, read with esptool; the owner approved identifying B1 by its verified MAC
in place of a physical label (2026-11-17), and will label the boards physically as well.

## Assignments

Decided by the owner on 2026-11-17 (SD19).

| Label | Board | Role |
| --- | --- | --- |
| B1 | Lonely Binary ESP32-S3 N16R8 | Primary vehicle controller |
| B2 | Lonely Binary ESP32-S3 N16R8 | Telemetry bridge to the instrument cluster |
| B3 | Lonely Binary ESP32-S3 N16R8 | Spare and development testing |
| IC | Elecrow CrowPanel 7.0-inch ESP32-S3 HMI, DIS08070H, hardware V3.0 | Instrument cluster, diagnostics and service interface |

## Identification

Read 2026-11-17 with esptool 4.8.1 `flash_id`, which resets the board into its ROM bootloader, loads esptool's helper
into RAM only, reads, and resets the board back into its own firmware. Nothing was erased or written.

| Label | USB | Chip | Flash | PSRAM | MAC |
| --- | --- | --- | --- | --- | --- |
| B1 | UART connector: CH340 bridge `1a86:7522`. The other connector is the S3's own USB, `303a:1001` | ESP32-S3 (QFN56) rev v0.2, 40 MHz crystal | 16 MB quad (manufacturer 0x46, device 0x4018) | 8 MB embedded | 58:E6:C5:74:37:40 |
| B2 | Not connected yet | | | | |
| B3 | Not connected yet | | | | |
| Spare (to replace B1) | UART connector: CH340 `1a86:7522` | ESP32-S3 (QFN56) rev v0.2, 40 MHz crystal | 16 MB quad (0x46, 0x4018) | 8 MB embedded | 58:E6:C5:74:2D:AC |
| IC | CH340 bridge `1a86:7523` | ESP32-S3 (QFN56) rev v0.2, 40 MHz crystal | 4 MB quad (manufacturer 0xC8, device 0x4016) | 8 MB embedded | 94:A9:90:E9:53:70 |

B1 matches the N16R8 the specification assumes. The CrowPanel is an N4R8 part, as Elecrow documents for this panel.
Its hardware version is **V3.0**, read by the owner from the PCB silkscreen on 2026-11-17 (photographs kept by the
owner).

## Firmware on each board

| Label | Firmware at identification | Notes |
| --- | --- | --- |
| B1 | Factory firmware as shipped (cycles the RGB LED red, green, blue), per the owner; never flashed before | |
| IC | **Not factory firmware.** A touchscreen test application installed earlier, built with PlatformIO on the owner's MacBook Air (environment `crowpanel7`, LovyanGFX, GT911 touch; confirmed by the owner 2026-11-17) | The panel's original factory firmware is **not backed up on this workstation**: no earlier backup, toolchain or project exists here. Whether a factory backup exists depends on the earlier work on the MacBook Air; not yet checked |

## Firmware running now

| Label | Firmware | Since |
| --- | --- | --- |
| B1 | Non-actuating bench firmware `7d4ec6f` (`experiments/bench/`) | TP-001, 2026-11-17 |
| IC | Bench display firmware `cee08da` (`experiments/bench-display/`, Feature 005 touchscreen calibration) | TP-008, 2026-11-18; before it `f69e348` (TP-003, 2026-11-17) |

Both factory or earlier images are restorable from the backups below.

## Firmware backups

Each backup is a full read of the board's flash, taken before anything is written to it. The files stay outside the
repository, in `~/hardware-backups/`, because they may contain stored settings or credentials. A backup counts as
verified when esptool's `verify_flash` reports that the board's flash matches the file (the board computes the digest
of its own flash).

| Label | Content | File | Size | SHA-256 | Verified |
| --- | --- | --- | --- | --- | --- |
| B1 | Factory firmware | `~/hardware-backups/b1-vehicle-controller/2026-11-17-b1-factory-firmware-full-flash.bin` | 16,777,216 bytes | `a979264707e12329db876008406f6451c5b0229ffefd09161493aa66332bb7c7` | Yes, 2026-11-17: `verify OK (digest matched)` |
| Spare 58:e6:c5:74:2d:ac (from the same three-pack; to replace B1) | Factory firmware | `~/hardware-backups/spare-582dac/2026-11-20-spare-582dac-factory-firmware-full-flash.bin` | 16,777,216 bytes | `b35320ba32f4349da641620f54d7c60ea56e57c120dfa51b55fb2000fff7c043` | Yes, 2026-11-20: `verify OK (digest matched)`; read in 1 MB pieces at 115200 |
| IC | Touch-test application (not factory) | `~/hardware-backups/crowpanel-instrument-cluster/2026-11-17-crowpanel-touch-test-app-full-flash.bin` | 4,194,304 bytes | `323047894e0f99e80df2b7bcd77af3df5a102571e830d53d21b63d852dbcbdca` | Yes, 2026-11-17: `verify OK (digest matched)` |

Reading B1's 16 MB through its CH340 failed with corrupt data at 921600 and 460800 baud, and one 1 MB piece stalled
at 460800. It was read in 1 MB pieces (seven at 460800 with retries, nine at 115200 on the first try), joined, and
verified as a whole against the board.

## Board behavior found in testing

| Label | Behavior | Found | Consequence |
| --- | --- | --- | --- |
| B1 | Opening its CH340 (UART connector) serial port restarts the board, even with DTR and RTS released by the program: the firmware reports `POWERON` and its clock restarts | TP-001 steps 3 and 5, 2026-11-17 | Any program that opens this port restarts B1. Harmless on the bench; on the vehicle a console connection must never be able to restart the vehicle controller (RK19) |
| B1 | Its CH340 corrupts long reads from the board above 115200 baud | Backup, 2026-11-17 | Read large images at 115200; uploads at 460800 verified correctly |
| B1 | **Failed: will not power on** (owner, 2026-11-20). Its last report was at 22:24:24 with the loop OFF, no pulse and normal readings; nothing after. It had been driving the servo with the horn attached to the tie rod from 22:01 (TP-010 run 1 record) | 2026-11-20 | Cause not yet known. No board goes back on the same wiring until the cause is found. The replacement is identified, backed up and recorded here before it is flashed |

To restore a board, write its file back from address 0 with esptool `write_flash`. That is a flash, so it happens only
under a reviewed test procedure ([R8](../requirements.md#r8---reviewed-procedures-before-hardware)).
