---
title: "Feature 002: System specification"
summary: The drive-by-wire system specification and phased plan for the Power Wheels Jeep Wrangler 4xe; draft for the owner's review.
category: Feature Specs
audience: Developers
tags: [system, specification, safety, plan]
order: 2
---

# Feature 002: System specification

**Status:** Draft, 2026-11-17, revised the same day for Feature 004 and again after the owner's review of that day
(module health, visual commissioning, the second independent review's findings). Awaiting the owner's answers to the
open questions below; SD17 and SD18 await their final architecture and safety review.
**Progress:** [log](../progress/002-system-specification.md).
**Requirements:** R6, R7, R8, R28.

**In one sentence:** the owner can read, correct and accept one specification of the whole drive-by-wire system
(architecture, hardware interfaces, safety, requirements, verification, plan and risks) before any firmware exists.

**Scope:**

| # | Delivers | Priority |
| --- | --- | --- |
| S1 | [Architecture](../system/01-architecture.md): components, control authority, vehicle states, firmware layering, decision register | P1 |
| S2 | [Hardware interfaces](../system/02-hardware-interfaces.md): every interface with its failure detection, the power layout and a proposed pin assignment | P1 |
| S3 | [Safety](../system/03-safety.md): prototype status, testing rules, hazards, fault reactions, interlocks, safe start, fault clearing | P1 |
| S4 | [Requirements](../requirements.md#product-requirements) R6 to R33, each with its verification methods | P1 |
| S5 | [Verification](../system/04-verification.md): methods, test levels, the automated test matrix, the test procedure gate and its [template](../test-procedures/README.md) | P1 |
| S6 | [Plan](../system/05-plan.md): phases, features, exit gates, the autonomy boundary | P1 |
| S7 | [Risks](../system/06-risks.md): the register of unknowns that could change the design | P2 |
| S8 | A draft spec for the first functional milestone, [Feature 003: Steering by wire](003-steering-by-wire.md) | P1 |
| S9 | The agent instructions carry the hardware and fault rules, so no session can skip them | P1 |

**Not in scope:**

- Any firmware, test code or build configuration. The first code arrives in Feature 003: throwaway experiment
  firmware in its Step 0, under reviewed test procedures, then the product firmware from its step 1.
- Flashing any board or commanding any actuator.
- Specs for Features 005 to 010. The plan reserves their numbers; each is written when its phase starts.
- Wiring diagrams and a bill of materials. Feature 003 adds the steering wiring once E1 and E2 settle the servo supply
  and the board.
- The protocol message catalogue between the vehicle controller and the telemetry bridge (Feature 007).
- Autonomy, the Milwaukee M18 battery and rider use, which the plan keeps out of the initial release.

## Acceptance scenarios

- **S1.1** Given the architecture page, when the owner reads the authority rank and transitions, then every source is
  either ranked or excluded, and no path lets a display, console or bridge message grant authority.
- **S1.2** Given the decision register, when the owner compares it with the confirmed decisions of 2026-11-17, then
  each one appears in the decision register (SD1 to SD11, SD19, SD20, SD21) and every recommendation of the
  designer is marked *proposed*.
- **S2.1** Given the hardware interfaces page, when the owner reads any interface, then it names how its failure is
  detected, and every value not confirmed from a source is marked *proposed* or **contract to confirm**.
- **S3.1** Given the fault reaction table, when the owner reads any row, then it states the steering reaction and the
  propulsion reaction, and no row commands center.
- **S3.2** Given the testing rules, when the owner reads them, then they require rider-free testing, fixture before
  wheels-up before ground, and a reviewed procedure before any flash or actuation.
- **S4.1** Given the requirements page, when the record check runs, then every requirement from R6 is cited by a spec
  or marked deferred, and each names its verification methods.
- **S5.1** Given the verification page, when the owner looks for the four test categories they asked for
  (calibration, input validity, control authority, communication failures), then each has a row in the automated
  test matrix naming its cases and the feature that adds them.
- **S6.1** Given the plan, when the owner reads it, then steering is the first functional milestone and autonomy is
  outside every initial-release phase.
- **S7.1** Given the risk register, when the owner reads any risk, then it names the experiment or feature that settles
  it.
- **S8.1** Given Feature 003, when the owner reads it, then it is a Draft that writes no actuator code before its
  Step 0 and reviewed test procedures, and its scope does not include propulsion.
- **S9.1** Given `AGENTS.md`, when a coding agent starts a session, then it is told never to flash or actuate without a
  reviewed test procedure and never to center the steering as a fault reaction, with links to the owning pages.

## Changes to existing behavior

| Existing behavior | Change | Owner page |
| --- | --- | --- |
| The starter's architecture page described only the record and the gate | Modified: it now points at the system specification for the product | [Architecture](../architecture.md) |
| `AGENTS.md` described a stack-neutral starter | Modified: it names the product and adds the hardware and fault rules | [AGENTS.md](../../AGENTS.md) |

## Decisions taken at review

None yet. The owner's decisions given with the brief on 2026-11-17 are recorded as SD1 to SD11 in the
[decision register](../system/01-architecture.md#decision-register).

## Why

The vehicle will carry a small child eventually, and the system will be built by an agent in many sessions. A spec
that settles who has authority, what happens on each fault and how every hardware step is gated has to exist before
the first line of firmware, or each session will reinvent those answers. The owner's other projects show that a
reviewed specification with numbered requirements and a gate keeps that reasoning in one place.

## What the person sees

1. The owner opens the [system specification](../system/README.md) and reads it in the order it gives.
2. The owner answers the open questions below, or accepts the recommended answers.
3. Each answer becomes a decision here and, where it settles a *proposed* item, the system pages are updated in the
   same commit.
4. The owner accepts the specification. Its status becomes reviewed, and Feature 003 goes to its own review.

## Design

### Data

No data. The specification is Markdown under `docs/system/`, `docs/requirements.md` and `docs/test-procedures/`.

### Backend

No firmware.

### Interface

No interface. The system pages are the deliverable.

### Permissions

No change.

### Migration and rollback

Not applicable; the pages are new.

## Open questions

| # | Question | Recommended answer | Who decides |
| --- | --- | --- | --- |
| Q1 | When may the child drive, and what happens when the parent releases LB? | Supervised driving (SD12): the child drives only while the parent remote is connected with a healthy link and the vehicle was armed from it. Pressing LB gives the parent authority; releasing it sets propulsion to zero and authority to None with the steering held; the child engages again by pickup (Q10) and must release the pedal before propulsion resumes | Owner |
| Q2 | Which parent remote button is the parent stop, and does it latch? | B, latching until acknowledged with a button combination (R20) | Owner |
| Q3 | During a steering input sensor fault, may the parent still steer with LB held? | Yes, steering only. Propulsion stays withdrawn until the fault is resolved and acknowledged, so the parent can straighten the wheels on the stand or in the yard | Owner |
| Q4 | Should the steering feedback sensor close an outer position loop around the servo? | No for the initial release (SD13). It supervises tracking and calibrates; the servo's own loop positions it. An outer loop can be added later with its own spec | Owner |
| Q5 | How is the servo supply chosen? | After E1 confirms the servo's voltage and stall current: a regulator rated at least 1.5 times the stall current, buck-boost if the servo is a 12 V part, with an enable switched by the vehicle controller and its own fuse | Owner |
| Q6 | How does the telemetry bridge reach the instrument cluster, and why a separate bridge? | Wired UART from the vehicle controller to the bridge (SD15). For bridge to cluster, wired UART if the CrowPanel exposes one, else ESP-NOW. Please confirm the reason for the bridge (distance, radio, isolation), because it decides that link | Owner. **Answered 2026-11-22:** the bridge is the owner's spare ESP32-S3 board, identical to B1. B1 to bridge is wired UART on B1's own UART pins, never its CH340 port, because opening that port restarts B1 (RK19). Bridge to cluster is **wireless** (ESP-NOW expected), with the CrowPanel and the bridge each on 5 V USB from the logic buck through power-only leads. Reason for the bridge: **radio isolation**. B1's radio stays with the Xbox controller's BLE link, and no Wi-Fi stack runs on the steering controller. Before the laptop leaves: B1 stores its own calibration and settings. Q11 (requests over radio) is decided in the bridge feature's spec |
| Q7 | Which firmware toolchain? | PlatformIO, the Arduino-ESP32 framework for adapters, a framework-free core tested on the host with Unity (SD14). The Bluetooth LE framework version is pinned by Feature 005's Step 0 | Owner |
| Q8 | Who may clear a latched fault? | As in [Clearing a fault](../system/03-safety.md#clearing-a-fault): condition gone 1 s, stationary, pedal released, then an acknowledgement from the parent remote, or a request from the console or cluster that the vehicle controller checks | Owner |
| Q9 | Is the phase order right: steering (003) with the simulated cluster UI (004) alongside it, then parent remote (005), propulsion (006), cluster on the panel (007) and its request path (008), ground trials (009), M18 (010)? | Yes. Steering stays the first physical milestone; 004 touches no hardware. The parent remote must exist before propulsion so there is always a stop; the cluster's port follows, because calibration works from the maintenance console meanwhile | Owner |
| Q10 | How does the rider regain steering after a start, a fault clear, a calibration or a parent handback? | By pickup (SD16): steering holds where the wheels are, and the child's steering engages only once the steering wheel is turned to match them, within 3 % of the span. The wheels never slew toward the steering wheel on their own | Owner |
| Q11 | The brief described the telemetry bridge as one-way. Calibration and service from the display need a return path. Accept the two-way, request-only [cluster link](../system/01-architecture.md#cluster-link) (SD17), with the request path wired end to end? | Yes. Requests come from a closed list, carry no actuator command, are idempotent and rate limited, and every decision stays in the vehicle controller (R30). Keep the request path wired; allow radio only for downstream telemetry | Owner. Supports the direction (2026-11-17); final architecture and safety review after the findings are resolved |
| Q12 | How is propulsion "independently disabled" for a powered steering movement? | A keyed service interlock (SD18): in SERVICE it de-energizes a contactor in the motor controller's battery feed and is read by the vehicle controller on two contacts; every service movement is accepted only in SERVICE (R31). Until the contactor exists (Feature 006), the drive motors are unplugged | Owner. Supports the direction (2026-11-17); final review as for Q11 |

## Design exit criteria (Step 0)

None for this feature: it changes no hardware and no code. Its risky unknowns are design exit criteria of the
features that depend on them, listed in [Risks](../system/06-risks.md).

## Verification plan

| Scenario | How it is proven | Where | Result |
| --- | --- | --- | --- |
| S1.1 | Owner inspection of the authority rank and transitions | [Architecture](../system/01-architecture.md#control-authority) | Pending |
| S1.2 | Owner inspection of SD1 to SD21 against the brief and the review of 2026-11-17 | [Decision register](../system/01-architecture.md#decision-register) | Pending |
| S2.1 | Owner inspection; designer self-review recorded in the progress log | [Hardware interfaces](../system/02-hardware-interfaces.md) | Pending |
| S3.1 | Owner inspection of every row | [Fault reactions](../system/03-safety.md#fault-reactions) | Pending |
| S3.2 | Owner inspection | [Testing rules](../system/03-safety.md#testing-rules) | Pending |
| S4.1 | `python3 tools/check_record.py` passes; traceability regenerated | `bash tools/ci.sh` | Pending |
| S5.1 | Owner inspection | [Automated test matrix](../system/04-verification.md#automated-test-matrix) | Pending |
| S6.1 | Owner inspection | [Plan](../system/05-plan.md) | Pending |
| S7.1 | Owner inspection | [Risks](../system/06-risks.md) | Pending |
| S8.1 | Owner inspection; the record check passes for Feature 003 | [Feature 003](003-steering-by-wire.md) | Pending |
| S9.1 | Inspection of `AGENTS.md`; the record check's sixty-line warning does not fire | [AGENTS.md](../../AGENTS.md) | Pending |

**Not tested:** nothing in this feature runs on hardware.

## Implementation sequence

| Step | Delivers | Depends on |
| --- | --- | --- |
| 0 | No design exit criteria | |
| 1 | System pages, requirements, test procedure template, agent instructions, Feature 003 draft; gate passes | 0 |
| 2 | Owner review round: answers recorded as decisions, *proposed* items settled, pages revised | 1 |
| 3 | Owner accepts; status set to reviewed; pull request carries the record | 2 |

## Implementation record

Empty until the review round.
