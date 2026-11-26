"""TP-010 R4.13: the range sweep's stop rules, against a simulated servo-center on a synthetic clock."""

import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools" / "bench"))

from servo_console import allowed_command  # noqa: E402
from servotest import ServoStatus, ServoTest, Sweep  # noqa: E402


class SimB1:
    """servo-center's rules (a step of up to 50 us from the last pulse, only while ON) and a spline that follows the pulse
    between its own travel ends: shaft = base + slope * (position - 1500), clamped to 0..4095."""

    def __init__(self, base=1800, slope=1.6, travel=(None, None), noise=0, ignore_moves=False):
        self.base, self.slope, self.travel, self.noise, self.ignore = base, slope, travel, noise, ignore_moves
        self.on, self.pulse, self.last, self.n = False, None, None, 0
        self.position = 1500

    def apply(self, line):
        line = line.strip()
        assert allowed_command(line) == line, line
        if line == "ENABLE CENTER":
            self.on, self.pulse, self.last = True, 1500, 1500
        elif line == "OFF":
            self.on, self.pulse = False, None
        elif line.startswith("MOVE ") and not self.ignore:
            us = int(line[5:])
            assert self.on and 0 < abs(us - self.last) <= 50 and 500 <= us <= 2500, (line, self.last)
            self.pulse = self.last = us
        if self.on:
            lo, hi = self.travel
            self.position = max(lo or 0, min(hi or 9999, self.pulse))

    def status(self, t_ms):
        self.n += 1
        shaft = self.base + self.slope * (self.position - 1500) + (self.noise if self.n % 2 else -self.noise)
        shaft = max(0, min(4095, round(shaft)))
        return ServoStatus(t_ms, self.on, self.pulse if self.on else None, 19000 if self.on else None, 1171, 2253, shaft,
                           self.last, True)


def run(sim, max_s=400.0, stop_reports_at=None, pulses_off_at=None):
    test, sweep, now, t_ms = ServoTest(), Sweep(), 10.0, 10_000
    for _ in range(6):
        now, t_ms = now + 0.2, t_ms + 200
        test.feed(sim.status(t_ms), now)
    result, text, line = sweep.start(test, now)
    assert result == "OK", text
    lines, events = [line.strip()], []
    sim.apply(line)
    start = now
    while sweep.running and now - start < max_s:
        now, t_ms = now + 0.2, t_ms + 200
        if pulses_off_at is not None and now - start >= pulses_off_at:
            sim.on, sim.pulse = False, None  # e.g. B1's own limit, or the servo supply switched off
        if stop_reports_at is None or now - start < stop_reports_at:
            test.feed(sim.status(t_ms), now)
        ev, line = sweep.update(test, now)
        events += ev
        if line:
            lines.append(line.strip())
            sim.apply(line)
    return sweep, lines, events


def pulses(lines):
    return [int(x[5:]) for x in lines if x.startswith("MOVE ")]


