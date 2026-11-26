---
title: "Feature 004: Instrument cluster UI on simulated data"
summary: The instrument cluster application (Drive, Diagnostics with network and module health, Service, Settings) built with LVGL at 800×480 on simulated vehicle data, with a desktop simulator, a tailnet browser preview, screenshots and automated UI state tests; draft revised after the owner's review.
category: Feature Specs
audience: Developers
tags: [instrument-cluster, ui, lvgl, simulator, calibration, module-health]
order: 4
---

# Feature 004: Instrument cluster UI on simulated data

**Status:** Draft, 2026-11-17, revised the same day after the owner's review (decisions D5 to D19). The owner approves
the direction; this revision is for the owner's acceptance before any UI is implemented. It depends on the proposed
[cluster link](../system/01-architecture.md#cluster-link) (SD17) and service interlock (SD18), which stay *proposed*
until their final architecture and safety review (Feature 002 Q11 and Q12).
**Progress:** [log](../progress/004-instrument-cluster-ui.md).
**Requirements:** R8, R9, R24, R27, R28, R30, R31, R32, R33.

**In one sentence:** the owner can open the instrument cluster application in a browser from any device on the
tailnet, at the CrowPanel's 800×480, switch between simulated scenarios (normal driving, parent takeover, lost
controller, sensor faults, stale telemetry, calibration, module health) and see exactly what the cluster will show,
with every state change covered by automated tests.

**Scope:**

| # | Delivers | Priority |
| --- | --- | --- |
| S1 | A modular cluster application under `cluster/`: view model, link interface, simulator, UI and platforms kept apart, so the UI moves to the CrowPanel unchanged; resource use measured on a skeleton in Step 0 and again after implementation | P1 |
| S2 | The shell: status bar, section tabs, the automotive dark theme, a persistent SIMULATED marker, and stale-data handling everywhere | P1 |
| S3 | Drive: speedometer, battery voltage and estimate, direction indicators, drive authority, parent remote status, steering position, accelerator position, readiness and faults, and a compact module health indicator | P1 |
| S4 | Diagnostics: both steering sensors raw and calibrated, commanded against actual steering with the error, servo command, accelerator raw and calibrated, communication health, active and historical faults | P1 |
| S5 | Service: servo setup, guided steering calibration, accelerator calibration, individual sensor diagnostics, hardware and firmware information, and fault acknowledgement, all as requests the simulated vehicle controller decides | P1 |
| S6 | Settings: brightness, theme, units and other display preferences, kept on the display and never sent to the vehicle | P2 |
| S7 | A simulated vehicle controller and scenarios SC1 to SC20, answering requests under the cluster link rules | P1 |
| S8 | A desktop simulator and a browser preview served only on the tailnet | P1 |
| S9 | Automated tests of view-model transitions, widget states and golden screenshots, run by `bash tools/ci.sh` and in CI | P1 |
| S10 | Screenshots of every scenario's key frames for the owner's review | P1 |
| S11 | Network and Module Health: a Diagnostics page listing every module in the registry with its state, and a detail view per module | P1 |

**Not in scope:**

