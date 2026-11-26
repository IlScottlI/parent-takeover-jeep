---
title: Requirements
summary: The numbered requirements of the project, each cited by the feature specs that deliver it.
category: General
audience: Developers
tags: [requirements, traceability]
order: 3
---

# Requirements

A requirement says what the project must do, in one or two sentences, without saying how. Feature specs cite the
requirements they deliver on their `**Requirements:**` line. The record check fails when a requirement is cited by no
spec, unless the requirement is marked deferred. [Traceability](traceability.md) shows which features deliver which
requirement.

## How to add a requirement

1. Add a heading `### R<n> - <Title>` under [The requirements](#the-requirements), with the next free number.
   Numbers are never reused.
2. Write what must be true and how it would be observed.
3. Cite the requirement from the spec that delivers it, or write `**Deferred:** <why, and until when>` in its body.
4. Run `python3 tools/check_record.py --write`.

## The requirements

R1 to R5 are the process requirements every project made from the starter begins with. Product requirements follow
from R6.

### R1 - A spec exists before the code

Every feature has a specification in `docs/features/` that was written and accepted by the owner before its
implementation began. The spec states scope, what is not in scope, acceptance scenarios and how each is verified.

### R2 - A progress log is kept while building

Every feature has a progress log in `docs/progress/` with the same name as its spec. The log is updated at each
milestone with checkable evidence, and it reports failures as failures.

### R3 - A gate checks the record

One command checks that the record is complete and fails when it is not. The same command runs locally and in CI.

### R4 - The agent's instructions are short and point at the record

The coding agent reads one canonical instruction file of at most sixty lines. Each rule in the file links to the
page that owns the rule.

### R5 - History is not rewritten

Commits that exist are not reset, amended or force-pushed by the agent. Changes the agent did not make are preserved.

## Product requirements

R6 onwards are the drive-by-wire requirements introduced by the [system specification](system/README.md). Each states
its verification methods, coded as in [Verification](system/04-verification.md#methods): T host test, B bench, W
wheels-up, G ground, A analysis, I inspection. Requirements marked **Safety** protect against a hazard in
[Safety](system/03-safety.md#hazards).

### R6 - Experimental prototype status

The project's documents shall state that the vehicle is an experimental prototype that is not safety-certified, and
no document shall authorize a rider in the initial release. Method: I. **Safety.**

### R7 - Rider-free testing

Every test in the initial release shall be rider-free, run first on a bench fixture, then with the drive wheels off
the ground, and only then on the ground with ballast, as the testing rules in Safety state. Method: I. **Safety.**

### R8 - Reviewed procedures before hardware

No firmware shall be flashed to the vehicle controller or any other board of the system, and no actuator shall be
commanded, until the feature's spec is accepted and the test procedure for that step is reviewed by the owner with a
matching firmware revision. Method: I. **Safety.**

### R9 - The vehicle controller holds all authority

Only the vehicle controller shall command the steering servo and the motor controller. Messages from the telemetry
bridge, the instrument cluster and the maintenance console shall be requests that the vehicle controller grants or
refuses with a reason, and none shall grant drive authority or the propulsion permit by itself. Method: T, I.
**Safety.**

### R10 - Drive authority arbitration

The vehicle controller shall give drive authority to exactly one of Parent, Maintenance, Rider or None at a time,
by the rank and transitions in the architecture. No change of authority shall make the steering jump: a change to
Parent slews at the rate limit, and the child engages only when the steering input is within the pickup tolerance of
the current command. Method: T, W. **Safety.**

### R11 - Steering sensor validity

The vehicle controller shall detect an invalid steering input or feedback sensor reading (out of band, implausible
step, sensor rail out of range) within a detection time *proposed* in Feature 003 and measured in its experiment E3, and shall not detect a fault from noise at the
level measured on the vehicle. Method: T, B. **Safety.**

### R12 - Steering tracking supervision

The vehicle controller shall detect when the measured steering position does not follow the command within a
tolerance for longer than a time limit, both *proposed* in Feature 003 and confirmed on the fixture. Method: T, B, W.
**Safety.**

### R13 - No automatic centering on a fault

No fault reaction shall command the steering to center. After a fault the steering command shall be the last valid
command or the measured position, as the fault reaction table states. Method: T, B, W. **Safety.**

### R14 - Safe start

At power-up and after any reset, the vehicle controller shall send no servo pulse until a valid calibration is loaded
and the feedback sensor is valid, and its first servo command shall correspond to the measured steering position.
No source shall move the steering after a start until it engages. The only exception is the servo installation step
of a first calibration, with the servo horn removed and that confirmed by the operator. Method: T, B. **Safety.**

### R15 - No propulsion after an unresolved sensor fault

While a sensor fault is latched, the propulsion permit shall be withdrawn. A fault shall clear only when its condition
has gone, the vehicle is stationary with the pedal released, and the fault has been acknowledged. Method: T, W.
**Safety.**

### R16 - No propulsion during calibration

A calibration session shall open only while the vehicle is stationary and the propulsion permit is withdrawn, and the
permit shall stay withdrawn until the session is committed or aborted. Method: T, W. **Safety.**

### R17 - Guided calibration with validation before commit

The vehicle controller shall calibrate both steering potentiometers and the servo by capturing left, center and right
points, shall validate the captured set (stability, order, span, margins, direction consistency) before storing it,
and shall keep the previous calibration if validation fails, the session is aborted or power is lost during the
commit. Method: T, B, W. **Safety.**

### R18 - Steering command shaping

The steering command shall stay inside the calibrated left and right limits less a margin, and shall change no faster
than a rate limit *proposed* in Feature 003. Method: T, B.

### R19 - Parent remote with deadman

The parent's commands shall have authority only while the parent remote's link is healthy and LB is held. Loss of
the link shall be detected within a timeout *proposed* in Feature 005 and shall withdraw the propulsion permit.
Method: T, W. **Safety.**

**Deferred:** delivered by Feature 005 (parent remote), not yet specified.

### R20 - Parent stop

A dedicated button on the parent remote shall withdraw the propulsion permit and latch until acknowledged, whatever
the drive authority. Method: T, W. **Safety.**

**Deferred:** delivered by Feature 005 (parent remote), not yet specified.

### R21 - Propulsion through the motor controller

The vehicle controller shall command the motor controller over packet serial with checked responses, and the motor
controller shall be configured to stop the motors when it receives no valid command within its serial timeout.
Method: T, W. **Safety.**

**Deferred:** delivered by Feature 006 (propulsion), not yet specified.

### R22 - Accelerator pedal validity

An accelerator pedal reading outside its calibrated band shall be a fault, and the vehicle shall not arm while the
pedal reads anything but released. Method: T, W. **Safety.**

**Deferred:** delivered by Feature 006 (propulsion), not yet specified.

### R23 - Communication failure handling

Every communication link shall be supervised for timeout, framing and integrity errors, and its loss shall have the
effect stated in the fault reaction table: losing the parent remote stops propulsion; losing the telemetry bridge
changes no driving behavior. Method: T, W. **Safety.**

### R24 - Instrument cluster

The instrument cluster shall present Drive, Diagnostics, Service and Settings sections; shall show the vehicle
state, drive authority, latched faults, steering position, battery voltage and parent remote status; and shall mark
any value older than its heartbeat timeout as stale and never show it as current. Display preferences shall never
change vehicle behavior. Method: T, B, W.

### R25 - Event log

The vehicle controller shall record every fault, fault clear, drive authority change, calibration commit and boot
reason with a timestamp, in a log that survives until it is read out over the maintenance console. Method: T, B.

### R26 - Power monitoring

The vehicle controller shall measure the battery and servo supply voltages and treat values outside their thresholds
as faults; every power branch shall be fused for its wiring. Method: T, B, A.

### R27 - Automated host tests

The core logic shall be tested automatically on a computer, without hardware, by `bash tools/ci.sh` and in CI,
covering sensor calibration, input validity, control authority, communication failures and fault reactions.
Method: T, I.

### R28 - Autonomy is kept separate

The initial release shall contain no autonomy code, message, configuration or dependency, and any future autonomy
shall be a source ranked below the parent, through one dedicated interface, with the vehicle controller keeping final
authority. Method: I.

### R29 - Milwaukee M18 power

The vehicle shall run from a Milwaukee M18 battery with motor voltage limits suited to the 12 V motors and its own
under-voltage thresholds. Method: A, B, W.

**Deferred:** a later phase (Feature 010); the initial release uses the factory 12 V battery.

### R30 - The cluster link only carries requests upstream

Messages from the instrument cluster and the maintenance console shall be requests from the closed list in the
architecture's cluster link, each answered once by the vehicle controller after it checks every rule. No upstream
message shall carry a steering angle, a servo pulse, a motor command, a drive authority or the propulsion permit.
Requests shall be bound to the current session and to their requester, with request ids that only increase; an exact
repeat of the last id shall not execute twice; the bridge shall hold no queue; a stale requester shall have its
session aborted; and recovery of communication shall never resume an interrupted operation. Method: T, I. **Safety.**

### R31 - Restricted service movement

Every powered steering movement that is not driving (a jog step, switching the servo on inside a session, and
direction verification) shall be accepted only inside a calibration or service session, with the service interlock
in SERVICE (propulsion disabled in hardware), the vehicle stationary, the deadman not held and the owning requester's
link fresh. It shall stay inside the bounds of the architecture's service movement rules, including a movement check
when no calibration exists, and the procedure shall be rider-free. No request, confirmation (including the
horn-removed confirmation), calibration state or recovery of communication shall authorize a movement by itself or
bypass these conditions. Method: T, B, W. **Safety.**

### R32 - Visual commissioning feedback

Every sensor, controller, actuator and communication interface added to the vehicle shall come with a diagnostic view
that lets the person assembling and testing it see what the controllers receive and command, sufficient to commission
it independently of terminal output. Each feature spec shall state what its commissioning view shows. The instrument
cluster shall become the primary onboard commissioning, troubleshooting and diagnostic interface; terminal output
remains for automated testing and debugging. Method: I, D.

### R33 - Module health diagnostics

The instrument cluster shall show, for every module in the vehicle's registry, its state (Initializing, Online,
Online with warnings, Online with faults, Degraded, Stale, Offline, Unknown or Not installed) and, where the module
supports it, its identity, role, hardware revision, firmware and protocol versions, connection type, uptime,
heartbeat and its age, message rate, missed messages, errors, restarts and reset reason, warnings, faults and
communication history. Unsupported or unconfirmed values shall be shown as unavailable or unknown, never invented. A
module that is not installed shall raise no fault. A healthy network shall never be presented as proof that the
vehicle is safe; the vehicle controller remains the authority for readiness. Production delivery is in Features 007
and 008. Method: T, B, W.