class RangeSweep(unittest.TestCase):
    def assert_one_step_at_a_time(self, lines):
        last = 1500
        for line in lines:
            if line == "ENABLE CENTER":
                last = 1500
            elif line.startswith("MOVE "):
                us = int(line[5:])
                self.assertEqual(abs(us - last), 50, lines)
                last = us
        self.assertEqual(lines[-1], "OFF")
        self.assertEqual(lines[0], "ENABLE CENTER")

    def test_servo_travel_ends_found_both_ways_then_back_to_center_and_off(self):
        sweep, lines, events = run(SimB1(travel=(900, 2100)))
        self.assertEqual(sweep.phase, "done", events)
        self.assert_one_step_at_a_time(lines)
        self.assertEqual(sweep.ends["up"]["last_moving_us"], 2100)
        self.assertEqual(sweep.ends["up"]["stopped_us"], 2150)
        self.assertTrue(sweep.ends["up"]["reason"].startswith("wiper stopped"))
        self.assertEqual(sweep.ends["down"]["last_moving_us"], 900)
        self.assertEqual(sweep.ends["down"]["stopped_us"], 850)
        self.assertEqual((max(pulses(lines)), min(pulses(lines))), (2150, 850))  # one step past each end, no more
        self.assertEqual(lines[-2], "MOVE 1500")  # back at center before OFF
        self.assertIn("up to 2100 us", sweep.summary())

    def test_window_ends(self):
        sweep, lines, _ = run(SimB1(base=2000, slope=0.5))
        self.assertEqual(sweep.phase, "done")
        self.assertEqual((max(pulses(lines)), min(pulses(lines))), (2500, 500))
        self.assertEqual(sweep.ends["up"]["reason"], "window end")
        self.assertEqual(sweep.ends["down"]["reason"], "window end")

    def test_pot_end_near(self):
        sweep, lines, _ = run(SimB1(base=1000))  # 950 us -> 120, 900 us -> 40
        self.assertEqual(sweep.phase, "done")
        self.assertEqual(sweep.ends["down"]["stopped_us"], 900)
        self.assertIn("near the pot's end", sweep.ends["down"]["reason"])
        self.assertEqual(min(pulses(lines)), 900)

    def test_wrong_way_ends_it_with_off(self):
        sweep, lines, events = run(SimB1(slope=-1.6))
        self.assertEqual(sweep.phase, "aborted")
        self.assertEqual(lines, ["ENABLE CENTER", "MOVE 1550", "OFF"])
        self.assertTrue(any("wrong way" in e for e in events), events)

    def test_unsteady_shaft_ends_it_with_off(self):
        sweep, lines, events = run(SimB1(noise=30))
        self.assertEqual(sweep.phase, "aborted")
        self.assertEqual(lines, ["ENABLE CENTER", "OFF"])
        self.assertTrue(any("not steady" in e for e in events), events)

    def test_b1_not_applying_a_move_ends_it_with_off(self):
        sweep, lines, events = run(SimB1(ignore_moves=True))
        self.assertEqual(lines, ["ENABLE CENTER", "MOVE 1550", "OFF"])
        self.assertTrue(any("did not report 1550" in e for e in events), events)

    def test_pulses_stopping_ends_it(self):
        sweep, lines, events = run(SimB1(travel=(900, 2100)), pulses_off_at=5.0)
        self.assertEqual(sweep.phase, "aborted")
        self.assertEqual(lines[-1], "OFF")
        self.assertTrue(any("pulses stopped" in e or "did not report" in e for e in events), events)

    def test_reports_stopping_ends_it(self):
        sweep, lines, events = run(SimB1(travel=(900, 2100)), stop_reports_at=5.0)
        self.assertEqual(sweep.phase, "aborted")
        self.assertEqual(lines[-1], "OFF")
        self.assertTrue(any("reports stopped" in e for e in events), events)

    def test_abort_on_request_and_refusals(self):
        test, sweep = ServoTest(), Sweep()
        self.assertEqual(sweep.start(test, 10.0)[0], "REFUSED")  # no report
        test.feed(ServoStatus(0, False, None, None, 1, 2, None, None, False), 10.0)
        self.assertEqual(sweep.start(test, 10.0)[0], "REFUSED")  # no shaft field
        self.assertEqual(sweep.abort("owner"), ([], None))  # nothing running: nothing sent
        test.feed(ServoStatus(200, False, None, None, 1, 2, 1800, None, True), 10.2)
        result, _, line = sweep.start(test, 10.2)
        self.assertEqual((result, line), ("OK", "ENABLE CENTER\n"))
        self.assertEqual(sweep.start(test, 10.2)[0], "REFUSED")  # already running
        events, line = sweep.abort("SERVO OFF on the CrowPanel")
        self.assertEqual(line, "OFF\n")
        self.assertFalse(sweep.running)


if __name__ == "__main__":
    unittest.main()
