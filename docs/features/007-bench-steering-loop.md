---
title: "Feature 007: Bench steering loop, the lower potentiometer closes the loop"
summary: B1 runs a steering loop on the bench in which the upper potentiometer requests a steering angle, the lower potentiometer reports the actual angle, and the servo moves only until the two agree, started, held and stopped from the CrowPanel, which shows requested and actual side by side; bench first, then the vehicle with the drive motors disabled and nobody riding.
category: Feature Specs
audience: Developers
tags: [steering, servo, closed-loop, calibration, crowpanel, bench]
order: 7
---

# Feature 007: Bench steering loop, the lower potentiometer closes the loop

**Status:** Draft, 2026-11-19. Built the same day at the owner's direction ("review the existing firmware, pin
assignments, and servo configuration, then implement what's missing for this bench test"). Host tests and both
firmware builds pass; **nothing is flashed and the servo has not been powered**: that waits for the owner's review of
[TP-010](../test-procedures/TP-010-bench-steering-loop.md)
([R8](../requirements.md#r8---reviewed-procedures-before-hardware)). Decisions marked *assumed* await the owner's
review.
**Progress:** [log](../progress/007-bench-steering-loop.md).
**Requirements:** R7, R8, R13, R17, R30, R32.

**In one sentence:** on the bench, the owner turns the upper potentiometer to request a steering angle, the servo moves
toward it, and it stops and holds only when the lower potentiometer, which reports where the steering actually is,
agrees within a small tolerance; the CrowPanel shows requested and actual side by side.

**Scope:**

| # | Delivers | Priority |
| --- | --- | --- |
| S1 | B1 firmware `experiments/steer-loop/`: reads both potentiometers, runs the loop every 10 ms, drives the servo pulse on GPIO14 only after an operator start; comes up OFF after every reset | P1 |
| S2 | The lower sensor installed on GPIO2 in the bench calibration service, calibrated on the CrowPanel like the upper one, its part declared by REPLACE SENSOR | P1 |
| S3 | Both saved calibrations sent from the bench service to B1 while the loop is OFF; calibration refused while the loop is not OFF | P1 |
| S4 | The CrowPanel STEERING LOOP screen: requested and actual angle side by side, the error, the servo's state and pulse, START, HOLD and SERVO OFF | P1 |
| S5 | Fault reactions that hold the pulse (never toward center), including link loss and the bench service stopping | P1 |
| S6 | [TP-010](../test-procedures/TP-010-bench-steering-loop.md) for the bench, and the [vehicle measurements](#vehicle-measurements) the next procedure needs | P1 |

**Not in scope:**

- The vehicle test itself. It follows the bench pass under its own procedure, after the measurements below, with the
  pulse window, the start position and the no-progress check set for the vehicle.
- The drive motors, the motor controller and propulsion of any kind.
- The phone and the web dashboard: set aside by the owner on 2026-11-19 ([Feature 006](006-bench-web-dashboard.md)).
  The dashboard still runs and shows the loop, but no browser can start, hold or stop it.
- Degrees. Angles are percent of full lock until the wheel angles are measured (M1).
- B1 switching the servo supply (GPIO21) and measuring it (GPIO6). On the bench the servo supply has a hand switch,
  which is the emergency stop.
- Resolving RK18 or building the TP-002 variant B circuit. RK18 stays an unresolved safety risk, and this feature makes
  it more important (RK20).
- Feature 003's product firmware: the core modules, calibration stored on B1, the arbiter, safe start from the
  measured position.

## Acceptance scenarios

The first three are the owner's bench test, in the owner's words.

- **S1.1** Given both potentiometers centered and the loop started, when the owner turns the upper potentiometer
  slightly right, then the actual angle still reads center and the servo moves in the direction that steers right.
- **S1.2** Given the upper potentiometer held still with the servo moving, when the owner turns the lower potentiometer
  by hand until the actual angle is within 2 % of the requested angle, then the servo stops and stays steady.
- **S1.3** Given the same test to the left and then a request for center, when the owner brings the lower potentiometer
  to each requested angle, then the servo settles each time without hunting.
- **S1.4** Given the lower potentiometer left where it is, when the upper requests an angle, then the servo runs to the
  edge of its pulse window and stops there: nothing but the lower potentiometer ends the movement short of the window.
- **S1.5** Given any reset of B1, when it starts, then no pulse is sent until an operator starts the loop.
- **S2.1** Given the lower sensor wired, when the owner declares its part and captures and saves left, center and
  right on the CrowPanel, then it has its own saved profile and the upper's is unchanged.
- **S3.1** Given both sensors saved and the loop OFF, when B1 reports, then it holds the same calibration within 2 s,
  and START is refused until it does.
- **S3.2** Given the loop not OFF, when any calibration request other than CANCEL arrives, then it is refused.
- **S4.1** Given the loop OFF, when START is requested with either potentiometer more than 5 % from center, a sensor
  reading invalid or the bench service silent, then it is refused with the reason.
- **S4.2** Given a request id that was already executed, when it arrives again, then nothing is executed twice.
- **S5.1** Given the loop running, when a sensor reads beyond its range, jumps further than a hand can turn it in
  10 ms, or the bench service goes silent for 1 s, then the loop holds the current pulse.
- **S5.2** Given the loop running, when the bench service stops, then it sends HOLD first.
- **S5.3** Given a browser, when it posts a loop command, then it is rejected and nothing reaches B1.
- **S6.1** Given TP-010 reviewed, when it runs on the bench, then S1.1 to S1.5 and S5.1 are observed on the servo.

## Changes to existing behavior

| Existing behavior | Change | Owner page |
| --- | --- | --- |
| The bench bridge never wrote to B1 (Features 005, 006) | Modified: it sends B1 only the saved calibration, START, HOLD, OFF and a heartbeat | [TP-010](../test-procedures/TP-010-bench-steering-loop.md) |
| The lower sensor showed NOT INSTALLED (Feature 005) | Modified: installed on GPIO2; its part must be declared before a calibration saves | [TP-010](../test-procedures/TP-010-bench-steering-loop.md) |
| The CrowPanel COMPARE screen showed percentages from the bench service | Modified: the STEERING LOOP screen shows B1's own requested, actual and error, the servo state and the loop buttons | [TP-010](../test-procedures/TP-010-bench-steering-loop.md) |
| Calibration requests were always considered | Modified: refused while the loop is not OFF, except CANCEL | [TP-010](../test-procedures/TP-010-bench-steering-loop.md) |
| Calibration refused a span under 40 % of full scale (Feature 005 D6) | Modified: the minimum is 5 % (D16), for the potentiometers turning one-to-one with the steering wheel and the knuckle | [TP-010](../test-procedures/TP-010-bench-steering-loop.md) |
| B1 ran the read-only bench firmware `7d4ec6f` | Replaced on the bench by `steer-loop` under TP-010; `7d4ec6f` remains buildable for TP-001 and TP-002 | [TP-010](../test-procedures/TP-010-bench-steering-loop.md) |

## Decisions taken at review

| # | Decision | Where |
| --- | --- | --- |
| D1 | Owner, 2026-11-19: the phone is dropped from the steering workflow; the dashboard and network work are set aside. Steering is finished with B1, the 7-inch display, the two potentiometers and the servo already on hand | [Not in scope](#feature-007-bench-steering-loop-the-lower-potentiometer-closes-the-loop) |
| D2 | Owner, 2026-11-19: the lower potentiometer closes the loop. This replaces Feature 002 Q4's recommendation (no outer loop, SD13) for steering; Feature 003's "not in scope: an outer position loop" is to be revised at its review | [Design](#design) |
| D3 | Owner, 2026-11-19: the display shows the requested angle and the actual angle side by side | [What the person sees](#what-the-person-sees) |
| D4 | *Assumed:* an integrating loop around the position servo. While the error is above the restart tolerance (4 %) the pulse moves toward the side that reduces it at 8 µs/s per percent of error, at least 20 and at most 150 µs/s; at or below 2 % it stops changing. The two tolerances keep it from hunting | [Values](#values) |
| D5 | *Assumed:* bench pulse window 1100 to 1900 µs, start at 1500 µs; a longer pulse steers right (build flag `SERVO_DIR`); TP-010 records which way the horn turns | [Values](#values) |
| D6 | *Assumed:* START from OFF needs both potentiometers within 5 % of center; START from HOLD continues from the held pulse. START comes only from the CrowPanel, with a confirmation; HOLD and SERVO OFF act at once and also from the bridge's terminal keys | [Design](#design) |
| D7 | *Assumed:* B1 holds the calibration in RAM, sent by the bench service whenever it differs and the loop is OFF. After a reset B1 is OFF without calibration until it is sent again. The bench service on the workstation stays the single place calibration is kept (Feature 005); storing it on B1 belongs to Feature 003 | [Design](#design) |
| D8 | *Assumed:* the loop holds the pulse when a sensor reads more than 10 % of its range beyond a captured end, moves more than 30 percentage points in 10 ms, or no line arrives from the bench service for 1 s. A no-progress check exists but is off on the bench, where the owner moves the lower potentiometer by hand; it is on for the vehicle | [Values](#values) |
| D9 | *Assumed:* angles are percent of full lock until the wheel angles are measured (M1) | [What the person sees](#what-the-person-sees) |
| D10 | Owner, 2026-11-19: the servo is mounted on the Jeep, on an aluminium bracket, its horn screwed straight to the tie rod. TP-010 runs with that screw removed so the horn is free; it goes back only under the vehicle procedure, after the pulse window is set from M5 | [Vehicle measurements](#vehicle-measurements) |
| D11 | Owner, 2026-11-19: the servo is powered from the Jeep's 12 V battery (answers Q1). Because a charged battery rests near 12.8 V and charges at about 14.4 V, above the servo's 12.6 V, it is fed through its own fused, switched branch and a 12.0 V buck-boost regulator, as [Power](../system/02-hardware-interfaces.md#power) already plans; never straight from the battery | [Wiring](#wiring) |
| D12 | Owner, 2026-11-19: the Jeep keeps its stock drive system (pedal and shifter); the variable throttle and motor controller wait. Feature 007 does not touch the drive circuit; the drive motors stay unplugged for every Feature 007 test. Driving with the stock system while B1 steers is a later feature with its own spec and procedure | [Not in scope](#feature-007-bench-steering-loop-the-lower-potentiometer-closes-the-loop) |
| D13 | Owner, 2026-11-19: the lower potentiometer is a Tokyo Cosmos RV24YN20S B103 (photograph: case marked RV24YN 20S, B103, terminals numbered 3, 2, 1). Wired with terminal 3 to 3V3, terminal 1 to GND and terminal 2, the wiper, through 1 kΩ to GPIO2; declared on the CrowPanel with REPLACE SENSOR. Which way it turns for "right" does not matter: calibration captures each end (answers Q2) | [Wiring](#wiring) |
| D14 | Owner, 2026-11-19: the lower potentiometer goes on top of a steering knuckle, turning with it, so it reads the wheel angle directly; the upper potentiometer goes on the steering column and reads the steering wheel as the request. The steering's range is a little limited by the servo horn's connection to the tie rod, and that is accepted for now: full lock is not needed yet. The tested vehicle range is whatever the linkage allows, captured at calibration | [Vehicle measurements](#vehicle-measurements) |
| D15 | Owner, 2026-11-19: the stock steering shaft is removed, so the steering wheel has no mechanical link to the tie rod and the servo cannot turn it (answers Q6). The steering wheel has its own stops at the top, and the linkage has stops at the bottom. The upper potentiometer must still reach neither of its own ends before the steering wheel's stops (M2) | [Vehicle measurements](#vehicle-measurements) |
| D16 | *Assumed*, from the owner's measurements 2026-11-19 (M1, M2): the steering wheel turns about 15° each way and the wheels about 13° each way, so a potentiometer turning one-to-one moves only about a tenth of its travel. Values rescaled: calibration minimum span 5 % of full scale (was 40 %), stop and restart tolerances 4 % and 8 % of the half range (about 0.5° and 1° at the wheels; were 2 % and 4 %), start from OFF within 15 % of center (about 2°; was 5 %), range check 20 % beyond a captured end (was 10 %), jump check 60 points in 10 ms (was 30). Replaces those values in D4, D6 and D8. A host test with these ranges and 4 counts of noise: the old tolerances restart 25 to 36 times in 10 s while on target; the new ones at most once, with no pulse change | [Values](#values) |
| D17 | Owner, 2026-11-21, from TP-010 R5.5 (the servo on the tie rod through a metal clamping horn, lower calibration #9): **a longer pulse turns the wheels left**, so the loop's direction is `-1` (replaces D5's "a longer pulse steers right"; the `SERVO_DIR` build flag is removed and the value lives in `steer::linkageConfig()`). Start from OFF at 1390 µs (straight ahead measured at about 1360 to 1420 µs on the tooth fitted that day); pulse window 1020 to 1810 µs (full locks extrapolated at about 1010 and 1820 µs at 0.85 counts per µs, kept just inside, as a backup); the request is clamped to 90 % of each half range, so the loop never aims at a lock. Re-measured (R5.5) whenever the horn is refitted | [Values](#values) |
| D18 | Owner, 2026-11-21: the steering is an old, worn plastic linkage with play and flex; the loop is tuned to work with it, not to remove it. Measured slack on reversal 40 to 50 µs (1.5 to 2°) | [Values](#values) |
| D19 | Owner, 2026-11-21: **sensor-based stall protection.** While the loop pushes one way it counts the pulse travel since the wheels last moved that way. The first 60 µs after a new push direction is slack, never a stall. A further 60 µs, or 1 s past the slack or at the window end, without the wheels moving 3 % toward the request, is a stall: the pulse goes back 30 µs past where the wheels last moved (never past where that push began), and the loop stops pushing that way. It stays running (no HOLD, no OFF): steering the other way is free at once, and the block clears when the request is on the other side of the wheels, or the wheels move on by themselves. Reported as reason `STALL` with the limit flag. The relief moves the pulse toward where the wheels are held, not toward center, so R13 and the fault reactions (sensor faults hold the last pulse) are unchanged. Supersedes D8's no-progress check on the linkage (off) | [Values](#values) |
| D20 | Owner, 2026-11-21: **manual jog**, so the operator moves the servo rather than forcing the wheels through its gears, to straighten them and to find the locks for calibration. The CrowPanel's STEERING LOOP and STEERING CALIBRATION tabs get ◀ LEFT 25 / 5 and RIGHT ▶ 5 / 25 µs (about 0.75° and 0.15° at the wheels) and the calibration tab a SERVO OFF; the bench service forwards them as `J` with the step in µs toward the right. B1's new MANUAL state: the first jog from OFF (confirmed once on the CrowPanel) starts the pulse where the servo is, estimated from the lower pot's raw reading (2174 counts at 1390 µs, 0.85 counts per µs), so nothing jumps. The not-following check works on raw counts (10 counts). **Jogging needs a saved front-wheel calibration and keeps the wheels 25 counts (about 1°) inside its locks** (owner, 2026-11-21, after the jog sessions: the locks are found by hand with the servo's fuse out, when it turns freely, which gives the safe working range; the jog is a separate tool for recentering and fine work, such as the CENTER point, once that range exists). The estimate uses the calibrated center as the reading at the start pulse. When the wheels stop following (after the slack, only until the wheels first move that way, 30 µs without 10 counts of movement, checked 0.6 s after the last jog) it is a **stop**: B1 eases off 30 µs past where the wheels last moved and refuses further full jogs that way (JOG - STOP); the other way stays free. At a stop, **5 µs nudges** that way are allowed up to 25 µs past where the wheels last moved, each answered WARN; if a nudge moves the wheels it was play and the stop clears; 2 s after the last nudge without movement B1 eases off again, so nothing is left straining. However fast the taps, the pulse never runs more than slack + 30 + 50 µs past the last wheel movement. The jog range, 100 µs past the loop's window (920 to 1910 µs), is the last backup. (Owner, 2026-11-21: the first build stopped at what proved to be the real limit of the servo through this horn, about 1050 µs right, wheels near 80 %; a warn-only build then let the servo strain against it for over a minute; the owner chose the stop back, with a bounded nudge.) Calibration may be captured and saved while jogging; B1 takes the new calibration once OFF. START from MANUAL continues from the current pulse, as from HOLD; SERVO OFF always stops the pulses; sensor and link faults hold the pulse as in the loop | [Values](#values) |
| D21 | Finding, owner 2026-11-21 17:52: **this servo holds its last position when the pulses stop.** After B1 was restarted (pulses OFF) it kept straining against the right lock until the owner pulled its fuse. So SERVO OFF, HOLD, a B1 reset and every fault reaction leave the servo holding, and pushing if it was pushing; only removing its power lets it go. Powered, it is nearly impossible to turn by hand even with no pulses; with its fuse out it turns freely (owner). Force at a stop is relieved only by a pulse that eases off (D19, D20) or by the servo's fuse or branch switch, which stays the emergency stop. Not yet built: a way for B1 to cut the servo's power (a relay or switch on the servo branch); to be specified | [Design](#design) |
| D22 | Owner, 2026-11-21 18:06: front wheels calibrated by hand with the servo fuse out and the horn connected: lower profile **#10, left 2507, center 2266, right 1929** (range 578; #9 by hand before the horn went on: 2555, 2174, 1845). The horn and linkage limit the travel short of the knuckle locks (the right end matches where the servo stopped jogging, about 1900 to 1935), so #10 is the working range. Its center is 92 counts from #9's, at about the servo's 1500 µs position; the owner to confirm straight with the straightedge. Because a recalibrated center does not move the servo, the start pulse and the jog estimate use the measured servo-to-sensor relation (2174 raw at 1390 µs, 0.85 counts per µs), not the calibration's center, and **START from OFF takes hold where the servo is** instead of jumping to 1390 µs (which with #10 is about 27 % right). Replaces D17's "start from OFF at 1390 µs" | [Values](#values) |
| D23 | Owner, 2026-11-21: **a way to center the servo for fitting the horn**, with the steering firmware, and the SERVO TEST tab repurposed. B1 gets `C` (CENTER): from OFF, HOLD or MANUAL the pulse goes at once to the servo's own center, 1500 µs (`servoCenterUs`), and B1 stays in MANUAL holding it; no calibration needed; refused while the loop steers. The jump is safe only with the horn off; the CrowPanel asks before sending. The tab is now SERVO (renamed SERVO MAINTENANCE by D24): with the steering bench service it shows SERVO CENTER (horn-fitting steps, CENTER SERVO 1500 us with a confirmation, SERVO OFF, the servo's state, the front-wheel reading, and the reminder that only the fuse releases the servo, D21); with the servo test bridge it shows the SERVO TEST view as before. Horn fitting: servo centered, fuse out, wheels straight, horn on the nearest tooth with its arm about 90° to the tie-rod link (keeping both ends clear of dead center), then CENTER recaptured and the linkage sweep (R5.5) repeated, since `linkageConfig()` (start relation, window) belongs to the horn position | [Design](#design) |
| D24 | Owner, 2026-11-21: **show the servo's position** on the CrowPanel, so it is clear whether it is near its limits; the SERVO tab becomes **SERVO MAINTENANCE** (the display keeps STEERING CALIBRATION, STEERING LOOP and MODULES), with the full horn procedure (fuse out, centre screw and pinch bolt off, CENTER SERVO, fuse out, wheels straight, horn on at about 90° to the link, CENTER recaptured, sweep). The Q line gains the last pulse B1 reported this boot (the servo holds there with the pulses OFF, D21), the loop's window, the jog range, the direction and the servo's center, the last four read by the bench service from B1's identity lines (`I,servo`, `I,jog`; B1 now states its center). A bar on the STEERING LOOP and SERVO MAINTENANCE tabs shows the servo between the jog range's ends, drawn the way the wheels turn, the window shaded with amber ends, the center marked; amber when outside the window, grey with "held" when the pulses are OFF | [What the person sees](#what-the-person-sees) |
| D25 | 2026-11-21 18:55, the linkage sweep (R5.5) after the horn was refitted with the servo centered (R7; lower calibration #14: left 2595, center 2306, right 1866): straight ahead (2305) at 1500 µs; left 0.69 and right 0.96 counts per µs; clean, monotonic response from 1220 to 1670 µs (each direction ended by the 80-count lock margin, not by the linkage); reversal slack about 60 µs; hand-measured locks extrapolated at about 1045 and 1920 µs. `linkageConfig()` now: start relation 2305 at 1500 µs, window 1150 to 1800 µs (the measured range plus 70 and 130 µs as the backup ends), request limit 60 % (the most both sides reach inside the window with the slack: about 1780 and 1195 µs), stall slack 75 µs. Replaces D17's and D22's values. A host test on a plant built from this sweep steers to the limit both ways with reversals and no stall. To widen: a sweep closer to the locks | [Values](#values) |
| D26 | Owner, 2026-11-21: the stall check must live with the worn plastic suspension: play is not a stall. Wheel movement is now judged on the lower pot's reading smoothed over 0.1 s, 12 counts toward the request (was 3 % of the half range on the raw reading, about 9 to 13 counts against a reading that wanders ±10 counts: at 18:14 noise released a stall twice and the loop pushed three times). The play allowance after a reversal is 100 µs (measured about 60), and applies only until the wheels first move that way; after that an obstacle gets the normal 60 µs. Host tests: up to 100 µs of play with ±10 counts of noise steers with no stall (about 110 µs is the limit); a noisy reading at an obstacle stays stalled for 10 s with no re-push; an obstacle mid-turn is stalled within about 100 µs of push | [Values](#values) |
| D27 | Owner, 2026-11-21, after the first good bench run ("works at 60 %, a bit slow"): the pulse speed limit raised from 150 to **300 µs/s**, tried in simulation first. The cap acts only on errors above about 37 % (8 µs/s per percent), so a full swing nearly halves (4.0 to 2.4 s) while small moves and reversals near center are unchanged. Simulation on the refitted horn found that at 300 the pulse leads the servo by about 75 µs (0.15 s of servo lag plus 0.1 s of smoothing), which with worn play (100 µs) and ±10 counts of noise gave false stalls and left a blocked wheel pushed 73 µs: the stall check now measures the push from a model of where the servo is (the pulse lagged by 0.25 s), not from the pulse. Result, measured play and worn play: full swing 2.4 to 2.5 s, no overshoot, no reversal hunting near center, a slow weave tracked with one reversal per half cycle, no false stall; a blocked wheel stalled 0.3 to 0.5 s after contact, eased, and released by steering back | [Values](#values) |
| D28 | Owner, 2026-11-21: the steering speed is the user's to adjust, not hard-coded. B1 takes `V` (steering speed, the pulse speed limit) at any time, **100 to 400 µs/s**, and reports it as the last field of its L line. Every speed in that range was tried in simulation on the refitted horn with the measured and a worn play (no false stall, no hunting, a blocked wheel caught and eased; full swing 6.0 s at 100, 3.3 at 200, 2.4 at 300, 2.1 at 400); 500 gave 1.9 s with more push at an obstacle, so 400 is the top. The bench service keeps the setting in `steering-settings.json` beside the calibration (default 300) and sends it whenever B1 reports another speed (at start and after every B1 restart). The CrowPanel's STEERING LOOP tab has STEERING SPEED with − and + (50 µs/s steps), showing the speed B1 uses (and the one set, while they differ). Bench, 19:23 to 19:25 at 300: 95 s of steering over ±60 % with no stall, fault or limit | [Values](#values) |
| D29 | Owner, 2026-11-21: the max steering travel (the request limit) is a user setting too, up to the full calibrated range, on a dedicated **SETTINGS** tab. B1 takes `T` 20 to 100 % at any time and reports it after the speed in its L line; the bench service keeps both settings in `steering-settings.json` (`speed`, `travel`; default 300 µs/s, 60 %) and sends them whenever B1 differs. The CrowPanel gets a fifth tab, SETTINGS (steering speed and max travel, − / +, with notes), tab labels on two lines. Above about 60 % the servo window (1150..1800 µs) stops the wheels first (AT PULSE LIMIT / STALL, eased off) until the window is widened from a sweep closer to the locks. Owner: an intuition build, prototype and fail fast | [Values](#values) |
| D30 | Owner, 2026-11-21: the steering speed cap up to **1200 µs/s**. Simulation on the refitted horn: with the gain at 8 µs/s per % the loop never asks for more than about 800, so 800 and 1200 swing alike (1.5 s); gain 16 makes 1200 real (full swing 0.85 to 0.94 s, about 6 % overshoot, no reversal hunting, near-center settling 0.9 to 1.1 s instead of 1.8 to 2.3), gain 24 starts hunting. At 1200 a blocked wheel was pushed up to about 150 µs for about 0.3 s, and an ease-off of 30 µs left it pushing 18 to 37 µs; 70 µs relaxes it in every case. Now: speed 100 to 1200 µs/s in steps of 100 (default 300; the owner's kept 400 stays), gain 16, ease-off 70 µs | [Values](#values) |
| D31 | Owner, 2026-11-21: HOLD faults when the steering wheel is moved fast. Log 19:41 to 19:49: three LOWER_INVALID and one LOWER_STEP, all at full left (travel 100 %, speed 1200, the pulse at the 1800 µs window end), the front-wheel reading spiking between −60 and −98 % from one 50 ms report to the next: a worn spot of the pot's track (noisy there all day, even unpowered) shaken by the wheels reaching the end fast. The sensor checks now judge the median of the last 5 control periods; out of band must hold 3 medians in a row (a broken wire held about 50 ms after it breaks); a jump to an out-of-band reading is left to the band check; and a period whose fresh reading is out of band or jumped does not move the pulse, so neither a spike nor a breaking wire drives the servo. The loop itself still uses the fresh reading (the median's delay hurt the 1200 µs/s response in simulation). Advised meanwhile: max travel about 70 % | [Values](#values) |
| D32 | Owner, 2026-11-21: 1200 us/s was nice, **2000 would be better**: the steering speed cap is 2000 (steps of 100). Gain stays 16: in simulation gains 24 to 32 overshot and reversed near center. With gain 16 the pulse peaks near 1700 us/s on a full swing (rate = 16 x error), so 2000 is a little faster than 1200 on big swings and the same near center; a full right swing overshoots about 7 % and creeps back; an obstacle is pushed no harder (worst 165 us past the play, eased to 0 to 10 us) | [Values](#values) |
| D33 | Owner, 2026-11-22: the pulse window's ends adjustable with − / + so they can be re-set after suspension or linkage changes. Each end is a setting in µs of pulse past the servo's center toward its side (+ is more travel): **RIGHT END** default 350 (1150 µs), **LEFT END** default 300 (1800 µs), 100 to 500 in steps of 10, on a new SETTINGS page STEERING ENDS; kept by the bench service in `steering-settings.json` and resent whenever B1 differs, like speed and travel (B1 commands `Y` right, `Z` left; both ends in the L line; B1 reprints its window and jog range on each change). Taken at any time, except that B1 refuses an end the driven servo is already beyond (the pulse would jump); the CrowPanel then shows it as not yet taken. The jog range follows the window (100 µs past it). The window end stays a backup: at an end the stall check still eases off | [Values](#values) |
| D34 | Owner, 2026-11-22: on STEERING ENDS, show the ends in use (the panel had shown `--` with dead − / +: it kept only 32 fields of the 35-field Q line; now 48, with a test that the panel keeps every Q field) and add a controlled sweep and jogs to push the servo to its outermost left and right. Built: **SWEEP ◀ / ▶** per side (confirmed once): the bench service jogs B1 10 µs toward that side every 0.7 s, one jog in flight, so B1's own jog stop check (the wheels stop following: ease off) runs between steps; it ends at that stop, the calibrated lock (25 counts inside), the jog range (100 µs past the current end) or 90 s, and stops on STOP SWEEP, any other loop command, SERVO OFF, a B1 restart or silence, judging only L lines that already show its last jog handled. **SET END HERE** makes the servo's current pulse that side's end, rounded outward to 10 µs (refused outside 100..500). The four jog buttons and SERVO OFF are on the page too; a G line carries the sweep's state to the panel | [Values](#values) |
| D35 | Owner, 2026-11-22: the right sweep gives up too early; it must forgive the steering's slop. Log `bridge-003142`: three right sweeps stopped after 30 to 40 µs with the front-wheel reading flat (2304 to 2314), short of the 100 µs play allowance. Cause: jog's "the wheels followed" check compared single 10 ms readings, so one noisy period counted as movement, the play was taken as gone, and 30 µs later it was a stop. Now jog judges movement on the smoothed reading (100 ms, as the loop's stall check does) and a stop needs 50 µs past the last movement (was 30). A host test of a 10 µs sweep through 100 µs of play with pot noise 4/10/16 reproduces the bench failure on the old code (stopped after 3 jogs) and reaches the lock with either change; a real obstacle still stops it with the servo eased off | [Values](#values) |
| D36 | Owner, 2026-11-22: after the right sweep, the left sweep needed a detour through START to recenter. Log `bridge-004646`: from the right end (1020 µs) the left sweep stopped at 1080 µs, the wheels never moved (reversal slop), the reading at the pot's worn spot jumping 1932 to 1975. Noise passed even the smoothed 10-count movement check, so the slop was taken as gone. Now movement needs 25 counts (about 30 µs of real motion), and the sweep steps 25 µs while the wheels are more than 10 % on the other side of center, then 10 µs. Host test: left sweep from the right end with random noise of ±20 and ±40 counts reaches well past center (the old threshold stopped after 8 jogs at ±40) | [Values](#values) |
| D37 | Owner, 2026-11-22: 380 / 380 is proven on this Jeep (fewer errors than the wider ends the sweep found; even both ways); fresh installs start there. Defaults: `linkageConfig()` window 1120..1880 µs (was 1150..1800), the bench service's RIGHT_END and LEFT_END 380 (were 350 and 300). A kept `steering-settings.json` still wins. Simulation: the old 1800 µs left end clamped fast full swings; at 380 / 380 a full ±60 % swing at 1200 to 2000 µs/s overshoots and creeps back, settling in up to 3.2 s (was 0.8 to 2.0 s), never with a stall. The D30 and D32 speed tests keep their tuning window (350 / 300); a new test covers 380 / 380 (settled within 3.5 s, no stall) | [Values](#values) |

## Why

The owner wants the steering finished on the Jeep. The servo is a position servo: its own internal potentiometer
decides where its horn goes, and on its own it knows nothing about where the wheels are. The owner wants proof that the
lower potentiometer, on the steering linkage, is what decides when the steering has arrived, before anything is
mounted on the vehicle.

## What the person sees

1. The CrowPanel's second tab is STEERING LOOP: REQUESTED ANGLE (upper potentiometer) and ACTUAL ANGLE (lower
   potentiometer) side by side with the ERROR beside them, two bars, and the steering servo's state with START, HOLD
   and SERVO OFF. The values are B1's own, from the calibration B1 holds: what the controller is responding to.
2. With both potentiometers centered, START asks for confirmation (horn free, hands clear, both centered). The servo
   goes to 1500 µs and the state shows ON TARGET.
3. Turning the upper potentiometer right makes REQUESTED read, for example, +15.0 %, ACTUAL stays near 0, and the state
   reads MOVING RIGHT with the pulse climbing. Turning the lower potentiometer toward +15 % slows nothing until it is
   within 2 %; then the state reads ON TARGET and the pulse stops changing.
4. HOLD freezes the pulse (HOLD (by you)); START continues from there. SERVO OFF stops the pulses. A fault shows HOLD -
   FAULT with its reason.
5. While the loop is not OFF, calibration buttons answer REFUSED with "tap SERVO OFF first".

## Design

### Firmware (B1)

`experiments/steer-loop/`: `lib/steerloop/` is the framework-free loop core with host tests (`test/host/`), and
`src/main.cpp` is the board adapter. The adapter samples GPIO1 (upper), GPIO2 (lower) and GPIO7 (rail, optional) at
1 kHz, steps the loop with the 10 ms means, and writes the pulse with the LEDC peripheral at 50 Hz and 14 bits (about
1.2 µs per step). The pulse pin is driven low first thing in `setup()`, and the LEDC duty is 0 (no pulses) whenever the
loop is OFF. B1 reports every 50 ms: `D` (upper, the same line as the bench firmware), `E` (lower), and `L` (the loop),
and answers each command once with `R`.

Commands from the bench service are checksummed and carry B1's boot id and an id that only increases (R30): `P` loads
the calibration of both sensors (refused unless OFF), `S` starts, `H` holds, `X` stops the pulses, `B` is a heartbeat.
A command for an earlier boot is refused; a repeated id is ignored.

### Bench service

`tools/bench/b1link.py` builds those lines and tracks B1's loop. `bench_bridge.py` feeds the lower sensor's `E` lines to
the calibration service, sends the saved calibration when it differs from B1's and the loop is OFF, forwards START,
HOLD and OFF from the CrowPanel, sends a heartbeat every 200 ms, answers the CrowPanel when B1 answers (or reports
NO_ANSWER after 1.2 s), refuses calibration while the loop runs, sends HOLD when it stops, and logs every loop line to
`<log>-loop.csv`. It refuses START itself unless B1 holds the saved calibration of both sensors, no calibration draft
is open and no browser holds commissioning mode.

### Display

`experiments/bench-display/`: the COMPARE screen becomes STEERING LOOP, fed by a new `Q` line, and sends `K` requests
START, HOLD and OFF for `loop`.

### Values

| Value | Bench setting | Vehicle |
| --- | --- | --- |
| Control period | 10 ms, means of 10 samples | Same |
| Calibration minimum span | 5 % of full scale (D16) | Same |
| Stop tolerance, restart tolerance | 4 %, 8 % of the half range (D16): about 0.5° and 1° at the wheels | Confirmed on the vehicle |
| Pulse speed | 8 µs/s per percent of error, 20 to 150 µs/s | 20 µs/s up to the steering speed, 100..400 µs/s, set on the CrowPanel, default 300 (D27, D28) |
| Pulse window | 1100 to 1900 µs, start 1500 µs (horn free) | 1020 to 1810 µs, start 1390 µs, direction −1 (D17) |
| Request limit | 100 % | 90 % of each half range (D17) |
| Stall protection | Off | Play 100 µs after a reversal (until the wheels move), then 60 µs or 1 s without 12 counts of smoothed movement; relief 30 µs (D19, D26) |
| Start from OFF | Both within 15 % of center (D16) | Safe start from the measured position (Feature 003) |
| Sensor range check | 20 % of the half range beyond a captured end (D16) | Same |
| Jump check | 60 percentage points in 10 ms (D16) | Same |
| Link timeout | 1 s | Same |
| No-progress check | Off | Off: superseded by stall protection (D19) |

### Wiring

The bench wiring is in [TP-010](../test-procedures/TP-010-bench-steering-loop.md#wiring). Pins are those already
proposed in [Hardware interfaces](../system/02-hardware-interfaces.md#pin-assignment): GPIO1, GPIO2, GPIO14.

### Data

The bench calibration file is unchanged (schema 1); the lower sensor's entry gains a part and a profile when it is
saved. B1 stores nothing.

### Permissions

Only the CrowPanel can start the loop. HOLD and SERVO OFF come from the CrowPanel or the bridge's terminal keys. No
browser request reaches B1 (the web whitelist holds calibration commands only).

### Migration and rollback

Rollback is flashing `experiments/bench` (`7d4ec6f`) to B1 and the previous display image, under TP-001 and TP-008.

## Vehicle measurements

Taken with the main switch off, nothing connected, the front wheels off the ground. Each is needed to set the
vehicle's values or to choose a mounting.

| # | Measure | How | Why |
| --- | --- | --- | --- |
| M1 | Front wheel angle at full left and full right lock, each wheel | Phone inclinometer or protractor on the wheel face, from straight ahead | Degrees on the display; the steering range. Measured 2026-11-19 by the owner: about 13° each way (D16) |
| M2 | Steering wheel rotation from stop to stop, in degrees, at its own built-in stops (D15) | Mark the wheel rim, measure the angle | It must be less than the upper potentiometer's travel, with margin, so the wheel's stops are reached before the potentiometer's own ends (E6, RK5). Measured 2026-11-19 by the owner: about 15° each way, well inside the potentiometer's travel (D16) |
| M3 | Steering column at the upper potentiometer: shaft diameter and thread, free length, what the potentiometer body can bolt to | Calipers, photographs | The coupling must not slip (a flat or a pin, RK4) |
| M4 | The knuckle's rotation from full left to full right lock, in degrees (D14), and what is on top of the knuckle for the potentiometer's shaft to couple to | Phone inclinometer or protractor on the wheel face; a photograph of the top of the knuckle | Decides Q5: with the potentiometer turning one-to-one with the knuckle it uses only a small part of its travel |
| M5 | How the servo will drive the steering, and the rotation needed lock to lock. Known (D10): the horn is screwed to the tie rod. Still needed: the distance from the servo shaft centre to the horn screw (mm); the tie rod's travel from full left to full right lock (mm); whether the horn points straight at the rod (square to it) with the wheels straight ahead | Calipers or ruler, with the horn screw out; a photograph at each lock | With TP-010's degrees per µs, sets the vehicle pulse window short of both locks, so the servo cannot push the steering into its stops (RK21) |
| M6 | Force to turn the steering at the steering wheel rim, at full lock both ways, on a hard floor and on grass, with the seat empty and with ballast | Spring scale at the rim, rim radius | The servo's margin (E5, RK6) |
| M7 | Wire lengths from B1's planned position to each potentiometer, the servo and the CrowPanel | Tape measure | Wiring and noise |
| M8 | Battery voltage at rest, fully charged and after use | Multimeter | The regulator's input range (RK1, RK11) |

## Open questions

| # | Question | Recommended answer | Who decides |
| --- | --- | --- | --- |
| Q1 | What powers the servo on the bench? | Answered by the owner (D11): the Jeep's battery, through a 7.5 A fuse, a switch and a 12.0 V buck-boost regulator | Owner, answered |
| Q6 | Is the steering column still connected to the tie rod? | Answered by the owner (D15): the stock shaft is removed; the steering wheel has its own stops | Owner, answered |
| Q7 | Which regulator? | For the bench (TP-010, horn free, light load): the owner's step-down module (diymore 20 A 300 W CC CV, 6 to 40 V in), set to 11.5 V by the procedure in TP-010's preconditions; it caps the servo's supply below 12.6 V whatever the battery does, but follows the battery down about 1 V below it. For the vehicle under load: a buck-boost module (10 to 15 V in, 10 A or more out, 12.0 V), unless measurements on the step-down module show the servo's supply stays above 10 V at the battery's lowest working voltage under load | Owner |
| Q2 | Which potentiometer is the lower one on the bench? | Answered by the owner (D13): the Tokyo Cosmos RV24YN20S B103 | Owner, answered |
| Q3 | Does the servo respond to B1's 3.3 V pulse? | Probably; many servos do. TP-010 step 8 shows it; if it does not, add a logic-level buffer before going further | TP-010 |
| Q4 | Accept D4 to D9 as starting values? | Yes for the bench; each vehicle value is set from the measurements and recorded as a decision | Owner |
| Q5 | With the lower potentiometer turning one-to-one with the knuckle (D14), its span is well under the old 40 % minimum. Gear it up, or lower the minimum? | Answered by the measurements (D16): direct mount, minimum lowered to 5 %. TP-010 checks the reading at rest; if it wanders by more than a quarter of the 4 % stop tolerance, gear it up | Owner, answered |
| Q8 | Driving in the yard (owner, 2026-11-21): rocks and ruts jerk the front wheels, and the front-wheel pot sees every jolt. What must change before the loop steers a moving Jeep? | Treat jolts as disturbances the servo holds against, not errors to chase: (1) the outer loop acts on the front-wheel reading smoothed over about 0.2 to 0.3 s, and only on an error that persists (about 0.2 s), so a bump never moves the pulse; (2) the jump check (60 points in 10 ms, which latches HOLD) is raised or replaced by a rate limit on the smoothed reading, so a hard kick does not freeze the steering; (3) a stall caused by the ground pushing the wheels is retried after a short time while the request still asks, instead of staying blocked until the request crosses; (4) a capacitor at the ADC pin if the wiper itself bounces. Proven first on the bench: a host test with injected jolts, and a TP-010 row where the owner knocks the lifted wheels while the loop holds. Part of the driving feature (D12), not of the bench loop | Owner |

## Design exit criteria (Step 0)

| # | Experiment | Passes when | Result |
| --- | --- | --- | --- |
| E1 | Host tests of the loop core with the owner's three steps, faults and a simulated linkage that lags the servo by 0.15 s | All pass; the simulated linkage settles at every target with at most one reversal and then holds a constant pulse | Pass, 2026-11-19: 1 122 checks; again after D16, 2026-11-19: 1 150 checks, including the vehicle ranges with noise |
| E2 | The bench service's lines against B1's own C++ parser and formatter | Every command parsed as built; a bad checksum rejected; B1's L and R lines parsed | Pass, 2026-11-19 |
| E3 | The real bench service with a fake loop B1 and a fake CrowPanel | Calibration reaches B1; START, HOLD, OFF answered once; calibration refused while running; NO_ANSWER reported; browsers rejected; HOLD at stop | Pass, 2026-11-19 |
| E4 | The servo's voltage and model (Feature 003 E1) | Recorded before the servo is powered | Partly, 2026-11-19: 10 to 12.6 V, 12 V version, 270°, from the purchase listing and its label photo; the unit's own label is checked in TP-010's preconditions |

## Verification plan

| Scenario | How it is proven | Where | Result |
| --- | --- | --- | --- |
| S1.1 | Host test; TP-010 step 8 | `experiments/steer-loop/test/host/test_steerloop.cpp`, TP-010 | Pass (host); bench pending |
| S1.2 | Host test with hand jitter; TP-010 step 9 | Same | Pass (host); bench pending |
| S1.3 | Host test; simulated linkage; TP-010 steps 10 to 12 | Same | Pass (host); bench pending |
| S1.4 | Host test; TP-010 step 13 | Same | Pass (host); bench pending |
| S1.5 | Inspection of `setup()`; TP-010 steps 3 and 6 | `experiments/steer-loop/src/main.cpp`, TP-010 | Bench pending |
| S2.1 | Unit test; TP-010 step 4 | `test/test_cal_service.py`, TP-010 | Pass (unit); bench pending |
| S3.1 | Integration test; TP-010 step 5 | `test/test_b1link.py` | Pass (integration); bench pending |
| S3.2 | Integration test; TP-010 step 15 | `test/test_b1link.py` | Pass (integration); bench pending |
| S4.1 | Host and integration tests; TP-010 step 7 | `test_steerloop.cpp`, `test/test_b1link.py` | Pass (host, integration) |
| S4.2 | Host test of the gate; integration test | Same | Pass |
| S5.1 | Host tests; TP-010 steps 16 and 17 | `test_steerloop.cpp`, TP-010 | Pass (host); bench pending |
| S5.2 | Integration test; TP-010 step 17 | `test/test_b1link.py` | Pass (integration); bench pending |
| S5.3 | Integration test | `test/test_b1link.py`, `test/test_display_frame.py` | Pass |
| S6.1 | TP-010 run | TP-010 run record | Pending the owner's review |

**Not tested automatically:** the servo's real response, its behavior when pulses stop (RK2) and the pulse pin through
B1's boot (RK3): TP-010 observes the first two by eye; the third needs a logic analyzer or oscilloscope (Feature 003
E4).

## Implementation sequence

| Step | Delivers | Depends on |
| --- | --- | --- |
| 1 | Loop core and host tests | |
| 2 | B1 firmware, built | 1 |
| 3 | Bench service: lower sensor, B1 link, tests | 1 |
| 4 | CrowPanel STEERING LOOP screen, built | 3 |
| 5 | TP-010 reviewed by the owner | 2, 4 |
| 6 | TP-010 run on the bench | 5 |
| 7 | Vehicle measurements M1 to M8, then the vehicle procedure | 6 |

## Implementation record

See the [progress log](../progress/007-bench-steering-loop.md).
