// Host tests of the Feature 007 steering loop core. Built and run by test/test_steer_loop_core.py:
//   g++ -std=c++17 -I lib/steerloop lib/steerloop/steerloop.cpp test/host/test_steerloop.cpp
#include <initializer_list>
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "steerloop.h"

using namespace steer;

static int failures = 0, checks = 0;
#define CHECK(cond)                                                          \
  do {                                                                       \
    ++checks;                                                                \
    if (!(cond)) {                                                           \
      ++failures;                                                            \
      printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                 \
    }                                                                        \
  } while (0)

// The owner's saved upper profile #1 (kit B10K, reversed: left reads high) and a lower profile.
static Cal upperCal() { Cal c; c.left = 3904; c.center = 2353; c.right = 27; return c; }
static Cal lowerCal() { Cal c; c.left = 300; c.center = 2000; c.right = 3800; return c; }

// Raw reading for a position in percent (inverse of position()).
static float rawAt(const Cal &c, float pct) {
  return pct < 0 ? c.center + (-pct / 100.0f) * (c.left - c.center) : c.center + (pct / 100.0f) * (c.right - c.center);
}

struct Bench {
  Loop loop;
  uint32_t t = 1000;
  float up = 0, lo = 0;  // percent
  explicit Bench(const Config &cfg = Config()) : loop(cfg) {
    loop.loadCal(upperCal(), lowerCal(), 7);
    tick(5);
  }
  void tick(int periods = 1) {
    for (int i = 0; i < periods; ++i) {
      t += 10;
      loop.linkSeen(t);
      loop.step(t, rawAt(upperCal(), up), rawAt(lowerCal(), lo));
    }
  }
  // Move a pot gradually (as a hand does) to a target over n periods.
  void turn(float &pot, float target, int periods) {
    float start = pot;
    for (int i = 1; i <= periods; ++i) {
      pot = start + (target - start) * i / periods;
      tick();
    }
  }
};

// Feature 010 D23: READY may start with the wheels off center; the loop brings them back slowly.
static void test_recenter_start() {
  Config c;
  c.maxRateUsPerS = 2000;  // the owner's fast steering speed
  c.progressCheck = false;
  c.stallCheck = false;
  Bench b(c);
  b.lo = 40;  // the wheels were left turned
  b.tick(3);
  CHECK(b.loop.start(b.t).code == Result::Refused);  // the screen's START: refused, as before
  b.up = 30;  // the kid left the steering wheel turned too (D24): READY still starts, and the wheels follow it
  b.tick();
  CHECK(b.loop.start(b.t).code == Result::Refused);  // the screen's START: refused
  CHECK(b.loop.start(b.t, true).code == Result::Ok);
  b.loop.off();
  b.up = 0;
  b.tick();
  CHECK(b.loop.start(b.t, true).code == Result::Ok);
  float p0 = b.loop.pulseUs();
  b.tick(10);  // 100 ms
  float moved = fabsf(b.loop.pulseUs() - p0);
  CHECK(moved > 1.0f && moved <= 300.0f * 0.1f + 1.0f);  // at most 300 us/s while settling
  b.lo = 0;  // the wheels reached center: on target
  b.tick(5);
  CHECK(b.loop.state() == State::OnTarget);
  b.lo = 40;  // a normal steering demand afterwards: full speed again
  b.tick(2);
  p0 = b.loop.pulseUs();
  b.tick(10);
  CHECK(fabsf(b.loop.pulseUs() - p0) > 300.0f * 0.1f + 1.0f);
}

// Feature 010 D25: guards that do not trust the sensors.
static void test_end_held_eases_off() {
  Config c;
  c.stallCheck = true;
  c.stallPushUs = 100000;  // the normal stall guard out of the way (as noise made it on the Pi)
  c.stallMs = 100000;
  c.slackUs = 0;
  c.progressCheck = false;
  c.maxRateUsPerS = 2000;
  Bench b(c);
  CHECK(b.loop.start(b.t).code == Result::Ok);
  b.turn(b.up, 100, 50);  // the request full one way (turned over 0.5 s); the wheels never move (pushing at a lock)
  b.tick(60);  // the pulse reaches the window end
  CHECK(b.loop.state() == State::Tracking);
  float end = b.loop.pulseUs();
  CHECK(end == (float)c.minUs || end == (float)c.maxUs);
  b.tick(220);  // 2.2 s more at the end
  CHECK(b.loop.state() == State::Hold && b.loop.reason() == Reason::EndHeld);
  CHECK(fabsf(b.loop.pulseUs() - end) == c.reliefUs);  // eased off by reliefUs, not moved to center
}

static void test_noisy_pot_holds() {
  Config c;
  c.progressCheck = false;
  Bench b(c);
  CHECK(b.loop.start(b.t).code == Result::Ok);
  b.turn(b.up, 40, 30);
  for (int i = 0; i < 30; ++i) {  // healthy spread (about 40 counts): keeps steering
    b.loop.sensorSpread(40, 40);
    b.tick();
  }
  CHECK(b.loop.state() == State::Tracking || b.loop.state() == State::OnTarget);
  for (int i = 0; i < 15 && b.loop.state() != State::Hold; ++i) {  // the front-wheel pot jumps 250 counts
    b.loop.sensorSpread(40, 250);
    b.tick();
  }
  CHECK(b.loop.state() == State::Hold && b.loop.reason() == Reason::LowerNoisy);
  CHECK(strcmp(reasonName(Reason::LowerNoisy), "LOWER_NOISY") == 0);
  // D27: once the pot is quiet again a new START runs; the old noise history does not refuse it at once.
  CHECK(b.loop.start(b.t).code == Result::Ok);
  for (int i = 0; i < 5; ++i) {
    b.loop.sensorSpread(40, 40);
    b.tick();
  }
  CHECK(b.loop.state() != State::Hold);
}

// Feature 010 D26: the supply.
static void test_supply_low() {
  CHECK(supplyScale(100, kRailNominalMv) == 1.0f);        // no divider fitted: no correction
  CHECK(supplyScale(1000, kFiveNominalMv) == 1.0f);       // a floating pin at 1 V is not a 2 V supply: no correction
  CHECK(fabsf(supplyScale(2350, kFiveNominalMv) - 5000.0f / 4700.0f) < 1e-4f);  // the Pi's 4.7 V: pedal scaled up 6 %
  CHECK(fabsf(supplyScale(1450, kRailNominalMv) - 3300.0f / 2900.0f) < 1e-4f);  // a 2.9 V rail: readings scaled up
  Config c;
  c.progressCheck = false;
  Bench b(c);
  b.loop.supplyLow(true);
  CHECK(b.loop.start(b.t).code == Result::Refused);
  b.loop.supplyLow(false);
  CHECK(b.loop.start(b.t).code == Result::Ok);
  b.turn(b.up, 30, 20);
  b.loop.supplyLow(true);
  b.tick();
  CHECK(b.loop.state() == State::Hold && b.loop.reason() == Reason::SupplyLow);
}

static void test_calibration_rules() {
  CHECK(calProblem(upperCal()) == nullptr);
  CHECK(calProblem(lowerCal()) == nullptr);
  Cal bad = lowerCal();
  bad.center = 100;
  CHECK(calProblem(bad) != nullptr);  // out of order
  Cal narrow; narrow.left = 1950; narrow.center = 2000; narrow.right = 2050;
  CHECK(calProblem(narrow) != nullptr);  // span too small
  CHECK(fabsf(position(upperCal(), 2353)) < 0.01f);
  CHECK(fabsf(position(upperCal(), 3904) + 100) < 0.01f);
  CHECK(fabsf(position(upperCal(), 27) - 100) < 0.01f);
  Loop loop;
  CHECK(loop.loadCal(upperCal(), bad, 3).code == Result::Refused);
  CHECK(!loop.hasCal());
}

// Owner's step 1: both centered, upper slightly right: actual still center, servo moves toward right.
static void test_step1_request_right_moves_servo_right() {
  Bench b;
  CHECK(b.loop.start(b.t).code == Result::Ok);
  CHECK(b.loop.pulsing());
  CHECK(b.loop.pulseUs() == 1500);
  CHECK(b.loop.state() == State::OnTarget);
  b.turn(b.up, 10, 20);
  b.tick(50);
  CHECK(b.loop.state() == State::Tracking);
  CHECK(fabsf(b.loop.actual()) < 0.5f);  // actual still reads center
  CHECK(b.loop.moving() == +1);
  CHECK(b.loop.pulseUs() > 1500 + 20);   // dir +1: a longer pulse steers right
}

// Owner's step 2: hold the upper still, bring the lower up by hand: the servo stops and stays steady.
static void test_step2_lower_pot_closes_the_loop() {
  Bench b;
  b.loop.start(b.t);
  b.turn(b.up, 10, 20);
  b.tick(100);
  CHECK(b.loop.state() == State::Tracking);
  b.turn(b.lo, 8.5f, 100);  // within the 2 % tolerance
  CHECK(b.loop.state() == State::OnTarget);
  CHECK(b.loop.moving() == 0);
  float held = b.loop.pulseUs();
  // Steady for 10 s, with hand jitter of +-1 % on both pots (inside the 4 % restart band).
  for (int i = 0; i < 1000; ++i) {
    b.up = 10 + ((i % 7) - 3) * 0.3f;
    b.lo = 8.5f + ((i % 5) - 2) * 0.5f;
    b.tick();
    CHECK(b.loop.pulseUs() == held);
  }
  CHECK(b.loop.state() == State::OnTarget);
}

// Without the lower pot moving, nothing stops the servo short of its window: the lower pot closes the loop.
static void test_without_lower_movement_servo_runs_to_window_limit() {
  Bench b;
  b.loop.start(b.t);
  b.turn(b.up, 10, 20);
  b.tick(2000);  // 20 s
  CHECK(b.loop.state() == State::Tracking);
  CHECK(b.loop.atLimit());
  CHECK(b.loop.pulseUs() == 1900);
  CHECK(b.loop.moving() == 0);
}

// Owner's step 3: left, then center: settles at each with no hunting.
static void test_step3_left_then_center() {
  Bench b;
  b.loop.start(b.t);
  b.turn(b.up, -12, 20);
  b.tick(30);
  CHECK(b.loop.moving() == -1);
  float p1 = b.loop.pulseUs();
  CHECK(p1 < 1500);
  b.turn(b.lo, -11, 80);
  CHECK(b.loop.state() == State::OnTarget);
  float held = b.loop.pulseUs();
  b.tick(300);
  CHECK(b.loop.pulseUs() == held);
  // Request center: error +11, the servo moves back toward right.
  b.turn(b.up, 0, 20);
  b.tick(30);
  CHECK(b.loop.state() == State::Tracking);
  CHECK(b.loop.moving() == +1);
  CHECK(b.loop.pulseUs() > held);
  b.turn(b.lo, 0.5f, 80);
  CHECK(b.loop.state() == State::OnTarget);
  held = b.loop.pulseUs();
  b.tick(300);
  CHECK(b.loop.pulseUs() == held);
}

static void test_direction_setting_reverses_pulse() {
  Config cfg;
  cfg.dir = -1;
  Bench b(cfg);
  b.loop.start(b.t);
  b.turn(b.up, 10, 20);
  b.tick(50);
  CHECK(b.loop.moving() == +1);       // still steering right
  CHECK(b.loop.pulseUs() < 1500);     // with a shorter pulse
}

static void test_rate_grows_with_error_and_is_capped() {
  Bench a, c;
  a.loop.start(a.t);
  c.loop.start(c.t);
  a.up = 10;  // 10 % error -> 80 us/s (above the 8 % restart tolerance)
  c.up = 25;  // 25 % error -> 200 us/s, capped at 150 us/s (25 points: under the jump limit)
  a.tick(1);
  c.tick(1);
  float a0 = a.loop.pulseUs(), c0 = c.loop.pulseUs();
  a.tick(100);
  c.tick(100);
  CHECK(fabsf((a.loop.pulseUs() - a0) - 80.0f) < 1.0f);
  CHECK(fabsf((c.loop.pulseUs() - c0) - 150.0f) < 1.0f);
}

static void test_start_refusals() {
  Loop none;
  CHECK(none.start(100).code == Result::Refused);  // no calibration
  Bench b;
  b.up = 20;
  b.tick();
  CHECK(b.loop.start(b.t).code == Result::Refused);  // not centered
  CHECK(!b.loop.pulsing());
  b.up = 0;
  b.lo = 130;  // lower beyond its range
  b.tick();
  CHECK(b.loop.start(b.t).code == Result::Refused);
  b.lo = 0;
  b.tick();
  Loop quiet;  // never heard the bench service
  quiet.loadCal(upperCal(), lowerCal(), 1);
  quiet.step(10, rawAt(upperCal(), 0), rawAt(lowerCal(), 0));
  CHECK(quiet.start(10).code == Result::Refused);
  CHECK(b.loop.start(b.t).code == Result::Ok);
}

// Every fault holds the pulse where it is; none moves it toward center.
static void test_faults_hold_last_pulse_never_center() {
  {
    Bench b;
    b.loop.start(b.t);
    b.turn(b.up, 30, 20);
    b.tick(100);
    float p = b.loop.pulseUs();
    CHECK(p > 1550);
    b.lo = 140;  // lower reads far beyond its range (broken wire): held once the median shows it (D31)
    b.tick(6);
    CHECK(b.loop.state() == State::Hold);
    CHECK(b.loop.reason() == Reason::LowerInvalid);
    float held = b.loop.pulseUs();
    CHECK(fabsf(held - p) < 2.0f);
    b.lo = 0;
    b.tick(200);
    CHECK(b.loop.pulseUs() == held);  // stays held after the condition clears
    CHECK(b.loop.pulsing());
  }
  {
    Bench b;
    b.loop.start(b.t);
    b.turn(b.up, -30, 20);
    b.tick(50);
    float p = b.loop.pulseUs();
    b.lo = -80;  // an 80-point jump that stays, beyond the 60-point limit (D31: seen once the median follows)
    b.tick(3);
    CHECK(b.loop.reason() == Reason::LowerStep);
    CHECK(fabsf(b.loop.pulseUs() - p) < 2.0f);  // the suspect periods did not move the servo
  }
  {
    Bench b;
    b.loop.start(b.t);
    b.up = 70;  // jump on the request that stays, beyond the 60-point limit
    b.tick(3);
    CHECK(b.loop.reason() == Reason::UpperStep);
    CHECK(fabsf(b.loop.pulseUs() - 1500) < 2.0f);
  }
  {
    Bench b;
    b.loop.start(b.t);
    b.turn(b.up, 20, 20);
    b.tick(20);
    float p = b.loop.pulseUs();
    // Link silent: steps continue without linkSeen.
    for (int i = 0; i < 120; ++i) {
      b.t += 10;
      b.loop.step(b.t, rawAt(upperCal(), b.up), rawAt(lowerCal(), b.lo));
    }
    CHECK(b.loop.state() == State::Hold);
    CHECK(b.loop.reason() == Reason::Link);
    CHECK(b.loop.pulseUs() >= p);
    CHECK(b.loop.pulseUs() <= p + 150 * 1.02f);  // at most 1 s of movement before the hold
  }
}

static void test_start_from_hold_continues_without_jump() {
  Bench b;
  b.loop.start(b.t);
  b.turn(b.up, 25, 20);
  b.tick(100);
  b.loop.hold();
  float held = b.loop.pulseUs();
  CHECK(b.loop.state() == State::Hold);
  CHECK(b.loop.reason() == Reason::Operator);
  b.tick(100);
  CHECK(b.loop.pulseUs() == held);
  CHECK(b.loop.start(b.t).code == Result::Ok);  // not centered, but resumes from HOLD
  CHECK(b.loop.pulseUs() == held);
  b.tick();
  CHECK(fabsf(b.loop.pulseUs() - held) < 2.0f);
}

