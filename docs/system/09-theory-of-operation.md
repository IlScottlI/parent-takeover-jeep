---
title: Theory of operation
summary: How the Power Wheels Jeep's drive-by-wire system works as built on 2026-11-23, from the sensors through the steering loop and the propulsion core to the servo and the RoboClaw, with the control source, READY, every stop and fault, and what is not built yet.
category: System
audience: Developers
tags: [system, theory, operation, steering-loop, propulsion, roboclaw, control-source, xbox, faults, calibration]
order: 19
---

# Theory of operation

This page explains how the system works as built on 2026-11-23: what each part does, how the front wheels are
steered and the rear wheels driven, who is in control, and what happens when something fails. The wires are in
[Wiring](08-wiring.md). The rules the finished vehicle must meet are in [Architecture](01-architecture.md) and
[Safety](03-safety.md); this page describes what the flashed firmware does today (B1 `27c0fc3`, the display
`6263908`) and says where that differs.

> **Experimental prototype, not safety-certified.** This page explains; it authorizes nothing. The rules for every
> test are in [Safety](03-safety.md) and the test procedures. The servo switch and the RoboClaw's cut-off switch are
> the real stops.

## The idea

The Jeep has no mechanical link between the steering wheel and the front wheels: the stock steering shaft is
removed. A child turns the steering wheel and presses the pedal; a controller reads both, turns the front wheels with
a servo and drives the rear motors through a motor controller. Because the controller sits in the middle, a parent
holding an Xbox controller can take the steering and the throttle away from the child at any moment with one button,
and stop everything with another.

The Jeep first drove this way on 2026-11-22, around the block on the Xbox controller, and ran 72 minutes armed in
public on 2026-11-23 ([Feature 010 log](../progress/010-bench-propulsion-roboclaw.md)).

## Parts and their jobs

| Part | Job |
| --- | --- |
| Vehicle controller (B1, ESP32-S3) | Reads every sensor, decides everything, sends the servo its position and the RoboClaw its duty. Every rule on this page runs inside B1 |
| Steering wheel potentiometer ("upper") | Tells B1 where the child's steering wheel points |
| Front wheel potentiometer ("lower") | Tells B1 where the front wheels actually point |
| Steering servo (DS51150) | Pushes the tie rod. It holds whatever position B1 last commanded, using its own internal position loop |
| Accelerator pedal | The child's throttle, forward only |
| RoboClaw 2x30A | Drives both rear motors with the duty B1 sends. It limits each motor's current and stops by itself if B1 goes quiet |
| Xbox Series controller | The parent's remote, linked to B1 by Bluetooth LE |
| Display (CrowPanel 7-inch) | Shows the kid's drive screen; behind a PIN, the parent's screens send requests (START, HOLD, ARM, SERVO OFF, settings). It decides nothing |
| On-board host (Raspberry Pi 4), or the bench PC | Runs the bench service: carries lines between B1 and the display, keeps the calibration and settings, writes the logs |

## How the steering works

B1 runs the steering loop. Positions are in percent of full lock: 0 is straight ahead, +100 is the right lock, −100
the left.

1. **Read.** B1 samples both potentiometers 1000 times a second. Every 10 ms (one control period) it takes the mean
   of each, and the loop uses the median of the last five periods, so one bad period cannot move the wheels.
2. **Convert.** The calibration turns each raw reading into percent, using three captured points per sensor: left,
   center and right.
