---
title: Plan
summary: The phases of the initial release, the feature that delivers each, the gate that ends each phase, and the boundary that keeps autonomy out of the initial scope.
category: System
audience: Developers
tags: [system, plan, phases, roadmap, autonomy]
order: 15
---

# Plan

Each phase is delivered by one or more features, each with its own spec, progress log and pull request. A phase ends
at its **exit gate**: a demonstration under a reviewed test procedure, recorded in the feature's progress log. The
next phase does not start its hardware steps before the previous exit gate passed; its spec may be written earlier.

Feature numbers after 004 are reserved here and may be renumbered if the owner splits or reorders them. They were
renumbered once, on 2026-11-17, when the owner inserted Feature 004.

## Phases

| Phase | Feature | Delivers | Exit gate |
| --- | --- | --- | --- |
| 0 Record | [001](../features/001-starter-foundation.md) | The spec-driven process, the record check and the gate (inherited from the starter) | Done |
| 0 Record | [002](../features/002-system-specification.md) | This system specification: architecture, interfaces, safety, verification, plan, risks, requirements | Owner accepts the system specification |
| 1 Steering | [003](../features/003-steering-by-wire.md) | Steering by wire: both potentiometers, calibration from the maintenance console, validation, servo control with safe start, tracking supervision, fault reactions, the authority arbiter, the event log, host tests in CI | Wheels-up steering acceptance, rider-free, propulsion physically disconnected |
| 1 Cluster UI, simulated | [004](../features/004-instrument-cluster-ui.md) | The instrument cluster application (Drive, Diagnostics with Network and Module Health, Service, Settings) in LVGL on simulated vehicle data: a desktop simulator at 800×480, a browser preview on the tailnet, screenshots and automated UI state tests. Software only; it runs alongside Phase 1 and touches no hardware | Owner reviews the remote preview and the screenshots of every scenario; gate passes |
| 2 Parent remote | 005 | The Xbox Series controller over Bluetooth LE: deadman, parent steering, parent stop, arming, link-loss handling | Wheels-up: takeover, release, stop and link loss shown with steering only |
| 3 Propulsion | 006 | The RoboClaw over packet serial, the Hall pedal and its calibration, the direction selector, the vehicle speed source, the service interlock contactor, the propulsion permit wired to real motors, the serial timeout, the stop profile, speed limits | Wheels-up: rider and parent propulsion, every propulsion interlock and fault shown |
| 4 Cluster | 007 | The telemetry bridge carrying one-way telemetry, and Feature 004's application ported to the CrowPanel on live data, with stale marking and production module health (R33) | Bench and wheels-up: cluster shows live and stale data correctly; losing it changes nothing |
| 4 Cluster | 008 | The request path of the [cluster link](01-architecture.md#cluster-link): guided calibration, service jog, pedal calibration and fault acknowledgement requested from the cluster, decided by the vehicle controller | Wheels-up: a full calibration from the display, and every refusal and link-loss case |
| 5 Ground | 009 | Rider-free ground trials with ballast in a closed area, at increasing speed limits | Every scenario of the trial plan passed at the lowest limit |
| 6 Power | 010 | The Milwaukee M18 battery: voltage limits for the 12 V motors, under-voltage thresholds, charging and fusing | Bench and wheels-up on M18 |

## Commissioning views

Every feature that adds a sensor, controller, actuator or communication interface states in its spec what its
**commissioning view** shows: the diagnostic visualization the person assembling and testing the hardware uses to see
what the controllers receive and command ([R32](../requirements.md#r32---visual-commissioning-feedback)). Early
commissioning views may run on the workstation or on a bench display; the instrument cluster is where they settle.
Examples by feature:

| Feature | Commissioning view |
| --- | --- |
| 003 | Steering wheel and feedback sensors raw and calibrated, command against actual, tracking error, servo command; the bench monitor first, then the cluster |
| 005 | Parent remote link, deadman, sticks and buttons, link-loss events |
| 006 | Accelerator raw and calibrated, direction selector, motor commands and currents, wheel speed, service interlock and contactor state |
| 007 | Module health for B1, B2 and the cluster; link statistics |
| 010 | Battery voltage and current under load, supply rails |

Bench experiments such as TP-003 (live sensor visualization on the CrowPanel through the workstation) are physical
test procedures. They keep a one-way data flow, do not expand Feature 004's simulated scope, and may share visual
components with it where practical.

## The first functional milestone

Steering is first because everything else depends on it and because it can be built and proven without any
propulsion at all. Feature 003 ends with the vehicle on a stand, motors unplugged, steering by wire from the steering
wheel, calibrated, and every steering fault shown to react as the
[fault reaction table](03-safety.md#fault-reactions) specifies. See [Feature 003](../features/003-steering-by-wire.md).

Feature 004 does not change this. It is software only, on simulated data, and it builds the instrument cluster's
application so that Feature 007 ports a reviewed interface instead of designing one against live hardware.

## After the initial release

These need their own specs and reviews and are **not** authorized by anything in this plan:

- any ride by a child or other person;
- over-the-air firmware updates;
- speed-dependent steering and other driving refinements.

## Autonomy boundary

Future autonomy is planned with a Raspberry Pi 4 (4 GB), LiDAR, ROS 2, and a fleet controller speaking VDA 5050. It
is a separate track ([R28](../requirements.md#r28---autonomy-is-kept-separate)):

- No autonomy code, message, configuration or dependency is added to the vehicle controller in the initial release.
- When it comes, autonomy is a **source** below Parent in the [authority rank](01-architecture.md#sources-and-their-rank),
  connected through one dedicated interface that is disabled unless deliberately enabled. The vehicle controller
  keeps final authority and every safety reaction on this page set.
- Autonomy specs live in their own feature numbers and do not change initial-release requirements except by an
  explicit decision recorded in this set.
