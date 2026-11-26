---
title: System specification
summary: Reading order, conventions and document map of the drive-by-wire system specification for the Power Wheels Jeep Wrangler 4xe.
category: System
audience: Developers
tags: [system, specification, index, conventions]
order: 10
---

# System specification

**Status:** Draft 0.1, 2026-11-17, for the owner's review through [Feature 002](../features/002-system-specification.md).

This set specifies a drive-by-wire system for a Power Wheels Jeep Wrangler 4xe. The vehicle controller, an ESP32-S3,
steers the front wheels with a large servo and drives the rear motors through a RoboClaw motor controller. The child
in the seat steers with a steering wheel and drives with a pedal. A parent holding an Xbox Series controller can take
over steering and propulsion at any moment, and can stop the vehicle. A 7-inch display is the instrument cluster and
the maintenance screen.

> **This is an experimental prototype. It is not safety-certified.** Nothing in this set authorizes a child or any
> other person to ride the vehicle. Every test in the initial release is rider-free, first on a bench fixture, then
> with the drive wheels off the ground. See [Safety](03-safety.md).

## Visual commissioning feedback

The person assembling, wiring and testing the vehicle must be able to see what the controllers receive and command,
independently of terminal output. Every new sensor, controller, actuator or communication interface therefore comes
with a commissioning view, and the instrument cluster becomes the primary onboard commissioning, troubleshooting and
diagnostic interface (SD20, [R32](../requirements.md#r32---visual-commissioning-feedback)). Terminal output stays for
automated tests and debugging. A diagnostic view, a healthy module list or a passed bench test is never evidence that
the vehicle is safe to ride.

## Reading order

1. [Architecture](01-architecture.md): components, who decides what, the vehicle states and the decision register.
2. [Safety](03-safety.md): the testing rules, hazards and what happens on every fault.
3. [Hardware interfaces](02-hardware-interfaces.md): every electrical and communication interface, with how a
   failure of it is detected.
4. [Verification](04-verification.md): test levels, the automated test matrix and the test procedure gate.
5. [Plan](05-plan.md): phases, features and the gate that ends each phase.
6. [Risks](06-risks.md): what could change the design, and the experiment that settles each.
7. [Requirements](../requirements.md): R6 onwards are the product requirements this set introduces.

## Document map

| Page | Owns | Normative? |
| --- | --- | --- |
| [01 Architecture](01-architecture.md) | Context, components, control authority, vehicle states, system decisions SD1 onwards | Yes |
| [02 Hardware interfaces](02-hardware-interfaces.md) | Signals, power, pin assignment, per-interface failure detection | Yes, values marked *proposed* are not yet |
| [03 Safety](03-safety.md) | Prototype status, testing rules, hazards, fault reactions, interlocks | Yes |
| [04 Verification](04-verification.md) | Verification methods, test levels, automated test matrix, test procedure gate | Yes |
| [05 Plan](05-plan.md) | Phases, features, phase exit gates, the autonomy boundary | Living |
| [06 Risks](06-risks.md) | Risk register RK1 onwards | Living |
| [07 Hardware inventory](07-hardware-inventory.md) | The boards on hand, their roles, identification and factory backups | Evidence |
| [08 Wiring](08-wiring.md) | The wiring as built, power and signal diagrams, B1's terminals wire by wire, planned wiring | Living |
| [09 Theory of operation](09-theory-of-operation.md) | How the built system works: the steering loop, the control source, stops and faults | Living |
| [Requirements](../requirements.md) | Requirements R1 onwards | Yes |

## Conventions

- **shall** is a requirement; **should** is guidance; **may** is permission.
- A value or choice marked *proposed* is the designer's recommendation and is not settled until the owner accepts
  it in a review or a Step 0 experiment confirms it. Code and procedures cite *proposed* values as such.
- Each fact has one home. Requirements live only in [requirements](../requirements.md), fault reactions only in
  [Safety](03-safety.md#fault-reactions), pin numbers only in
  [Hardware interfaces](02-hardware-interfaces.md#pin-assignment).
- Numbers are never reused: requirements R, system decisions SD, hazards H, risks RK, test procedures TP. A retired
  item keeps its heading and is marked *Withdrawn*.
- An interface that has not been confirmed from its source (a datasheet, a manual, a measurement) is a **contract
  to confirm**. Work that depends on it stops at the experiment that confirms it; it never guesses.

## Names used everywhere

| Name | Means |
| --- | --- |
| Vehicle controller | The ESP32-S3 N16R8 that decides all steering and propulsion |
| Steering input sensor | The 10 kΩ linear potentiometer on the steering wheel shaft |
| Steering feedback sensor | The second potentiometer, on the steering linkage, measuring where the wheels actually point |
| Steering servo | The DSServo 150 kg·cm servo that moves the steering linkage |
| Servo supply | The dedicated regulated supply that powers only the steering servo |
| Motor controller | The RoboClaw 2x30A that drives the two rear motors |
| Accelerator pedal | The proportional Hall-effect pedal |
| Parent remote | The Xbox Series controller held by the parent |
| Deadman | The parent remote's LB button; the parent's commands count only while it is held |
| Instrument cluster | The 7-inch CrowPanel ESP32-S3 display |
| Telemetry bridge | The separate ESP32 that relays messages between the vehicle controller and the instrument cluster |
| Maintenance console | The vehicle controller's USB serial console, used on the bench |
| Drive authority | Which source the vehicle controller is currently taking steering and propulsion commands from |
| Rider | The child in the seat, as a source of steering and pedal commands; one value of the drive authority |
| Service interlock | The keyed switch that disables propulsion in hardware and tells the vehicle controller a service procedure is under way |
| Service movement | Any powered steering movement that is not driving: a jog step, switching the servo on inside a session, or direction verification ([R31](../requirements.md#r31---restricted-service-movement)) |
| Provisional calibration | A calibration that passed review and is used only inside its session for direction verification; it is never stored or active outside it |
| Module | A board or device that takes part in the vehicle's communication, listed in the module registry with its expected state |
| Commissioning view | The diagnostic visualization that lets the person building the vehicle check a new interface |
| Non-actuating bench firmware | Experiment firmware that configures no output and can move nothing; it may print, accept a restart, and read inputs |
| Propulsion permit | The vehicle controller's internal decision that a non-zero motor command may be sent |
| Calibration | The stored left, center and right points of both steering sensors and the servo |