static void test_off_and_calibration_changes() {
  Bench b;
  b.loop.start(b.t);
  CHECK(b.loop.loadCal(upperCal(), lowerCal(), 8).code == Result::Refused);
  CHECK(b.loop.clearCal().code == Result::Refused);
  CHECK(b.loop.gen() == 7);
  b.loop.off();
  CHECK(!b.loop.pulsing());
  CHECK(b.loop.state() == State::Off);
  CHECK(b.loop.hold().code == Result::Ok);  // nothing to hold, stays off
  CHECK(!b.loop.pulsing());
  CHECK(b.loop.loadCal(upperCal(), lowerCal(), 8).code == Result::Ok);
  CHECK(b.loop.gen() == 8);
  CHECK(b.loop.loadCal(Cal(), Cal(), 0).code == Result::Ok);
  CHECK(!b.loop.hasCal());
}

static void test_progress_check_for_vehicle() {
  Config cfg;
  cfg.progressCheck = true;
  Bench b(cfg);
  b.loop.start(b.t);
  b.turn(b.up, 20, 20);
  b.tick(200);  // lower never moves
  CHECK(b.loop.state() == State::Hold);
  CHECK(b.loop.reason() == Reason::NoProgress);
  Bench bench;  // default bench config: no progress check
  bench.loop.start(bench.t);
  bench.turn(bench.up, 20, 20);
  bench.tick(200);
  CHECK(bench.loop.state() == State::Tracking);
}

// A vehicle-like plant: the linkage moves the lower pot, with the servo lagging 0.15 s.
static void test_closed_linkage_settles_without_hunting() {
  Config cfg;
  cfg.progressCheck = true;
  Loop loop(cfg);
  loop.loadCal(upperCal(), lowerCal(), 1);
  uint32_t t = 0;
  float horn = 1500, req = 0;
  auto actualPct = [&]() { return (horn - 1500) / 3.5f; };  // 350 us of pulse per 100 % of lower travel
  auto run = [&](int periods, int *directionChanges, float *pulseAtEnd) {
    int lastMove = 0, changes = 0;
    for (int i = 0; i < periods; ++i) {
      t += 10;
      loop.linkSeen(t);
      horn += (loop.pulsing() ? (loop.pulseUs() - horn) : 0) * (0.01f / 0.15f);
      loop.step(t, rawAt(upperCal(), req), rawAt(lowerCal(), actualPct()));
      int m = loop.moving();
      if (m != 0 && lastMove != 0 && m != lastMove) ++changes;
      if (m != 0) lastMove = m;
    }
    *directionChanges = changes;
    *pulseAtEnd = loop.pulseUs();
  };
  loop.step(0, rawAt(upperCal(), 0), rawAt(lowerCal(), 0));
  loop.linkSeen(0);
  loop.step(10, rawAt(upperCal(), 0), rawAt(lowerCal(), 0));
  t = 10;
  CHECK(loop.start(t).code == Result::Ok);
  const float targets[] = {20, -20, 0, 60, -45, 0};
  for (float target : targets) {
    float start = req;
    for (int i = 1; i <= 30; ++i) {  // the request is turned over 0.3 s
      req = start + (target - start) * i / 30;
      t += 10;
      loop.linkSeen(t);
      horn += (loop.pulseUs() - horn) * (0.01f / 0.15f);
      loop.step(t, rawAt(upperCal(), req), rawAt(lowerCal(), actualPct()));
    }
    int changes;
    float pEnd;
    run(1500, &changes, &pEnd);  // 15 s
    CHECK(loop.state() == State::OnTarget);
    CHECK(fabsf(loop.error()) <= cfg.startTolPct);
    CHECK(changes <= 1);  // at most one reversal (a small overshoot), never hunting
    int c2;
    float p2;
    run(500, &c2, &p2);
    CHECK(p2 == pEnd);  // steady: the pulse no longer changes
    if (loop.state() != State::OnTarget || changes > 1)
      printf("  target %.0f: state %s err %.2f changes %d\n", target, stateName(loop.state()), loop.error(), changes);
  }
}

// The Jeep's measured ranges (Feature 007 D16): the steering wheel turns about 15 degrees each
// way and the wheels about 13, so each potentiometer (about 300 degrees of travel) moves only
// about 205 and 177 counts from center. Each 10 ms reading carries up to 4 counts of noise and,
// now and then, a spike (TP-002 run 1: single samples up to 72 counts off, a tenth of that in a
// 10-sample mean). The loop must still settle, and once on target the servo must stay put.
static void test_vehicle_ranges_with_noise_hold_still() {
  Cal up; up.left = 2253; up.center = 2048; up.right = 1843;  // steering wheel, reversed
  Cal lo; lo.left = 1871; lo.center = 2048; lo.right = 2225;  // knuckle
  CHECK(calProblem(up) == nullptr);
  CHECK(calProblem(lo) == nullptr);
  Config cfg;
  cfg.progressCheck = true;
  Loop loop(cfg);
  CHECK(loop.loadCal(up, lo, 1).code == Result::Ok);
  uint32_t seed = 12345, t = 0;
  auto noise = [&]() {
    seed = seed * 1103515245u + 12345u;
    float n = (float)((seed >> 16) % 9) - 4.0f;  // -4 .. +4 counts
    if ((seed >> 8) % 97 == 0) n += 7.0f;         // an occasional spike
    return n;
  };
  float horn = 1500, req = 0;
  auto actualPct = [&]() { return (horn - 1500) / 3.5f; };
  auto stepOnce = [&]() {
    t += 10;
    loop.linkSeen(t);
    horn += (loop.pulsing() ? (loop.pulseUs() - horn) : 0) * (0.01f / 0.15f);
    loop.step(t, rawAt(up, req) + noise(), rawAt(lo, actualPct()) + noise());
  };
  for (int i = 0; i < 5; ++i) stepOnce();
  CHECK(loop.start(t).code == Result::Ok);
  const float targets[] = {20, -20, 0, 60, -45, 0};
  for (float target : targets) {
    float start = req;
    for (int i = 1; i <= 30; ++i) {
      req = start + (target - start) * i / 30;
      stepOnce();
    }
    for (int i = 0; i < 1500; ++i) stepOnce();  // 15 s to settle
    float settled = loop.pulseUs();
    float lowest = settled, highest = settled;
    int restarts = 0;
    State last = loop.state();
    for (int i = 0; i < 1000; ++i) {  // then 10 s hands off
      stepOnce();
      lowest = fminf(lowest, loop.pulseUs());
      highest = fmaxf(highest, loop.pulseUs());
      if (last == State::OnTarget && loop.state() == State::Tracking) ++restarts;
      last = loop.state();
    }
    CHECK(loop.state() != State::Hold);
    CHECK(fabsf(loop.error()) <= cfg.startTolPct + 4.0f);
    CHECK(highest - lowest < 2.0f);  // under 2 us of pulse wander: the horn does not move
    CHECK(restarts <= 2);            // the state does not flick between ON TARGET and MOVING
    if (loop.state() == State::Hold || highest - lowest >= 2.0f || restarts > 2)
      printf("  noisy target %.0f: state %s reason %s err %.2f wander %.1f us restarts %d\n", target,
             stateName(loop.state()), reasonName(loop.reason()), loop.error(), highest - lowest, restarts);
  }
}

static void test_protocol_frames_and_gate() {
  char line[128];
  CHECK(frame(line, sizeof line, "S,1a2b,5") > 0);
  Command c;
  CHECK(parseCommand(line, c));
  CHECK(c.kind == 'S' && c.boot == 0x1a2b && c.id == 5);
  line[2] = '2';  // corrupt
  CHECK(!parseCommand(line, c));
  CHECK(frame(line, sizeof line, "P,1a2b,6,1002,3904,2353,27,300,2000,3800") > 0);
  CHECK(parseCommand(line, c));
  CHECK(c.kind == 'P' && c.gen == 1002 && c.upper.left == 3904 && c.lower.right == 3800);
  CHECK(frame(line, sizeof line, "P,1a2b,7,0") > 0);
  CHECK(parseCommand(line, c) && c.gen == 0);
  CHECK(frame(line, sizeof line, "P,1a2b,7,5,1,2") > 0);
  CHECK(!parseCommand(line, c));  // wrong number of fields
  CHECK(frame(line, sizeof line, "Z,1a2b,7") > 0);
  CHECK(!parseCommand(line, c));
  CHECK(!parseCommand("S,1a2b,5", c));  // no checksum
  CHECK(frame(line, sizeof line, "W,1a2b,8,4") > 0);  // Feature 010 E4
  CHECK(parseCommand(line, c) && c.kind == 'W' && c.test == 4 && c.id == 8);
  CHECK(frame(line, sizeof line, "W,1a2b,8") > 0);
  CHECK(!parseCommand(line, c));
  CHECK(frame(line, sizeof line, "A,1a2b,9,1") > 0);  // Feature 010: arm
  CHECK(parseCommand(line, c) && c.kind == 'A' && c.value == 1);
  CHECK(frame(line, sizeof line, "N,1a2b,10,25") > 0);
  CHECK(parseCommand(line, c) && c.kind == 'N' && c.value == 25);
  CHECK(frame(line, sizeof line, "Q,1a2b,11,2700") > 0);
  CHECK(parseCommand(line, c) && c.kind == 'Q' && c.value == 2700);
  CHECK(frame(line, sizeof line, "U,1a2b,12") > 0);
  CHECK(!parseCommand(line, c));
  Gate g(0x1a2b);
  Command s;
  s.kind = 'S'; s.boot = 0x1a2b; s.id = 3;
  CHECK(g.admit(s).code == Result::Ok);
  CHECK(g.admit(s).code == Result::Ignored);  // repeated
  s.id = 2;
  CHECK(g.admit(s).code == Result::Ignored);  // older
  s.id = 4; s.boot = 0x9999;
  CHECK(g.admit(s).code == Result::Refused);  // another boot
  s.boot = 0x1a2b;
  CHECK(g.admit(s).code == Result::Ok);
}


// ---------------------------------------------------------------- the Jeep's linkage (TP-010 R5.5)
// A plant built from the 2026-11-21 sweep: lower calibration #9 (left 2555, center 2174, right
// 1845), the saved steering-wheel profile U#8, a longer pulse turning the wheels left at 0.85
// counts per us with straight ahead at 1390 us, 45 us of slack taken up on every reversal, the
// servo following its pulse with a 0.15 s lag, up to 4 counts of noise, and hard stops: the
// locks, or an obstacle placed anywhere.
// The first horn position (R5.5, 16:57), which the simulated Jeep models: the stall, jog and loop tests run on it,
// so they do not change when linkageConfig() is remeasured.
static Config firstHornConfig() {
  Config c = linkageConfig();
  c.centerUs = 1390;
  c.minUs = 1020;
  c.maxUs = 1810;
  c.reqLimitPct = 90;
  c.slackUs = 60;
  c.countsPerUs = 0.85f;
  c.straightRaw = 2174;
  c.maxRateUsPerS = 150;  // the speed limit of that time (D27 raised it to 300 for the refitted horn)
  c.gainUsPerSPerPct = 8;  // and the gain and ease-off of that time (D30 changed them)
  c.reliefUs = 30;
  return c;
}

struct Jeep {
  Cal up, lo;
  Loop loop;
  uint32_t t = 0;
  float req = 0;                         // steering wheel, percent
  float horn = 1390, wheelUs = 1390;     // servo output and wheel position, as pulse-equivalents
  float slack = 45, countsPerUs = 0.85f;
  int noiseAmp = 4;                      // counts of noise on the lower reading (4 here; up to 10 seen on the Jeep)
  float stopRight = 1845, stopLeft = 2555;  // wheel counts where something stops them
  int n = 0;
  explicit Jeep(const Config &cfg = firstHornConfig()) : loop(cfg) {
    up.left = 666; up.center = 1166; up.right = 1665;
    lo.left = 2555; lo.center = 2174; lo.right = 1845;
    loop.loadCal(up, lo, 9);
    tick(5);
  }
  float counts() const { return 2174 + countsPerUs * (wheelUs - 1390); }
  float noise() { ++n; return (float)(((n * 7) % 9 - 4) * noiseAmp) / 4.0f; }  // +-noiseAmp, deterministic
  // How hard the servo pushes past where the wheels are held (pulse-equivalent beyond the slack).
  float overPush() const { float d = fabsf(horn - wheelUs) - slack / 2; return d > 0 ? d : 0; }
  void physics() {
    if (loop.pulsing()) horn += (loop.pulseUs() - horn) * (0.01f / 0.15f);
    float want = wheelUs;
    if (horn - wheelUs > slack / 2) want = horn - slack / 2;
    if (horn - wheelUs < -slack / 2) want = horn + slack / 2;
    float lo_us = 1390 + (stopRight - 2174) / countsPerUs, hi_us = 1390 + (stopLeft - 2174) / countsPerUs;
    wheelUs = want < lo_us ? lo_us : want > hi_us ? hi_us : want;
  }
  void tick(int periods = 1) {
    for (int i = 0; i < periods; ++i) {
      t += 10;
      physics();
      loop.linkSeen(t);
      loop.step(t, rawAt(up, req), counts() + noise());
    }
  }
  float actualPct() const { return position(lo, counts()); }
  // Turn the steering wheel to target over 0.3 s, then wait; count reversals of the loop's motion.
  int steer(float target, int waitPeriods, float *maxOverPush = nullptr) {
    float start = req;
    int last = 0, changes = 0;
    float mo = 0;
    for (int i = 1; i <= 30 + waitPeriods; ++i) {
      if (i <= 30) req = start + (target - start) * i / 30;
      tick();
      int m = loop.moving();
      if (m && last && m != last) ++changes;
      if (m) last = m;
      if (overPush() > mo) mo = overPush();
    }
    if (maxOverPush) *maxOverPush = mo;
    return changes;
  }
};

static void test_linkage_config_from_the_sweep() {
  Config c = linkageConfig();  // remeasured after the horn refit (18:55)
  CHECK(c.dir == -1);
  CHECK(c.centerUs == 1500 && c.straightRaw == 2150.0f);  // D27: re-measured on the ground
  CHECK(c.minUs == 1120 && c.maxUs == 1880);  // D37: the owner's 380 / 380
  CHECK(c.minUs < 1220 && c.maxUs > 1670);  // the window contains the measured clean range
  CHECK(c.reqLimitPct == 60.0f);
  CHECK(c.stallCheck && !c.progressCheck);
  CHECK(c.slackUs >= 100.0f);  // well above the measured about 60 us (a worn linkage)
  CHECK(c.servoCenterUs == 1500);
}

static void test_linkage_steers_with_slack_without_hunting_or_false_stalls() {
  Jeep j;
  CHECK(j.loop.start(j.t).code == Result::Ok);
  CHECK(fabsf(j.loop.pulseUs() - 1390.0f) <= 6.0f);  // where the servo is (estimated, within the noise)
  int right = j.steer(30, 10);
  CHECK(j.loop.pulseUs() < 1390.0f);  // dir -1: steering right shortens the pulse
  (void)right;
  const float targets[] = {30, -30, 10, -50, 0, 60, -60, 5, -5, 85, -85, 0};
  for (float target : targets) {
    int changes = j.steer(target, 1000);  // 10 s
    CHECK(j.loop.state() == State::OnTarget);
    CHECK(fabsf(j.loop.error()) <= 8.0f);
    CHECK(changes <= 1);
    if (j.loop.state() != State::OnTarget || changes > 1)
      printf("  target %.0f: %s err %.1f changes %d pulse %.0f\n", target, stateName(j.loop.state()), j.loop.error(), changes,
             j.loop.pulseUs());
  }
  CHECK(j.loop.stallCount() == 0);  // reversals through the slack are never stalls
  float p = j.loop.pulseUs();
  j.tick(500);
  CHECK(j.loop.pulseUs() == p);  // on target: the servo stays put despite the noise
}

