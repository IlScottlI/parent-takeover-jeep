---
title: Architecture
summary: The drive-by-wire system's components, the single-authority control model, the vehicle states and the register of system decisions.
category: System
audience: Developers
tags: [system, architecture, authority, states, decisions]
order: 11
---

# Architecture

## Purpose

The vehicle keeps its toy-car feel for the child: a steering wheel and a pedal. Underneath, nothing is mechanical
between the child and the wheels. The vehicle controller reads what the child asks for, decides whether to allow it,
and commands the steering servo and the motor controller. Because every command passes through one decision point,
a parent can take over, a fault can stop the vehicle, and a maintenance screen can calibrate it.

## Scope

**In scope for the initial release:** steering by wire, propulsion by wire, the parent remote with deadman and stop,
the instrument cluster with guided calibration, rider-free testing on a fixture, wheels-up and on the ground, and the
factory 12 V battery.

**Not in scope for the initial release:** autonomy of any kind (Raspberry Pi 4, LiDAR, ROS 2, a fleet controller over
VDA 5050), the Milwaukee M18 battery, riding by a child or any person, over-the-air firmware updates, and any form of
safety certification. Autonomy is a separate track with its own specs; see [Plan](05-plan.md#autonomy-boundary).

## Context

```mermaid
flowchart LR
  SW["Steering wheel<br/>steering input sensor"] -->|analog| VC
  PED["Accelerator pedal<br/>Hall effect"] -->|analog| VC
  FB["Steering feedback sensor<br/>on the linkage"] -->|analog| VC
  XB["Parent remote<br/>Xbox Series controller"] -->|Bluetooth LE| VC
  VC["Vehicle controller<br/>ESP32-S3 N16R8"] -->|servo pulses| SERVO["Steering servo<br/>150 kg·cm"]
  VC -->|packet serial| RC["Motor controller<br/>RoboClaw 2x30A"]
  RC --> MOT["Rear motors"]
  VC <-->|framed serial| BR["Telemetry bridge<br/>ESP32"]
  BR <-->|link to confirm| IC["Instrument cluster<br/>CrowPanel 7-inch"]
  USB["Maintenance console<br/>USB serial"] <--> VC
  SERVO -.moves.-> FB
```

Power: the factory 12 V battery feeds the motor controller through the main fuse and switch, the servo supply, and
a separate logic supply for the vehicle controller. See [Hardware interfaces](02-hardware-interfaces.md#power).

## Components

| Component | Does | Never does |
| --- | --- | --- |
| Vehicle controller | Reads all sensors, validates them, decides drive authority and the propulsion permit, commands the steering servo and the motor controller, latches faults, stores calibration, logs events | Delegates a driving or safety decision to another device |
| Steering servo | Holds the position the vehicle controller commands, using its own internal position loop | Receives a command from anything but the vehicle controller |
| Motor controller | Drives the motors at the duty the vehicle controller commands; stops the motors when the vehicle controller stops talking to it (serial timeout) | Takes the pedal or any other input directly |
| Parent remote | Sends the parent's sticks and buttons to the vehicle controller | Commands anything without the deadman held |
| Telemetry bridge | Relays telemetry from the vehicle controller to the instrument cluster, and the cluster's requests back ([cluster link](#cluster-link)) | Decides anything, changes a frame, or builds a request of its own |
| Instrument cluster | Shows state, faults, module health and calibration guidance; sends requests from the closed list of the [cluster link](#cluster-link) (calibration steps, service movement, fault acknowledgement, information) | Commands steering or propulsion; assigns drive authority; shows old data as if it were current |
| Maintenance console | Same requests as the instrument cluster, over USB, for bench work | The same as the instrument cluster |

## Control authority

The vehicle controller is the only authority over steering and propulsion
([R9](../requirements.md#r9---the-vehicle-controller-holds-all-authority)). Other devices are **sources** (they
supply commands the vehicle controller may adopt) or **requesters** (they ask for an action the vehicle controller
may grant or refuse, with a reason).

### Sources and their rank

| Rank | Source | Has authority when |
| --- | --- | --- |
| 1 | Fault and interlock logic | Always. A latched fault removes the propulsion permit and sets the steering reaction in [Safety](03-safety.md#fault-reactions), whatever the other sources say. One exception is *proposed* (Feature 002 Q3): during a steering input sensor fault the parent may steer, never propel |
| 2 | Parent stop | The parent pressed the stop button. Latches until acknowledged ([R20](../requirements.md#r20---parent-stop)) |
| 3 | Parent | The parent remote's link is healthy and the deadman is held ([R19](../requirements.md#r19---parent-remote-with-deadman)). A deadman press during a calibration session aborts the session first |
| 4 | Maintenance | A calibration session is open. It opens only from Standby, or from Fault for a calibration fault, while the vehicle is stationary, the propulsion permit is withdrawn and the deadman is not held ([R16](../requirements.md#r16---no-propulsion-during-calibration)) |
| 5 | Rider | None of the above applies and the child has engaged by pickup (SD16). The child's steering needs no parent link; the child's pedal propels only under SD12 |
| – | Autonomy | Never in the initial release. No code path exists ([R28](../requirements.md#r28---autonomy-is-kept-separate)) |

**Pickup.** After every start, fault clear, calibration session and parent handback, the drive authority is None
and the steering servo holds the measured position. The child engages only when the steering input is valid and
within the pickup tolerance of the held command (*proposed* SD16, 3 % of the span). Until then, turning the steering
wheel moves nothing; once it matches, the wheels follow from where they are. Nothing ever slews the wheels toward
the steering wheel on its own.

**Stationary** means the propulsion permit has been withdrawn and the propulsion command has been zero for at least
2 s *proposed*. From the propulsion feature on, it also requires the motor controller to report no motion (a contract
to confirm in that feature).

The **drive authority** is exactly one of Parent, Maintenance, Rider or None at any instant. It is reported in
telemetry and every change is logged with its reason
([R25](../requirements.md#r25---event-log)).

### Transitions

| From | To | When | What happens to the commands |
| --- | --- | --- | --- |
| Rider or None | Parent | Deadman pressed with a healthy link | Steering slews from the current command to the parent's command at the normal rate limit; propulsion follows the parent's trigger from zero |
| Parent | None | Deadman released | Propulsion command goes to zero and steering holds. The child engages again by pickup and propels only after the pedal reads released (*proposed*, Feature 002 Q1). Under a steering input sensor fault the child cannot engage |
| Parent | None | Link lost while the deadman was held | Propulsion command goes to zero and a fault latches; steering holds its last command |
| None | Rider | Pickup: the steering input is valid and within the pickup tolerance of the held command | Steering follows the child from the held position, with no jump |
| Rider | None | A fault that blocks the child, such as a steering input sensor fault | Steering reacts as the fault reaction table says |
| None | Maintenance | Calibration requested under the rules of rank 4 | Steering follows the calibration session only; propulsion stays withdrawn for the whole session |
| Maintenance | Parent | Deadman pressed during a session | The session is aborted and the previous calibration kept; parent steering slews from the held command; propulsion stays withdrawn until the vehicle is armed again |
| Maintenance | None | Session committed or aborted | With a valid calibration active, the command is re-seeded from the measured position under it and held; with none, servo pulses stop and the servo supply is switched off. Nothing moves until a source engages |

No transition ever moves the steering to center on its own
([R13](../requirements.md#r13---no-automatic-centering-on-a-fault)).

## Cluster link

*Proposed* (SD17), subject to the owner's final architecture and safety review once the outstanding review findings
are resolved ([Feature 002](../features/002-system-specification.md#open-questions), Q11). The owner supports the
direction (2026-11-17).

### What changes from the original design

The original telemetry design was **one-way**: the vehicle controller sent telemetry out through the telemetry
bridge and listened to nothing coming back. That kept the vehicle controller focused on control, with no input from
the display that it had to judge.

Guided calibration, service movement, pedal calibration and fault acknowledgement on the instrument cluster need the
cluster to **ask** the vehicle controller for something. The return path adds exactly that and nothing more:

| Responsibility | Vehicle controller | Telemetry bridge | Instrument cluster |
| --- | --- | --- | --- |
| Decides whether a request is allowed | Yes, every time, at the moment it arrives | No | No |
| Moves an actuator, assigns drive authority, grants the propulsion permit | Only the vehicle controller, by its own rules | Never | Never |
| Builds a request | No | Never | Yes, from the closed list only |
| Shows the result | No | No | Yes, only what the vehicle controller answered or reported |

Physical bench experiments that only show data (for example [TP-003](../test-procedures/README.md)) keep the original
one-way flow and carry no request path at all.

### Shape

```mermaid
sequenceDiagram
  participant IC as Instrument cluster
  participant BR as Telemetry bridge
  participant VC as Vehicle controller
  VC->>BR: Telemetry at 20 Hz, events, heartbeat
  BR->>IC: Relayed unchanged
  IC->>BR: Request (requester, session, id, type, arguments), heartbeat
  BR->>VC: Relayed unchanged, at once
  VC->>BR: Response (id, Accepted, Refused with reason, or Result)
  BR->>IC: Relayed unchanged
```

The link is asymmetric. Downstream carries telemetry, events and responses. Upstream carries only requests and a
heartbeat. Every rule below is enforced in the vehicle controller
([R30](../requirements.md#r30---the-cluster-link-only-carries-requests-upstream)).

### Rules

1. **A closed list of requests.** The vehicle controller decodes only the request types in the table below. An
   unknown or malformed request is refused and logged.
2. **Nothing upstream commands an actuator.** No request carries a steering angle, a servo pulse, a motor command, a
   drive authority or the propulsion permit. There is no "move to" and no "keep moving" request.
3. **No bypass.** No request, confirmation, calibration state or recovery of communication bypasses a movement
   interlock. Every servo movement inside a session, including switching the servo on, is a
   [service movement](#service-movement) and meets every condition of
   [R31](../requirements.md#r31---restricted-service-movement) at that moment.
4. **The vehicle controller decides.** It checks every rule when the request arrives and answers exactly once:
   Accepted, Refused with a reason code, or a Result. The cluster greys out controls from telemetry for convenience
   only; nothing relies on it.
5. **Bound to a session.** Every request inside a session carries the session id. A request whose session id is not
   the current session is refused, so a delayed request from an aborted session can never act in a new one.
6. **Ordered and idempotent.** Each requester numbers its requests with ids that only increase within the requester's
   boot. A request whose id is lower than or equal to the last one accepted from that requester is refused, except an
   exact repeat of the last id, which gets the original answer and is not executed again. After a lost response the
   requester retries with the same id; after a refusal it uses a new id.
7. **One owner per session.** The requester that opened a session (the instrument cluster or the maintenance
   console) owns it. Requests for that session from the other requester are refused, except `cal.abort`, which either
   may send.
8. **Liveness both ways.** Each requester sends a heartbeat every 200 ms *proposed*: the instrument cluster over the
   bridge, and the maintenance console tool over USB while a session is open. When the owning requester's heartbeat
   is older than 500 ms *proposed*, the vehicle controller aborts its session (see
   [Ending a session](#ending-a-session)). A request that arrives while its requester is stale is refused. When
   telemetry is older than 500 ms *proposed*, the cluster marks it stale.
9. **Recovery never resumes.** When communication returns, nothing that was in progress continues. The cluster shows
   "Communication lost — vehicle state unknown" until fresh telemetry reports the vehicle controller's actual state
   and calibration generation; any service work needs a new session.
10. **The bridge only relays.** It forwards each frame at once, unchanged, holds no queue, drops corrupted frames,
    and has no code that builds a request.
11. **The request path is wired end to end** (*proposed*, Feature 002 Q11). Downstream telemetry may go by radio, but
    a radio request path would accept requests from any nearby device. If the owner chooses radio for the bridge to
    the cluster, upstream frames need encryption, pairing and an allowlist, specified in Feature 008 before any code.
12. **Rate limited.** The vehicle controller accepts at most 20 requests per second per requester and at most one
    outstanding service movement. A movement is outstanding from its acceptance until the vehicle controller reports
    it finished (the command reached its target and the feedback settled) or ended by a fault; a further movement
    request meanwhile is refused, never queued.

### Requests

| Request | Accepted only when (checked by the vehicle controller) | Effect |
| --- | --- | --- |
| `cal.open` (kind: `servo_setup` or `linkage`) | Standby, or Fault for a calibration fault; stationary; propulsion permit withdrawn; deadman not held; no session open | Opens a session of that kind; drive authority becomes Maintenance |
| `service.horn_removed` | A `servo_setup` session is open | Records the operator's confirmation that the servo horn is off. Moves nothing and enables nothing by itself; a `servo_setup` session refuses movement until it is recorded |
| `service.jog` (direction, small or large) | Every condition of [R31](../requirements.md#r31---restricted-service-movement) and of [Service movement](#service-movement) | One bounded service movement |
| `cal.capture` | The current point's reading is stable and no movement is outstanding | Records the point in the session; nothing is stored |
| `cal.review` | Every point of the session is captured | Returns each validation rule with pass or fail |
| `cal.provisional` | The review passed | Loads the captured set as a **provisional** calibration, used only inside this session; the stored calibration is untouched |
| `cal.verify_direction` (start, stop) | A provisional calibration is loaded and every condition of R31 holds | Starts or stops direction verification, a restricted service movement (see [Calibration procedures](#calibration-procedures)) |
| `cal.confirm_direction` (yes or no) | Direction verification has run and its automatic check passed | Records the operator's visual check. No ends the session as a failed verification |
| `cal.commit` | The provisional calibration passed its automatic direction check and the operator answered yes | Writes the calibration to the unused slot, reads it back, verifies it and only then activates it; returns its generation |
| `cal.abort` | A session is open | Ends the session (see [Ending a session](#ending-a-session)) |
| `fault.ack` | The [clearing rules](03-safety.md#clearing-a-fault) are met | Clears the latched faults whose conditions are gone |
| `info.read`, `log.read` | Always | Returns hardware and firmware information, or a page of the event log |

Pedal calibration requests follow the same pattern and are added with the pedal in Feature 006; their path from the
cluster arrives in Feature 008.

## Calibration procedures

*Proposed*, replacing the single "first calibration" flow after the owner's review of 2026-11-17. Each stage is a
separate step of a reviewed test procedure.

| Stage | Done how | Servo | What it establishes |
| --- | --- | --- | --- |
| 1 Servo setup | A `servo_setup` session, horn removed and confirmed, service interlock in SERVICE | Unloaded; nothing attached to the output shaft | That the servo responds across its confirmed pulse range, which way an increasing pulse turns it, and the installation pulse. Stored as the servo setup record, not as a calibration |
| 2 Linkage reconnection | Main switch off, by hand, under the procedure | No power | The horn fitted at the installation position with the wheels straight, and the linkage connected. No firmware step; no confirmation from it authorizes anything |
| 3 Linkage calibration | A `linkage` session, service interlock in SERVICE | Connected | Steering wheel left, center and right (no movement), then front wheels left, center and right by service movement, each capture holding the servo pulse and the feedback reading |
| 4 Review and provisional | `cal.review`, `cal.provisional` | Holding | The validation rules; the provisional calibration |
| 5 Direction verification | `cal.verify_direction`, restricted service movement | Following the steering wheel through the provisional calibration at half the normal rate *proposed*, inside the provisional limits | Automatic check: turning the steering wheel left moves the feedback reading toward the provisional left, and right toward right. Then the operator's visual yes or no |
| 6 Final commit | `cal.commit` | Holding | The new calibration, active only after write, read-back and verification |

The previous valid calibration stays stored and active outside the session until stage 6 succeeds. If stage 5 fails
(the automatic check, a No, a timeout or a lost link), the provisional calibration is discarded, nothing new is
activated, and a calibration verification fault latches, so propulsion stays withdrawn until it is resolved and
acknowledged.

### Service movement

A service movement is a `service.jog` step, the switching on of the servo inside a session, or direction
verification. Each is accepted only under every condition of
[R31](../requirements.md#r31---restricted-service-movement), and additionally:

| Situation | Bounds |
| --- | --- |
| `servo_setup`, horn removal not recorded | Refused |
| `servo_setup`, first movement | Switches the servo on at the installation pulse *proposed* (1500 µs, or the confirmed center pulse) |
| `servo_setup`, later movements | Steps inside the servo's confirmed pulse range |
| `linkage`, no valid calibration, first movement | Switches the servo on at the stored installation pulse. If the feedback reading then moves by more than 5 % of full scale *proposed* within 500 ms, an uncalibrated tracking fault latches |
| `linkage`, no valid calibration, later movements | Steps inside the provisional travel window around the installation pulse (±250 µs *proposed*, from E6) and inside the servo's range. Each step must move the feedback reading in a consistent direction by at least 0.5 % of full scale *proposed* for a large step, and never toward within 3 % of the sensor's electrical end; otherwise an uncalibrated tracking fault latches |
| `linkage`, with a valid calibration | Steps inside the active calibration's limits plus 5 % of the span *proposed*, and inside the servo's range; the normal tracking check applies |
| Direction verification | Inside the provisional limits less the limit margin, at half the normal rate *proposed* |

### Provisional movement values

The owner decided on 2026-11-17 that these values are **not final**. They are placeholders that let the rules above be
written and host-tested; each is replaced by a value derived from measurements on the real servo and steering
mechanism, in a controlled experiment under a reviewed test procedure, before any service movement runs on the
vehicle. Until then no procedure may rely on them as safe limits.

| Value | Placeholder | Why this starting point | How the final value is found | Where |
| --- | --- | --- | --- | --- |
| Requester heartbeat | 200 ms | Several heartbeats fit inside the 500 ms stale threshold, so one lost frame does not abort a session | Measure the interval and jitter of heartbeats over the real link (console over USB first, the bridge later) for a long run; set the period so the worst observed gap is well inside the stale threshold, and the threshold short enough that a stopped jog cannot run on noticeably | TP-003 (bench path), Feature 007 |
| Uncalibrated travel window | ±250 µs around the installation pulse | Roughly a quarter of a typical servo's travel either side of center, before the linkage geometry is known | Measure pulse width against horn angle on the fixture (µs per degree), then the steering angle from straight to each mechanical stop on the vehicle; the window is the pulse change that reaches a stated fraction of the travel short of the stops | E4, E6, TP-006, TP-007 |
| Switch-on movement threshold | 5 % of full scale within 500 ms | Larger than any plausible sensor noise, smaller than a meaningful steering movement | Measure the feedback reading's change when the servo is switched on at the installation pulse with the wheels already there, repeated; the threshold sits above the largest observed change plus noise, with the margin stated | E3, E4, TP-006 |
| Minimum response per large step | 0.5 % of full scale | A 25 µs step should move a servo several degrees; half a percent catches a step that moved nothing | Measure the feedback change per small and large step on the fixture and with the linkage loaded on the vehicle, including deadband and backlash; the minimum is a stated fraction of the smallest response measured | TP-006, TP-007 |
| End margin | 3 % of the sensor's electrical range | Keeps the feedback potentiometer clear of its end and of the band where an open wire reads | Measure each potentiometer's end readings, noise and part tolerances in the final circuit; the margin covers the spread with a stated factor | E3 (variant B), E6 |
| Allowance beyond the calibrated limits | 5 % of the span | Lets a recalibration reach slightly past the old limits | Measure the distance between the calibrated limits and the mechanical stops on the vehicle; the allowance stays below it with margin | E6, TP-007 |
| Direction verification rate | Half the normal rate limit | Slow enough for the operator to see the direction before much travel | Measure the servo's slew rate (E4); choose the rate so the wheels move a visible but small angle in the first second, and confirm with the operator in the wheels-up procedure | E4, TP-007 |

Each final value is recorded as a decision in the feature that measured it, with the measurements, and replaces its
placeholder here in the same pull request.

### Ending a session

| How it ends | Calibration | Servo |
| --- | --- | --- |
| Final commit succeeded | The new one is active | Re-seeded from the measured position under the new calibration, then held |
| Abort, deadman, stale owner, any fault, with a valid calibration active | The previous one stays active | Re-seeded from the measured position under the previous calibration, then held |
| The same, with no valid calibration (servo setup or first linkage calibration) | None; the calibration fault stays latched | Pulses stop and the servo supply is switched off, the only reaction possible without a calibration; it is not centering |
| Direction verification failed | Nothing new is activated; a calibration verification fault latches | As the two rows above, by whether a previous calibration exists |

## Module registry and health

*Proposed* design for [R33](../requirements.md#r33---module-health-diagnostics), owner direction of 2026-11-17
(SD21). The instrument cluster reports module health; the vehicle controller remains the authority for readiness and
every safety decision. A heartbeat proves only that a module is talking, not that it is healthy or safe.

### Registry

The vehicle's configuration lists every module it expects, so a missing module is told apart from one that is not
fitted. The initial registry:

| Module | Role | Expected | Link |
| --- | --- | --- | --- |
| B1 | Vehicle controller | Required | Source of all vehicle telemetry |
| B2 | Telemetry bridge | Required once Feature 007 is installed | UART to B1; link to the cluster |
| IC | Instrument cluster | Required once Feature 007 is installed | Through B2 |
| B3 | Spare | Not installed | None |

Later modules join the registry with their own feature: the motor controller (006), the parent remote (005),
additional sensor modules, and a future autonomy computer, which is listed only when its own specification exists and
adds no autonomy function to the initial release ([R28](../requirements.md#r28---autonomy-is-kept-separate)).

### Module states

| State | Means |
| --- | --- |
| Not installed | Not expected in this configuration. Never a fault |
| Unknown | Expected, but nothing has been heard since the cluster started, or the information cannot be confirmed |
| Initializing | Talking, reporting that it is starting up |
| Online | Talking, reporting normal status |
| Online with warnings | Talking, reporting warnings |
| Online with faults | Talking, reporting faults |
| Degraded | Talking, with message loss or errors above a threshold |
| Stale | Was talking; nothing for longer than its stale threshold |
| Offline | Stale for longer than its offline threshold, or reported disconnected |

### What each module reports

Where the module supports it: name, unique identifier, role, hardware revision, firmware version, protocol version,
connection type, uptime, last heartbeat and its age, message rate, missed messages, communication errors, restart count
and last reset reason, active warnings and faults, and the history of communication loss and recovery. A value that is
not supported or cannot be confirmed is shown as **unavailable** or **unknown**, never invented.

Production rules (Features 007 and 008): unique module identities; a defined heartbeat per module; sequence tracking;
explicit stale and offline thresholds; expected against installed configuration; firmware and protocol compatibility
checks; loss and recovery events; module-specific fault reporting. What the vehicle must do when it loses each
operational module is defined and reviewed separately for each module; losing a diagnostic display or a nonessential
module must not make the vehicle less safe.

## Vehicle states

```mermaid
stateDiagram-v2
  [*] --> Boot
  Boot --> Standby: self-test passed, calibration valid, sensors valid
  Boot --> Fault: self-test failed or calibration invalid
  Standby --> Active: armed (SD12), pedal released
  Active --> Standby: disarmed
  Standby --> Calibration: calibration requested, stationary
  Fault --> Calibration: only for a calibration fault
  Calibration --> Standby: committed or aborted with a valid calibration
  Calibration --> Fault: aborted with no valid calibration
  Active --> Fault: fault latched
  Standby --> Fault: fault latched
  Fault --> Standby: condition gone and acknowledged
```

| State | Steering | Propulsion permit |
| --- | --- | --- |
| Boot | No servo pulses until the feedback sensor and calibration are valid; the first command equals the measured position ([R14](../requirements.md#r14---safe-start)) | Withdrawn |
| Standby | Holds the measured position until a source engages, then follows it | Withdrawn |
| Active | Follows the source with authority | Granted while no fault is latched |
| Calibration | Follows the calibration session | Withdrawn |
| Fault | As the [fault reaction](03-safety.md#fault-reactions) table says; never driven to center | Withdrawn until the fault is resolved and acknowledged ([R15](../requirements.md#r15---no-propulsion-after-an-unresolved-sensor-fault)) |

## Firmware structure

The firmware is split so that every safety decision can be tested on a computer, without hardware:

| Layer | Holds | Tested by |
| --- | --- | --- |
| Core | Signal validation, calibration sessions and their validation, the steering map and command shaping, tracking supervision, the fault manager, the authority arbiter, the propulsion permit, link supervision, message framing | Host tests, run in CI ([R27](../requirements.md#r27---automated-host-tests)) |
| Adapters | ADC sampling, servo pulse output, UART, Bluetooth LE, non-volatile storage, watchdog | Bench tests under a reviewed test procedure |
| Application | The control loop that reads adapters, runs the core and writes adapters, on a fixed period | Bench and wheels-up tests |

The core has no Arduino, ESP-IDF or FreeRTOS include. Time is passed in, never read, so tests can control it.

## Decision register

Decisions SD1 to SD11, SD19 and SD20 were made by the owner on 2026-11-17, and SD21 is the owner's direction with a
*proposed* design. SD12 to SD18 are *proposed* and are open questions in
[Feature 002](../features/002-system-specification.md#open-questions) until the owner answers them.

| # | Decision | Status |
| --- | --- | --- |
| SD1 | The vehicle controller is an ESP32-S3 N16R8 (16 MB flash, 8 MB octal PSRAM) | Owner, 2026-11-17 |
| SD2 | Power is the factory 12 V battery; the Milwaukee M18 comes later in its own feature | Owner, 2026-11-17 |
| SD3 | The steering input sensor is a 10 kΩ linear potentiometer coupled to the custom 3/8-inch threaded steering shaft. The AS5600 magnetic sensor is not selected | Owner, 2026-11-17 |
| SD4 | A second potentiometer measures the actual steering linkage position | Owner, 2026-11-17 |
| SD5 | The steering actuator is a DSServo 150 kg·cm servo on a dedicated regulated supply | Owner, 2026-11-17 |
| SD6 | Propulsion uses the RoboClaw 2x30A (already purchased); the accelerator is a proportional Hall-effect pedal | Owner, 2026-11-17 |
| SD7 | The parent remote is an Xbox Series controller with a hold-to-enable LB deadman | Owner, 2026-11-17 |
| SD8 | The 7-inch CrowPanel ESP32-S3 is the instrument cluster and maintenance interface, reached through a separate telemetry bridge ESP32; the vehicle controller keeps all authority | Owner, 2026-11-17 |
| SD9 | The instrument cluster guides a left, center, right calibration of both potentiometers and the vehicle controller validates it before committing | Owner, 2026-11-17 |
| SD10 | A fault never drives the steering to center by itself; propulsion is prevented during calibration and after an unresolved sensor fault | Owner, 2026-11-17 |
| SD11 | The project is an experimental, non-certified prototype; early testing is rider-free on a fixture or wheels-up; autonomy is a separate track; nothing is deployed to hardware or actuated before its design and test procedure are reviewed | Owner, 2026-11-17 |
| SD12 | *Proposed:* the child's pedal can propel the vehicle only while the parent remote is connected with a healthy link and the vehicle was armed from it (supervised driving). The child's steering needs no link. The deadman gives the parent authority; releasing it returns authority to None until the child engages by pickup | Feature 002 Q1 |
| SD13 | *Proposed:* the steering feedback sensor supervises the servo (tracking check) and does not close an outer position loop in the initial release | Feature 002 Q4 |
| SD14 | *Proposed:* firmware is built with PlatformIO, the Arduino-ESP32 framework for the adapters, and a framework-free core tested on the host with Unity | Feature 002 Q7 |
| SD15 | *Proposed:* the vehicle controller and the telemetry bridge talk over a wired UART with framed, sequenced, CRC-checked messages | Feature 002 Q6 |
| SD16 | *Proposed:* the child engages steering by pickup, never by the wheels slewing to the steering wheel; see [Control authority](#control-authority) | Feature 002 Q10 |
| SD17 | *Proposed:* the telemetry bridge becomes two-way and asymmetric: telemetry and responses down, a closed list of requests up, with every decision in the vehicle controller; see [Cluster link](#cluster-link). This revises SD8's one-way bridge. The owner supports the direction; final architecture and safety review follows the resolution of the outstanding findings | Feature 002 Q11 |
| SD18 | *Proposed:* a keyed service interlock disables propulsion in hardware and is read by the vehicle controller; every service movement is possible only with it in SERVICE ([R31](../requirements.md#r31---restricted-service-movement)). The owner supports the direction; final review as for SD17 | Feature 002 Q12 |
| SD19 | Three identical Lonely Binary ESP32-S3 N16R8 boards: B1 the vehicle controller, B2 the telemetry bridge, B3 spare and development; the CrowPanel is the instrument cluster. See [Hardware inventory](07-hardware-inventory.md) | Owner, 2026-11-17 |
| SD20 | Visual commissioning feedback is a development principle: every new sensor, controller, actuator or communication interface comes with a diagnostic view sufficient to commission it, and the instrument cluster becomes the primary onboard commissioning and diagnostic interface ([R32](../requirements.md#r32---visual-commissioning-feedback)) | Owner, 2026-11-17 |
| SD21 | Module-level health diagnostics on the instrument cluster, with a registry of expected modules ([R33](../requirements.md#r33---module-health-diagnostics)); the design in [Module registry and health](#module-registry-and-health) is *proposed* | Owner direction, 2026-11-17 |
