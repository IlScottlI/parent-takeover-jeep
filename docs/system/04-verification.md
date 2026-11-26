---
title: Verification
summary: How each requirement is proven, the test levels from host tests to rider-free ground tests, the automated test matrix, and the review gate every hardware test procedure passes.
category: System
audience: Developers
tags: [system, verification, testing, test-procedures, hil]
order: 14
---

# Verification

## Methods

Each requirement names the methods that prove it.

| Code | Method | Needs hardware | Needs a reviewed test procedure |
| --- | --- | --- | --- |
| T | Automated host test of the core, run by `bash tools/ci.sh` and in CI | No | No |
| B | Bench test: vehicle controller on the bench, sensors on a test board, servo on a test stand or absent | Yes | Yes |
| W | Wheels-up test on the vehicle, rider-free | Yes | Yes |
| G | Ground test, rider-free with ballast, in a closed area | Yes | Yes |
| A | Analysis: a calculation or a datasheet comparison, written down | No | No |
| I | Inspection: someone reads the document, the wiring or the code against a stated rule | No | No |

## Test levels

Every behavior climbs these levels in order. A level is entered only when the one below passed for that behavior.

| Level | Proves | Propulsion |
| --- | --- | --- |
| 1 Host | The logic: every decision, threshold and transition, including faults that are hard to cause on hardware | Not applicable |
| 2 Bench, no actuator | Sensors read, validate and fail as the circuit predicts; the firmware boots, runs and logs | Not connected |
| 3 Bench, actuator on a fixture | The servo starts, follows, holds and reacts to faults as specified, with nothing attached that can hurt | Not connected |
| 4 Wheels-up | The same on the vehicle, with the real linkage; propulsion only from the propulsion feature on | Disconnected until its feature |
| 5 Ground, rider-free | Behavior under real load and motion, with ballast | Lowest speed limit |

## Automated test matrix

The core is tested on the host for the four categories the owner named, plus the fault reactions that tie them
together ([R27](../requirements.md#r27---automated-host-tests)). Each row is a group of tests; the feature that adds
the module names the individual cases.

| Category | Cases | Feature |
| --- | --- | --- |
| Sensor calibration | Stable capture of each point; rejected capture while the reading moves; left, center and right in a consistent order; minimum span; center between left and right with margin; points inside the electrical band; the servo pulse and the feedback reading move in a consistent direction; the input sensor's direction recorded; servo pulse points inside the servo's range; a provisional calibration is used only inside its session; commit only after the automatic and visual direction checks pass; commit writes a new record only after validation and read-back; a failed verification, a failed or aborted session keeps the previous calibration; a corrupt record at boot is refused; a power loss during commit leaves the previous calibration valid | 003 |
| Input validity | Each wiring fault pattern of the [potentiometer circuit](02-hardware-interfaces.md#potentiometers); out-of-band for fewer and for more than the debounce count; implausible step; noise at the measured level does not trip; sensor rail out of range; pedal out of band and pedal pressed at arming | 003, 006 |
| Control authority | Rank order of the [sources](01-architecture.md#sources-and-their-rank); each transition in the transition table; pickup after start, fault clear, calibration and handback; deadman press and release; a requester (display or console) can never grant authority or the permit; calibration refused while not stationary or while permitted; no autonomy source exists; propulsion permit truth table | 003 for the arbiter with a simulated parent source, 005 with the real one |
| Communication failures | Parent source stale after its timeout; link loss with and without the deadman held; corrupted frame; wrong CRC; sequence gap; replayed sequence; truncated frame; unknown message type; heartbeat timeout; motor controller missing acknowledgements | 003 for link supervision of a simulated source; 005, 006, 007 and 008 for each real link |
| Cluster link and service movement | Every request type accepted and refused by each rule of the [cluster link](01-architecture.md#cluster-link); unknown and malformed requests; wrong session id; request id lower than or equal to the last; exact repeat answered without executing; owner and non-owner requests, abort from either; stale requester refused and its session aborted; recovery does not resume; one outstanding movement, a second refused; every condition of R31 missing in turn, including the service interlock in transit; horn-removed confirmation moves and enables nothing; movement bounds with and without a valid calibration; the uncalibrated movement check; direction verification failure activates nothing | 003 for the console, 004 for the cluster's side against the simulator, 008 for the real link |
| Module health | Each module state; not-installed module raises no fault; required module offline; online with a fault; degraded; stale heartbeat; unexpected restart; firmware or protocol incompatibility; recovery; unknown and unavailable values shown as such | 004 against the simulator; 007 and 008 for real modules |
| Fault reactions | For every fault in the [fault reaction table](03-safety.md#fault-reactions), the steering command after the fault equals the last valid command or the measured position, and never center unless one of those already was; measured position takes precedence over hold; re-seeding after supply recovery and commit; propulsion is withdrawn; latching and clearing rules | 003 onward |

## Test procedure gate

A **test procedure** (TP) is written for every bench, wheels-up and ground step before it is run
([R8](../requirements.md#r8---reviewed-procedures-before-hardware)). It lives in
[test-procedures/](../test-procedures/README.md), from the template there, and names:

- the firmware revision and the exact build command;
- the setup: what is connected and what is deliberately disconnected;
- the preconditions, including the rider-free and wheels-up conditions that apply;
- the steps, each with its expected result;
- the abort criteria and how to abort (main switch, servo supply switch);
- where the evidence is recorded.

A TP is **Draft** until the owner reviews it and sets its status to **Reviewed** with the date. Flashing firmware to
any board of the system, including a bare board on the bench, or running any step that commands an actuator, is
allowed only under a Reviewed TP whose firmware revision matches. A changed firmware revision needs the TP's revision line
updated and re-confirmed by the owner.

## Evidence

Host tests report pass and fail counts from `bash tools/ci.sh`. A TP run is recorded in the feature's progress log with
the TP number, the firmware revision, the result of each step, and the location of any recording or log capture,
which stays outside the repository.