static void test_linkage_never_aims_at_a_lock() {
  Jeep j;
  j.loop.start(j.t);
  float mo;
  j.steer(100, 1000, &mo);  // the steering wheel against its own stop
  CHECK(j.loop.requested() == 90.0f);
  CHECK(j.loop.state() == State::OnTarget);
  CHECK(j.actualPct() < 96.0f);  // short of the right lock
  CHECK(j.loop.stallCount() == 0);
  j.steer(-100, 1000, &mo);
  CHECK(j.loop.requested() == -90.0f);
  CHECK(j.actualPct() > -96.0f);
  CHECK(j.loop.stallCount() == 0);
}

static void test_linkage_stall_at_an_obstacle_relieves_and_releases() {
  Jeep j;
  j.loop.start(j.t);
  j.stopRight = 2174 - 0.40f * (2174 - 1845);  // something stops the wheels at 40 % right
  float mo;
  j.steer(80, 300, &mo);
  CHECK(j.loop.stallCount() == 1);
  CHECK(j.loop.stalled() == 1);
  CHECK(j.loop.reason() == Reason::Stall);
  CHECK(j.loop.state() == State::Tracking);  // still running: no HOLD, no OFF, no move to center
  CHECK(j.loop.atLimit());
  CHECK(mo <= 60.0f + 60.0f + 20.0f);  // bounded by slack + stallPush (+ the 0.1 s smoothing of the reading)
  float p = j.loop.pulseUs();
  float worst = 0;
  for (int i = 0; i < 500; ++i) { j.tick(); if (j.overPush() > worst) worst = j.overPush(); }  // 5 s more
  CHECK(j.loop.pulseUs() == p);   // no further force that way
  CHECK(worst <= 5.0f);           // relieved: the servo is no longer pushing past the slack
  CHECK(j.loop.stallCount() == 1);
  // Steering back is free at once, and the stall clears.
  j.steer(20, 1000);
  CHECK(j.loop.stalled() == 0);
  CHECK(j.loop.reason() == Reason::None);
  CHECK(j.loop.state() == State::OnTarget);
  CHECK(fabsf(j.loop.error()) <= 8.0f);
  // With the obstacle gone, the same request works.
  j.stopRight = 1845;
  j.steer(60, 1000);
  CHECK(j.loop.state() == State::OnTarget);
  CHECK(j.loop.stallCount() == 1);
}

static void test_linkage_stall_at_a_lock_closer_than_calibrated() {
  Jeep j;
  j.loop.start(j.t);
  j.stopLeft = 2174 + 0.75f * (2555 - 2174);  // the left lock is really at 75 % (flex, wear)
  float mo;
  j.steer(-90, 500, &mo);
  CHECK(j.loop.stalled() == -1);
  CHECK(mo <= 130.0f);
  j.tick(300);
  CHECK(j.overPush() <= 5.0f);
  j.steer(-60, 1000);  // back inside the lock: free
  CHECK(j.loop.stalled() == 0);
  CHECK(j.loop.state() == State::OnTarget);
}

static void test_linkage_wheels_that_never_move_are_a_bounded_stall() {
  Jeep j;
  j.countsPerUs = 0;  // horn off the spline, or the servo unpowered: the wheels never move
  j.loop.start(j.t);
  float startPulse = j.loop.pulseUs();  // where the servo was (estimated)
  float lowest = 2000;
  for (int i = 1; i <= 30 + 500; ++i) {
    if (i <= 30) j.req = 30.0f * i / 30;
    j.tick();
    if (j.loop.pulseUs() < lowest) lowest = j.loop.pulseUs();
  }
  CHECK(j.loop.stalled() == 1);
  CHECK(startPulse - lowest <= 160.0f);  // slack + stallPush (120 us) from where the servo is, the pulse a little ahead
  CHECK(j.loop.pulseUs() == startPulse);  // relieved to where the push began; not run to the window end
}

static void test_linkage_window_end_is_a_backup() {
  Jeep j;
  j.countsPerUs = 0.40f;  // a linkage needing more pulse than the window allows
  j.loop.start(j.t);
  j.steer(90, 600);
  CHECK(j.loop.pulseUs() >= 1020.0f);  // never below the window
  CHECK(j.loop.stalled() == 1);        // at the window end without reaching it: reported, no endless push
  CHECK(j.loop.atLimit());
}

static void test_linkage_hold_off_and_start_clear_a_stall() {
  Jeep j;
  j.loop.start(j.t);
  j.stopRight = 2174 - 0.40f * (2174 - 1845);
  j.steer(80, 300);
  CHECK(j.loop.stalled() == 1);
  j.loop.hold();
  CHECK(j.loop.stalled() == 0 && j.loop.reason() == Reason::Operator);
  float held = j.loop.pulseUs();
  j.tick(100);
  CHECK(j.loop.pulseUs() == held);
  j.loop.off();
  CHECK(j.loop.stalled() == 0 && !j.loop.pulsing());
}

static void test_linkage_sensor_faults_still_hold_the_last_pulse() {
  Jeep j;
  j.loop.start(j.t);
  j.steer(40, 600);
  float p = j.loop.pulseUs();
  for (int i = 1; i <= 6; ++i) j.loop.step(j.t + 10 * i, rawAt(j.up, 40), 4095);  // lower wiper lost: the rail
  CHECK(j.loop.state() == State::Hold);
  CHECK(j.loop.reason() == Reason::LowerInvalid);
  CHECK(j.loop.pulseUs() == p);  // held where it was, never toward center
}

static void test_stall_reason_on_the_wire() {
  Jeep j;
  j.loop.start(j.t);
  j.stopRight = 2174 - 0.40f * (2174 - 1845);
  j.steer(80, 300);
  char line[200];
  CHECK(loopLine(line, sizeof line, 0x1a2b, 1234, j.loop, 3) > 0);
  CHECK(strstr(line, ",TRACKING,STALL,") != nullptr);
}


// ---------------------------------------------------------------- manual jog (MANUAL state)
// The wheels resting at -20 % (left), where R5.5 left them: the servo at about 1480 us.
static void restAt(Jeep &j, float pct) {
  float counts = pct < 0 ? 2174 + (-pct / 100.0f) * (2555 - 2174) : 2174 - (pct / 100.0f) * (2174 - 1845);
  j.wheelUs = j.horn = 1390 + (counts - 2174) / j.countsPerUs;
  j.tick(5);
}

// Tap a jog, then let it settle for `gapPeriods` (a person tapping a button).
static Result tap(Jeep &j, int32_t rightUs, int gapPeriods = 70) {
  Result r = j.loop.jog(rightUs, j.t);
  j.tick(gapPeriods);
  return r;
}

static void test_jog_from_off_starts_where_the_servo_is() {
  Jeep j;
  restAt(j, -20);
  float horn0 = j.horn, counts0 = j.counts();
  float est = j.loop.estimatedPulse();
  CHECK(fabsf(est - horn0) <= 30.0f);  // the estimate lands within the slack
  Result r = tap(j, +5, 50);
  CHECK(r.code == Result::Ok);
  CHECK(j.loop.state() == State::Manual);
  CHECK(j.loop.pulsing());
  CHECK(fabsf(j.counts() - counts0) <= 15.0f);  // nothing jumped: at most a few counts
  CHECK(fabsf(j.horn - horn0) <= 35.0f);
}

static void test_jog_straightens_the_wheels() {
  Jeep j;
  restAt(j, -20);
  for (int i = 0; i < 20 && j.actualPct() < -2.0f; ++i) tap(j, +25);
  CHECK(fabsf(j.actualPct()) <= 6.0f);  // straight, by jogging, without forcing anything
  CHECK(j.loop.stallCount() == 0);
  float p = j.loop.pulseUs();
  CHECK(j.loop.start(j.t).code == Result::Ok);  // START from MANUAL continues from the current pulse
  CHECK(j.loop.pulseUs() == p);
  CHECK(j.loop.jog(5, j.t).code == Result::Refused);  // no jog while the loop runs
}

// Owner, 2026-11-21: stop at a lock (as first built), with a bounded way to push a little: 5 us nudges up to 25 us
// past where the wheels last moved, easing off again 2 s after the last nudge. Never left straining.
static Result tapUntilRefused(Jeep &j, int32_t us, int *taps, float *worst) {
  Result r;
  *taps = 0;
  do {
    r = j.loop.jog(us, j.t);
    for (int k = 0; k < 70; ++k) { j.tick(); if (j.overPush() > *worst) *worst = j.overPush(); }
  } while (r.code == Result::Ok && ++*taps < 80);
  return r;
}

static void test_jog_stops_at_each_lock_and_eases() {
  Jeep j;
  restAt(j, 0);
  j.stopRight = 1900;  // as measured: the servo through this horn gets the wheels to about 1900, short of 1845
  j.stopLeft = 2500;
  int taps;
  float worst = 0;
  Result r = tapUntilRefused(j, +25, &taps, &worst);
  CHECK(r.code == Result::Refused);
  CHECK(strstr(r.msg, "at a stop") != nullptr);
  CHECK(j.loop.stalled() == 1);
  CHECK(j.loop.reason() == Reason::Stall);
  CHECK(j.loop.state() == State::Manual);
  CHECK(j.actualPct() >= 80.0f);  // where the servo can take them
  CHECK(worst <= 75.0f);          // at most a jog and the stop allowance past the stop
  j.tick(200);
  CHECK(j.overPush() <= 5.0f);    // eased: not straining
  CHECK(tap(j, -25).code == Result::Ok);  // the other way is free
  CHECK(j.loop.stalled() == 0);
  worst = 0;
  tapUntilRefused(j, -25, &taps, &worst);
  CHECK(j.loop.stalled() == -1);
  CHECK(j.actualPct() <= -80.0f);
  j.tick(200);
  CHECK(j.overPush() <= 5.0f);
}

// Owner, 2026-11-21: the locks are found by hand (servo fuse out); jogs stay inside them.
static void test_jog_stays_inside_the_calibrated_locks() {
  Jeep j;  // the servo could reach the locks here: only the calibration stops it
  restAt(j, 0);
  Result r;
  int taps = 0;
  do { r = tap(j, +25); } while (r.code == Result::Ok && ++taps < 80);
  for (int i = 0; i < 20 && r.code == Result::Refused && strstr(r.msg, "at a stop"); ++i) r = tap(j, +5);
  CHECK(r.code == Result::Refused);
  CHECK(strstr(r.msg, "calibrated lock") != nullptr);
  CHECK(j.counts() >= 1845.0f + 25.0f - 6.0f);  // never closer than the margin (within the noise)
  CHECK(j.overPush() <= 1.0f);                  // never pushed against the lock
  CHECK(tap(j, -25).code == Result::Ok);         // away from it: free
  do { r = tap(j, -25); } while (r.code == Result::Ok && ++taps < 200);
  CHECK(strstr(r.msg, "calibrated lock") != nullptr);
  CHECK(j.counts() <= 2555.0f - 25.0f + 6.0f);
  CHECK(j.overPush() <= 1.0f);
}

static void test_nudge_at_a_stop_is_bounded_and_eases_off() {
  Jeep j;
  restAt(j, 0);
  j.stopRight = 1900;
  int taps;
  float worst = 0;
  tapUntilRefused(j, +25, &taps, &worst);
  CHECK(j.loop.stalled() == 1);
  j.tick(200);
  int nudges = 0;
  worst = 0;
  Result r;
  for (int i = 0; i < 20; ++i) {
    r = j.loop.jog(+5, j.t);
    for (int k = 0; k < 30; ++k) { j.tick(); if (j.overPush() > worst) worst = j.overPush(); }  // 0.3 s apart
    if (r.code != Result::Ok) break;
    CHECK(strstr(r.msg, "WARNING") != nullptr);
    ++nudges;
  }
  CHECK(nudges >= 5 && nudges <= 12);  // from the eased pulse up to 25 us past where the wheels last moved
  CHECK(r.code == Result::Refused);
  CHECK(strstr(r.msg, "nudged as far as allowed") != nullptr);
  CHECK(worst <= 50.0f);               // a little push, bounded
  CHECK(j.loop.stalled() == 1);
  j.tick(250);                         // 2.5 s without a tap
  CHECK(j.overPush() <= 5.0f);         // eased off again by itself
  CHECK(j.loop.jog(+25, j.t).code == Result::Refused);  // full jogs still refused that way
  CHECK(tap(j, -25).code == Result::Ok);
}

static void test_a_nudge_that_moves_the_wheels_clears_the_stop() {
  Jeep j;
  restAt(j, 0);
  j.stopRight = 2174 - 0.50f * (2174 - 1845);  // something holds the wheels at 50 % right...
  int taps;
  float worst = 0;
  tapUntilRefused(j, +25, &taps, &worst);
  CHECK(j.loop.stalled() == 1);
  j.tick(200);
  j.stopRight = 1900;  // ...and gives way (play taken up, a bind freed)
  for (int i = 0; i < 12 && j.loop.stalled(); ++i) tap(j, +5, 30);
  CHECK(j.loop.stalled() == 0);  // the wheels followed a nudge: not the stop after all
  CHECK(j.loop.reason() == Reason::None);
  CHECK(tap(j, +25).code == Result::Ok);  // full jogs again
}

static void test_jog_through_reversal_play_does_not_stop() {
  Jeep j;
  restAt(j, 0);
  for (int i = 0; i < 4; ++i) tap(j, +25);  // right a little
  for (int i = 0; i < 8; ++i) CHECK(tap(j, -25).code == Result::Ok);  // back left through the 45 us of play
  CHECK(j.loop.stallCount() == 0);
  CHECK(j.loop.reason() == Reason::None);
}

static void test_fast_taps_at_a_stop_are_bounded() {
  Jeep k;
  restAt(k, 0);
  k.stopRight = 2174;  // the wheels cannot move right at all
  int accepted = 0;
  for (int i = 0; i < 20; ++i) { if (k.loop.jog(+25, k.t).code == Result::Ok) ++accepted; k.tick(2); }  // 20 taps in 0.4 s
  const Config &c = k.loop.config();
  float bound = c.slackUs + c.manualStallUs + c.manualAheadUs;  // the jog allowance (D35: stop at 50 us, was 30)
  CHECK(fabsf(k.loop.pulseUs() - 1390) <= bound);
  CHECK(accepted <= (int)(bound / 25.0f) + 1);
  k.tick(100);
  CHECK(k.loop.stalled() == 1);
  CHECK(k.overPush() <= 5.0f);
}

