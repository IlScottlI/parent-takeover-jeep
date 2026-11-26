---
title: Hardware interfaces
summary: Every electrical and communication interface of the vehicle controller, the proposed pin assignment, the power layout, and how a failure of each interface is detected.
category: System
audience: Developers
tags: [system, hardware, interfaces, pins, power, esp32-s3]
order: 12
---

# Hardware interfaces

Values marked *proposed* are recommendations that a Step 0 experiment or the owner's review must confirm. A row
marked **contract to confirm** depends on a datasheet or manual that has not yet been read from its source; no code
or wiring may depend on it until it has been.

## Summary

| Interface | Kind | Rate | Failure detected by | Detail |
| --- | --- | --- | --- | --- |
| Steering input sensor | Analog, potentiometer on the 3.3 V sensor rail | 1 kHz sampled, filtered to the control period | Out-of-band reading, implausible step, sensor supply out of range | [Potentiometers](#potentiometers) |
| Steering feedback sensor | Analog, same circuit | Same | Same, plus tracking disagreement with the command | [Potentiometers](#potentiometers) |
| Steering servo | Servo pulse, 500 to 2500 µs (contract to confirm) | 50 Hz *proposed* | Tracking check through the feedback sensor; servo supply voltage | [Steering servo](#steering-servo) |
| Accelerator pedal | Analog, Hall effect, via divider | Control period | Out-of-band reading, pressed at arming | [Accelerator pedal](#accelerator-pedal) |
| Motor controller | UART packet serial with CRC | Control period | Missing or bad acknowledgement; the motor controller's own serial timeout | [Motor controller](#motor-controller) |
| Parent remote | Bluetooth LE HID | As the controller reports | Report age, connection loss | [Parent remote](#parent-remote) |
| Telemetry bridge | UART, framed messages, two-way *proposed* | 20 Hz telemetry *proposed*; requests on demand | Heartbeat age, CRC, sequence | [Telemetry bridge and instrument cluster](#telemetry-bridge-and-instrument-cluster) |
| Service interlock | Two digital contacts | Control period | Contacts disagree | [Service interlock](#service-interlock) |
| Maintenance console | Native USB serial | On demand | Not safety relevant | [Maintenance console](#maintenance-console) |
| Battery and servo supply voltages | Analog, resistor dividers | 10 Hz *proposed* | Under- and over-voltage thresholds | [Power](#power) |

The control period is 10 ms (100 Hz) *proposed*.

## Potentiometers

Both steering sensors are 10 kΩ linear potentiometers wired the same way. The circuit is chosen so that **every
single wiring fault produces a reading outside the valid band** (*proposed*, confirmed in Feature 003, E3), which is
how the vehicle controller tells a broken sensor from a turned one. The ADC measures against an internal reference,
so the reading is not ratiometric by itself: the firmware divides each wiper reading by the measured sensor rail.

| Part | Value *proposed* | Why |
| --- | --- | --- |
| Supply | The 3.3 V sensor rail, filtered, measured through a divider on its own ADC input | A sagging rail is detected and divided out, not read as steering. The rail itself is above the ADC's usable range, hence the divider |
| Top end resistor | 1.5 kΩ between the rail and the potentiometer | Keeps the highest wiper voltage (about 2.86 V) inside the ADC's usable range, which E3 confirms |
| Bottom end resistor | 470 Ω between the potentiometer and ground | Keeps the lowest wiper voltage (about 0.13 V) above zero |
| Wiper pull-down | 47 kΩ to ground at the ADC pin | An open wiper decays toward zero with a time constant of about 5 ms instead of floating. The loading bends the curve by a few percent, which calibration absorbs |
| Input filter | 3.3 kΩ series and 100 nF at the ADC pin | Cut-off about 480 Hz, below half the 1 kHz sample rate, so motor and servo noise is not aliased |

An open wiper sweeps the reading toward zero faster than any hand can turn the wheel, so the implausible-step check,
not the band check, is expected to catch it first, within one or two control periods. E3 measures the time to fault
and how far the command moves before it latches.

| Wiring fault | Reading |
| --- | --- |
| Wiper open, or wiper shorted to ground | Near 0 V, below the band |
| Supply wire open | Near 0 V, below the band |
| Ground wire open | Pulled toward 3.3 V through the potentiometer against the 47 kΩ pull-down: about 2.5 to 2.9 V depending on the wiper position, which **may fall inside the band**. Expected to be caught by the implausible-step check unless the wiper was already near that voltage; a known weakness measured in E3 (RK18) |
| Wiper shorted to the supply | Near 3.3 V, above the band |
| Wiper shorted to the potentiometer's own end terminal | The electrical end (about 0.13 V or 2.86 V). Out of band only because the calibrated band plus its margin stays inside the hard stops, which E6 ensures |

The valid band is the calibrated span plus a margin, and never wider than the electrical limits set by the end
resistors. A sample outside it, held for 3 consecutive control periods *proposed*, is a sensor fault. A change between
consecutive filtered samples larger than the mechanism can physically move in one period is an implausible step and
is also a fault. Thresholds are confirmed in Feature 003, experiment E3.

**Steering input sensor mounting.** The potentiometer is coupled to the 3/8-inch threaded steering shaft. The
mechanism needs hard stops that stop the steering wheel before the potentiometer reaches its own end of travel, and a
coupling that cannot slip without being seen (a flat or pin, not friction alone). The steering wheel's
lock-to-lock rotation must fit inside the potentiometer's electrical angle (Feature 003, E6).

**Steering feedback sensor mounting.** The potentiometer is driven by the steering linkage so that it turns through
most of its electrical angle between the left and right steering limits, and is never driven past its end of travel.

## Steering servo

| Item | Value | Source |
| --- | --- | --- |
| Model | DSServo 150 kg·cm digital servo, 12 V version, 18T output spline (DS51150 family) | Owner; purchase listing, 2026-11-19 |
| Supply voltage | **10 to 12.6 V** (a 12 V part): not 6 to 8.4 V | Purchase listing shown by the owner 2026-11-19: title "12V ... 150KG Digital RC Servo ... 270° Control Angle", 18T output; its photo of the case label reads "DSSERVO 150 Kg Dc10~12.6V". The unit's own label is checked against it in TP-010 |
| Stall current | About 8 A at 12 V in one listing | **Contract to confirm** |
| Pulse range | 270° travel (purchase listing); 500 to 2500 µs, center 1500 µs, 3 µs deadband in one listing | Travel from the purchase listing; pulse range **contract to confirm** |
| Frame rate | 50 Hz is safe for any servo; digital servos often accept more | **Contract to confirm** |
| Signal level | Not documented: no DSServo datasheet found, and resellers' listings give no signal voltage (searched 2026-11-20). GPIO14 drives a non-inverting buffer, never the servo directly. The level is established as [TP-010's wiring notes](../test-procedures/TP-010-bench-steering-loop.md#wiring) say: asked of DSServo and the seller in writing; failing that, chosen by the owner as an accepted risk, 3.3 V (SN74AHC125) before 5 V (SN74AHCT125) | **Contract to confirm**; pending the owner's review |
| Behavior when pulses stop | Unknown: may hold, go limp, or move | **Measured** in Feature 003, E4 |

- The servo pulse pin has an external pull-down so the servo sees no pulse while the vehicle controller is in reset
  or booting, and the pin is one that does not toggle during boot.
- The servo supply has an enable the vehicle controller switches, with an external pull-down (*proposed*), so the
  servo is unpowered during a reset and boot and stays unpowered until calibration and the feedback sensor are
  valid. Feature 003, E4 measures this.
- The servo is mechanically capable of about 15 N·m. The linkage, horn and mounting are guarded against pinching,
  and every actuation test keeps hands out of the linkage (see [Safety](03-safety.md#testing-rules)).
- Since 2026-11-19 the steering feedback sensor closes the loop around the servo (owner,
  [Feature 007](../features/007-bench-steering-loop.md) D2): the vehicle controller moves the pulse until the feedback
  agrees with the request, then holds it. The bench wiring is in [TP-010](../test-procedures/TP-010-bench-steering-loop.md#wiring).

## Accelerator pedal

| Item | Value | Source |
| --- | --- | --- |
| Sensor | Proportional Hall effect | Owner |
| Supply and output range | Typically 5 V supply with about 0.8 to 4.2 V output | **Contract to confirm** on the purchased pedal |
| Channels | One or two outputs | **Contract to confirm**; two would allow a cross-check |
| Interface | Resistor divider into an ADC input so the full output range stays inside the ADC's usable range | *Proposed* |

A reading below the pedal's released voltage or above its fully pressed voltage, beyond a margin, is a pedal fault. A
pedal that does not read released when the vehicle is armed blocks the propulsion permit until it does. Details are
specified in the propulsion feature.

## Motor controller

| Item | Value | Source |
| --- | --- | --- |
| Model | RoboClaw 2x30A, BasicMicro item IMC413 (package label) | Owner; received 2026-11-20 |
| Link | Packet serial over UART, each packet with a CRC-16 | **Contract to confirm** from the RoboClaw user manual for its firmware version |
| Serial timeout | The RoboClaw stops the motors when no valid packet arrives within a configured time; disabled by default | **Contract to confirm** (command and units) |
| Emergency stop inputs | S3, S4 and S5 can be set as E-stop inputs; active low with an internal pull-up | **Contract to confirm** |

The E-stop inputs are active low and pulled up, so a vehicle controller that stops driving the line does **not**
stop the motors. The serial timeout is therefore the fail-safe for a vehicle controller that resets or hangs, and the
E-stop input is an additional, commanded stop. Both are verified wheels-up in the propulsion feature.

## Parent remote

| Item | Value | Source |
| --- | --- | --- |
| Device | Xbox Series controller, Bluetooth LE firmware | Owner |
| Link | Bluetooth LE HID to the ESP32-S3 (the S3 has no Bluetooth Classic) | **Contract to confirm** in the parent remote feature's Step 0 |
| Deadman | LB held | Owner |
| Stop | A dedicated button, *proposed* B | Feature 002 Q2 |
| Link loss detection | Report age and connection events. If the controller sends reports only on change, report age alone cannot detect a lost link | **Measured** in the parent remote feature's Step 0 |

Public reports describe unstable Bluetooth LE links between ESP32 chips and Xbox controllers in some framework
versions. Link stability over a long session is a design exit criterion of the parent remote feature, before any
code depends on it.

## Telemetry bridge and instrument cluster

| Link | Proposed | Why |
| --- | --- | --- |
| Vehicle controller to telemetry bridge | Wired UART, 115200 baud *proposed* | Deterministic and free of radio interference |
| Telemetry bridge to instrument cluster | **To be confirmed** by the owner: wired UART if the CrowPanel exposes one, otherwise ESP-NOW for telemetry only | Feature 002 Q6 and Q11 |

This section owns only the electrical and framing layer. What may travel in each direction, and every rule the
vehicle controller enforces, is owned by [Architecture: cluster link](01-architecture.md#cluster-link).

Every frame carries a start marker, a protocol version, a message type, a sequence number, a length and a CRC-16. Each
direction sends a heartbeat. The message catalogue is specified in Feature 007 (telemetry) and Feature 008
(requests); Feature 004 defines the view the cluster's application consumes, on simulated data.

Losing the telemetry bridge never changes how the vehicle drives. It is logged; a session the cluster owns is
aborted and ends as [Ending a session](01-architecture.md#ending-a-session) says.

## Service interlock

*Proposed* (SD18). A keyed switch with two positions, DRIVE and SERVICE.

| Item | Value |
| --- | --- |
| Propulsion cut | In SERVICE the switch de-energizes a contactor in the motor controller's battery feed, so propulsion is disabled without any software. The contactor arrives with Feature 006; until then the drive motors are unplugged for every test, which the test procedures require |
| Sensing | Two contacts read by the vehicle controller: one closed only in SERVICE, one closed only in DRIVE. Both contacts open for up to 100 ms *proposed* is the key in transit; longer, or both closed, is an interlock fault, which reads as "not in SERVICE" |
| Contactor confirmation | From Feature 006, an auxiliary contact on the contactor (or a check that the motor controller is unpowered) is read by the vehicle controller; SERVICE counts only while the contactor is confirmed open, so a welded contactor is detected |
| Use | Every service movement is accepted only in SERVICE ([R31](../requirements.md#r31---restricted-service-movement)). Arming for propulsion is refused in SERVICE |

## Inputs still to be chosen

| Input | Status |
| --- | --- |
| Vehicle speed | No speed sensor is in the hardware list, but the speedometer and the definition of stationary need one. Options: wheel-speed Hall sensors, motor encoders read by the RoboClaw, or a back-EMF estimate. Chosen in Feature 006 |
| Direction selector | The factory forward and reverse shifter, read as digital inputs. **Contract to confirm** on the vehicle in Feature 006 |
| Rider in seat | No seat sensor. Rider-free testing is assured by procedure, not sensed; revisit before any rider specification |

## Maintenance console

The vehicle controller's native USB serial port carries a line-based console on the bench: telemetry, the event log,
and the same requests as the instrument cluster (calibration steps, fault acknowledgement). It is the calibration
interface until the instrument cluster feature exists.

## Power

| Rail | From | Feeds | Notes |
| --- | --- | --- | --- |
| Main 12 V | Factory battery through a main fuse and a main switch | Motor controller, servo supply, logic supply | The main switch is the bench and wheels-up emergency stop. A lead-acid 12 V battery ranges from about 10.5 V empty to about 14.4 V on charge |
| Servo supply | A regulator sized for the servo's stall current with margin, behind its own fuse | Steering servo only | If the servo is a 12 V part, a 12 V regulated output from a 10.5 to 14.4 V battery needs a buck-boost regulator. Chosen after the servo contract is confirmed |
| Logic 5 V | A separate buck regulator with its own fuse | Vehicle controller board, pedal, telemetry bridge | Separate from the servo supply, so a servo stall cannot reset the vehicle controller |
| Sensor 3.3 V | The vehicle controller board's regulator, filtered | Both potentiometers | Measured through a divider on its own ADC input |

Battery voltage and servo supply voltage are measured through dividers sized for up to 21 V, so the same divider
serves the M18 battery later (100 kΩ over 15 kΩ *proposed*). All grounds meet at one star point near the battery
negative.

## Pin assignment

*Proposed* for an ESP32-S3 N16R8 development board, to be checked against the actual board's schematic before any
wiring (Feature 003, E2). Analog inputs use ADC1 only, because ADC2 cannot be read while the radio is in use.

| GPIO | Function | Direction |
| --- | --- | --- |
| 1 | Steering input sensor (ADC1) | In |
| 2 | Steering feedback sensor (ADC1) | In |
| 4 | Accelerator pedal (ADC1) | In |
| 5 | Battery voltage (ADC1) | In |
| 6 | Servo supply voltage (ADC1) | In |
| 7 | Sensor 3.3 V rail through a divider (ADC1) | In |
| 14 | Servo pulse, with external pull-down | Out |
| 21 | Servo supply enable, with external pull-down | Out |
| 17, 10 | UART1 TX and RX to the motor controller (RX moved from 18, which has no terminal on the carrier; Feature 010 D7) | Out, In |
| 15, 16 | UART2 TX and RX to the telemetry bridge | Out, In |
| 11, 12 | The stock shifter's forward and reverse switches to GND, internal pull-ups (Feature 010 D17) | In |
| 39 | Motor controller E-stop line | Out |
| 40 | Buzzer | Out |
| 41, 42 | Service interlock contacts, SERVICE and DRIVE, with pull-ups | In |
| 19, 20 | Native USB, maintenance console | Both |

Pins avoided: 0, 3, 45 and 46 (boot strapping); 26 to 32 (flash); 33 to 37 (used by the octal PSRAM on N16R8
modules); 43 and 44 (UART0, the board's programming port); 38 and 48 (the RGB LED on many development boards).
