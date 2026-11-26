# Power Wheels Parent Takeover

Drive-by-wire for a ride-on toy Jeep. An ESP32-S3 vehicle controller steers the front wheels with a 150 kg·cm servo and
drives the rear motors through a RoboClaw 2x30A motor controller. The child steers with the steering wheel and drives
with the pedal. A parent holding an Xbox Series controller can take over the steering and the throttle, or stop the
vehicle, at any moment. A 7-inch touchscreen is the dashboard.

> **Experimental prototype, not safety-certified.** This is one person's build log, published so others can learn
> from it. A ride-on toy under computer control can steer or drive when nobody expects it, and its battery and motor
> wiring can start a fire. Nothing here is a design you should put a child in, and nothing in this repository
> authorizes anyone to ride. The software is provided as is, without warranty of any kind (see [LICENSE](LICENSE)).
> Read [Safety](docs/system/03-safety.md) before building anything from it.

## What it does today

As of 2026-11-23 the Jeep drives under drive-by-wire: it was driven around the block and for 72 minutes armed in public,
with the parent on the Xbox controller.

- **Steering:** a closed loop around the servo. A potentiometer on the steering column says where the wheel points,
  another on the steering knuckle says where the front wheels point, and the controller moves the servo until they
  agree. The stock steering shaft is removed.
- **Propulsion:** the RoboClaw drives both rear motors at the duty the controller sends, capped by separate power
  limits for the child and the parent, with a boost button for the parent.
- **Parent takeover:** one button on the Xbox controller switches who drives. Another stops the steering and
  disarms the motors at once.
- **Faults:** every fault holds the steering where it is (never toward center) and disarms the motors. The motor
  controller stops by itself if the vehicle controller goes quiet.
- **Dashboard:** the touchscreen shows the child a drive screen; the parent's calibration and settings screens are
  behind a PIN.

None of this has passed its formal verification yet. [Status](docs/status.md) lists what is verified, and each
feature's [progress log](docs/progress/README.md) records what was tried, what failed and what worked, with the
evidence.

## How it works

Start with the [theory of operation](docs/system/09-theory-of-operation.md) and the [wiring](docs/system/08-wiring.md):

[![Wiring diagram](docs/system/assets/wiring.svg)](docs/system/08-wiring.md)

The full design, including what is planned and not built, is the [system specification](docs/system/README.md).

## Hardware

| Part | Used here |
| --- | --- |
| Vehicle | A 12 V ride-on Jeep with two rear motors and the stock sealed lead-acid battery |
| Vehicle controller | ESP32-S3 N16R8 board in a screw-terminal breakout |
| Steering | DSServo DS51150 servo (12 V, 150 kg·cm) on the tie rod; two 10 kΩ potentiometers as sensors |
| Motor controller | BasicMicro RoboClaw 2x30A, packet serial |
| Parent remote | Xbox Series controller, Bluetooth LE |
| Dashboard | Elecrow CrowPanel 7-inch ESP32-S3 display |
| On-board host | Raspberry Pi 4 running the bench service, on a USB power bank |

The complete list, with what was measured on each part, is the [hardware inventory](docs/system/07-hardware-inventory.md).

## Repository

| Path | What it is |
| --- | --- |
| `experiments/steer-loop/` | The vehicle controller's firmware (PlatformIO): the steering loop, the Xbox link, propulsion. Its cores in `lib/` are plain C++ and tested on the host |
| `experiments/bench-display/` | The dashboard's firmware (PlatformIO, LVGL) |
| `experiments/bench/`, `experiments/servo-center/` | Earlier bring-up and servo test firmware |
| `tools/bench/` | The bench service (Python): links the vehicle controller and the dashboard, keeps calibration and settings, logs, serves a read-only web dashboard |
| `tools/roboclaw/` | One-time RoboClaw setup and test scripts |
| `tools/udev/`, `tools/bench/systemd/` | Linux setup for the boards and for running the bench service on the on-board host |
| `docs/` | The record: system specification, feature specs, progress logs, test procedures |
| `test/` | Tests of the bench service, the firmware cores and the tools |

The firmware is called experiment code because the product firmware is specified separately
([Feature 003](docs/features/003-steering-by-wire.md)) and is not written yet.

## Building and testing

You need Python 3.9 or newer, pyserial for the bench service, and [PlatformIO](https://platformio.org) for the
firmware. Tests that need pyserial, or g++ for the firmware cores, skip themselves when it is missing.

```bash
python3 -m pip install pyserial==3.5
python3 -m unittest discover -s test                 # every test, including the firmware cores on the host
pio run -d experiments/steer-loop -e steer-loop      # vehicle controller firmware
pio run -d experiments/bench-display -e bench-display  # dashboard firmware
bash tools/bench/bench.sh start                      # the bench service, with both boards on USB
bash tools/ci.sh                                     # the gate: the record check and the tests
```

Flashing a board and powering anything that moves are done only under a test procedure reviewed for that firmware
revision ([test procedures](docs/test-procedures/README.md)).

## How the project is built

The project is built with an AI coding agent ([Claude Code](https://code.claude.com/docs)) under a spec-first
process: every feature starts as a specification the owner reviews and accepts, is built one step at a time, and
keeps a progress log written as it goes. Failures are recorded next to the runs that later passed. The rules are in
[Process](docs/process.md), and the agent's instructions in [AGENTS.md](AGENTS.md).

This repository was published on 2026-11-26 as a snapshot of a private development repository. The commit hashes the
records cite as evidence (for example "B1 `27c0fc3`") are commits in that private repository, not in this one.

The agent's skills load from a separate repository that is not public, so the `/spec`, `/build` and `/finish`
commands in `.claude/` will not work in a clone. Everything they produced is plain Markdown under `docs/`, and the
record check (`python3 tools/check_record.py`) runs without them.

## License

MIT. See [LICENSE](LICENSE).

Power Wheels is a trademark of Mattel, and Jeep and Wrangler are trademarks of FCA US LLC. This project is not
affiliated with or endorsed by either company. Other product names are used only to say which parts were used.