static void test_jog_refusals_and_hand_offs() {
  Jeep j;
  restAt(j, 0);
  CHECK(j.loop.jog(0, j.t).code == Result::Refused);
  CHECK(j.loop.jog(51, j.t).code == Result::Refused);
  CHECK(!j.loop.pulsing());  // a refused first jog powers nothing
  CHECK(tap(j, -10).code == Result::Ok);
  CHECK(j.loop.hold().code == Result::Ok);  // HOLD in MANUAL keeps the pulse
  CHECK(j.loop.state() == State::Manual);
  float p = j.loop.pulseUs();
  // The bench service goes quiet: hold the pulse, as for any fault.
  for (int i = 0; i < 150; ++i) { j.t += 10; j.physics(); j.loop.step(j.t, rawAt(j.up, 0), j.counts()); }
  CHECK(j.loop.state() == State::Hold);
  CHECK(j.loop.reason() == Reason::Link);
  CHECK(j.loop.pulseUs() == p);
  j.tick(5);
  CHECK(tap(j, +10).code == Result::Ok);  // from HOLD a jog continues from the held pulse
  CHECK(j.loop.state() == State::Manual);
  CHECK(fabsf(j.loop.pulseUs() - (p - 10 * -1 * -1)) <= 0.5f);
  CHECK(j.loop.off().code == Result::Ok);
  CHECK(!j.loop.pulsing());
  Jeep n;  // without a calibration (the locks not yet found by hand): no jog
  restAt(n, -20);
  n.loop.clearCal();
  n.tick(5);
  Result nr = n.loop.jog(+25, n.t);
  CHECK(nr.code == Result::Refused && strstr(nr.msg, "calibrate first") != nullptr);
  CHECK(!n.loop.pulsing());
  Jeep m;  // the wiper lost while jogging: hold the pulse
  restAt(m, 0);
  tap(m, +25);
  for (int i = 1; i <= 6; ++i) m.loop.step(m.t + 10 * i, rawAt(m.up, 0), 4095);
  CHECK(m.loop.state() == State::Hold && m.loop.reason() == Reason::LowerInvalid);
}

static void test_jog_on_the_wire() {
  Command cmd;
  char line[64];
  char body[] = "J,1a2b,9,-25";
  frame(line, sizeof line, body);
  CHECK(parseCommand(line, cmd));
  CHECK(cmd.kind == 'J' && cmd.id == 9 && cmd.jogUs == -25);
  char bad[64];
  frame(bad, sizeof bad, "J,1a2b,9");
  CHECK(!parseCommand(bad, cmd));
  Jeep j;
  restAt(j, 0);
  tap(j, 5);
  char l[200];
  CHECK(loopLine(l, sizeof l, 0x1a2b, 1, j.loop, 2) > 0);
  CHECK(strstr(l, ",MANUAL,") != nullptr);
}


// START from OFF takes hold where the servo is, whatever center the calibration has (owner's #10: 2266 vs 2174).
static void test_start_from_off_takes_hold_where_the_servo_is() {
  Jeep j;
  Cal lo; lo.left = 2507; lo.center = 2266; lo.right = 1929;  // calibration #10 (horn connected)
  j.lo = lo;
  j.loop.loadCal(j.up, lo, 10);
  j.wheelUs = j.horn = 1390 + (2266 - 2174) / j.countsPerUs;  // the wheels at 2266: the servo at about 1498 us
  j.tick(5);
  float horn0 = j.horn, counts0 = j.counts();
  CHECK(fabsf(j.loop.estimatedPulse() - horn0) <= 6.0f);
  CHECK(j.loop.start(j.t).code == Result::Ok);
  CHECK(fabsf(j.loop.pulseUs() - horn0) <= 6.0f);  // not 1390: no jump
  j.tick(100);
  CHECK(fabsf(j.counts() - counts0) <= 12.0f);
  CHECK(j.loop.state() == State::OnTarget);
  j.loop.off();
  CHECK(fabsf(j.loop.estimatedPulse() - j.horn) <= 6.0f);  // and the jog estimate agrees
}


// Servo center for fitting the horn (D23): no calibration needed, refused while steering, held in MANUAL.
static void test_servo_center_for_fitting_the_horn() {
  Jeep j;
  j.loop.clearCal();  // works without a calibration (fitting the horn comes before calibrating)
  j.tick(5);
  Result r = j.loop.centerServo(j.t);
  CHECK(r.code == Result::Ok);
  CHECK(strstr(r.msg, "1500 us") != nullptr);
  CHECK(j.loop.state() == State::Manual && j.loop.pulsing());
  CHECK(j.loop.pulseUs() == 1500.0f);
  j.tick(300);
  CHECK(j.loop.pulseUs() == 1500.0f);  // held there
  CHECK(j.loop.off().code == Result::Ok);
  Jeep k;
  restAt(k, 0);
  CHECK(k.loop.start(k.t).code == Result::Ok);
  CHECK(k.loop.centerServo(k.t).code == Result::Refused);  // never while steering
  k.loop.hold();
  CHECK(k.loop.centerServo(k.t).code == Result::Ok);       // from HOLD
  CHECK(k.loop.pulseUs() == 1500.0f && k.loop.state() == State::Manual);
  Command cmd;
  char line[32];
  frame(line, sizeof line, "C,1a2b,4");
  CHECK(parseCommand(line, cmd) && cmd.kind == 'C' && cmd.id == 4);
}


// The simulated rig of R5.5 (straight 2305 at 1500 us); the Jeep's own straightRaw was re-measured (D27).
static Config rigConfig() {
  Config c = linkageConfig();
  c.straightRaw = 2305;
  return c;
}

// The refitted horn as measured at 18:55 (calibration #14; left 0.69, right 0.96 counts per us; 60 us of play;
// straight 2305 at 1500 us), with linkageConfig() as built from it.
static void test_refitted_horn_steers_without_stalls() {
  Loop loop(rigConfig());
  Cal up; up.left = 718; up.center = 1162; up.right = 1749;
  Cal lo; lo.left = 2595; lo.center = 2306; lo.right = 1866;
  CHECK(loop.loadCal(up, lo, 14).code == Result::Ok);
  float horn = 1500, wheel = 1500, req = 0;
  uint32_t t = 0;
  int n = 0;
  auto counts = [&]() {
    float c = wheel >= 1500 ? 2305 + 0.69f * (wheel - 1500) : 2305 - 0.96f * (1500 - wheel);
    return c < 1866 ? 1866.0f : c > 2595 ? 2595.0f : c;
  };
  auto tick = [&]() {
    t += 10;
    if (loop.pulsing()) horn += (loop.pulseUs() - horn) * (0.01f / 0.15f);
    if (horn - wheel > 30) wheel = horn - 30;
    if (horn - wheel < -30) wheel = horn + 30;
    loop.linkSeen(t);
    ++n;
    loop.step(t, rawAt(up, req), counts() + (float)((n * 7) % 9 - 4));
  };
  for (int i = 0; i < 5; ++i) tick();
  CHECK(loop.start(t).code == Result::Ok);
  CHECK(fabsf(loop.pulseUs() - 1500) <= 8.0f);  // takes hold where the servo is
  const float targets[] = {30, -30, 60, -60, 100, -100, 50, -50, 0};
  float lowest = 2000, highest = 1000;
  for (float target : targets) {
    float start = req;
    int last = 0, changes = 0;
    for (int i = 1; i <= 30 + 1000; ++i) {
      if (i <= 30) req = start + (target - start) * i / 30;
      tick();
      int m = loop.moving();
      if (m && last && m != last) ++changes;
      if (m) last = m;
      if (loop.pulseUs() < lowest) lowest = loop.pulseUs();
      if (loop.pulseUs() > highest) highest = loop.pulseUs();
    }
    CHECK(loop.state() == State::OnTarget);
    CHECK(changes <= 1);
    if (loop.state() != State::OnTarget || changes > 1)
      printf("  refitted target %.0f: %s err %.1f changes %d pulse %.0f stalls %lu\n", target, stateName(loop.state()),
             loop.error(), changes, loop.pulseUs(), (unsigned long)loop.stallCount());
  }
  CHECK(loop.stallCount() == 0);           // full lock both ways and the reversals: no stall
  CHECK(lowest >= loop.config().minUs && highest <= loop.config().maxUs);  // inside the window
  CHECK(highest > 1720 && lowest < 1260);  // 60 % each way reached
}


// Owner, 2026-11-21: worn plastic steering. Play and a wandering reading must not look like a stall, and must not
// release a real one.
static void test_worn_linkage_play_is_not_a_stall() {
  Config cfg = firstHornConfig();
  cfg.slackUs = linkageConfig().slackUs;  // the play allowance as built for the Jeep
  Jeep j(cfg);
  j.slack = 100;      // well over the play measured (45 to 60 us); the build tolerates about 110 us
  j.noiseAmp = 10;    // and the reading wandering +-10 counts
  j.loop.start(j.t);
  const float targets[] = {40, -40, 20, -60, 60, 0};
  for (float target : targets) {
    j.steer(target, 1000);
    CHECK(j.loop.state() == State::OnTarget);
  }
  CHECK(j.loop.stallCount() == 0);
}

static void test_a_noisy_reading_does_not_release_a_stall() {
  Jeep j;
  j.noiseAmp = 10;
  j.loop.start(j.t);
  j.stopRight = 2174 - 0.40f * (2174 - 1845);  // an obstacle at 40 % right
  j.steer(80, 300);
  CHECK(j.loop.stalled() == 1);
  float worst = 0;
  for (int i = 0; i < 1000; ++i) { j.tick(); if (j.overPush() > worst) worst = j.overPush(); }  // 10 s held
  CHECK(j.loop.stallCount() == 1);  // stayed stalled: no push again and again
  CHECK(worst <= 10.0f);            // eased: at most a few us past the play
  j.steer(20, 1000);                // steering back still releases it
  CHECK(j.loop.stalled() == 0 && j.loop.state() == State::OnTarget);
}


// The play allowance is only for the start of a push: once the wheels have moved, an obstacle gets the normal
// 60 us, not 100 + 60.
static void test_an_obstacle_mid_turn_gets_no_play_allowance() {
  Config cfg = firstHornConfig();
  cfg.slackUs = linkageConfig().slackUs;  // 100 us of play allowed after a reversal
  Jeep j(cfg);
  j.loop.start(j.t);
  j.stopRight = 2174 - 0.40f * (2174 - 1845);  // the wheels move freely, then meet something at 40 % right
  float mo;
  j.steer(80, 300, &mo);
  CHECK(j.loop.stalled() == 1);
  CHECK(mo <= 60.0f + 45.0f);  // 60 us plus the servo's lag and the smoothing; never 160
}


// D27: the speed limit raised to 300 us/s. The refitted horn as measured (calibration #14; left 0.69, right 0.96
// counts/us; straight 2305 at 1500 us; servo lag 0.15 s), with the measured play and a worn one.
struct Refitted {
  Cal up, lo;
  Loop loop;
  float horn = 1500, wheel = 1500, req = 0, play = 60;
  int noiseAmp = 4, n = 0;
  float blockRaw = 0;  // an obstacle on the right: the wheels cannot read below this
  float spike = 0;     // added to the next readings (a worn pot track)
  uint32_t t = 0;
  explicit Refitted(float playUs, int noise) : loop(rigConfig()), play(playUs), noiseAmp(noise) {
    up.left = 718; up.center = 1162; up.right = 1749;
    lo.left = 2595; lo.center = 2306; lo.right = 1866;
    loop.loadCal(up, lo, 14);
    for (int i = 0; i < 10; ++i) tick();
  }
  float countsAt(float w) const {
    float c = w >= 1500 ? 2305 + 0.69f * (w - 1500) : 2305 - 0.96f * (1500 - w);
    return c < 1866 ? 1866.0f : c > 2595 ? 2595.0f : c;
  }
  float counts() const { return countsAt(wheel); }
  float act() const { return position(lo, counts()); }
  float overPush() const { float d = fabsf(horn - wheel) - play / 2; return d > 0 ? d : 0; }
  void tick() {
    t += 10;
    if (loop.pulsing()) horn += (loop.pulseUs() - horn) * (0.01f / 0.15f);
    float want = wheel;
    if (horn - wheel > play / 2) want = horn - play / 2;
    if (horn - wheel < -play / 2) want = horn + play / 2;
    if (blockRaw > 0 && countsAt(want) < blockRaw) want = 1500 - (2305 - blockRaw) / 0.96f;
    wheel = want;
    loop.linkSeen(t);
    ++n;
    loop.step(t, rawAt(up, req), counts() + spike + (float)(((n * 7) % 9 - 4) * noiseAmp) / 4.0f);
  }
  // Steering wheel to target over 0.3 s; returns the seconds until ON TARGET (within 8 %) for good, or -1.
  float steer(float target, float holdS, int *reversals = nullptr) {
    float start = req;
    int settled = -1, last = 0, rev = 0;
    for (int i = 1; i <= 30 + (int)(holdS * 100); ++i) {
      if (i <= 30) req = start + (target - start) * i / 30;
      tick();
      int m = loop.moving();
      if (m && last && m != last) ++rev;
      if (m) last = m;
      bool ok = loop.state() == State::OnTarget && fabsf(loop.error()) <= 8.0f;
      if (ok && settled < 0) settled = i;
      if (!ok && i > 30) settled = -1;
    }
    if (reversals) *reversals = rev;
    return settled < 0 ? -1.0f : settled / 100.0f;
  }
};

static void test_faster_loop_on_the_refitted_horn() {
  CHECK(linkageConfig().maxRateUsPerS == 300.0f && linkageConfig().gainUsPerSPerPct == 16.0f);
  for (float play : {60.0f, 100.0f}) {
    Refitted j(play, play > 60 ? 10 : 4);
    CHECK(j.loop.start(j.t).code == Result::Ok);
    j.steer(-60, 6);
    float right = j.steer(60, 6), left = j.steer(-60, 6);
    CHECK(right > 0 && right <= 2.7f);  // a full swing: about 2.4 s (4.0 s at 150 us/s)
    CHECK(left > 0 && left <= 2.7f);
    float worstSettle = 0;
    int worstRev = 0;
    for (float target : {10.0f, -10.0f, 15.0f, -15.0f, 5.0f, -5.0f, 20.0f, -20.0f, 0.0f}) {  // reversals near center
      int rev;
      float s = j.steer(target, 4, &rev);
      CHECK(s > 0);
      if (s > worstSettle) worstSettle = s;
      if (rev > worstRev) worstRev = rev;
    }
    CHECK(worstSettle <= 2.5f);
    CHECK(worstRev == 0);  // never hunting through the play
    int last = 0, rev = 0;
    for (int i = 0; i < 2400; ++i) {  // a person weaving +-15 % through center at 0.25 Hz
      j.req = 15.0f * sinf(2 * 3.14159f * 0.25f * i / 100.0f);
      j.tick();
      int m = j.loop.moving();
      if (m && last && m != last) ++rev;
      if (m) last = m;
    }
    CHECK(rev <= 13);  // one reversal per half cycle: 12
    CHECK(j.loop.stallCount() == 0);
    if (j.loop.stallCount() || worstRev || rev > 13)
      printf("  play %.0f: stalls %lu worst settle %.2f reversals %d weave %d\n", play, (unsigned long)j.loop.stallCount(),
             worstSettle, worstRev, rev);
    // A blocked wheel: caught, eased, released.
    j.steer(0, 4);
    j.blockRaw = 2306 - 0.30f * (2306 - 1866);
    float worst = 0;
    for (int i = 1; i <= 600; ++i) {
      if (i <= 30) j.req = 60.0f * i / 30;
      j.tick();
      if (j.overPush() > worst) worst = j.overPush();
    }
    CHECK(j.loop.stalled() == 1);
    CHECK(worst <= 140.0f);          // briefly, before easing
    CHECK(j.overPush() <= 15.0f);    // then eased
    j.blockRaw = 0;
    CHECK(j.steer(10, 4) > 0);       // steering back releases it
    CHECK(j.loop.stalled() == 0);
  }
}