- Flashing the CrowPanel or any other board, and any real hardware data. The port to the CrowPanel is Feature 007,
  under a reviewed test procedure ([R8](../requirements.md#r8---reviewed-procedures-before-hardware)).
- TP-003, the physical bench experiment that shows a potentiometer on the CrowPanel through the workstation. It is a
  separate test procedure with a one-way data flow; it does not expand this feature's scope or bypass its
  dependencies. Visual components may be shared between the two where practical (D19).
- The telemetry bridge, the wire protocol's bytes, the real request path and real module health (Features 007 and
  008). This feature defines the views the UI consumes and a link interface; the simulator implements them.
- Real calibration storage or validation. The simulator's answers imitate the vehicle controller's rules for display
  purposes; Feature 003's core is the authority, and the simulator is rebuilt on it once it exists (RK17).
- Any autonomous drive authority, autonomous command or autonomy configuration (D5,
  [R28](../requirements.md#r28---autonomy-is-kept-separate)).
- Sound, animations beyond simple transitions, languages other than English, and display touch calibration.
- Jeep and Power Wheels logos or trade dress; the theme takes inspiration from the 4xe's colors and feel only.
- Public access to the preview. It is served on the tailnet only, never through a public tunnel.

## Acceptance scenarios

- **S1.1** Given the repository, when the cluster's libraries are built, then `cluster/lib/view`, `cluster/lib/link`
  and `cluster/lib/sim` include no LVGL or platform header, `cluster/lib/ui` includes LVGL but no platform header, and
  only `cluster/platform/` touches SDL, the browser or the panel.
- **S1.2** Given the finished application, when it is compiled for the CrowPanel's ESP32-S3 with the panel driver
  configuration, the LVGL memory pool and both display buffers (no flashing), then flash, internal RAM and PSRAM use
  and the display buffer sizes are recorded and compared with E4's skeleton figures, and each is at most 70 % of what
  E1 found. Runtime on the panel is measured in Feature 007.
- **S2.1** Given any section, when the application runs, then the status bar shows the vehicle state, the drive
  authority, the parent remote status, the propulsion status and the SIMULATED marker, and the tab bar shows Drive,
  Diagnostics, Service and Settings.
- **S2.2** Given telemetry older than the stale threshold, when any screen is shown, then every live value is greyed
  and marked stale, the status bar shows NO DATA, the propulsion badge shows its last known value as stale rather than
  as current, and fresh telemetry restores the screen without a restart.
- **S3.1** Given scenario SC1, when Drive is shown, then speed, battery voltage and estimate, direction, drive
  authority, parent remote status, steering position, accelerator position and readiness all follow the simulated
  values, with speed in the selected units.
- **S3.2** Given a latched fault, when Drive is shown, then readiness shows not ready and the fault indicator names the
  highest-priority fault and how many others are active.
- **S3.3** Given SC2, when the simulated deadman is pressed and released, then the authority chip shows Parent Remote,
  then No control with "turn the steering wheel to match", then Rider once pickup is reported.
- **S3.4** Given SC3, when the parent remote's link is lost during rider driving and during parent driving, then the
  parent remote icon shows lost, the propulsion badge shows disabled with its reason, and the fault appears.
- **S3.5** Given SC10, when the battery voltage falls, then Drive shows a low-battery warning and then the
  under-voltage fault, with the measured voltage always shown and the estimate labeled as an estimate.
- **S3.6** Given no measured speed, when Drive is shown, then the speedometer shows dashes; given a direction selector
  with no neutral position, then no N indicator is shown, and the selected direction is never shown as the propulsion
  state.
- **S3.7** Given any module state, when Drive is shown, then the compact module health indicator summarizes it (all
  present, warnings, faults, missing, stale) and never reads as a statement that the vehicle is safe or ready.
- **S4.1** Given scenario SC1, when Diagnostics is shown, then each sensor shows its raw ADC value and calibrated
  position, and the steering panel shows command, actual and error, and the servo command in microseconds.
- **S4.2** Given faults raised and cleared during a scenario, when the fault list is opened, then active faults appear
  first, and the history shows each raise and clear with its time and reason.
- **S4.3** Given a link with errors, when communication health is shown, then it shows heartbeat age, message rate and
  error counts for the cluster link and the parent remote link, and the motor controller link as not installed until
  Feature 006 provides it.
- **S5.1** Given steering calibration started with a valid servo setup record, when the operator works through it,
  then the sequence is steering wheel left, center, right; front wheels left, center, right; review; provisional
  calibration; direction verification; final commit, shown in a progress indicator with no way to skip a step.
- **S5.2** Given a capture step, when the reading is not stable, then Capture is disabled and the screen says to hold
  still; when stable, Capture sends a request, the button shows pending, and the screen shows the vehicle controller's
  answer: captured, or refused with its reason in plain words.
- **S5.3** Given the jog buttons, when there is no session, a movement is outstanding, the service interlock is not
  in SERVICE, the vehicle is not stationary, or (in servo setup) the horn removal is not yet recorded, then they are
  locked with the reason; otherwise each press sends exactly one `service.jog` request, holding a button sends no
  repeats, and the live marker moves only as the simulated vehicle reports.
- **S5.4** Given every point captured, when the review step is shown, then each validation rule appears with the
  vehicle controller's pass or fail, and Make provisional is enabled only if all passed.
- **S5.5** Given a provisional calibration, when direction verification runs, then the screen asks the operator to turn
  the steering wheel left and right, shows the automatic check's result, and asks "Did the wheels turn the same way?";
  a No or a failed automatic check shows that nothing new was activated and a calibration verification fault is
  latched; only after Yes and a passed check is Commit enabled.
- **S5.6** Given an open session, when the operator presses Abort or the simulated parent presses the deadman, then
  the session ends and the screen shows, from the vehicle controller's report, which calibration is active and that
  propulsion is disabled.
- **S5.7** Given an open session or a commit just sent, when the simulated link goes stale, then the screen shows
  "Communication lost — vehicle state unknown" and claims nothing about the calibration; when fresh telemetry returns,
  it shows the active calibration generation the vehicle controller reports, and offers only a new session.
- **S5.8** Given no servo setup record (SC9), when Service is opened, then servo setup is offered first; its screen
  asks the operator to remove the horn, sends `service.horn_removed` only as a recorded confirmation, and the servo
  moves only through accepted jog requests.
- **S5.9** Given accelerator calibration, when it is run against the simulator, then released and fully pressed are
  captured, reviewed and committed in the same request and answer style.
- **S5.10** Given sensor diagnostics, when a sensor is selected, then its raw reading, calibrated value, valid band and
  fault state are shown live.
- **S5.11** Given hardware and firmware information, when it is opened, then each module's reported identity and
  versions are shown, and anything not reported is shown as unavailable.
- **S5.12** Given the Drive section, when Service or Settings is touched briefly, then it does not open; it opens only
  on a hold of 2 s.
- **S5.13** Given latched faults, when the operator opens Faults in Service and presses Acknowledge, then one
  `fault.ack` request is sent and the screen shows the vehicle controller's answer, including a refusal with its
  reason.
- **S6.1** Given Settings, when brightness, theme or units are changed, then the change applies at once, survives a
  restart of the application, and produces no request to the vehicle.
- **S7.1** Given each scenario SC1 to SC20, when it runs, then the simulated telemetry and answers follow its script,
  and every request is answered under every rule of the cluster link.
- **S8.1** Given the desktop simulator, when it starts, then it opens an 800×480 window, takes mouse input as touch,
  and switches scenarios from the keyboard.
- **S8.2** Given the owner on another tailnet device, when they open the preview address, then the application runs in
  their browser at 800×480 with a scenario picker beside it, and the address is not reachable from outside the
  tailnet.
- **S9.1** Given `bash tools/ci.sh`, when it runs, then the view-model, widget and screenshot tests run and pass, locally
  and in CI.
- **S10.1** Given the screenshot tool, when it runs, then it renders each scenario's key frames to PNG files at
  800×480, and the progress log links the set the owner reviewed.
- **S11.1** Given SC12, when Network and Module Health is opened, then B1, B2 and the instrument cluster show Online
  and B3 shows Not installed, with no fault for B3.
- **S11.2** Given SC13 to SC19, when each runs, then the affected module shows, in turn, Not installed without a
  fault, Offline as a required module, Online with faults, Degraded, Stale, a restart with its reset reason, and an
  incompatible firmware or protocol version.
- **S11.3** Given SC20, when communication recovers, then the module returns to its reported state and the history
  shows the loss and the recovery with their times.
- **S11.4** Given a module selected, when its detail view opens, then each field is shown as reported, or as
  unavailable or unknown, and no value is invented.

## Changes to existing behavior

| Existing behavior | Change | Owner page |
| --- | --- | --- |
| The telemetry bridge was one-way in the brief | Proposed two-way, request-only cluster link (SD17) | [Architecture](../system/01-architecture.md#cluster-link) |
| The servo could be jogged in any calibration session | Proposed: every service movement only with the service interlock in SERVICE (SD18, R31) | [Safety](../system/03-safety.md#interlocks) |
| A single first-calibration flow with a direction check after commit | Separate servo setup, linkage reconnection, linkage calibration, provisional calibration, direction verification, final commit | [Calibration procedures](../system/01-architecture.md#calibration-procedures) |
| The authority value for the child was Child | Renamed Rider | [Architecture](../system/01-architecture.md#sources-and-their-rank) |
| Features 004 to 009 in the plan | Renumbered 005 to 010 | [Plan](../system/05-plan.md#phases) |

## Decisions taken at review

| # | Decision | Where |
| --- | --- | --- |
| D1 | The owner approved this feature, the four sections and their contents, LVGL in a desktop simulator at 800×480, simulated data only, and the six calibration screen improvements. 2026-11-17 | [Scope](#feature-004-instrument-cluster-ui-on-simulated-data) |
| D2 | The vehicle controller makes every calibration validation and acceptance decision; the cluster only asks and shows. Owner, 2026-11-17 | [Design](#design) |
| D3 | Any powered steering movement belongs to a restricted, stationary, rider-free service procedure with propulsion independently disabled. Owner, 2026-11-17; realized as SD18 and R31, proposed | [Service](#service) |
| D4 | The owner authorized the read-only identification and backup of the CrowPanel for E1: the board may enter its bootloader and esptool's helper may run in its RAM, but nothing is erased or written, and the board is returned to its own firmware. Owner, 2026-11-17 | [Design exit criteria](#design-exit-criteria-step-0) |
| D5 | Answers Q1: no autonomous authority, autonomous command or autonomy configuration in the initial release. Owner, 2026-11-17 | [Drive](#drive) |
| D6 | Answers Q2: a 2 s hold opens Service and Settings. It is a usability measure, not a safety interlock; powered service operations are restricted by the physical service interlock and every vehicle controller condition. Owner, 2026-11-17 | [Shell](#shell) |
| D7 | Answers Q3: dashes when measured speed is unavailable; never an invented speed. Owner, 2026-11-17 | [Drive](#drive) |
| D8 | Answers Q4: direction indicators follow the actual factory selector positions, to be confirmed; no neutral is shown if the selector has none; the selected direction is shown apart from the actual propulsion state. Owner, 2026-11-17 | [Drive](#drive) |
| D9 | Answers Q5: measured voltage, plus a clearly labeled estimated battery state that accounts for the battery chemistry and measurement conditions; never presented as precise state of charge. Owner, 2026-11-17 | [Drive](#drive) |
| D10 | Answers Q6: prefer LVGL 9, subject to confirming compatibility with the exact CrowPanel revision; the chosen version and all dependencies are pinned. Owner, 2026-11-17 | [Build and preview](#build-and-preview) |
| D11 | Answers Q7: a tailnet-only browser preview of the actual LVGL application through WebAssembly, on a dedicated port, preserving every existing Tailscale Serve configuration. Owner, 2026-11-17 | [Build and preview](#build-and-preview) |
| D12 | Answers Q8: themes 4xe Dark (default), Night and High Contrast. Owner, 2026-11-17 | [Theme](#theme) |
| D13 | Answers Q9: mph by default, km/h in Settings. Owner, 2026-11-17 | [Settings](#settings) |
| D14 | Calibration order is capture, review, provisional calibration, restricted direction verification, final commit; the previous calibration is kept until verification passes; a failed verification activates nothing and permits no propulsion. Owner, 2026-11-17 | [Service](#service) |
| D15 | Servo setup with the horn removed is separate from power-removed linkage reconnection, connected-linkage calibration and direction verification; no horn-removal confirmation authorizes servo movement. Owner, 2026-11-17 | [Service](#service) |
| D16 | Communication lost during calibration shows "Communication lost — vehicle state unknown" until the vehicle controller confirms its state. Owner, 2026-11-17 | [Service](#service) |
| D17 | E4 measures a representative skeleton; the measurements are repeated after implementation (S1.2). Owner, 2026-11-17 | [Design exit criteria](#design-exit-criteria-step-0) |
| D18 | Module health scenarios are part of this feature; the UI never implies that a healthy network means a safe vehicle. Owner, 2026-11-17 | [Network and Module Health](#network-and-module-health) |
| D19 | TP-003 is a separate physical bench experiment; it does not expand this feature's scope. Visual components may be reused between the bench application and the cluster where practical. Owner, 2026-11-17 | [Not in scope](#feature-004-instrument-cluster-ui-on-simulated-data) |

## Why

The cluster is the only screen on the vehicle, its calibration screens ask the vehicle to move its own steering, and
it is to become the primary commissioning and diagnostic interface
([R32](../requirements.md#r32---visual-commissioning-feedback)). Designing it against live hardware would mix UI
mistakes with safety mistakes. Building it first on a simulator lets the owner review every state, including the
faults, refusals and module failures that are hard to cause on a real vehicle, from anywhere on the tailnet, before
any of it runs on the panel.

## What the person sees

1. On a phone or laptop on the tailnet, the owner opens the preview address. The page shows the 800×480 cluster and,
   beside it, a scenario picker labeled **Simulated vehicle**.
2. The cluster opens on **Drive**: speed in large digits (or dashes), battery voltage with its estimate, direction,
   the authority chip reading **RIDER**, the parent remote icon, a module health indicator, a steering arc with
   commanded and actual markers, an accelerator bar, and a readiness or fault strip. The status bar reads
   **SIMULATED** at all times.
3. The owner picks **Parent takeover**. The authority chip changes to **PARENT REMOTE**; when the simulated deadman is
   released it shows **NO CONTROL — turn wheel to match**, then **RIDER** once the simulated steering wheel catches the
   wheels.
4. The owner picks **Stale telemetry**. Every value greys out, the status bar shows **NO DATA**, and the values return
   when the scenario restores the link.
5. The owner opens **Diagnostics › Network and Module Health**: B1, B2 and the cluster Online, B3 Not installed.
   Picking **Required module offline** turns B2 Offline and the Drive indicator amber; selecting B2 shows its detail
   with the loss in its history.
6. The owner holds **Service** for 2 s, opens **Steering calibration**, and follows the guided steps under
   [Service](#service): captures accepted and refused, the review, the provisional calibration, direction
   verification and the final commit.
7. In **Settings** the owner switches units to km/h and the theme to Night; both stay after a reload.

## Design

### Layout of the code

| Path | Holds | May include |
| --- | --- | --- |
| `cluster/lib/view/` | `VehicleView` (one telemetry snapshot), `ModuleView` (one module's reported health), `ClusterState` (what the UI shows, derived from views, answers and time), the service wizards' state machines, settings | Standard C and C++ only |
| `cluster/lib/link/` | `ClusterLink`, the interface the application uses to receive telemetry and answers and to send requests | Standard only |
| `cluster/lib/sim/` | `SimVehicle`, the simulated vehicle controller and modules, and the scenario scripts | Standard only |
| `cluster/lib/ui/` | The theme, the shell, the four sections and their components | LVGL |
| `cluster/platform/desktop/` | SDL window, mouse as touch, keyboard scenario switching | SDL, LVGL |
| `cluster/platform/web/` | WebAssembly build and the preview page with the scenario picker | Emscripten, LVGL |
| `cluster/platform/headless/` | Screenshot tool and widget tests, rendering into memory | LVGL |
| `cluster/test/` | View-model tests, widget tests, golden screenshots | |

The CrowPanel platform is added in Feature 007, behind the same `ClusterLink` and the same UI library.

Time is passed in everywhere, so tests and screenshots are deterministic. The SIMULATED marker is compiled in for
every simulator build and cannot be turned off from Settings.

### Data

`VehicleView` carries what telemetry will carry: vehicle state, drive authority, latched faults, steering input and
feedback (raw and calibrated), steering command and error, servo pulse, accelerator (raw and calibrated), speed (or
none), selected direction, battery voltage, servo supply voltage, parent remote link and deadman state, service
interlock state, propulsion permit and its reason, calibration session state and active calibration generation, and
link statistics. `ModuleView` carries the fields of
[Module registry and health](../system/01-architecture.md#module-registry-and-health), each of which may be
unavailable. Their field lists are the starting point for the telemetry catalogue of Feature 007, which fixes the
wire format.

Settings live in the display's own storage: a file on the desktop, browser storage in the preview, non-volatile
storage on the panel later.

### Theme

An automotive dark theme inspired by the 4xe: near-black background, graphite panels, a bright electric-blue accent
for live values and the active tab, white primary text, amber for warnings and stale data, red for faults, green for
ready. Large digits for speed in an open-licensed condensed numeral font. Touch targets at least 48 px. Three
themes: **4xe Dark** (default), **Night** (dimmer, warmer), **High Contrast** (for sunlight) (D12).

### Shell

A status bar across the top (vehicle state, authority chip, parent remote, propulsion badge, SIMULATED) and a tab bar
across the bottom (Drive, Diagnostics, Service, Settings). Service and Settings open on a 2 s hold, a usability
measure against a child's taps and not a safety interlock (D6). The propulsion badge shows the vehicle controller's
reported permit: **Propulsion enabled**, **Propulsion disabled** with its reason, or the last value greyed as stale.

Authority values and their labels:

| Drive authority (architecture) | Chip label |
| --- | --- |
| Rider | RIDER |
| Parent | PARENT REMOTE |
| Maintenance | SERVICE |
| None | NO CONTROL, with "turn wheel to match" while pickup is pending |

There is no autonomous value (D5).

### Drive

Speedometer (dashes without a measured speed, D7); battery voltage with a five-segment estimate labeled "est.",
derived for the battery's chemistry and marked uncertain under load (D9); direction indicators for the positions the
factory selector really has, apart from the propulsion state (D8); authority chip; parent remote connection; steering
arc with commanded and actual markers; accelerator bar; readiness strip with the top fault; and a compact module
health indicator. Speed and direction are simulated here; on the vehicle they need the inputs Feature 006 chooses
([Inputs still to be chosen](../system/02-hardware-interfaces.md#inputs-still-to-be-chosen)).

### Diagnostics

Tables of raw and calibrated readings for both steering sensors and the accelerator; command, actual, error and servo
pulse; communication health for the cluster link and the parent remote link, with the motor controller link shown as
not installed until Feature 006; the fault list with Active and History tabs; and Network and Module Health.

### Network and Module Health

A list of every module in the registry with its state from
[Module states](../system/01-architecture.md#module-states), and a detail view per module with every reported field
or "unavailable". The page carries a fixed note: "Module health shows communication, not vehicle safety. Readiness is
decided by the vehicle controller." The Drive indicator summarizes the same states. Not-installed modules are listed
in grey and raise no fault (R33).

### Service

| Task | What it does |
| --- | --- |
| Servo setup | Offered when no servo setup record exists: the operator removes the horn, the screen records the confirmation with `service.horn_removed`, and jog buttons establish the servo's response and installation pulse. The confirmation moves nothing (D15) |
| Steering calibration | The guided sequence below |
| Accelerator calibration | Released and fully pressed captures, review and commit, in the same request style; real in Features 006 and 008 |
| Sensor diagnostics | One sensor at a time, live, against its valid band and calibrated range |
| Hardware and firmware | Identity and versions from `info.read` for each module, or "unavailable" |
| Faults | The latched faults and an Acknowledge button that sends one `fault.ack`; the answer is shown |

The steering calibration starts from the [concept](assets/004-instrument-cluster-ui/concept-steering-calibration.png)
the owner supplied, changed as the owner accepted, and follows the
[calibration procedures](../system/01-architecture.md#calibration-procedures):

1. **Steering wheel left, center, right.** Live marker and stability indicator; Capture only when reported stable.
2. **Front wheels left, center, right by jog.** Small and large jog buttons, one request per press, no repeat while
   held, locked with the reason when there is no session, a movement is outstanding, the service interlock is not in
   SERVICE or the vehicle is not stationary. Before them, the screen lists the procedure's conditions (no rider,
   wheels off the ground, hands clear, service key in SERVICE) as reminders; only the key and the vehicle controller's
   conditions are checked.
3. **Review.** The vehicle controller's verdict on each validation rule.
4. **Provisional calibration.** Loaded only inside the session; the previous calibration is still the stored one.
5. **Direction verification.** A restricted service movement: the operator turns the steering wheel left and right,
   the screen shows the automatic check's result, then asks "Did the wheels turn the same way?". A No or a failed
   check ends the session with nothing new activated and a calibration verification fault latched (D14).
6. **Final commit.** Enabled only after a passed check and a Yes; shows the new generation.

Abort is always visible. Every refusal and every ended session is explained in plain words from the vehicle
controller's answer. If communication is lost during a session or after a commit was sent, the screen shows
"Communication lost — vehicle state unknown" and claims nothing until fresh telemetry reports the vehicle state and
the active calibration generation; a lost session is never resumed (D16).

### Settings

Brightness, theme, units (mph by default, km/h, D13), time format, and whether Diagnostics shows raw values in counts
or volts. No setting changes vehicle behavior or sends a request.

### Scenarios

| # | Scenario | Shows |
| --- | --- | --- |
| SC1 | Normal driving | Rider authority, speed, steering and accelerator moving, ready |
| SC2 | Parent takeover | Deadman pressed, Parent Remote, released, No control, pickup, Rider |
| SC3 | Parent remote disconnected | Link lost while the rider drives (propulsion stops) and while the parent drives (fault) |
| SC4 | Steering input sensor fault | Fault, steering held, propulsion disabled, acknowledgement refused then accepted |
| SC5 | Feedback and tracking faults | Feedback sensor fault; tracking fault holding at the measured position |
| SC6 | Stale telemetry | Telemetry stops, everything stale, then recovers |
| SC7 | Calibration, success | The full guided sequence through the final commit |
| SC8 | Calibration, refusals | Unstable capture; jog outside SERVICE; jog while one is outstanding; failed review; direction check No; failed automatic check; abort; deadman during a session; link loss during a session; link loss after commit sent |
| SC9 | No servo setup record | Calibration fault at start, servo setup with the horn removed, then a first linkage calibration |
| SC10 | Low battery | Battery warning, then under-voltage fault |
| SC11 | Accelerator calibration | The pedal sequence against the simulator |
| SC12 | All modules online | B1, B2, cluster Online; B3 Not installed |
| SC13 | Optional module not installed | B3 Not installed, no fault |
| SC14 | Required module offline | B2 goes Stale then Offline |
| SC15 | Module online with a fault | B1 reports a fault while talking normally |
| SC16 | Degraded communication | Message loss and errors above the threshold |
| SC17 | Stale heartbeat | One module's heartbeat stops |
| SC18 | Unexpected restart | B1's uptime resets, with its reset reason |
| SC19 | Incompatible versions | A module reports a protocol or firmware version the cluster does not support |
| SC20 | Recovery | Lost modules return; history shows loss and recovery |

### Tests

| Kind | Proves | Runs |
| --- | --- | --- |
| View-model tests | `ClusterState` transitions: stale thresholds, authority labels, fault ordering and history, every wizard transition for every answer and timeout, one request per tap and none on hold, the unknown state after link loss, module states and their summary, settings and units | Host, no LVGL |
| Widget tests | For scripted scenario moments, the LVGL objects' states: text, colors from the theme, enabled and disabled, hidden, the active step | Headless LVGL |
| Golden screenshots | Each scenario key frame matches its reviewed PNG within a small pixel tolerance; a failure writes a diff image | Headless LVGL |

### Build and preview

All builds run in pinned container images, so the workstation needs only Docker and CI uses the same images: one with
a C/C++ toolchain, CMake and SDL for the native builds, one with Emscripten for the browser build, and the ESP-IDF
image for the ESP32-S3 compile checks. LVGL 9 is preferred, subject to E2, and every version is pinned (D10).
`cluster/tools/preview.sh` builds the WebAssembly version of the actual application and serves it with `tailscale
serve` on its own port, tailnet only, leaving every existing serve entry as it is (D11).

### Permissions

The cluster is a requester. It sends only requests from the closed list in the
[cluster link](../system/01-architecture.md#cluster-link), under its rules. It has no request for authority, the
propulsion permit, a steering angle or a motor command, because none exists.

### Commissioning view

This feature is the cluster's own commissioning view for later features: the Diagnostics tables, Sensor diagnostics
and Network and Module Health are the screens each hardware feature extends with its interface (R32).

### Migration and rollback

New code only; nothing existing changes. Rollback is reverting the feature's commits.

## Open questions

None open. Q1 to Q9 were answered by the owner on 2026-11-17 (D5 to D13).

## Design exit criteria (Step 0)

| # | Experiment | Passes when | Result |
| --- | --- | --- | --- |
| E1 | Identify the panel under D4: model and revision from its label; chip, flash size and PSRAM by a read-only esptool ID; display interface and touch controller from Elecrow's documentation for that revision. Back up the firmware currently installed first (a touchscreen test application, not the factory firmware). Nothing is erased or written | Each recorded with its source in the [hardware inventory](../system/07-hardware-inventory.md); the backup file exists outside the repository and is verified | Partly: chip ESP32-S3 rev v0.2, 4 MB flash, 8 MB embedded PSRAM read 2026-11-17; label, display interface, touch controller and backup pending |
| E2 | Choose the LVGL version: what Elecrow supports for that revision, and whether LVGL 9 compiles with Elecrow's display and touch driver configuration for it, in the ESP-IDF container (no flashing) | Version chosen and pinned with the reason; the driver configuration compiles with it. Rendering on the panel is proven in Feature 007 | Pending |
| E3 | Toolchain: an 800×480 hello screen built natively, headless and for the browser in the pinned containers, and served with `tailscale serve` on its own port | The owner opens it from another tailnet device; the existing serve entry is unchanged | Pending |
| E4 | Fit: a representative skeleton application (the shell, one screen with each widget type, a chart, the fonts and theme) compiled for the ESP32-S3 with the panel driver configuration, the LVGL memory pool and two 800×480 RGB565 buffers in PSRAM (about 1.5 MB); no flashing | Flash, internal RAM and PSRAM each at most 70 % of what E1 found; figures recorded for comparison in S1.2 | Pending |
| E5 | Determinism: render the same scenario frame twice locally and once in CI | Identical PNG files | Pending |

No implementation begins until every criterion has a recorded result.

## Verification plan

| Scenario | How it is proven | Where | Result |
| --- | --- | --- | --- |
| S1.1 | A gate check of includes per library | `tools/ci.sh` | Pending |
| S1.2 | ESP32-S3 compile in the ESP-IDF container after implementation; figures compared with E4 | `tools/ci.sh`, progress log | Pending |
| S2.1 | Widget tests; screenshots | `cluster/test/` | Pending |
| S2.2 | View-model test of the stale threshold; widget test and screenshot of SC6 | `cluster/test/` | Pending |
| S3.1 | Widget tests and screenshots of SC1 in both units | `cluster/test/` | Pending |
| S3.2 | Widget test of SC4 and SC5 | `cluster/test/` | Pending |
| S3.3 | View-model test of authority labels; screenshots of SC2 | `cluster/test/` | Pending |
| S3.4 | Widget test of SC3 | `cluster/test/` | Pending |
| S3.5 | Widget test and screenshot of SC10 | `cluster/test/` | Pending |
| S3.6 | View-model tests with no speed and with a selector without neutral | `cluster/test/` | Pending |
| S3.7 | View-model test of the summary for every module state; widget test of its wording | `cluster/test/` | Pending |
| S4.1 | Widget test of SC1 | `cluster/test/` | Pending |
| S4.2 | View-model test of fault ordering and history; screenshot of SC4 | `cluster/test/` | Pending |
| S4.3 | Widget test of SC3 and SC6 | `cluster/test/` | Pending |
| S5.1 | View-model test of the wizard sequence; screenshots of SC7 | `cluster/test/` | Pending |
| S5.2 | View-model and widget tests of SC8's unstable capture | `cluster/test/` | Pending |
| S5.3 | View-model tests of every lock reason, of one request per press and none on hold | `cluster/test/` | Pending |
| S5.4 | View-model test; screenshots of SC7 and SC8's failed review | `cluster/test/` | Pending |
| S5.5 | View-model tests of Yes, No and a failed automatic check | `cluster/test/` | Pending |
| S5.6 | View-model tests of abort and deadman | `cluster/test/` | Pending |
| S5.7 | View-model tests of link loss during a session and after commit sent, and of recovery | `cluster/test/` | Pending |
| S5.8 | View-model and widget tests of SC9 | `cluster/test/` | Pending |
| S5.9 | Widget test of SC11 | `cluster/test/` | Pending |
| S5.10 | Widget test of the sensor diagnostics page | `cluster/test/` | Pending |
| S5.11 | Widget test with a module that reports no versions | `cluster/test/` | Pending |
| S5.12 | Widget test of a short and a 2 s press on Service and on Settings | `cluster/test/` | Pending |
| S5.13 | View-model test of acknowledgement accepted and refused | `cluster/test/` | Pending |
| S6.1 | View-model test of settings persistence; widget test that no request is sent | `cluster/test/` | Pending |
| S7.1 | Tests of `SimVehicle` per scenario and per cluster link rule | `cluster/test/` | Pending |
| S8.1 | Manual run, recorded in the progress log | Progress log | Pending |
| S8.2 | The owner opens the preview from another tailnet device; a check from outside the tailnet fails | Progress log | Pending |
| S9.1 | `bash tools/ci.sh` locally and in CI | CI run | Pending |
| S10.1 | Screenshot set generated and linked | `docs/features/assets/004-instrument-cluster-ui/`, progress log | Pending |
| S11.1 | Widget test and screenshot of SC12 | `cluster/test/` | Pending |
| S11.2 | View-model tests and screenshots of SC13 to SC19 | `cluster/test/` | Pending |
| S11.3 | View-model test of SC20's history | `cluster/test/` | Pending |
| S11.4 | Widget test with every field unavailable | `cluster/test/` | Pending |

**Not tested:** the CrowPanel itself, including rendering speed, frame rate and touch on the real glass (Feature 007);
real telemetry, requests and module health (Features 007 and 008).

## Implementation sequence

| Step | Delivers | Depends on |
| --- | --- | --- |
| 0 | E1 to E5 recorded | Spec accepted |
| 1 | `cluster/` skeleton, containers, theme, shell and tab bar on desktop, browser and headless; tests wired into the gate | 0 |
| 2 | `VehicleView`, `ModuleView`, `ClusterState`, `ClusterLink`, `SimVehicle` and the scenario engine, with view-model tests | 1 |
| 3 | Drive and Diagnostics, including Network and Module Health, with widget tests and screenshots | 2 |
| 4 | Service: servo setup, steering calibration, accelerator calibration, sensor diagnostics, information, faults, with tests | 2 |
| 5 | Settings and persistence | 1 |
| 6 | Golden screenshots of every scenario, the resource measurements of S1.2, the preview on the tailnet, and the owner's review | 3, 4, 5 |

## Implementation record

Empty until the build.
