// Host tests of the propulsion core (Feature 010 Steps 3-4). Built and run by test/test_drive_core.py:
//   g++ -std=c++17 -I lib/drive lib/drive/drive.cpp test/host/test_drive.cpp
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "drive.h"

using namespace drive;

static int failures = 0, checks = 0;
#define CHECK(cond)                                            \
  do {                                                         \
    ++checks;                                                  \
    if (!(cond)) {                                             \
      ++failures;                                              \
      printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);   \
    }                                                          \
  } while (0)

static bool near(float a, float b, float tol = 0.6f) { return fabsf(a - b) <= tol; }

// Everything fine, XBOX source, stick released, enable not held.
static Inputs okXbox() {
  Inputs in;
  in.source = Source::Xbox;
  in.controllerLinked = true;
  in.loopRunning = true;
  in.rcReady = true;
  in.battKnown = true;
  in.battDv = 127;
  return in;
}
static Inputs okKid(int raw = 700, Gear gear = Gear::Forward) {
  Inputs in = okXbox();
  in.source = Source::Kid;
  in.controllerLinked = false;
  in.pedalRaw = raw;
  in.gear = gear;
  return in;
}
static void calPedal(Drive &d) {
  d.settings().pedalLo = 700;
  d.settings().pedalHi = 2700;
  d.settings().shifter = true;  // the kid tests assume the shifter (D17); testShifter covers both
}
// Steps every 10 ms for ms, returns the last duty.
static int16_t run(Drive &d, uint32_t &t, const Inputs &in, uint32_t ms) {
  int16_t duty = 0;
  for (uint32_t e = 0; e < ms; e += 10) duty = d.step(t += 10, in);
  return duty;
}

static void testNothingWithoutArm() {
  Drive d;
  uint32_t t = 0;
  Inputs in = okXbox();
  in.enableHeld = true;
  in.stickPct = 100;
  CHECK(run(d, t, in, 1000) == 0);
  CHECK(!d.armed() && d.reason() == Reason::NotArmed);
}

static void testArmBlockers() {
  Drive d;
  Inputs in = okXbox();
  in.rcReady = false;
  CHECK(!d.arm(0, in).ok);
  in = okXbox(); in.battDv = 112;
  CHECK(!d.arm(0, in).ok && strstr(d.arm(0, in).msg, "11.5"));
  in = okXbox(); in.loopRunning = false;
  CHECK(strstr(d.arm(0, in).msg, "steering loop"));
  in = okXbox(); in.controllerLinked = false;
  CHECK(!d.arm(0, in).ok);
  in = okXbox(); in.enableMapped = false;
  CHECK(!d.arm(0, in).ok);
  in = okXbox(); in.enableHeld = true; in.stickPct = 50;
  CHECK(strstr(d.arm(0, in).msg, "release the stick"));
  in = okXbox(); in.rcStatus = 0x00001000u;  // a motor current error
  CHECK(!d.arm(0, in).ok);
  in = okXbox(); in.rcStatus = 0xC3000000u;  // warnings only (over-regen, idle): fine
  CHECK(d.arm(0, in).ok);
  Drive k;
  CHECK(strstr(k.arm(0, okKid()).msg, "not calibrated"));
  calPedal(k);
  CHECK(strstr(k.arm(0, okKid(1500)).msg, "release the pedal"));
  CHECK(strstr(k.arm(0, okKid(20)).msg, "out of range"));  // wire open
  CHECK(k.arm(0, okKid(700)).ok);
}

static void testXboxStickRampsCapsAndStops() {
  Drive d;
  uint32_t t = 0;
  Inputs in = okXbox();
  CHECK(d.arm(t, in).ok);
  in.stickPct = 100;  // enable not held: nothing
  CHECK(run(d, t, in, 300) == 0);
  CHECK(d.armed());
  in.enableHeld = true;
  int16_t duty = run(d, t, in, 250);
  CHECK(near(d.outPct(), 10.0f, 0.5f));  // 40 %/s for 0.25 s
  duty = run(d, t, in, 500);
  CHECK(near(d.outPct(), 20.0f));  // capped at MAX POWER 20 %
  CHECK(duty == 6553);
  in.stickPct = 55;  // half of the travel past the deadband: 50 % of the cap
  run(d, t, in, 20);
  CHECK(near(d.outPct(), 10.0f));  // a decrease is immediate
  in.enableHeld = false;  // releasing LB: zero at once, still armed
  CHECK(run(d, t, in, 10) == 0 && d.armed());
  in.enableHeld = true;
  in.stickPct = -100;  // reverse
  run(d, t, in, 1000);
  CHECK(near(d.outPct(), -20.0f));
  in.stickPct = 100;  // straight to forward: through zero at once, then ramped
  run(d, t, in, 10);
  CHECK(near(d.outPct(), 0.4f, 0.5f));
  in.stopPressed = true;
  CHECK(run(d, t, in, 10) == 0 && !d.armed() && d.reason() == Reason::StopButton);
}