// D28: the operator sets the steering speed, 100..400 us/s, at any time; B1 reports it.
static void test_steering_speed_is_settable_within_the_tried_range() {
  Jeep j;
  restAt(j, 0);
  CHECK(j.loop.setSpeed(99).code == Result::Refused);
  CHECK(j.loop.setSpeed(2001).code == Result::Refused);
  CHECK(j.loop.config().maxRateUsPerS == 150.0f);  // unchanged by a refusal (the first-horn config)
  CHECK(j.loop.setSpeed(2000).code == Result::Ok);   // the top (D32)
  CHECK(j.loop.setSpeed(150).code == Result::Ok);
  CHECK(j.loop.start(j.t).code == Result::Ok);
  CHECK(j.loop.setSpeed(400).code == Result::Ok);   // while steering
  CHECK(j.loop.config().maxRateUsPerS == 400.0f);
  float fastest = 0, prev = j.loop.pulseUs();
  for (int i = 1; i <= 130; ++i) {  // the steering wheel turned to 90 % over 0.3 s, then 1 s
    if (i <= 30) j.req = 90.0f * i / 30;
    j.tick();
    float stepUs = fabsf(j.loop.pulseUs() - prev);
    prev = j.loop.pulseUs();
    if (stepUs > fastest && stepUs < 20.0f) fastest = stepUs;  // per 10 ms (not counting an ease-off)
  }
  CHECK(fastest > 3.9f && fastest <= 4.01f);  // 400 us/s: 4 us per 10 ms, reached and never exceeded
  char line[200];
  CHECK(loopLine(line, sizeof line, 0x1a2b, 1, j.loop, 2) > 0);
  CHECK(strstr(line, ",400,90,WHEEL,NONE,1010,0,") != nullptr);  // speed, travel, source, controller, as the last fields
  Command cmd;
  char v[32];
  frame(v, sizeof v, "V,1a2b,7,250");
  CHECK(parseCommand(v, cmd) && cmd.kind == 'V' && cmd.speed == 250);
}


// D29: the operator sets the max steering travel, 20..100 % of the calibrated range, at any time.
static void test_max_travel_is_settable() {
  Jeep j;
  restAt(j, 0);
  CHECK(j.loop.setTravel(19).code == Result::Refused && j.loop.setTravel(101).code == Result::Refused);
  CHECK(j.loop.setTravel(40).code == Result::Ok);
  j.loop.start(j.t);
  j.steer(100, 800);  // the steering wheel against its stop
  CHECK(j.loop.requested() == 40.0f);
  CHECK(j.loop.state() == State::OnTarget && fabsf(j.actualPct() - 40.0f) <= 8.0f);
  CHECK(j.loop.setTravel(80).code == Result::Ok);  // while steering: the wheels follow to the new limit
  j.tick(800);
  CHECK(j.loop.requested() == 80.0f && fabsf(j.actualPct() - 80.0f) <= 8.0f);
  Command cmd;
  char v[32];
  frame(v, sizeof v, "T,1a2b,8,75");
  CHECK(parseCommand(v, cmd) && cmd.kind == 'T' && cmd.travel == 75);
}


// D30: the steering speed up to 1200 us/s (gain 16, ease-off 70 us), on the refitted horn, measured and worn play.
static void test_steering_at_1200() {
  for (float play : {60.0f, 100.0f}) {
    Refitted j(play, play > 60 ? 10 : 4);
    j.loop.setEnd(+1, 350);  // D37: tuned on the 1150..1800 us window (350 / 300); 380 / 380 is checked separately
    j.loop.setEnd(-1, 300);
    CHECK(j.loop.setSpeed(1200).code == Result::Ok);
    CHECK(j.loop.start(j.t).code == Result::Ok);
    j.steer(-60, 6);
    float right = j.steer(60, 6), left = j.steer(-60, 6);
    CHECK(right > 0 && right <= 1.1f);  // a full swing in about 0.9 s
    CHECK(left > 0 && left <= 1.1f);
    int worstRev = 0;
    for (float target : {10.0f, -10.0f, 15.0f, -15.0f, 5.0f, -5.0f, 0.0f}) {
      int rev;
      CHECK(j.steer(target, 4, &rev) > 0);
      if (rev > worstRev) worstRev = rev;
    }
    CHECK(worstRev == 0);
    CHECK(j.loop.stallCount() == 0);
    j.blockRaw = 2306 - 0.30f * (2306 - 1866);
    float worst = 0;
    for (int i = 1; i <= 600; ++i) {
      if (i <= 30) j.req = 60.0f * i / 30;
      j.tick();
      if (j.overPush() > worst) worst = j.overPush();
    }
    CHECK(j.loop.stalled() == 1);
    CHECK(worst <= 165.0f);
    CHECK(j.overPush() <= 5.0f);  // eased: relaxed
    j.blockRaw = 0;
    CHECK(j.steer(10, 4) > 0 && j.loop.stalled() == 0);
    if (j.overPush() > 5.0f || worst > 165.0f) printf("  1200 play %.0f: push %.0f eased %.1f\n", play, worst, j.overPush());
  }
}


// D32: the steering speed cap raised to 2000 us/s, gain still 16 (24 to 32 overshot and reversed near center in
// simulation). A full swing overshoots about 7 % and creeps back, so "settled for good" is looser; an obstacle is
// pushed no harder than at 1200.
static void test_steering_at_2000() {
  for (float play : {60.0f, 100.0f}) {
    Refitted j(play, play > 60 ? 10 : 4);
    j.loop.setEnd(+1, 350);  // D37: tuned on the 1150..1800 us window (350 / 300); 380 / 380 is checked separately
    j.loop.setEnd(-1, 300);
    CHECK(j.loop.setSpeed(2000).code == Result::Ok);
    CHECK(j.loop.start(j.t).code == Result::Ok);
    j.steer(-60, 6);
    float right = j.steer(60, 6), left = j.steer(-60, 6);
    CHECK(right > 0 && right <= 2.1f);
    CHECK(left > 0 && left <= 1.1f);
    int worstRev = 0;
    for (float target : {10.0f, -10.0f, 15.0f, -15.0f, 5.0f, -5.0f, 0.0f}) {
      int rev;
      CHECK(j.steer(target, 4, &rev) > 0);
      if (rev > worstRev) worstRev = rev;
    }
    CHECK(worstRev == 0);
    CHECK(j.loop.stallCount() == 0);
    j.blockRaw = 2306 - 0.30f * (2306 - 1866);
    float worst = 0;
    for (int i = 1; i <= 600; ++i) {
      if (i <= 30) j.req = 60.0f * i / 30;
      j.tick();
      if (j.overPush() > worst) worst = j.overPush();
    }
    CHECK(j.loop.stalled() == 1);
    CHECK(worst <= 165.0f);
    CHECK(j.overPush() <= 5.0f);
    j.blockRaw = 0;
    CHECK(j.steer(10, 4) > 0 && j.loop.stalled() == 0);
  }
}


// Feature 008 steering slice: the Xbox controller's right stick as the steering source.
static void xboxTicks(Refitted &j, int periods, float stick, bool b = false, bool reports = true) {
  for (int i = 0; i < periods; ++i) {
    if (reports) j.loop.controllerInput(j.t + 10, stick, b);
    j.tick();
  }
}

static void test_xbox_source_selection_and_start() {
  Refitted j(60, 4);
  CHECK(j.loop.source() == Source::Wheel);
  CHECK(j.loop.setSource(Source::Xbox).code == Result::Ok);
  CHECK(!j.loop.pulsing());  // selecting a source never starts anything
  CHECK(j.loop.start(j.t).code == Result::Refused);  // no controller report yet
  xboxTicks(j, 20, 40);
  CHECK(j.loop.start(j.t).code == Result::Refused);  // the stick is not centered
  xboxTicks(j, 20, 2);                               // inside the deadband: straight ahead
  CHECK(j.loop.requested() == 0.0f);
  CHECK(j.loop.start(j.t).code == Result::Ok);
  CHECK(j.loop.setSource(Source::Wheel, j.t).code == Result::Ok && j.loop.pickupPending());  // on the fly (009 D8)
  j.loop.off();
  CHECK(j.loop.setSource(Source::Wheel).code == Result::Ok);
  Command cmd;
  char line[32];
  frame(line, sizeof line, "O,1a2b,5,XBOX");
  CHECK(parseCommand(line, cmd) && cmd.kind == 'O' && cmd.source == Source::Xbox);
  frame(line, sizeof line, "O,1a2b,5,PS4");
  CHECK(!parseCommand(line, cmd));
}

static void test_xbox_stick_steers_quickly() {
  Refitted j(60, 4);
  j.loop.setSource(Source::Xbox);
  j.loop.setSpeed(1200);
  j.loop.setTravel(60);
  xboxTicks(j, 20, 0);
  CHECK(j.loop.start(j.t).code == Result::Ok);
  xboxTicks(j, 150, 100);  // full right on the stick for 1.5 s: the request is the travel limit
  CHECK(j.loop.requested() == 60.0f);
  CHECK(fabsf(j.act() - 60.0f) <= 8.0f && j.loop.state() == State::OnTarget);
  xboxTicks(j, 150, -100);  // and full left
  CHECK(fabsf(j.act() + 60.0f) <= 8.0f);
  xboxTicks(j, 150, 30);
  CHECK(fabsf(j.act() - 30.0f) <= 8.0f);
  for (int k = 0; k < 10; ++k) xboxTicks(j, 40, k % 2 ? -50 : 50);  // flicked back and forth every 0.4 s
  xboxTicks(j, 200, 0);
  CHECK(j.loop.state() == State::OnTarget && fabsf(j.act()) <= 8.0f);
  CHECK(j.loop.stallCount() == 0);
}

static void test_xbox_stale_controller_holds_never_centers() {
  Refitted j(60, 4);
  j.loop.setSource(Source::Xbox);
  xboxTicks(j, 20, 0);
  j.loop.start(j.t);
  xboxTicks(j, 200, 50);
  float held = j.loop.pulseUs();
  xboxTicks(j, 60, 50, false, false);  // 0.6 s without a report
  CHECK(j.loop.state() == State::Hold && j.loop.reason() == Reason::Controller);
  CHECK(j.loop.pulseUs() == held);     // held where it was
  xboxTicks(j, 100, 50, false, false);
  CHECK(j.loop.pulseUs() == held);
  xboxTicks(j, 10, 50);                // reports again: it does not resume by itself (D13)
  CHECK(j.loop.state() == State::Hold);
  CHECK(j.loop.start(j.t).code == Result::Ok);  // START from HOLD continues from the held pulse
  CHECK(j.loop.pulseUs() == held);
}

static void test_b_is_a_latching_stop() {
  Refitted j(60, 4);
  j.loop.setSource(Source::Xbox);
  xboxTicks(j, 20, 0);
  j.loop.start(j.t);
  xboxTicks(j, 100, 40);
  float p = j.loop.pulseUs();
  xboxTicks(j, 5, 40, true);  // B
  CHECK(j.loop.state() == State::Hold && j.loop.reason() == Reason::BStop);
  CHECK(fabsf(j.loop.pulseUs() - p) <= 6.0f);
  CHECK(j.loop.start(j.t).code == Result::Refused);  // B still held
  xboxTicks(j, 5, 40, false);
  CHECK(j.loop.start(j.t).code == Result::Ok);
  Refitted w(60, 4);  // B also stops the steering-wheel source
  w.steer(0, 0.2f);
  w.loop.start(w.t);
  w.loop.controllerInput(w.t, 0, true);
  CHECK(w.loop.reason() == Reason::BStop);
}

static void test_xbox_ignores_the_steering_wheel_sensor() {
  Refitted j(60, 4);
  j.loop.setSource(Source::Xbox);
  xboxTicks(j, 20, 0);
  j.loop.start(j.t);
  for (int i = 0; i < 50; ++i) {  // the steering-wheel pot unplugged (reads the rail): monitor only in XBOX
    j.loop.controllerInput(j.t + 10, 20, false);
    j.t += 10;
    j.loop.linkSeen(j.t);
    j.loop.step(j.t, 4095, j.counts());
  }
  CHECK(j.loop.state() != State::Hold);
}


// Feature 008 D20: the controller reports only on a change; the mapping picks the stick, the enable and stop buttons.
static void padTicks(Refitted &j, int periods, const Pad &p) {
  for (int i = 0; i < periods; ++i) {
    j.loop.controllerInput(j.t + 10, p);
    j.tick();
  }
}

static void test_mapping_codes_and_command() {
  Mapping m;
  CHECK(m.code() == 1010);  // default: A resumes, right stick, LB enables, B stops
  CHECK(!Mapping::fromCode(1011, m));  // A cannot both stop and resume
  CHECK(Mapping::fromCode(4011, m) && m.resume == ResumeButton::Menu && m.stop == StopButton::A);
  CHECK(!Mapping::fromCode(5010, m) && !Mapping::fromCode(4144, m));
  // Feature 010 D16: the throttle digit.
  CHECK(Mapping::fromCode(1010, m) && m.throttle == ThrottleInput::LeftStick);
  CHECK(Mapping::fromCode(11010, m) && m.throttle == ThrottleInput::RightStick);
  CHECK(Mapping::fromCode(21010, m) && m.throttle == ThrottleInput::Triggers);
  CHECK(!Mapping::fromCode(21030, m));  // the trigger throttle with LT as the enable button
  CHECK(!Mapping::fromCode(31010, m));  // A / X throttle with A resuming
  CHECK(!Mapping::fromCode(34011, m));  // A / X throttle with A stopping
  CHECK(Mapping::fromCode(34010, m) && m.throttle == ThrottleInput::AX && m.resume == ResumeButton::Menu);
  CHECK(!Mapping::fromCode(41010, m) && !Mapping::fromCode(34144, m));
  {
    Pad p;
    p.ly = 40; p.ry = -30; p.rt = 80; p.lt = 20;
    Mapping t;
    CHECK(Mapping::fromCode(1010, t) && t.throttlePct(p) == 40);
    CHECK(Mapping::fromCode(11010, t) && t.throttlePct(p) == -30);
    CHECK(Mapping::fromCode(21010, t) && t.throttlePct(p) == 60);
    CHECK(Mapping::fromCode(34010, t) && t.throttlePct(p) == 0);
    p.a = true;
    CHECK(t.throttlePct(p) == 100);
    p.x = true;
    CHECK(t.throttlePct(p) == 0);  // both: nothing
    p.a = false;
    CHECK(t.throttlePct(p) == -100);
  }
  CHECK(Mapping::fromCode(143, m) && m.stick == SteerStick::Left && m.enable == EnableButton::RT && m.stop == StopButton::Y);
  CHECK(!Mapping::fromCode(200, m) && !Mapping::fromCode(50, m) && !Mapping::fromCode(4, m) && !Mapping::fromCode(-1, m));
  Command cmd;
  char line[32];
  frame(line, sizeof line, "M,1a2b,7,121");
  CHECK(parseCommand(line, cmd) && cmd.kind == 'M' && cmd.mapping == 121);
  Refitted j(60, 4);
  CHECK(j.loop.setMapping(121).code == Result::Ok && j.loop.mapping().code() == 121);
  CHECK(j.loop.setMapping(99).code == Result::Refused && j.loop.mapping().code() == 121);
  j.loop.setSource(Source::Xbox);
  xboxTicks(j, 20, 0);
  CHECK(j.loop.start(j.t).code == Result::Ok);
  CHECK(j.loop.setMapping(1010).code == Result::Refused);  // only with the loop OFF
  CHECK(j.loop.setMapping(121).code == Result::Ok);      // the same mapping again is fine (the bench resends it)
  char l[200];
  CHECK(loopLine(l, sizeof l, 0x1a2b, 5, j.loop, 0) > 0 && strstr(l, ",121,1,") != nullptr);
}

