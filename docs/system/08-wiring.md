---
title: Wiring
summary: The wiring of the Power Wheels Jeep as built on 2026-11-23, with a full wiring diagram, a power diagram, a signal diagram, a wire-by-wire table for the vehicle controller B1, and the wiring still planned.
category: System
audience: Developers
tags: [system, wiring, diagram, power, pins, esp32-s3, servo, potentiometer, pedal, roboclaw, motors, raspberry-pi]
order: 18
---

# Wiring

This page shows how the Jeep is wired on 2026-11-23, after the first drives under drive-by-wire
([Feature 010](../progress/010-bench-propulsion-roboclaw.md)), and what is still planned. It is the as-built record.
[Hardware interfaces](02-hardware-interfaces.md) owns the target design and the full pin plan;
[TP-010](../test-procedures/TP-010-bench-steering-loop.md#wiring) owns the checks made on each steering wire before it
was connected. How the parts work together is in [Theory of operation](09-theory-of-operation.md).

> **Experimental prototype, not safety-certified.** Pulling the servo fuse or opening the servo switch is the real
> steering stop: the servo holds its position when its pulses stop. Opening the cut-off switch is the real propulsion
> stop. The rules for every test are in [Safety](03-safety.md) and the test procedures.

Each line in the diagrams and tables is marked **Built** (wired and in use), **Partly built** or **Planned**
(decided, not wired). Re-check a wire against the vehicle before relying on this page: update the page, the
diagram's generator and the diagram in the same change that moves a wire.

## Wiring diagram

![Wiring diagram of the Jeep as built on 2026-11-23](assets/wiring.svg)

The diagram is generated: `python3 tools/wiring_diagram.py docs/system/assets/wiring.svg`. Solid lines are built,
dashed lines are planned, the dotted line is a radio link. A hop is a crossing and a dot is a joint. Wire colors are
the real ones where they are recorded below; otherwise red is a supply and black a ground.

## Parts

| Part | What it is | Where |
| --- | --- | --- |
| B1 | Vehicle controller: Lonely Binary ESP32-S3 N16R8 in a screw-terminal breakout board | In the Jeep |
| Display | Instrument cluster: Elecrow CrowPanel 7.0-inch, DIS08070H, hardware V3.0 | Mounted in the dash |
| Steering servo | DSServo DS51150, 150 kg·cm, 12 V version, metal clamping horn on the tie rod | Front axle |
| Steering wheel potentiometer | "Upper": Tokyo Cosmos RV24YN20S B103 (10 kΩ) | Steering column |
| Front wheel potentiometer | "Lower": Tokyo Cosmos RV24YN20S B103 (10 kΩ) | On top of the steering knuckle |
| Accelerator pedal | Hall effect, three wires | Floor |
| Servo regulator | Step-down module marked HW-920 | Servo branch |
| Motor controller | RoboClaw 2x30A (BasicMicro IMC413), firmware v4.4.8, packet serial at address 0x80, 115200 baud | Mounted in the Jeep; drives both rear motors |
| Rear motors | The two stock motors: M1 left rear, M2 right rear | Rear axle |
| Parent remote | Xbox Series controller | Handheld, Bluetooth LE to B1 |
| On-board host | Raspberry Pi 4 Model B running the bench service ([Feature 010](../features/010-bench-propulsion-roboclaw.md) D20) | Rides on the Jeep; B1 and the display plug into it by USB |
| Power bank | Anker Prime 26,250 mAh | Rides on the Jeep; 5 V for the on-board host |
| Bench PC | Laptop running the same bench service | Beside the Jeep on the bench, in place of the on-board host |

## Power diagram

```mermaid
flowchart LR
  BAT["12 V battery<br/>10.5 to 14.4 V"]
  BAT -->|"Built: + , 12 AWG"| F2["Fuse 30 A<br/>slow-blow"]
  F2 --> CUT["Cut-off switch<br/>(the propulsion stop)"]
  CUT -->|"Built: B+"| RC["RoboClaw 2x30A"]
  BAT -->|"Built: −, B−"| RC
  RC -->|"Built: M1A red, M1B black"| M1["Left rear motor"]
  RC -->|"Built: M2A light blue, M2B orange"| M2["Right rear motor"]
  BAT -->|"Built: +"| F1["Fuse 7.5 A<br/>at the battery"]
  F1 --> SW1["Servo switch<br/>(the steering stop)"]
  SW1 --> REG["Servo regulator<br/>HW-920 step-down"]
  REG -->|"Built: about 11.2 V"| SERVO["Steering servo<br/>red +, black −"]
  REG ---|"Built: one common ground wire"| B1["B1<br/>vehicle controller"]
  BANK["Power bank"] -->|"Built: USB-C 5 V"| HOST["On-board host<br/>Raspberry Pi 4"]
  HOST -->|"Built: USB"| B1
  HOST -->|"Built: USB"| DISP["Display<br/>CrowPanel 7-inch"]
  B1 -->|"Built: 3V3"| POTS["Both potentiometers"]
  B1 -->|"Built: 5 V"| PED["Accelerator pedal"]
  BAT -.->|"Planned: fuse about 2 A"| BUCK["Logic buck<br/>12 V to 5 V, 3 A"]
  BUCK -.->|"Planned"| HOST
```

| Branch | From | Through | To | State |
| --- | --- | --- | --- | --- |
| Motor controller feed + | Battery + | 12 AWG, a 30 A slow-blow fuse and the cut-off switch on the positive side | RoboClaw B+ | Built. The fuse went from 25 A to 30 A when the feed was found to be 12 AWG (D12) |
| Motor controller feed − | Battery − | 12 AWG, direct | RoboClaw B− | Built. Never broken while B1 or a USB cable is attached to the RoboClaw's logic |
| Left rear motor | RoboClaw M1A, M1B | Red on M1A, black on M1B | Left rear motor | Built (D10) |
| Right rear motor | RoboClaw M2A, M2B | Light blue on M2A, orange on M2B | Right rear motor | Built (D10). The motor is mounted mirror-image, so its leads are swapped to make positive duty forward |
| Servo + | Battery + | 7.5 A inline fuse at the battery, then the servo switch, then the servo regulator IN+ | Servo red | Built |
| Servo − | Battery − | Servo regulator IN−, OUT− | Servo black | Built |
| Common ground | Servo regulator OUT− | One wire | B1 GND | Built. Without it the servo pulse has no reference |
| Host supply | Power bank | USB-C | On-board host | Built 2026-11-23. The Pi 4 needs a real 5 V 3 A supply with both boards on its USB: a Pi 3 browned out on a phone supply, and the Pi 4 did until its supply was changed |
| B1 supply | On-board host (or the bench PC) | USB cable to B1's UART connector | B1 | Built |
| Display supply | On-board host (or the bench PC) | USB cable | Display USB-C | Built |
| Logic 5 V | Battery +, after the main switch | A fuse of about 2 A, then a 12 V to 5 V buck rated 3 A | The on-board host, or the display and B1 | Planned |

Rules for the power wiring:

- The servo's plus wire never touches B1's 3V3 or 5V pins. The servo is never fed from B1 or straight from the
  battery.
- The servo branch is taken at the battery, never from the stock selector or pedal wiring.
- The servo regulator's output was measured at 11.16 to 11.21 V with 12.78 to 12.86 V in on 2026-11-20, and its
  adjuster had no effect at that point. The servo is rated 10 to 12.6 V (from its listing). A regulator that holds
  its output across the battery's range is still to be chosen
  ([Hardware interfaces: power](02-hardware-interfaces.md#power)).
- The RoboClaw is switched off at the cut-off switch, positive first. The negative is never broken while B1's ground
  or a USB cable is attached to the RoboClaw, or the motor current could return through the logic ground.
- B1's 3.3 V regulator needs about 4.4 V in. On a sagging USB 5 V the potentiometers' supply drops with it and every
  steering reading is low: calibrations made on the Pi 3's sagging supply were 10 to 13 % off. Calibrate only on a
  clean 5 V.
- The logic buck is separate from the servo regulator, so a servo stall cannot reset B1 or the display.
- A buck and a host must never both feed the same board's 5 V: use a power-only lead from the buck and unplug the
  host's cable, or a data-only adapter on the host's cable.
- All grounds meet at one point near the battery negative.

## Signal diagram

```mermaid
flowchart LR
  UP["Steering wheel pot<br/>(upper)"] -->|"Built: wiper, 1 kΩ, GPIO1"| B1
  LO["Front wheel pot<br/>(lower)"] -->|"Built: wiper, 1 kΩ, GPIO2"| B1
  PED["Accelerator pedal"] -->|"Built: 10 kΩ / 22 kΩ divider, GPIO4"| B1
  XB["Xbox controller"] -->|"Built: Bluetooth LE"| B1
  B1["B1<br/>vehicle controller"] -->|"Built: GPIO14, 1 kΩ, servo white"| SERVO["Steering servo"]
  SERVO -.->|"tie rod turns the wheels"| LO
  B1 -->|"Built: GPIO17 TX to S1"| RC["RoboClaw 2x30A"]
  RC -->|"Built: S2 to GPIO10 RX"| B1
  B1 <-->|"Built: USB serial, 115200"| HOST["On-board host<br/>bench service"]
  HOST <-->|"Built: USB serial"| DISP["Display"]
  SHIFT["Stock shifter"] -.->|"Planned: GPIO11, GPIO12"| B1
  B1 -.->|"Planned: UART, GPIO15 / 16"| BR["Telemetry bridge<br/>spare ESP32-S3"]
  BR -.->|"Planned: ESP-NOW radio"| DISP
```

The RoboClaw's own USB port is used only from a PC, to set its mode, address and baud once
(`tools/roboclaw/setup.py`) and to read it during a test. It is unplugged for driving; the Jeep drove the same with
and without it.

## B1 terminals, wire by wire

Both potentiometers are wired the same way, each with a shielded four-wire cable labeled UPPER or LOWER at both
ends. The terminal numbers 1, 2, 3 are the ones on the potentiometer's case.

| B1 terminal | Wire | Goes to | State |
| --- | --- | --- | --- |
| 3V3 | Upper red, lower red | Terminal 3 of each potentiometer | Built |
| GND | Upper black, lower black | Terminal 1 of each potentiometer | Built |
| GND | Each cable's spare white and its shield | Connected at the B1 end only; cut back and insulated at the potentiometer | Built |
| GPIO1 | Upper green, through 1 kΩ | Steering wheel potentiometer terminal 2 (wiper) | Built |
| GPIO2 | Lower green, through 1 kΩ | Front wheel potentiometer terminal 2 (wiper) | Built |
| 5V | Pedal supply | Accelerator pedal + | Built |
| GND | Pedal ground | Accelerator pedal − | Built |
| GPIO4 | Pedal green (signal), through 10 kΩ; 22 kΩ from GPIO4 to GND | Accelerator pedal output | Built. Drives the motors in source KID (D9) |
| GPIO14 | Pigtail: 1 kΩ in series; 10 kΩ from terminal 14 to GND | Servo white (signal) | Built. The 10 kΩ keeps the line low while B1 resets |
| GND | Common ground | Servo regulator OUT− | Built |
| GPIO17 | UART1 TX | RoboClaw S1 signal pin | Built 2026-11-22 (D7). E3 proved the link: 3023 reads, no errors |
| GPIO10 | UART1 RX | RoboClaw S2 signal pin | Built 2026-11-22. GPIO10, because the carrier has no GPIO18 terminal (D7) |
| GND | Logic ground | The GND pin of the RoboClaw's S1 / S2 header | Built. The header's 5 V pin stays unconnected: B1 has its own supply |
| UART connector (USB) | USB cable | On-board host or bench PC | Built. Opening this port restarts B1 (RK19); the vehicle's own links never use it |
| GPIO8 | Wiper through 1 kΩ, with 3V3 and GND | A potentiometer on the servo's shaft, a test fixture for TP-010 R4 with the horn off | Test only; not part of the vehicle |
| GPIO7 | B1's 3.3 V rail through a 2:1 divider (10 kΩ / 10 kΩ) | | Planned (D26). The firmware reads the pin but ignores it until the divider is recorded as fitted (D27) |
| GPIO5 | B1's 5 V through a 2:1 divider (10 kΩ / 10 kΩ) | | Planned (D26), as GPIO7 |
| GPIO11, GPIO12 | One contact pair of the forward switch (GPIO11) and of the reverse switch (GPIO12), the other side of both to GND; the stock 12 V harness removed from both switches | Stock shifter | Planned. The firmware is built (D17); the wiring is tabled until after phase one, and the SHIFTER setting is off |
| GPIO15, GPIO16 | UART to the telemetry bridge | Spare ESP32-S3 | Planned ([Feature 002](../features/002-system-specification.md) Q6) |

Measured values on these wires:

| Wire | Value | When |
| --- | --- | --- |
| Pedal divider junction | 0.582 V released, 2.53 V fully pressed (B1 reads about 0.56 V and 2.66 V) | 2026-11-21 |
| Upper potentiometer, red to black | 9.82 kΩ | 2026-11-20 |
| Servo signal | 3.3 V pulses from B1, 50 Hz; the window is set by RIGHT END and LEFT END | 2026-11-22 |
| RoboClaw logic link | Reply median 1.4 ms, p99 1.9 ms at 115200 baud | 2026-11-22 |
| Motor current, wheels up | About 3.5 A per motor spinning up and 0.9 A running at 20 %; about 10 A per motor spinning up at 40 % | 2026-11-22 |
| Motor current, on the ground | First drive: peak 15 A, and a regen spike of −17 A per motor when boost was released (2026-11-22). Public outing: peaks logged as 28.0 / 29.9 A, 43 samples at 25 A or more; RoboClaw at most 27.9 °C (2026-11-23) | 2026-11-22, 2026-11-23 |
| Battery under load | 12.5 V at rest, lowest 10.6 V under boost | 2026-11-23 |

The servo's signal level is not documented by its maker. The 3.3 V pulses through the pigtail are the level the owner
chose to try, and the servo follows them.

## Planned wiring

| Item | Wiring | Decided in |
| --- | --- | --- |
| Logic 5 V buck | Battery + after the main switch, a fuse of about 2 A, a 12 V to 5 V buck rated 3 A (the display is rated 5 V 2 A), power-only USB leads | [Hardware interfaces: power](02-hardware-interfaces.md#power) |
| Supply dividers | Two 2:1 dividers of 10 kΩ / 10 kΩ: B1's 3.3 V to GPIO7, B1's 5 V to GPIO5. Then `kRailDividerFitted` and `kFiveDividerFitted` are set in B1's firmware | [Feature 010](../features/010-bench-propulsion-roboclaw.md) D26, D27 |
| Stock shifter | Stock 12 V harness off both switches; one pair each to GPIO11 and GPIO12, the other side to GND | [Feature 010](../features/010-bench-propulsion-roboclaw.md) D17 |
| Telemetry bridge | The spare ESP32-S3: UART to B1 on GPIO15 / 16, ESP-NOW radio to the display, 5 V from the logic buck | [Feature 002](../features/002-system-specification.md) Q6 |
| Regen diode | A diode across the cut-off switch for regenerative current, band toward the battery | [Feature 010](../features/010-bench-propulsion-roboclaw.md) S1 |
| Main fuse and main switch | In the battery positive, ahead of every branch | [Hardware interfaces: power](02-hardware-interfaces.md#power) |
| RoboClaw E-stop input | With the service interlock, not before (an active-low input with a pull-up would not trip on a dead B1) | [Feature 010](../features/010-bench-propulsion-roboclaw.md) Q6 |
| Service interlock, buzzer, battery and servo supply voltage sensing | As the pin plan | [Hardware interfaces: pin assignment](02-hardware-interfaces.md#pin-assignment) |

## Not known yet

| Item | What is missing |
| --- | --- |
| Servo branch and the motor fuses | On 2026-11-22 two 10 A test fuses were found in the 12 V path and replaced with 30 A; where the second fuse sits is not recorded. When the 12 V dropped out at 20:23 the steering stopped following too, so the servo branch may share a fuse with the motor feed. To be traced on the vehicle |
| Cut-off switch | Which of the fuse and the switch comes first, the switch's rating, and whether the regen diode is fitted |
| Logic supply on the Jeep | Whether B1 and the display take 5 V from the Pi 4's USB ports or straight from the power bank |
| Servo regulator | Whether the HW-920 regulates across 10.5 to 14.4 V in, and its setting |
| Servo branch wire | The gauge of the white pair labeled POS and NEG |
| Display current | The CrowPanel's measured draw at full brightness (rated 5 V 2 A) |
| Display UART connector | Which pin carries 5 V on hardware V3.0, and whether it is protected |
