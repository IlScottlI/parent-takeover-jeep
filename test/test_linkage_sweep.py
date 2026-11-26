"""TP-010 R5: the linkage sweep (servo on the tie rod) and its lock guard, against a simulated linkage."""

import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools" / "bench"))

from servo_console import allowed_command  # noqa: E402
from servotest import LINK_MARGIN, LinkageSweep, ServoStatus, ServoTest  # noqa: E402

LEFT, RIGHT, STRAIGHT = 2516, 1813, 2141  # R2.8a / R2.8b on the spare


class SimLinkage:
    """servo-center's rules, and front wheels that follow the spline: lower = straight + k * (pulse - 1500 - play),
    stopped by the locks. k < 0: a longer pulse turns the wheels right (the reading falls to the right)."""

    def __init__(self, k=-2.7, play_us=0, flip_after=None, start=STRAIGHT, noise=0):
        self.k, self.play, self.flip_after, self.lower = k, play_us, flip_after, start
        self.noise, self.n = noise, 0
        self.on, self.pulse, self.last, self.moves = False, None, None, 0

    def apply(self, line):
        line = line.strip()
        assert allowed_command(line) == line, line
        if line == "ENABLE CENTER":
            self.on, self.pulse, self.last = True, 1500, 1500
        elif line == "OFF":
            self.on, self.pulse = False, None
        else:
            us = int(line[5:])
            assert self.on and 0 < abs(us - self.last) <= 50, (line, self.last)
            self.pulse = self.last = us
            self.moves += 1
        if self.on:
            k = -self.k if self.flip_after is not None and self.moves > self.flip_after else self.k
            off = self.pulse - 1500
            off = 0 if abs(off) <= self.play else off - self.play * (1 if off > 0 else -1)
            self.lower = round(max(RIGHT, min(LEFT, STRAIGHT + k * off)))

    def status(self, t_ms):
        self.n += 1
        wander = (self.noise if self.n % 3 == 0 else -self.noise if self.n % 3 == 1 else 0)
        return ServoStatus(t_ms, self.on, self.pulse if self.on else None, 19000 if self.on else None, 1171,
                           self.lower + wander, 1800, self.last, True)


def run(sim, locks=(LEFT, RIGHT, STRAIGHT), max_s=600.0):
    test, sweep, now, t_ms = ServoTest(), LinkageSweep(), 10.0, 10_000
    for _ in range(6):
        now, t_ms = now + 0.2, t_ms + 200
        test.feed(sim.status(t_ms), now)
    result, text, line = sweep.start(test, now, *locks)
    if result != "OK":
        return sweep, [], [text], test
    lines, events, start, seen = [line.strip()], [], now, []
    sim.apply(line)
    while sweep.running and now - start < max_s:
        now, t_ms = now + 0.2, t_ms + 200
        test.feed(sim.status(t_ms), now)
        seen.append(sim.lower)
        ev, line = sweep.update(test, now)
        events += ev
        if line:
            lines.append(line.strip())
            sim.apply(line)
    sweep.seen = seen
    return sweep, lines, events, test


class LinkageSweepTests(unittest.TestCase):
    def assert_steps(self, lines, step=10):
        self.assertEqual(lines[0], "ENABLE CENTER")
        self.assertEqual(lines[-1], "OFF")
        last = 1500
        for line in lines[1:-1]:
            us = int(line[5:])
            self.assertEqual(abs(us - last), step, lines)
            last = us

    def test_normal_run_stays_off_the_locks_and_reports_direction(self):
        sweep, lines, events, test = run(SimLinkage(k=-2.7))
        self.assertEqual(sweep.phase, "done", events)
        self.assert_steps(lines)
        self.assertEqual(sweep.sign, -1)
        self.assertGreaterEqual(min(sweep.seen), RIGHT + LINK_MARGIN)  # never inside the margin
        self.assertLessEqual(max(sweep.seen), LEFT - LINK_MARGIN)
        self.assertIn("lock margin", sweep.ends["up"]["reason"])
        self.assertIn("lock margin", sweep.ends["down"]["reason"])
        self.assertEqual(lines[-2], "MOVE 1500")
        self.assertIn("turns the wheels RIGHT", sweep.summary())
        self.assertIn("matches", sweep.summary())
        self.assertIn("-27.0 counts per 10 us", sweep.summary())
        self.assertEqual(test.sensor, "lower")  # the bridge switches it back to the shaft afterwards

    def test_a_noisy_front_wheel_reading_still_completes(self):
        sweep, lines, events, _ = run(SimLinkage(k=-2.7, noise=10))  # +-10 counts, as on 2026-11-21 18:39
        self.assertEqual(sweep.phase, "done", events)
        self.assertEqual(sweep.sign, -1)
        self.assertGreaterEqual(min(sweep.seen), RIGHT + LINK_MARGIN - 12)
        self.assertLessEqual(max(sweep.seen), LEFT - LINK_MARGIN + 12)

    def test_opposite_direction_is_reported(self):
        sweep, lines, _, _ = run(SimLinkage(k=+2.7))
        self.assertEqual(sweep.phase, "done")
        self.assertIn("turns the wheels LEFT", sweep.summary())
        self.assertIn("OPPOSITE", sweep.summary())

    def test_free_play_ends_a_direction_as_no_response(self):
        sweep, lines, events, _ = run(SimLinkage(k=-2.7, play_us=80))
        self.assertEqual(sweep.phase, "done", events)
        self.assertIn("no response", sweep.ends["up"]["reason"])
        self.assertLessEqual(max(int(x[5:]) for x in lines if x.startswith("MOVE")), 1560)

    def test_wrong_way_ends_it_with_off_not_a_center(self):
        sweep, lines, events, _ = run(SimLinkage(k=-2.7, flip_after=3))
        self.assertEqual(sweep.phase, "aborted")
        self.assertEqual(lines[-1], "OFF")
        self.assertNotEqual(lines[-2], "ENABLE CENTER")
        self.assertTrue(any("wrong way" in e for e in events), events)

    def test_a_step_far_larger_than_assumed_ends_it_with_off(self):
        sweep, lines, events, _ = run(SimLinkage(k=-30))  # 300 counts per 10 us: the first step nearly reaches the lock
        self.assertEqual(sweep.phase, "aborted")
        self.assertEqual(lines, ["ENABLE CENTER", "MOVE 1510", "OFF"])
        self.assertTrue(any("within" in e and "lock" in e for e in events), events)

    def test_refused_unless_the_wheels_are_straight(self):
        sweep, lines, events, _ = run(SimLinkage(start=STRAIGHT + 150))
        self.assertEqual((sweep.phase, lines), ("idle", []))
        self.assertIn("straighten them first", events[0])

    def test_refused_with_bad_lock_readings(self):
        for locks in ((2300, 2100, 2200), (2516, 1813, 1900), (5000, 1813, 2141)):
            sweep, lines, events, _ = run(SimLinkage(), locks=locks)
            self.assertEqual(lines, [], locks)


if __name__ == "__main__":
    unittest.main()