static void test_enable_button_gates_the_stick() {
  Refitted j(60, 4);
  j.loop.setSource(Source::Xbox);
  j.loop.setSpeed(1200);
  Pad p;  // LB (the default enable) released, stick full right
  padTicks(j, 20, p);
  CHECK(j.loop.start(j.t).code == Result::Ok);  // the request is where the wheels are, so START is allowed
  p.rx = 100;
  padTicks(j, 150, p);
  CHECK(fabsf(j.act()) <= 3.0f && j.loop.state() == State::OnTarget);  // not enabled: nothing moves
  char l[200];
  CHECK(loopLine(l, sizeof l, 1, 5, j.loop, 0) > 0 && strstr(l, ",1010,0,") != nullptr);
  p.lb = true;  // held: the stick steers
  padTicks(j, 150, p);
  CHECK(fabsf(j.act() - 60.0f) <= 8.0f);
  p.rx = -100;  // full left, then LB released half way: the wheels stop there, never toward center
  padTicks(j, 40, p);
  p.lb = false;
  padTicks(j, 5, p);
  float frozen = j.loop.pulseUs();
  padTicks(j, 200, p);
  CHECK(fabsf(j.loop.pulseUs() - frozen) <= 2.0f);
  CHECK(j.loop.state() != State::Hold && j.act() > -55.0f && j.act() < 55.0f);
  Pad still = p;  // the controller sends nothing new, but the link is up: still fresh, no HOLD
  padTicks(j, 300, still);
  CHECK(j.loop.state() != State::Hold);
}

static void test_enable_none_and_other_buttons() {
  Refitted j(60, 4);
  j.loop.setSource(Source::Xbox);
  CHECK(j.loop.setMapping(103).code == Result::Ok);  // left stick, no enable button, Y stops
  Pad p;
  padTicks(j, 20, p);
  j.loop.start(j.t);
  p.lx = 50;
  p.rx = -100;  // the right stick is not mapped
  padTicks(j, 150, p);
  CHECK(fabsf(j.act() - 50.0f) <= 8.0f);
  p.b = true;  // B is not the stop button now
  padTicks(j, 5, p);
  CHECK(j.loop.state() != State::Hold);
  p.y = true;
  padTicks(j, 5, p);
  CHECK(j.loop.state() == State::Hold && j.loop.reason() == Reason::BStop);
  CHECK(j.loop.start(j.t).code == Result::Refused);  // Y still held
  j.loop.off();
  CHECK(j.loop.setMapping(30).code == Result::Ok);  // LT enables: half pressed or more
  p = Pad();
  p.rx = 40;
  p.lt = 49;
  padTicks(j, 5, p);
  CHECK(!j.loop.controllerEnabled());
  p.lt = 50;
  padTicks(j, 5, p);
  CHECK(j.loop.controllerEnabled() && j.loop.requested() == 40.0f);
}


// D21: a resume button restarts from HOLD like START: from where the servo is, never toward center.
static void test_resume_button_clears_a_hold() {
  Refitted j(60, 4);
  j.loop.setSource(Source::Xbox);
  Pad p;
  p.lb = true;
  padTicks(j, 20, p);
  CHECK(j.loop.start(j.t).code == Result::Ok);
  p.rx = 40;
  padTicks(j, 100, p);
  p.b = true;  // stop
  padTicks(j, 3, p);
  CHECK(j.loop.state() == State::Hold);
  float held = j.loop.pulseUs();
  p.a = true;  // resume while B is still held: refused
  padTicks(j, 3, p);
  CHECK(j.loop.state() == State::Hold && j.loop.resumeCount() == 1 && strstr(j.loop.resumeResult(), "REFUSED"));
  p.a = false;
  p.b = false;
  p.lb = false;
  padTicks(j, 3, p);
  p.a = true;  // enable released: refused
  padTicks(j, 3, p);
  CHECK(j.loop.state() == State::Hold && j.loop.resumeCount() == 2);
  p.a = false;
  p.lb = true;
  padTicks(j, 3, p);
  CHECK(j.loop.pulseUs() == held);
  p.a = true;  // A with LB held: running again from the held pulse
  j.loop.controllerInput(j.t + 10, p);
  CHECK((j.loop.state() == State::OnTarget || j.loop.state() == State::Tracking) && j.loop.pulseUs() == held && strncmp(j.loop.resumeResult(), "OK", 2) == 0);
  padTicks(j, 100, p);  // A held down: one resume per press
  CHECK(j.loop.resumeCount() == 3 && fabsf(j.act() - 40.0f) <= 8.0f);
  j.loop.off();  // OFF is not a hold: A does nothing
  p.a = false;
  padTicks(j, 3, p);
  p.a = true;
  padTicks(j, 3, p);
  CHECK(j.loop.state() == State::Off && j.loop.resumeCount() == 3);
  Refitted k(60, 4);  // resume none: A does nothing even in HOLD
  k.loop.setSource(Source::Xbox);
  CHECK(k.loop.setMapping(10).code == Result::Ok);
  p = Pad();
  p.lb = true;
  padTicks(k, 20, p);
  CHECK(k.loop.start(k.t).code == Result::Ok);
  p.b = true;
  padTicks(k, 3, p);
  p.b = false;
  padTicks(k, 3, p);
  p.a = true;
  padTicks(k, 3, p);
  CHECK(k.loop.state() == State::Hold && k.loop.resumeCount() == 0);
}


// D31: a worn pot track spikes (seen at the left end, 19:41 to 19:49): spikes neither trip a fault nor move the
// servo; a broken wire still holds within about 50 ms, the servo not moved meanwhile.
static void test_pot_spikes_are_not_faults() {
  Refitted j(60, 4);
  j.loop.setSpeed(1200);
  j.steer(0, 0.2f);
  j.loop.start(j.t);
  j.steer(-60, 2);
  float p = j.loop.pulseUs();
  for (int k = 0; k < 200; ++k) {  // 2 s with a spike every 7th period: 1 or 2 periods of +-250 counts
    j.spike = (k % 7 == 0 || k % 7 == 1) ? (k % 14 < 7 ? 250.0f : -250.0f) : 0.0f;
    j.tick();
  }
  j.spike = 0;
  CHECK(j.loop.state() != State::Hold);
  CHECK(fabsf(j.loop.pulseUs() - p) <= 15.0f);  // the spikes did not drive the servo around
  float held = j.loop.pulseUs();
  for (int i = 1; i <= 8; ++i) {  // now the wire breaks: the rail
    j.t += 10;
    j.loop.linkSeen(j.t);
    j.loop.step(j.t, rawAt(j.up, j.req), 4095);
  }
  CHECK(j.loop.state() == State::Hold && j.loop.reason() == Reason::LowerInvalid);
  CHECK(fabsf(j.loop.pulseUs() - held) <= 1.0f);  // held, not moved while the fault was being confirmed
}

// D33: the pulse window's ends are settable, each as us from the center toward its side.
static void test_window_ends_are_settable() {
  Refitted j(60, 4);
  CHECK(j.loop.endReach(+1) == 380 && j.loop.endReach(-1) == 380);  // linkageConfig: 1120..1880 us, dir -1 (D37)
  CHECK(j.loop.setEnd(+1, 99).code == Result::Refused && j.loop.setEnd(-1, 501).code == Result::Refused);
  CHECK(j.loop.setEnd(+1, 400).code == Result::Ok);  // right is the shorter pulse with dir -1
  CHECK(j.loop.config().minUs == 1100 && j.loop.config().maxUs == 1880);
  CHECK(j.loop.setEnd(-1, 250).code == Result::Ok);
  CHECK(j.loop.config().minUs == 1100 && j.loop.config().maxUs == 1750 && j.loop.endReach(-1) == 250);
  // Narrowed: at full request the pulse stops at the new end (the window end is a backup: a stall there eases off).
  j.loop.setTravel(100);
  CHECK(j.loop.setEnd(-1, 150).code == Result::Ok);
  CHECK(j.loop.start(j.t).code == Result::Ok);
  auto most = [&j](float target, int ticks) {
    float hi = 0, from = j.req;
    for (int i = 1; i <= ticks; ++i) {
      j.req = i <= 30 ? from + (target - from) * i / 30 : target;  // the steering wheel turned over 0.3 s
      j.tick();
      if (j.loop.pulseUs() > hi) hi = j.loop.pulseUs();
    }
    return hi;
  };
  float narrow = most(-100, 150);
  CHECK(narrow <= 1650.0f + 0.01f && narrow >= 1645.0f && j.loop.atLimit());
  // Narrowing past where the servo is driven now is refused (the pulse would jump); widening is taken at once.
  float before = j.loop.pulseUs();
  CHECK(before > 1600.0f);  // eased off the end, still well left
  Result r = j.loop.setEnd(-1, (int32_t)(before - 1500) - 10);
  CHECK(r.code == Result::Refused && strstr(r.msg, "beyond") != nullptr && j.loop.config().maxUs == 1650);
  CHECK(j.loop.pulseUs() == before);
  CHECK(j.loop.setEnd(-1, 300).code == Result::Ok && j.loop.config().maxUs == 1800);
  most(0, 300);
  float wide = most(-100, 150);
  CHECK(wide > 1750.0f && wide <= 1800.0f + 0.01f);  // further left with the wider end
  // With the loop OFF any end in range is taken; the jog range follows the window.
  j.loop.off();
  CHECK(j.loop.setEnd(-1, 100).code == Result::Ok && j.loop.config().maxUs == 1600);
  CHECK(j.loop.setEnd(+1, 500).code == Result::Ok && j.loop.config().minUs == 1000);
  // On the wire: Y right, Z left; both ends in the L line.
  Command cmd;
  char v[32];
  frame(v, sizeof v, "Y,1a2b,9,420");
  CHECK(parseCommand(v, cmd) && cmd.kind == 'Y' && cmd.endUs == 420);
  frame(v, sizeof v, "Z,1a2b,10,280");
  CHECK(parseCommand(v, cmd) && cmd.kind == 'Z' && cmd.endUs == 280);
  frame(v, sizeof v, "Z,1a2b,10");
  CHECK(!parseCommand(v, cmd));
  char l[200];
  CHECK(loopLine(l, sizeof l, 0x1a2b, 5, j.loop, 0) > 0 && strstr(l, ",500,100,-*") != nullptr);
}

// D35: a sweep of 10 us jogs every 0.75 s, after a reversal, with the linkage's slop and a noisy pot reading, must not
// stop in the slop (owner, 2026-11-22: the right sweep stopped after 30 to 40 us with the wheels never moving).
static float sweepJogs(Refitted &j, int side, int maxJogs, int *jogs) {
  int n = 0;
  for (; n < maxJogs; ++n) {
    Result r = j.loop.jog(side * 10, j.t);
    if (r.code != Result::Ok) break;
    for (int k = 0; k < 75; ++k) j.tick();
    if (j.loop.reason() == Reason::Stall) break;
  }
  if (jogs) *jogs = n;
  return j.counts();
}
static void test_sweep_through_slop_with_a_noisy_pot() {
  for (int noise : {4, 10, 16}) {
    Refitted j(100, noise);  // 100 us of play: worn
    j.horn = j.wheel = 1500 - 50;  // the horn at the left side of the play: a right push takes up 100 us first
    for (int i = 0; i < 50; ++i) j.tick();
    int jogs = 0;
    float raw = sweepJogs(j, +1, 80, &jogs);
    // Right: the wheels reach the calibrated lock's margin (raw 1891) or close to it, never stopped in the play.
    CHECK(raw < 1866.0f + 60.0f);
    if (!(raw < 1866.0f + 60.0f)) printf("  noise %d: stopped at raw %.0f after %d jogs, pulse %.0f\n", noise, raw, jogs, j.loop.pulseUs());
    j.loop.off();
  }
  // A real obstacle is still a stop: the wheels blocked 40 counts right of center.
  Refitted j(100, 10);
  j.blockRaw = 2305 - 40;
  for (int i = 0; i < 50; ++i) j.tick();
  int jogs = 0;
  sweepJogs(j, +1, 80, &jogs);
  CHECK(j.loop.reason() == Reason::Stall && jogs < 30);
  CHECK(j.overPush() <= 60.0f);  // the servo eased off: not left pushing hard against the obstacle
}

// Feature 009 D7: the View button toggles the source, WHEEL <-> XBOX, at any time but jogging; nothing jumps.
static void viewPress(Refitted &j, Pad p) {  // one press and release of View, the rest of the pad as given
  p.view = true;
  padTicks(j, 3, p);
  p.view = false;
  padTicks(j, 3, p);
}
static void test_view_toggles_the_source() {
  Refitted j(60, 4);
  CHECK(j.loop.toggleSource(j.t).code == Result::Refused && j.loop.source() == Source::Wheel);  // no controller
  Pad p;
  viewPress(j, p);
  CHECK(j.loop.source() == Source::Xbox && j.loop.viewCount() == 1 && strncmp(j.loop.viewResult(), "OK", 2) == 0);
  CHECK(!j.loop.pulsing());  // toggling never starts anything
  p.view = true;  // held down: one toggle per press
  padTicks(j, 100, p);
  CHECK(j.loop.source() == Source::Wheel && j.loop.viewCount() == 2);
  CHECK(!j.loop.pickupPending());  // OFF: START from OFF already needs both centered
  p.view = false;
  padTicks(j, 3, p);
  char l[200];
  CHECK(loopLine(l, sizeof l, 1, 5, j.loop, 0) > 0 && strstr(l, ",-*") != nullptr);
}

static void test_view_to_xbox_while_steering_holds_until_lb() {
  Refitted j(60, 4);
  j.loop.setSpeed(2000);
  Pad p;  // LB released, the stick full left
  padTicks(j, 20, p);
  CHECK(j.loop.start(j.t).code == Result::Ok);
  for (int i = 0; i < 30; ++i) { j.req = i; j.loop.controllerInput(j.t + 10, p); j.tick(); }
  padTicks(j, 150, p);
  CHECK(fabsf(j.act() - 30.0f) <= 8.0f);  // the steering wheel steered to 30 % right
  float at = j.act();
  p.rx = -100;
  viewPress(j, p);
  CHECK(j.loop.source() == Source::Xbox && j.loop.state() != State::Hold);
  padTicks(j, 150, p);
  CHECK(fabsf(j.act() - at) <= 4.0f);  // the wheels stay where they are
  j.req = -50;                          // the steering wheel moves nothing now
  padTicks(j, 150, p);
  CHECK(fabsf(j.act() - at) <= 4.0f);
  p.lb = true;
  p.rx = -40;
  padTicks(j, 200, p);
  CHECK(fabsf(j.act() + 40.0f) <= 8.0f);  // LB held: the stick steers
  CHECK(j.loop.stallCount() == 0);
}