static void testDeadband() {
  Drive d;
  uint32_t t = 0;
  Inputs in = okXbox();
  CHECK(d.arm(t, in).ok);
  in.enableHeld = true;
  in.stickPct = 9.5f;  // stick resting noise inside the 10 % deadband
  CHECK(run(d, t, in, 1000) == 0);
  in.stickPct = -9.5f;
  CHECK(run(d, t, in, 1000) == 0);
}

static void testBoost() {
  Drive d;
  uint32_t t = 0;
  Inputs in = okXbox();
  CHECK(d.arm(t, in).ok);
  in.enableHeld = true;
  in.stickPct = 100;
  run(d, t, in, 1000);
  CHECK(near(d.outPct(), 20.0f));
  in.boostHeld = true;
  run(d, t, in, 1000);
  CHECK(d.boosting() && near(d.outPct(), 60.0f));  // 40 %/s up from 20
  run(d, t, in, 2000);
  CHECK(near(d.outPct(), 100.0f));
  in.boostHeld = false;  // release RB: back to MAX POWER at once
  run(d, t, in, 10);
  CHECK(near(d.outPct(), 20.0f) && !d.boosting());
  in.boostHeld = true;
  in.boostAllowed = false;  // RB is the enable button: no boost
  run(d, t, in, 1000);
  CHECK(near(d.outPct(), 20.0f));
  d.settings().boostPct = 50;
  in.boostAllowed = true;
  run(d, t, in, 3000);
  CHECK(near(d.outPct(), 50.0f));
}

static void testFaultsDisarm() {
  struct Case { void (*apply)(Inputs &); Reason want; };
  Case cases[] = {
    {[](Inputs &i) { i.controllerLinked = false; }, Reason::ControllerLost},
    {[](Inputs &i) { i.loopRunning = false; }, Reason::LoopNotRunning},
    {[](Inputs &i) { i.rcReady = false; }, Reason::RoboClaw},
    {[](Inputs &i) { i.rcStatus = 0x00000040u; }, Reason::RoboClawError},
    {[](Inputs &i) { i.battDv = 151; }, Reason::BatteryHigh},
  };
  for (const Case &c : cases) {
    Drive d;
    uint32_t t = 0;
    Inputs in = okXbox();
    CHECK(d.arm(t, in).ok);
    in.enableHeld = true;
    in.stickPct = 100;
    run(d, t, in, 600);
    CHECK(d.outPct() > 10);
    c.apply(in);
    CHECK(d.step(t += 10, in) == 0);
    CHECK(!d.armed() && d.reason() == c.want);
    c.apply(in);
    Inputs back = okXbox();
    back.enableHeld = true;
    back.stickPct = 100;
    CHECK(run(d, t, back, 500) == 0);  // latched: fixing the fault does not re-arm
  }
}

static void testBatterySagIsNotAStop() {
  Drive d;
  uint32_t t = 0;
  Inputs in = okXbox();
  CHECK(d.arm(t, in).ok);
  in.enableHeld = true;
  in.stickPct = 100;
  in.battDv = 100;  // 10.0 V for 0.5 s under load
  run(d, t, in, 500);
  CHECK(d.armed());
  in.battDv = 120;
  run(d, t, in, 100);
  in.battDv = 100;
  run(d, t, in, 1100);  // for over a second: stop
  CHECK(!d.armed() && d.reason() == Reason::BatteryLow);
}

static void testKidPedal() {
  Drive d;
  calPedal(d);
  uint32_t t = 0;
  Inputs in = okKid(700);
  CHECK(d.arm(t, in).ok);
  in.pedalRaw = 2700;  // full press
  run(d, t, in, 1000);
  CHECK(near(d.outPct(), 20.0f));
  in.pedalRaw = 1700;  // half press: 50 % of the pedal, minus the 5 % deadband, of 20 %
  run(d, t, in, 20);
  CHECK(near(d.outPct(), 20.0f * (50.0f - 5.0f) / 95.0f));
  in.pedalRaw = 750;  // released (inside the deadband)
  CHECK(run(d, t, in, 10) == 0 && d.armed());
  in.boostHeld = true; in.enableHeld = true; in.pedalRaw = 2700;  // boost is XBOX only
  run(d, t, in, 2000);
  CHECK(near(d.outPct(), 20.0f) && !d.boosting());
  in.pedalRaw = 4090;  // wire shorted to 3.3 V
  CHECK(d.step(t += 10, in) == 0 && d.reason() == Reason::PedalInvalid);
}

static void testKidHasItsOwnCap() {  // D14: a toddler gets less than the parent
  Drive d;
  calPedal(d);
  d.settings().kidMaxPct = 10;
  d.settings().maxPct = 30;
  uint32_t t = 0;
  Inputs in = okKid(700);
  CHECK(d.arm(t, in).ok);
  in.pedalRaw = 2700;
  run(d, t, in, 2000);
  CHECK(near(d.outPct(), 10.0f) && near(d.capPct(), 10.0f));
  Inputs x = okXbox();  // the parent takes over with View: the stick gets the parent's cap
  x.enableHeld = true;
  x.stickPct = 0;
  run(d, t, x, 20);  // released once after the source change
  x.stickPct = 100;
  run(d, t, x, 2000);
  CHECK(near(d.outPct(), 30.0f));
}