3. **Request.** The request is where the wheels should point. It comes from the [control source](#control-source):
   the steering wheel, or the Xbox stick. It is limited to the max steering travel setting.
4. **Compare.** The error is the request minus the actual position of the front wheels.
5. **Move.** While the error is above 8 %, B1 moves the servo's pulse toward the request, faster for a larger error
   (16 µs per second for each percent of error), never faster than the steering speed setting. When the error is
   within 4 %, B1 stops changing the pulse: ON TARGET. The gap between 4 % and 8 % stops the loop hunting back and
   forth.
6. **Output.** The pulse goes to the servo 50 times a second. A longer pulse turns the wheels left on this Jeep. The
   pulse stays inside a window around the 1500 µs center, set by RIGHT END and LEFT END.

The servo is a position servo: it already holds the angle its pulse asks for. B1's loop sits around it and corrects
for what the servo cannot see: the play in the linkage and where the wheels really are.

The settings in use on 2026-11-23: steering speed 2000 µs/s, max steering travel 100 %, RIGHT END 410 µs (a window
end at 1090 µs), LEFT END 310 µs (1810 µs, last recorded 2026-11-22). The bench service keeps them and sends them to
B1 at every boot.

### Loop states

| State | Meaning | Servo |
| --- | --- | --- |
| OFF | After every reset. Nothing starts by itself | No pulses. The servo still holds its last position |
| TRACKING | Moving the wheels toward the request | Pulse changing |
| ON TARGET | Within 4 % of the request | Pulse steady |
| HOLD | Stopped by the operator or by a fault. Latched: only START, READY or the resume button leaves it | Pulse kept where it was, or eased off a push (below) |
| MANUAL | Jogging from the display | Pulse moved by the jog buttons |

### Starting the steering

There are two ways to start. Both need a calibration loaded, the front wheel sensor valid (and the steering wheel's in
source KID), the bench service heard from, and in source XBOX the controller connected with the stop button
released. Both clear the history the noise guard keeps.

- **START** on the display, from OFF, is strict: the request and the wheels must both be within 15 % of center. The
  pulse then starts where the servo already is (estimated from the front wheel sensor), so nothing jumps.
- **READY** on the controller (Menu held 2 s) lets the wheels start anywhere. The loop brings them to the request no
  faster than 300 µs/s until it is first on target, then at the normal steering speed (D23). In source XBOX the stick
  must be released; in source KID the steering wheel may be anywhere, and the wheels follow it slowly (D24). READY
  then arms the motors ([Propulsion](#how-propulsion-works)).

START from HOLD or MANUAL continues from the current pulse.

### Guards that do not trust the sensors

The loop's first guards trust the front wheel sensor. Two boards died with the servo pushing at a lock for too long,
on a supply that made that sensor jump (D25), so these guards rely on the pulse and on the noise alone:

| Guard | Trips when | B1 does |
| --- | --- | --- |
| STALL | The wheels stop following the pulse: an obstacle, a lock, or play | Eases the pulse back 70 µs past where the wheels last moved, so the servo stops pushing; the loop keeps running |
| END_HELD | The loop has tracked with the pulse at a window end for 2 s, whatever the sensors say | Eases off 70 µs and HOLDs |
| UPPER_NOISY, LOWER_NOISY | A potentiometer's spread within one control period exceeds 150 counts in more than 10 of the last 50 periods (healthy is about 40). The highest and lowest sample of each period are left out, so one spike is not noise | Eases off and HOLDs |
| SUPPLY_LOW | B1's 3.3 V rail reads below 3.15 V | Refuses to start or HOLDs. **Off until the GPIO7 divider is fitted** ([Wiring](08-wiring.md#planned-wiring)) |

None of them moves the wheels toward center.

## How propulsion works

B1 also runs the propulsion core. Duty is in percent of full, positive forward. Both rear motors always get the same
duty: there is no differential.

1. **Throttle.** In source XBOX it is the left stick, forward and back, while LB is held, with a 10 % deadband. The
   throttle input can be remapped to the right stick, the triggers (RT forward, LT back) or A / X (D16). In source KID
   it is the pedal, forward only, with a 5 % deadband; reverse is the Xbox's alone until the shifter is wired (D17).
2. **Cap.** The throttle is scaled to a cap: PARENT MAX POWER for the stick, KID MAX POWER for the pedal (5 to 50 %,
   both 20 % by default; the parent's was 50 % on 2026-11-23). In XBOX, RB held with LB raises the cap to BOOST POWER
   (default 100 %) and drops it back at once when released (D11).
3. **Ramp.** Increases are ramped at 40 % per second: 0 to 20 % in 0.5 s, 20 to 100 % in 2 s. A decrease, a release
   or a reversal is immediate on B1's side; the RoboClaw then slows the motors on its own, limited by its regen
   handling.
4. **Send.** B1 sends the duty to the RoboClaw over packet serial every 40 ms, and zero while not armed: the
   RoboClaw's 0.3 s serial timeout counts only motor commands, so the zeros keep it from firing while idle.
5. **Limit.** The RoboClaw holds each motor under its current limit, (budget − 2) / 2 A, where the budget is the lower
   of the FUSE RATING and the WIRE gauge's rating: 14 A per motor for the 30 A fuse on 12 AWG (D13, D15). Its regen
   limit is set equal to the current limit (D22).

### Arming

Nothing drives until propulsion is armed: ARM on the display's MOTORS tab, or READY on the controller. Arming is
refused, with the reason, unless:

- the RoboClaw is online and its safety settings are written and read back (below), with no error in its status;
- the battery is known and between 11.5 and 15.0 V;
- the steering loop is running (TRACKING or ON TARGET);
- in XBOX: the controller is connected and an enable button is mapped; in KID: the pedal is calibrated and its
  signal is in range;
- the throttle is released.

Armed, releasing LB (XBOX) or the pedal (KID) gives zero but stays armed. After ARM and after any change of control
source, the output stays zero until the new source's throttle has been released once. After every power-on, both the
steering and the motors come up OFF and disarmed.

### The RoboClaw's settings

Mode, address and baud (packet serial, 0x80, 115200) are saved in the RoboClaw once from a PC. Everything else B1
writes to the RoboClaw's working memory at every B1 boot and reads back: the serial timeout (0.3 s), the battery
limits (10.5 to 15.0 V) and each motor's current and regen limits. A RoboClaw restart loses them, so B1 writes them
again after any link dropout longer than 0.7 s and whenever its once-a-second check finds them changed; driving stops
until they read back correctly.

## Control source

The control source says who drives: who steers and whose throttle counts. Never both.

| Control source | Steering request | Throttle |
| --- | --- | --- |
| KID: WHEEL + PEDAL | The steering wheel | The pedal, forward only, capped by KID MAX POWER |
| PARENT: XBOX | The right stick, only while LB is held | The left stick, forward and back, only while LB is held, capped by PARENT MAX POWER or BOOST POWER |

It changes on the fly, from the controller's **View** button or the display's SETTINGS page, at any time except
while jogging. After a reset it is the kid.

**Parent takes over (View, kid to Xbox).** The front wheels stop where they are in the same control period, and the
motors drop to zero until the stick has been released once. The steering wheel and the pedal then move nothing. The
parent holds LB and steers with the right stick and drives with the left; with LB released the wheels stay put and
the motors give zero. The controller gives one long rumble. Refused when the controller is not connected while the
servo is driven.

**Parent hands back (View, Xbox to kid).** The motors drop to zero until the pedal has been released once. The wheels
stay where they are until the steering wheel is turned to within 3 % of where they point. Then the steering wheel
takes over, with no jump. This is the pickup. Nothing ever swings the wheels toward the steering wheel by itself. The
display says which way to turn it. The controller gives two short rumbles at the press and three short at the pickup.
Refused while the steering wheel's sensor is invalid.

### Controller buttons

| Control | Does |
| --- | --- |
| Menu held 2 s | READY: starts the steering, then arms. One long rumble: armed; three short: refused, with the reason in the event log |
| View (two squares, left of the Xbox button) | Toggles the control source. Not remappable |
| LB held | The enable: lets the sticks steer and drive. Released: the wheels stay where they are and the motors give zero |
| Right stick, left and right | Steers. Within 5 % of center asks for straight ahead |
| Left stick, forward and back | Throttle, forward and reverse |
| RB, with LB held | Boost to BOOST POWER (XBOX only; off when RB is the enable button) |
| B | Stop: HOLDs the steering and disarms the motors, whatever the control source. Two long rumbles |
| A, with LB held and B released | Resume the steering from HOLD, from where the servo is. The motors need ARM or READY again |

The steering stick, the throttle input and the enable, stop and resume buttons are settings on the display's
CONTROLLER page; the table shows the defaults.

## Stops and faults

A fault never centers the steering. Every steering stop keeps the pulse where it was, or eases it off a push, so the
wheels stay where they are. Every steering HOLD also disarms the motors: propulsion needs the loop running, so the
disarm reason then reads STEERING_NOT_RUNNING. A disarm sets the duty to zero at once, the RoboClaw slows the motors,
and the controller gives two long rumbles.

| Event | Steering | Motors | To continue |
| --- | --- | --- | --- |
| B pressed (a fresh controller report, either source) | HOLD, reason B_STOP | Disarmed | Release B, then READY; or A with LB and ARM |
| HOLD on the display | HOLD, reason OPERATOR | Disarmed | START, then ARM |
| DISARM on the display | Unchanged | Disarmed, reason OPERATOR | ARM |
| Controller link lost for 0.5 s while the Xbox is the control source | HOLD, reason CONTROLLER | Disarmed, reason CONTROLLER_LOST | Reconnect, then READY. It never resumes by itself |
| Controller link lost while the kid is the control source | Nothing: the kid keeps steering | Nothing: the kid keeps driving | **While the link is down the parent's B cannot reach B1.** Only the display, the switches or the RoboClaw's timeout stop the Jeep then |
| A potentiometer reading beyond its calibrated range by more than 20 %, three periods in a row (a broken wire) | HOLD, reason UPPER_INVALID or LOWER_INVALID | Disarmed | Fix the wire or the calibration, then START or READY |
| A potentiometer reading that jumps more than 60 percent points in one period | HOLD, reason UPPER_STEP or LOWER_STEP | Disarmed | START or READY |
| A noisy potentiometer, a window end held 2 s, a low 3.3 V rail | Eased off, HOLD (UPPER_NOISY, LOWER_NOISY, END_HELD, SUPPLY_LOW) | Disarmed | START or READY |
| The steering wheel's sensor fails while the Xbox is the control source | Nothing: it is shown only | Nothing | |
| Bench service not heard from for 1 s | HOLD, reason LINK | Disarmed | Restart the service, then START or READY |
| The wheels stop following the servo | STALL: the pulse is eased back; the loop keeps running | Unchanged | Steer or jog the other way |
| SERVO OFF | OFF: pulses stop | Disarmed | START or READY |
| RoboClaw offline, settings not confirmed, or an error in its status | Unchanged | Disarmed, reason ROBOCLAW_NOT_READY or ROBOCLAW_ERROR | Wait for SETTINGS OK, then ARM |
| Battery below 10.5 V for 1 s (a shorter sag under load is allowed), or above 15.0 V | Unchanged | Disarmed, reason BATTERY_LOW or BATTERY_HIGH | Charge, then ARM above 11.5 V |
| The pedal's signal out of range (an open or shorted wire) while the kid drives | Unchanged | Disarmed, reason PEDAL_SIGNAL | Fix the wire, then ARM |
| B1 resets, hangs or loses power | OFF. The pull-down on the signal wire keeps it low | The RoboClaw stops by its own 0.3 s serial timeout (E4 measured a stop within 1 s of silence) | START or READY |
| The RoboClaw's 12 V is lost | Unchanged, unless the servo shares the fuse ([Wiring](08-wiring.md#not-known-yet)) | Stopped; B1 sees it offline and disarms | Restore the feed; B1 rewrites the settings; ARM |

Facts about the hardware that shape every stop:

- **The servo holds its position without pulses.** SERVO OFF and a reset do not release it. The servo fuse and the
  servo switch take away its power: they are the real steering stop.
- **The cut-off switch is the real propulsion stop.** It takes the RoboClaw's power. Open it positive first.
- **The RoboClaw stops on silence, not on a command from a dead B1.** Its serial timeout fires 0.3 s after the last
  motor command and latches until the next command.
- **Never test the RoboClaw's outputs open.** With no motor connected its current reading has an offset that it takes
  for regeneration, and it then refuses every decrease in duty.

## Calibration and settings

B1 keeps nothing across a reset. The bench service keeps the calibration and the settings and sends them to B1 again
after every B1 restart, and whenever B1 reports a different value.

| Kept by the bench service | What it is |
| --- | --- |
| Steering calibration | Left, center and right for each potentiometer, captured on the display's STEERING CALIBRATION tab with the loop OFF, on a clean 5 V supply |
| Pedal calibration | The released and fully pressed readings, set on the PEDAL tab |
| Steering speed | The pulse speed limit, µs per second |
| Max steering travel | The request limit, percent of full lock |
| Steering ends | RIGHT END and LEFT END: the pulse window, µs from center |
| Controller mapping | The steering stick, the throttle input, and the enable, stop and resume buttons |
| PARENT MAX POWER, KID MAX POWER, BOOST POWER | The caps on the stick, the pedal and the boost |
| FUSE RATING, WIRE | The RoboClaw feed's fuse and wire gauge, from which B1 derives each motor's current limit |
| SHIFTER | Whether the stock shifter picks the pedal's direction; off until it is wired |

The display keeps one thing itself: the parent PIN, as a hash (D19).

Values measured on this Jeep (direction, center, counts per µs, linkage play, `straightRaw`) are in the firmware's
`linkageConfig()` and must be measured again whenever the horn is refitted or the linkage moves
([TP-010](../test-procedures/TP-010-bench-steering-loop.md) R5.5). `straightRaw`, the front wheel reading with the
pulse at 1500 µs, was re-measured from 2305 to 2150 on 2026-11-22 after a START began 200 µs off (D27). The steering
direction matters most: the wrong sign makes the loop drive the wheels to a lock.

## The display

The display starts on the kid's drive screen: battery voltage and charge estimate, a power dial, the Jeep from above
with its front wheels following the front wheel sensor, the throttle bar, STEERING ON / OFF and MOTORS ON / OFF, and
READY / DRIVING / STOPPED. Nothing on it can be touched except the gear in its corner, which asks for the parent PIN.
Behind the PIN are the parent's tabs: STEERING CALIBRATION, STEERING LOOP, MODULES, SERVO MAINTENANCE, SETTINGS, PEDAL
and MOTORS. They lock again after 5 minutes without a touch. `bash tools/bench/bench.sh pin-reset` clears the PIN
over the display's USB cable, so a reset needs physical access.

## Data flow

```mermaid
flowchart LR
  XB["Xbox controller"] -->|"Bluetooth LE: sticks, buttons"| B1["B1"]
  B1 -->|"rumble"| XB
  B1 -->|"duty every 40 ms, settings"| RC["RoboClaw"]
  RC -->|"battery, currents, temperature, status"| B1
  B1 -->|"status every 50 ms, M line every 100 ms"| SVC["Bench service<br/>on the host"]
  SVC -->|"calibration, settings, requests, heartbeat"| B1
  SVC -->|"status lines"| DISP["Display"]
  DISP -->|"requests: START, HOLD, ARM, DISARM, SERVO OFF, jog, settings"| SVC
```

Every line between B1, the bench service and the display carries a checksum. Each request carries B1's boot id and a
rising request id, so a request meant for an earlier boot is refused and a repeated one is ignored, never run twice.
B1 answers each request once: OK, REFUSED with a reason, or IGNORED. The bench service logs everything, including the
RoboClaw's telemetry to `-motors.csv`. Its web dashboard is read-only.

The controller's commands never pass through the display or the bench service. They go straight to B1, and B1 watches
that link itself. Every packet to and from the RoboClaw carries a CRC; B1 reads one value per 20 ms slot, so the
battery, currents, temperature and status each refresh about ten times a second.

## Measured on the ground

| What | Found | Source |
| --- | --- | --- |
| Speed | At BOOST 100 % the Jeep is hard to keep up with on foot | First drive, 2026-11-22 |
| Left turns | The wheels reach only −34 to −47 % at the left window end on the ground, so a held full left stalls and, after 2 s, END_HELD stops the drive | First drive, 2026-11-22 |
| Left lock | The front wheel sensor read −120 to −154 % at the left lock: four LOWER_INVALID holds. Traced to a center recapture that narrowed the left band; D28 is the proposed fix | Public outing, 2026-11-23 |
| Steering play | Mostly at the right knuckle; holding a straight line is hard. Ballast in the seat improved traction and steering | First drive, 2026-11-22 |
| Stops | 16 disarms in 72 minutes armed, all after a steering HOLD: B pressed 8, LOWER_INVALID 4, END_HELD 3; 46 stalls eased off | Public outing, 2026-11-23 |
| Logic power | Pi 4, B1 and display drew about 10 W together: about 10 h per charge of the 26,250 mAh bank | Public outing, 2026-11-23 |

## Not built yet

| Item | Today | Planned |
| --- | --- | --- |
| Sensor band from the full span (D28) | In the source and host-tested, not flashed: B1 still marks a sensor invalid 20 % of each half range past its captured end | 20 % of the full calibrated span in counts, the same on both sides and unchanged by a center recapture, after the owner's review ([Feature 010](../features/010-bench-propulsion-roboclaw.md) D28) |
| Running without a host | B1 holds within 1 s of losing the bench service on the Pi 4 or the laptop | B1 stores its own calibration and settings; a telemetry bridge (the spare ESP32-S3) links B1 by wire and the display by ESP-NOW ([Feature 002](../features/002-system-specification.md) Q6) |
| Logic power from the battery | A power bank feeds the on-board host | A 5 V logic buck from the battery ([Wiring](08-wiring.md#planned-wiring)) |
| Supply correction | Built in the firmware, off: the dividers are not fitted | Fit the GPIO7 and GPIO5 dividers; pot and pedal readings then hold on any supply, and SUPPLY_LOW works (D26, D27) |
| Shifter | Built in the firmware, off: the pedal drives forward only | Wire the stock shifter to GPIO11 / GPIO12; the pedal then drives the way it points (D17) |
| A stop while the kid drives and the controller's link is down | None from the controller | Not decided |
| RoboClaw E-stop input, main fuse and main switch, regen diode | Not wired | [Wiring](08-wiring.md#planned-wiring) |
| Speed sensor | None: the drive screen shows power, not speed | Not decided |
| Vehicle states, service interlock, speed limits, event log | Not built | [Architecture](01-architecture.md) |