static void test_view_back_to_the_wheel_needs_pickup() {
  Refitted j(60, 4);
  j.loop.setSpeed(2000);
  Pad p;
  p.lb = true;
  viewPress(j, p);  // XBOX, from OFF
  CHECK(j.loop.start(j.t).code == Result::Ok);
  p.rx = -40;
  padTicks(j, 200, p);
  CHECK(fabsf(j.act() + 40.0f) <= 8.0f);
  float at = j.act();
  j.req = 30;  // the steering wheel is 70 % right of the wheels
  padTicks(j, 10, p);
  viewPress(j, p);
  CHECK(j.loop.source() == Source::Wheel && j.loop.pickupPending() && j.loop.pickupTurn() == -1);
  char l[200];
  CHECK(loopLine(l, sizeof l, 1, 5, j.loop, 0) > 0 && strstr(l, ",L*") != nullptr);
  padTicks(j, 150, p);
  CHECK(fabsf(j.act() - at) <= 4.0f && j.loop.state() != State::Hold);  // nothing slews toward the steering wheel
  j.req = 60;  // turned the wrong way: still nothing
  padTicks(j, 100, p);
  CHECK(fabsf(j.act() - at) <= 4.0f && j.loop.pickupPending());
  // Turned left slowly through the wheels' position: it takes over there, without a jump.
  float worstErr = 0;
  for (int i = 0; i < 200 && j.loop.pickupPending(); ++i) { j.req = 60 - i; j.loop.controllerInput(j.t + 10, p); j.tick(); }
  CHECK(!j.loop.pickupPending() && j.loop.pickupCount() == 1);
  CHECK(fabsf(j.loop.error()) <= 3.0f + 2.0f);
  CHECK(loopLine(l, sizeof l, 1, 5, j.loop, 0) > 0 && strstr(l, ",-*") != nullptr);
  for (int i = 0; i < 30; ++i) {  // then the wheels follow the steering wheel to 10 % right
    j.req = at + (10.0f - at) * i / 30;
    j.loop.controllerInput(j.t + 10, p);
    j.tick();
    if (fabsf(j.loop.error()) > worstErr) worstErr = fabsf(j.loop.error());
  }
  padTicks(j, 150, p);
  CHECK(fabsf(j.act() - 10.0f) <= 8.0f && j.loop.state() != State::Hold);
  CHECK(j.loop.stallCount() == 0);
  p.rx = 80;  // the stick no longer steers
  padTicks(j, 100, p);
  CHECK(fabsf(j.act() - 10.0f) <= 8.0f);
}

static void test_view_refusals_hold_and_off() {
  Refitted j(60, 4);
  Pad p;
  padTicks(j, 20, p);
  CHECK(j.loop.jog(+10, j.t).code == Result::Ok && j.loop.state() == State::Manual);
  viewPress(j, p);  // jogging: refused, the source stays
  CHECK(j.loop.source() == Source::Wheel && strncmp(j.loop.viewResult(), "REFUSED", 7) == 0);
  j.loop.off();
  p.lb = true;
  viewPress(j, p);
  CHECK(j.loop.source() == Source::Xbox);
  CHECK(j.loop.start(j.t).code == Result::Ok);
  for (int i = 0; i < 50; ++i) {  // the steering-wheel pot unplugged (reads the rail): View back to it is refused
    j.loop.controllerInput(j.t + 10, p);
    j.t += 10;
    j.loop.linkSeen(j.t);
    j.loop.step(j.t, 4095, j.counts());
  }
  p.view = true;
  j.loop.controllerInput(j.t + 10, p);
  CHECK(j.loop.source() == Source::Xbox && strstr(j.loop.viewResult(), "invalid") != nullptr);
  CHECK(j.loop.state() != State::Hold);  // XBOX keeps steering
  p.view = false;
  j.loop.controllerInput(j.t + 10, p);
  padTicks(j, 50, p);  // plugged back in, steering wheel at center
  // HOLD: View back to the wheel is pending pickup; it does not complete in HOLD, and START keeps the wheels put.
  p.rx = 40;
  padTicks(j, 200, p);
  float at = j.act();
  CHECK(at > 30.0f);
  j.loop.hold();
  viewPress(j, p);
  CHECK(j.loop.source() == Source::Wheel && j.loop.pickupPending());
  j.req = at;  // matched while held: not taken over yet
  padTicks(j, 20, p);
  CHECK(j.loop.pickupPending());
  j.req = -30;  // then turned away before the resume
  padTicks(j, 20, p);
  CHECK(j.loop.start(j.t).code == Result::Ok);
  padTicks(j, 150, p);
  CHECK(fabsf(j.act() - at) <= 4.0f && j.loop.pickupPending());
  j.loop.off();
  CHECK(!j.loop.pickupPending());
}

// D36: from the right end, a left sweep first takes up the reversal slop (60 to 100 us) at the pot's worn spot, where the
// reading jumps by about +-20 counts (+-40 in single 10 ms periods). Noise must never count as the wheels following, or
// the slop is taken as gone and the sweep stops in it (owner, 2026-11-22: stopped 60 us into the reversal).
static uint32_t lcg = 12345;
static float spikeNoise(int amp) {
  lcg = lcg * 1103515245u + 12345u;
  return amp ? (float)((int)((lcg >> 16) % (uint32_t)(2 * amp + 1)) - amp) : 0.0f;
}
static float sweepNoisy(Refitted &j, int side, int step, int amp, int maxJogs, int *jogs) {
  int n = 0;
  for (; n < maxJogs; ++n) {
    if (j.loop.jog(side * step, j.t).code != Result::Ok) break;
    for (int k = 0; k < 75; ++k) { j.spike = spikeNoise(amp); j.tick(); }
    if (j.loop.reason() == Reason::Stall) break;
  }
  j.spike = 0;
  if (jogs) *jogs = n;
  return j.counts();
}
static void test_reversal_from_the_right_end_through_slop_at_a_worn_spot() {
  for (int amp : {20, 40}) {
    lcg = 12345u + (uint32_t)amp;
    Refitted j(100, 4);
    j.loop.setEnd(+1, 480);  // the right end the owner set (1020 us)
    int jogs = 0;
    sweepNoisy(j, +1, 10, 0, 80, &jogs);  // right to the jog range end, quietly
    float right = j.counts();
    CHECK(right < 1990.0f);
    float raw = sweepNoisy(j, -1, 10, amp, 120, &jogs);  // then left, through the slop, with the worn spot's noise
    CHECK(raw > 2305.0f + 150.0f);  // well past center to the left: never stopped in the reversal slop
    if (!(raw > 2455.0f)) printf("  amp %d: left sweep stopped at raw %.0f after %d jogs, pulse %.0f\n", amp, raw, jogs, j.loop.pulseUs());
    j.loop.off();
  }
}

// D37: the owner's 380 / 380 ends (1120..1880 us). In simulation the wider left end no longer clamps a fast full swing,
// so the pulse overshoots and creeps back: a full +-60 % swing settles in up to about 3.2 s (0.8 to 2.0 s on the old
// window), never with a stall. The owner drives at 380 / 380 and speed 2000 and finds it good.
static void test_full_swings_on_the_380_ends() {
  for (int speed : {300, 1200, 2000})
    for (float play : {60.0f, 100.0f}) {
      Refitted j(play, play > 60 ? 10 : 4);
      CHECK(j.loop.endReach(+1) == 380 && j.loop.endReach(-1) == 380);
      j.loop.setSpeed(speed);
      CHECK(j.loop.start(j.t).code == Result::Ok);
      j.steer(-60, 6);
      float right = j.steer(60, 6), left = j.steer(-60, 6);
      CHECK(right > 0 && right <= 3.5f);
      CHECK(left > 0 && left <= 3.5f);
      CHECK(j.loop.stallCount() == 0);
      CHECK(j.loop.state() == State::OnTarget);
    }
}

// Feature 009 D8: the parent takes over mid-swing (the kid steering wildly) and the kid's steering wheel does nothing.
static void test_parent_takeover_mid_swing() {
  Refitted j(60, 4);
  j.loop.setSpeed(2000);
  Pad p;
  padTicks(j, 20, p);
  CHECK(j.loop.start(j.t).code == Result::Ok);
  for (int i = 0; i < 37; ++i) {  // the kid swings the wheel from center toward full left, fast
    j.req = -(float)i * 2.5f;
    j.loop.controllerInput(j.t + 10, p);
    j.tick();
  }
  p.view = true;  // the parent presses View mid-swing
  j.loop.controllerInput(j.t + 10, p);
  CHECK(j.loop.source() == Source::Xbox);
  float pulseAt = j.loop.pulseUs();
  p.view = false;
  float worst = 0;
  for (int i = 0; i < 300; ++i) {  // the kid keeps swinging lock to lock: nothing follows
    j.req = (i / 40) % 2 ? 90.0f : -90.0f;
    j.loop.controllerInput(j.t + 10, p);
    j.tick();
    float d = fabsf(j.loop.pulseUs() - pulseAt);
    if (d > worst) worst = d;
  }
  CHECK(worst <= 40.0f);  // the pulse stopped where it was going (at most the last period's step and settling)
  CHECK(j.loop.state() != State::Hold && j.loop.stallCount() == 0);
  float at = j.act();
  p.lb = true;  // the parent steers back to straight with LB and the stick
  p.rx = 0;
  padTicks(j, 200, p);
  CHECK(fabsf(j.act()) <= 8.0f && fabsf(at) > 15.0f);
}

static void test_crowpanel_source_on_the_fly() {
  Refitted j(60, 4);
  padTicks(j, 20, Pad());
  CHECK(j.loop.start(j.t).code == Result::Ok);
  Refitted k(60, 4);  // no controller ever heard: Xbox with the servo driven is refused
  CHECK(k.loop.start(k.t).code == Result::Ok);
  CHECK(k.loop.setSource(Source::Xbox, k.t).code == Result::Refused && k.loop.source() == Source::Wheel);
  CHECK(j.loop.setSource(Source::Xbox, j.t + 10).code == Result::Ok && j.loop.pulsing());
  CHECK(j.loop.setSource(Source::Xbox, j.t + 10).code == Result::Ok);  // the same again: nothing changes
  CHECK(j.loop.setSource(Source::Wheel, j.t + 10).code == Result::Ok && j.loop.pickupPending());
  j.loop.off();
  CHECK(j.loop.jog(+10, j.t).code == Result::Ok);
  CHECK(j.loop.setSource(Source::Xbox, j.t).code == Result::Refused);  // jogging
}

// ---- Feature 010 D28 (review item 0003): the mall outing, 2026-11-23 -------------------------------------
// Four LOWER_INVALID holds at or near the left lock. Calibration L#20 (left 2340, center 2081, right 1590): the center
// was recaptured at 18:51 (from 1994), which shrank the old margin (20 % of the left half) to 52 counts, so 2392 was
// "invalid"; the wheels reached 2401..2422 under the servo and 2461..2511 by hand. D28: the margin is 20 % of the full
// span in counts (150 here: 1440..2490), the same on both sides and unchanged by a center recapture.
// What B1 passes to the propulsion core as loopRunning (src/main.cpp: Tracking or OnTarget).
static bool steering(const Loop &l) { return l.state() == State::Tracking || l.state() == State::OnTarget; }
static Cal outingUpper() { Cal c; c.left = 718; c.center = 1162; c.right = 1749; return c; }
static Cal outingLower() { Cal c; c.left = 2340; c.center = 2081; c.right = 1590; return c; }

// Lower readings logged on 2026-11-23 (calibration U#12/L#20) around each LOWER_INVALID HOLD, from 3 s before to
// 1.5 s after it: {ms from the window start, raw}. The 21:07 window was the wheels moved by hand, XBOX enable released.
static const int kOuting185819[][2] = {{0, 2342}, {53, 2346}, {104, 2348}, {154, 2344}, {210, 2341}, {262, 2350}, {313, 2352}, {387, 2351}, {426, 2350}, {479, 2348}, {533, 2351}, {589, 2332}, {642, 2300}, {703, 2232}, {751, 2172}, {812, 2124}, {869, 2079}, {924, 2029}, {969, 2014}, {1030, 2009}, {1080, 2007}, {1160, 2003}, {1210, 2004}, {1263, 1998}, {1319, 2005}, {1391, 2001}, {1434, 2004}, {1487, 2012}, {1532, 2019}, {1585, 2034}, {1635, 2038}, {1694, 2056}, {1744, 2062}, {1803, 2068}, {1873, 2074}, {1914, 2080}, {1968, 2083}, {2024, 2083}, {2077, 2083}, {2153, 2086}, {2204, 2088}, {2254, 2095}, {2307, 2092}, {2357, 2094}, {2429, 2105}, {2481, 2114}, {2524, 2118}, {2577, 2130}, {2628, 2177}, {2689, 2236}, {2737, 2279}, {2798, 2326}, {2849, 2357}, {2949, 2387}, {2991, 2403}, {3042, 2406}, {3089, 2401}, {3164, 2406}, {3209, 2400}, {3297, 2401}, {3347, 2395}, {3431, 2387}, {3475, 2377}, {3530, 2382}, {3573, 2371}, {3639, 2376}, {3686, 2375}, {3771, 2380}, {3824, 2374}, {3880, 2379}, {3951, 2379}, {3998, 2371}, {4049, 2375}, {4136, 2367}, {4186, 2379}, {4239, 2377}, {4290, 2376}, {4348, 2372}, {4393, 2375}, {4470, 2377}};
static const int kOuting210734[][2] = {{0, 2289}, {50, 2292}, {108, 2287}, {183, 2289}, {225, 2290}, {270, 2291}, {329, 2290}, {379, 2286}, {440, 2291}, {488, 2286}, {549, 2290}, {596, 2288}, {672, 2286}, {703, 2291}, {796, 2287}, {835, 2288}, {880, 2290}, {933, 2289}, {989, 2285}, {1041, 2286}, {1097, 2288}, {1150, 2289}, {1228, 2285}, {1269, 2285}, {1313, 2287}, {1366, 2289}, {1417, 2285}, {1470, 2286}, {1525, 2289}, {1578, 2288}, {1634, 2288}, {1706, 2287}, {1750, 2287}, {1800, 2281}, {1852, 2213}, {1905, 2154}, {1961, 2150}, {2014, 2154}, {2090, 2152}, {2122, 2116}, {2193, 2110}, {2267, 2113}, {2304, 2115}, {2354, 2145}, {2408, 2200}, {2463, 2246}, {2516, 2300}, {2566, 2344}, {2619, 2384}, {2675, 2386}, {2748, 2384}, {2800, 2389}, {2840, 2386}, {2885, 2389}, {2943, 2388}, {2994, 2389}, {3056, 2393}, {3104, 2394}, {3160, 2394}, {3233, 2396}, {3277, 2392}, {3318, 2397}, {3380, 2394}, {3427, 2397}, {3484, 2396}, {3537, 2397}, {3595, 2396}, {3641, 2400}, {3699, 2396}, {3759, 2399}, {3814, 2397}, {3858, 2398}, {3923, 2395}, {3968, 2397}, {4027, 2398}, {4072, 2398}, {4154, 2396}, {4181, 2397}, {4282, 2399}, {4321, 2399}, {4368, 2398}, {4419, 2396}, {4472, 2397}};
static const int kOuting211036[][2] = {{0, 2081}, {53, 2084}, {103, 2083}, {162, 2084}, {212, 2082}, {271, 2080}, {337, 2084}, {385, 2105}, {432, 2143}, {494, 2189}, {541, 2224}, {603, 2242}, {651, 2246}, {712, 2250}, {762, 2251}, {860, 2261}, {899, 2264}, {947, 2270}, {997, 2281}, {1050, 2276}, {1101, 2282}, {1154, 2302}, {1205, 2300}, {1265, 2308}, {1338, 2311}, {1384, 2321}, {1428, 2318}, {1487, 2325}, {1538, 2320}, {1597, 2315}, {1648, 2321}, {1707, 2319}, {1760, 2330}, {1856, 2336}, {1897, 2335}, {1943, 2326}, {1996, 2330}, {2047, 2322}, {2099, 2326}, {2152, 2323}, {2203, 2325}, {2259, 2324}, {2311, 2324}, {2383, 2319}, {2424, 2319}, {2483, 2333}, {2528, 2330}, {2592, 2336}, {2637, 2332}, {2703, 2336}, {2751, 2373}, {2828, 2346}, {2859, 2351}, {2944, 2377}, {2986, 2461}, {3044, 2443}, {3090, 2422}, {3162, 2417}, {3209, 2404}, {3278, 2404}, {3331, 2405}, {3430, 2416}, {3474, 2418}, {3520, 2427}, {3568, 2418}, {3642, 2378}, {3688, 2364}, {3775, 2366}, {3825, 2363}, {3904, 2367}, {3946, 2371}, {4000, 2375}, {4045, 2375}, {4119, 2373}, {4170, 2372}, {4246, 2371}, {4299, 2371}, {4380, 2370}, {4426, 2371}, {4479, 2375}};
static const int kOuting211045[][2] = {{0, 1787}, {54, 1791}, {115, 1791}, {163, 1776}, {214, 1774}, {278, 1759}, {328, 1752}, {393, 1749}, {437, 1749}, {495, 1750}, {550, 1748}, {624, 1748}, {677, 1756}, {728, 1747}, {780, 1735}, {831, 1763}, {884, 1764}, {955, 1752}, {997, 1723}, {1050, 1737}, {1103, 1747}, {1161, 1761}, {1211, 1790}, {1272, 1819}, {1320, 1829}, {1381, 1879}, {1432, 1905}, {1517, 1941}, {1539, 1984}, {1615, 2040}, {1666, 2100}, {1719, 2162}, {1769, 2216}, {1822, 2275}, {1873, 2298}, {1957, 2308}, {1998, 2334}, {2051, 2336}, {2101, 2338}, {2166, 2335}, {2214, 2341}, {2276, 2343}, {2324, 2342}, {2403, 2331}, {2431, 2346}, {2516, 2348}, {2541, 2344}, {2615, 2342}, {2668, 2341}, {2719, 2336}, {2771, 2343}, {2822, 2340}, {2875, 2350}, {2956, 2397}, {3000, 2405}, {3057, 2346}, {3105, 2374}, {3190, 2394}, {3240, 2375}, {3298, 2378}, {3343, 2372}, {3418, 2384}, {3478, 2384}, {3568, 2381}, {3587, 2386}, {3661, 2386}, {3714, 2386}, {3776, 2386}, {3823, 2384}, {3897, 2386}, {3943, 2388}, {4048, 2388}, {4090, 2387}, {4148, 2388}, {4188, 2389}, {4235, 2393}, {4286, 2397}, {4344, 2385}, {4395, 2382}, {4453, 2349}};