static void testShifter() {  // D17: the stock shifter picks the pedal's direction
  Drive d;
  calPedal(d);
  uint32_t t = 0;
  Inputs in = okKid(700, Gear::Neutral);
  CHECK(d.arm(t, in).ok);  // arming in neutral is fine
  in.pedalRaw = 2700;
  CHECK(run(d, t, in, 1000) == 0 && d.armed());  // neutral: nothing
  in.gear = Gear::Forward;  // shifted with the pedal down: nothing until it is released
  CHECK(run(d, t, in, 500) == 0 && d.waitingForRelease());
  in.pedalRaw = 700;
  run(d, t, in, 20);
  in.pedalRaw = 2700;
  run(d, t, in, 1000);
  CHECK(near(d.outPct(), 20.0f));
  in.gear = Gear::Reverse;  // shifted while driving: zero at once
  CHECK(run(d, t, in, 10) == 0);
  in.pedalRaw = 700;
  run(d, t, in, 20);
  in.pedalRaw = 2700;
  run(d, t, in, 1000);
  CHECK(near(d.outPct(), -20.0f));  // the pedal reverses in R, at the kid's cap
  in.gear = Gear::Fault;
  CHECK(d.step(t += 10, in) == 0 && !d.armed() && d.reason() == Reason::GearFault);
  CHECK(strstr(d.arm(t, okKid(700, Gear::Fault)).msg, "shifter"));
  Drive n;  // no shifter on this vehicle: pedal forward only, whatever the inputs read
  calPedal(n);
  n.settings().shifter = false;
  Inputs f = okKid(700, Gear::Reverse);
  CHECK(n.arm(t, f).ok);
  f.pedalRaw = 2700;
  run(n, t, f, 1000);
  CHECK(near(n.outPct(), 20.0f));
}

static void testParentStopsKid() {
  Drive d;
  calPedal(d);
  uint32_t t = 0;
  Inputs in = okKid(700);
  CHECK(d.arm(t, in).ok);
  in.pedalRaw = 2700;
  run(d, t, in, 600);
  in.stopPressed = true;  // the parent presses B on the controller
  CHECK(d.step(t += 10, in) == 0 && d.reason() == Reason::StopButton);
}

static void testSourceChangeWaitsForRelease() {
  Drive d;
  calPedal(d);
  uint32_t t = 0;
  Inputs in = okXbox();
  CHECK(d.arm(t, in).ok);
  in.enableHeld = true;
  in.stickPct = 100;
  run(d, t, in, 600);
  CHECK(d.outPct() > 10);
  Inputs kid = okKid(2700);  // switched to KID with the pedal already pressed
  CHECK(run(d, t, kid, 500) == 0 && d.armed() && d.waitingForRelease());
  kid.pedalRaw = 700;
  run(d, t, kid, 20);
  kid.pedalRaw = 2700;
  run(d, t, kid, 1000);
  CHECK(near(d.outPct(), 20.0f) && !d.waitingForRelease());
}

static void testCallerStallIsNotAJump() {
  Drive d;
  uint32_t t = 0;
  Inputs in = okXbox();
  CHECK(d.arm(t, in).ok);
  in.enableHeld = true;
  in.stickPct = 100;
  d.step(t += 10, in);
  d.step(t += 5000, in);  // the caller stalled 5 s
  CHECK(d.outPct() <= 4.5f);  // at most 0.1 s of ramp
}

static void testFuseToMotorLimit() {
  CHECK(motorLimitForFuse(30) == 14);  // the owner's fuse (D12): 28 A for both
  CHECK(motorLimitForFuse(25) == 11);
  CHECK(motorLimitForFuse(40) == 19);
  CHECK(motorLimitForFuse(10) == 4);
  CHECK(motorLimitForFuse(60) == 29);
  CHECK(motorLimitForFuse(100) == 30);  // never past the RoboClaw's rating
  for (int f = kFuseMinA; f <= kFuseMaxA; f += 5) CHECK(2 * motorLimitForFuse(f) < f);
}

int main() {
  testFuseToMotorLimit();
  testNothingWithoutArm();
  testArmBlockers();
  testXboxStickRampsCapsAndStops();
  testDeadband();
  testBoost();
  testFaultsDisarm();
  testBatterySagIsNotAStop();
  testKidPedal();
  testKidHasItsOwnCap();
  testShifter();
  testParentStopsKid();
  testSourceChangeWaitsForRelease();
  testCallerStallIsNotAJump();
  printf("drive: %d checks, %d failures\n", checks, failures);
  return failures ? 1 : 0;
}