static void test_d28_band_in_counts() {
  Cal l = outingLower();
  CHECK(inBand(l, 2422, 20.0f) && inBand(l, 2461, 20.0f));  // the wheels at the left lock (servo, then servo + play)
  CHECK(inBand(l, 2490, 20.0f) && !inBand(l, 2491, 20.0f));  // 20 % of the 750-count span past the captured left
  CHECK(inBand(l, 1440, 20.0f) && !inBand(l, 1439, 20.0f));  // and the same width past the captured right
  CHECK(!inBand(l, 0, 20.0f) && !inBand(l, 4095, 20.0f) && !inBand(l, 2600, 20.0f));  // rails; a slipped sensor
  CHECK(position(l, 2422) < -120.0f && position(l, 2401) < -120.0f);  // what the old rule (half-range %) held on
  Cal before = l;
  before.center = 1994;  // calibration #19, before the 18:51 center recapture: the band does not move
  int differ = 0;
  for (int r = 1200; r <= 2800; ++r) differ += inBand(l, (float)r, 20.0f) != inBand(before, (float)r, 20.0f);
  CHECK(differ == 0);
  Cal up = outingUpper();  // the upper sensor follows the same rule: 20 % of 1031 counts
  CHECK(inBand(up, 718 - 206, 20.0f) && !inBand(up, 718 - 207, 20.0f));
  CHECK(inBand(up, 1749 + 206, 20.0f) && !inBand(up, 1749 + 207, 20.0f));
}

// Each logged window, replayed every 10 ms (linear between the ~50 ms log samples) into a running loop on the XBOX
// source with the enable button released, as at 21:07 (the wheels stay where they are; the loop only watches).
static void test_d28_outing_windows_replay() {
  struct W { const int (*s)[2]; int n; } ws[] = {
      {kOuting185819, (int)(sizeof kOuting185819 / sizeof kOuting185819[0])},
      {kOuting210734, (int)(sizeof kOuting210734 / sizeof kOuting210734[0])},
      {kOuting211036, (int)(sizeof kOuting211036 / sizeof kOuting211036[0])},
      {kOuting211045, (int)(sizeof kOuting211045 / sizeof kOuting211045[0])}};
  for (const W &w : ws) {
    Loop loop(linkageConfig());
    loop.loadCal(outingUpper(), outingLower(), 20);
    loop.setEnd(+1, 410);
    loop.setEnd(-1, 310);
    loop.setSource(Source::Xbox);
    uint32_t t = 0;
    Pad idle;  // stick centered, enable released
    for (int i = 0; i < 20; ++i) {
      t += 10;
      loop.controllerInput(t, idle);
      loop.linkSeen(t);
      loop.step(t, (float)outingUpper().center, 2081.0f);  // straight ahead: READY needs the stick and wheels centered
    }
    CHECK(loop.start(t).code == Result::Ok);
    bool held = false, everBad = false;
    for (int j = 1; j <= 100; ++j) {  // then 1 s to where the window begins, the loop watching (enable released)
      t += 10;
      loop.controllerInput(t, idle);
      loop.linkSeen(t);
      loop.step(t, (float)outingUpper().center, 2081.0f + (float)(w.s[0][1] - 2081) * (float)j / 100.0f);
      held = held || loop.state() == State::Hold;
    }
    float minPct = 0;
    for (int k = 1; k < w.n; ++k) {
      int dt = w.s[k][0] - w.s[k - 1][0], steps = dt / 10 > 0 ? dt / 10 : 1;
      for (int j = 1; j <= steps; ++j) {
        float raw = (float)w.s[k - 1][1] + (float)(w.s[k][1] - w.s[k - 1][1]) * (float)j / (float)steps;
        t += 10;
        loop.controllerInput(t, idle);
        loop.linkSeen(t);
        loop.step(t, (float)outingUpper().center, raw);
        held = held || loop.state() == State::Hold;
        everBad = everBad || !loop.lowerOk();
        float p = position(outingLower(), raw);
        if (p < minPct) minPct = p;
      }
    }
    CHECK(minPct < -120.0f);  // each window went past where the old rule held
    CHECK(!held && !everBad && steering(loop));
  }
}

// The outing's settings on a simulated Jeep: ends RIGHT 410 / LEFT 310 us (1090..1810), 2000 us/s, travel 100 %, XBOX.
// Straight (2081) at 1500 us, 1.0 count per us left and 0.96 right, 60 us of play; the left lock at 2461 counts.
struct Outing {
  Cal up = outingUpper(), lo = outingLower();
  Loop loop;
  float horn = 1500, wheel = 1500, play = 60, lockLeft = 2461, lockRight = 1650;
  float shove = 0;     // counts: an outside force (a bump, a hand) holds the wheels here while nonzero
  float forceRaw = 0;  // a faulty sensor: the reading is this while nonzero, wherever the wheels are
  float minAct = 0;
  bool everHeld = false;
  int n = 0;
  uint32_t t = 0;
  Outing() : loop(linkageConfig()) {
    loop.loadCal(up, lo, 20);
    loop.setEnd(+1, 410);
    loop.setEnd(-1, 310);
    loop.setSpeed(2000);
    loop.setTravel(100);
    loop.setSource(Source::Xbox);
    run(20, 0);
  }
  float countsAt(float w) const {  // a longer pulse turns left and raises the reading
    float c = w >= 1500 ? 2081 + 1.0f * (w - 1500) : 2081 - 0.96f * (1500 - w);
    return c > lockLeft ? lockLeft : c < lockRight ? lockRight : c;
  }
  static float wheelAt(float c) { return c >= 2081 ? 1500 + (c - 2081) : 1500 - (2081 - c) / 0.96f; }
  void tick(float stick, bool enable) {
    t += 10;
    if (loop.pulsing()) horn += (loop.pulseUs() - horn) * (0.01f / 0.15f);
    float want = wheel;
    if (horn - wheel > play / 2) want = horn - play / 2;
    if (horn - wheel < -play / 2) want = horn + play / 2;
    float step = want - wheel;  // the servo moves the wheels at most 30 us-equivalent per period (about 3000 us/s)
    wheel = wheelAt(countsAt(wheel + (step > 30 ? 30 : step < -30 ? -30 : step)));
    if (shove > 0) wheel = wheelAt(shove);
    Pad p;
    p.rx = stick;
    p.lb = enable;
    loop.controllerInput(t, p);
    loop.linkSeen(t);
    ++n;
    float raw = forceRaw > 0 ? forceRaw : countsAt(wheel) + (float)(((n * 7) % 9 - 4) * 4) / 4.0f;
    loop.step(t, (float)up.center, raw);
    everHeld = everHeld || loop.state() == State::Hold;
    if (forceRaw <= 0 && position(lo, raw) < minAct) minAct = position(lo, raw);
  }
  void run(int periods, float stick, bool enable = true) {
    for (int i = 0; i < periods; ++i) tick(stick, enable);
  }
  float act() const { return position(lo, countsAt(wheel)); }
};

// Full left and back to center, twenty times; every other time the wheels are shoved to the lock (2461) at full left.
static void test_d28_full_left_and_back_repeats() {
  Outing o;
  CHECK(o.loop.start(o.t).code == Result::Ok);
  o.run(150, 0);
  int reachedLeft = 0, backToCenter = 0;
  for (int cycle = 0; cycle < 20; ++cycle) {
    o.run(150, -100);  // full left on the stick for 1.5 s
    if (o.act() <= -90.0f) ++reachedLeft;
    if (cycle % 2) {  // shoved to the lock in 0.15 s (the log: 2279 -> 2387 in 0.2 s), held there 0.3 s
      float from = o.countsAt(o.wheel);
      for (int k = 1; k <= 15; ++k) {
        o.shove = from + (2461 - from) * (float)k / 15.0f;
        o.run(1, -100);
      }
      o.run(30, -100);
      o.shove = 0;
      o.run(50, -100);
    }
    o.run(200, 0);  // back to center for 2 s
    if (fabsf(o.act()) <= 8.0f && steering(o.loop)) ++backToCenter;
  }
  CHECK(reachedLeft == 20 && backToCenter == 20);
  CHECK(!o.everHeld && steering(o.loop) && o.loop.lowerOk());
  CHECK(o.minAct < -140.0f);  // the old rule would have held at -120 %
}

// Genuine invalid feedback still holds, the pulse stays where it was (never toward center), and steering() goes false,
// which is what B1 passes to the propulsion core as loopRunning (src/main.cpp); test_drive covers the disarm itself.
static void test_d28_genuine_invalid_still_holds() {
  struct Case { float raw; } cases[] = {{2600}, {1300}, {4095}, {1}};  // slipped past left, past right; both rails
  for (const Case &c : cases) {
    Outing o;
    o.loop.start(o.t);
    o.run(150, -100);
    CHECK(steering(o.loop));
    float p = o.loop.pulseUs();
    o.forceRaw = c.raw;
    o.run(8, -100);
    CHECK(o.loop.state() == State::Hold && o.loop.reason() == Reason::LowerInvalid);
    CHECK(!steering(o.loop));
    CHECK(fabsf(o.loop.pulseUs() - p) <= 25.0f);  // held near where it was (at most 2 periods of tracking before the
                                                  // median confirmed), not moved toward center
    float held = o.loop.pulseUs();
    o.forceRaw = 0;
    o.run(100, -100);
    CHECK(o.loop.state() == State::Hold && o.loop.pulseUs() == held);  // latched after the reading recovers
  }
  {
    Outing o;  // READY is refused while the reading is out of band and allowed once it is back
    o.forceRaw = 2600;
    o.run(10, 0);
    CHECK(o.loop.start(o.t).code == Result::Refused);
    o.forceRaw = 0;
    o.run(10, 0);
    CHECK(o.loop.start(o.t).code == Result::Ok);
  }
  {
    Outing o;  // one or two periods out of band are a spike, not a fault (D31)
    o.loop.start(o.t);
    o.run(150, -100);
    o.forceRaw = 2600;
    o.run(2, -100);
    o.forceRaw = 0;
    o.run(50, -100);
    CHECK(!o.everHeld && steering(o.loop));
  }
}

int main() {
  test_parent_takeover_mid_swing();
  test_crowpanel_source_on_the_fly();
  test_full_swings_on_the_380_ends();
  test_reversal_from_the_right_end_through_slop_at_a_worn_spot();
  test_view_toggles_the_source();
  test_view_to_xbox_while_steering_holds_until_lb();
  test_view_back_to_the_wheel_needs_pickup();
  test_view_refusals_hold_and_off();
  test_sweep_through_slop_with_a_noisy_pot();
  test_window_ends_are_settable();
  test_calibration_rules();
  test_step1_request_right_moves_servo_right();
  test_step2_lower_pot_closes_the_loop();
  test_without_lower_movement_servo_runs_to_window_limit();
  test_step3_left_then_center();
  test_direction_setting_reverses_pulse();
  test_rate_grows_with_error_and_is_capped();
  test_start_refusals();
  test_faults_hold_last_pulse_never_center();
  test_start_from_hold_continues_without_jump();
  test_off_and_calibration_changes();
  test_progress_check_for_vehicle();
  test_closed_linkage_settles_without_hunting();
  test_vehicle_ranges_with_noise_hold_still();
  test_protocol_frames_and_gate();
  test_linkage_config_from_the_sweep();
  test_linkage_steers_with_slack_without_hunting_or_false_stalls();
  test_linkage_never_aims_at_a_lock();
  test_linkage_stall_at_an_obstacle_relieves_and_releases();
  test_linkage_stall_at_a_lock_closer_than_calibrated();
  test_linkage_wheels_that_never_move_are_a_bounded_stall();
  test_linkage_window_end_is_a_backup();
  test_linkage_hold_off_and_start_clear_a_stall();
  test_linkage_sensor_faults_still_hold_the_last_pulse();
  test_stall_reason_on_the_wire();
  test_jog_from_off_starts_where_the_servo_is();
  test_jog_straightens_the_wheels();
  test_jog_stops_at_each_lock_and_eases();
  test_jog_stays_inside_the_calibrated_locks();
  test_nudge_at_a_stop_is_bounded_and_eases_off();
  test_a_nudge_that_moves_the_wheels_clears_the_stop();
  test_jog_through_reversal_play_does_not_stop();
  test_fast_taps_at_a_stop_are_bounded();
  test_jog_refusals_and_hand_offs();
  test_jog_on_the_wire();
  test_start_from_off_takes_hold_where_the_servo_is();
  test_servo_center_for_fitting_the_horn();
  test_refitted_horn_steers_without_stalls();
  test_worn_linkage_play_is_not_a_stall();
  test_a_noisy_reading_does_not_release_a_stall();
  test_an_obstacle_mid_turn_gets_no_play_allowance();
  test_faster_loop_on_the_refitted_horn();
  test_steering_speed_is_settable_within_the_tried_range();
  test_max_travel_is_settable();
  test_steering_at_1200();
  test_steering_at_2000();
  test_xbox_source_selection_and_start();
  test_xbox_stick_steers_quickly();
  test_xbox_stale_controller_holds_never_centers();
  test_b_is_a_latching_stop();
  test_xbox_ignores_the_steering_wheel_sensor();
  test_mapping_codes_and_command();
  test_recenter_start();
  test_end_held_eases_off();
  test_noisy_pot_holds();
  test_supply_low();
  test_enable_button_gates_the_stick();
  test_enable_none_and_other_buttons();
  test_resume_button_clears_a_hold();
  test_pot_spikes_are_not_faults();
  test_d28_band_in_counts();
  test_d28_outing_windows_replay();
  test_d28_full_left_and_back_repeats();
  test_d28_genuine_invalid_still_holds();
  printf("%d checks, %d failures\n", checks, failures);
  return failures ? 1 : 0;
}
