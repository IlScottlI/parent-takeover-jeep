"""Feature 007 D34: the controlled end sweep and SET END HERE (tools/bench/endsweep.py)."""

import sys
import unittest
from dataclasses import dataclass
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools" / "bench"))

from endsweep import MAX_WAITS, STEP_GAP_S, EndSweep, reach_for  # noqa: E402


@dataclass
class St:
    state: str = "OFF"
    reason: str = "-"
    pulse_us: int | None = None
    gen: int = 0x000C000F
    boot: str = "1a2b"
    last_id: int = 10**9  # B1 has handled every command (the default)
    actual: float | None = None  # the wheels, % of the calibrated range (+ right)


class ReachFor(unittest.TestCase):
    def test_reach_matches_the_window_with_direction(self) -> None:
        # dir -1 (this Jeep): right is the shorter pulse.
        self.assertEqual(reach_for(+1, 1150, 1500, -1), 350)
        self.assertEqual(reach_for(-1, 1800, 1500, -1), 300)
        # rounded outward so the held servo stays inside the new end
        self.assertEqual(reach_for(+1, 1062, 1500, -1), 440)
        self.assertEqual(reach_for(-1, 1871, 1500, -1), 380)
        # dir +1: right is the longer pulse
        self.assertEqual(reach_for(+1, 1900, 1500, +1), 400)
        self.assertEqual(reach_for(-1, 1100, 1500, +1), 400)
        # the wrong side of center: zero or negative, which the caller refuses
        self.assertLessEqual(reach_for(+1, 1600, 1500, -1), 0)


class Sweep(unittest.TestCase):
    def setUp(self) -> None:
        self.s, self.t, self.rid = EndSweep(), 0.0, 0

    def jog(self, st, result="OK", message="jog"):
        step = self.s.step(self.t, st)
        if step is None:
            return None
        self.rid += 1
        self.s.sent(self.rid)
        self.s.answered(self.rid, result, message, self.t, st)
        return step

    def test_refusals_to_start(self) -> None:
        self.assertIn("no report", self.s.start(+1, 0, None))
        self.assertIn("running", self.s.start(+1, 0, St(state="TRACKING")))
        self.assertIn("calibrat", self.s.start(+1, 0, St(gen=0)))
        self.assertIsNone(self.s.start(+1, 0, St()))
        self.assertIn("already", self.s.start(-1, 0, St()))

    def test_right_sweep_steps_paced_until_b1_finds_the_stop(self) -> None:
        self.assertIsNone(self.s.start(+1, 0, St()))
        st = St(state="MANUAL", pulse_us=1400)
        steps = []
        for _ in range(40):
            self.t += 0.1
            step = self.jog(st)
            if step is not None:
                steps.append((round(self.t, 1), step))
        self.assertTrue(all(step == 10 for _, step in steps))  # +10 us toward the right, never bigger
        gaps = [b[0] - a[0] for a, b in zip(steps, steps[1:])]
        self.assertTrue(all(g >= STEP_GAP_S - 1e-9 for g in gaps), gaps)  # paced for B1's stop check
        st = St(state="MANUAL", reason="STALL", pulse_us=1062)
        self.t += 0.1
        self.assertIsNone(self.s.step(self.t, st))
        self.assertEqual((self.s.state, self.s.found_pulse, self.s.found_side), ("FOUND", 1062, +1))
        self.assertFalse(self.s.active)
        self.assertIsNone(self.s.step(self.t + 5, st))  # nothing more is sent

    def test_left_sweep_sends_negative_steps(self) -> None:
        self.s.start(-1, 0, St())
        self.assertEqual(self.s.step(0.0, St()), -10)

    def test_a_stall_before_the_first_jog_is_not_a_find(self) -> None:
        # Starting at an old stop (MANUAL, STALL): the first jog goes out; B1 answers the side it refuses.
        self.s.start(+1, 0, St(state="MANUAL", reason="STALL", pulse_us=1080))
        self.assertEqual(self.s.step(0.0, St(state="MANUAL", reason="STALL", pulse_us=1080)), 10)
        self.s.sent(1)
        self.s.answered(1, "REFUSED", "at a stop: tap 5 us to nudge a little further, or jog the other way", 0.0,
                        St(state="MANUAL", reason="STALL", pulse_us=1080))
        self.assertEqual((self.s.state, self.s.found_pulse), ("FOUND", 1080))

    def test_calibrated_lock_and_jog_range_end_the_sweep(self) -> None:
        for message, words in (("at the calibrated lock: the wheels stay 25 counts inside it; jog the other way",
                                "calibrated lock"),
                               ("at the jog range limit", "jog range")):
            s = EndSweep()
            s.start(-1, 0, St())
            s.step(0.0, St())
            s.sent(7)
            s.answered(7, "REFUSED", message, 0.0, St(state="MANUAL", pulse_us=1890))
            self.assertEqual((s.state, s.found_pulse), ("FOUND", 1890))
            self.assertIn(words, s.text)

    def test_not_followed_waits_for_b1_then_gives_up(self) -> None:
        self.s.start(+1, 0, St())
        st = St(state="MANUAL", pulse_us=1100)
        self.jog(st)  # one OK jog
        for k in range(MAX_WAITS):
            self.t += STEP_GAP_S
            self.jog(st, "REFUSED", "the wheels have not followed the last jogs yet; wait, or jog the other way")
            self.assertTrue(self.s.active, k)
        self.t += STEP_GAP_S
        self.jog(st, "REFUSED", "the wheels have not followed the last jogs yet; wait, or jog the other way")
        self.assertEqual((self.s.state, self.s.found_pulse), ("FOUND", 1100))

    def test_stops_on_off_restart_silence_start_timeout_and_unknown_refusal(self) -> None:
        cases = [
            (St(state="OFF"), "OFF"),
            (St(state="MANUAL", boot="ffff"), "restarted"),
            (None, "stopped reporting"),
            (St(state="TRACKING"), "started"),
        ]
        for st, words in cases:
            s = EndSweep()
            s.start(+1, 0, St())
            s.step(0.0, St())
            s.sent(1)
            s.answered(1, "OK", "jog", 0.0, St(state="MANUAL", pulse_us=1450))
            self.assertIsNone(s.step(1.0, st))
            self.assertEqual(s.state, "STOPPED", words)
            self.assertIn(words, s.text)
        s = EndSweep()
        s.start(+1, 0, St())
        self.assertIsNone(s.step(1000.0, St(state="MANUAL")))
        self.assertIn("no stop found", s.text)
        s = EndSweep()
        s.start(+1, 0, St())
        s.step(0.0, St())
        s.sent(1)
        s.answered(1, "REFUSED", "bench service not heard from", 0.0, St())
        self.assertEqual(s.state, "STOPPED")
        s = EndSweep()
        s.start(+1, 0, St())
        s.step(0.0, St())
        s.sent(1)
        s.no_answer(1)
        self.assertEqual(s.state, "STOPPED")

    def test_a_report_from_before_the_jog_does_not_end_the_sweep(self) -> None:
        self.s.start(+1, 0, St())
        self.s.step(0.0, St())
        self.s.sent(5)
        self.s.answered(5, "OK", "jog", 0.0, St())
        self.assertIsNone(self.s.step(0.1, St(state="OFF", last_id=4)))  # the L line read before the answer
        self.assertTrue(self.s.active)
        self.assertIsNone(self.s.step(0.2, St(state="MANUAL", reason="STALL", pulse_us=1200, last_id=4)))
        self.assertTrue(self.s.active)
        self.s.step(0.3, St(state="OFF", last_id=5))
        self.assertEqual(self.s.state, "STOPPED")

    def test_back_to_center_in_25_us_steps_then_10(self) -> None:
        # D36: a left sweep from the right end: 25 us steps while the wheels are more than 10 % right, then 10 us.
        self.s.start(-1, 0, St())
        self.assertEqual(self.s.step(0.0, St(state="MANUAL", actual=78.0)), -25)
        self.s.sent(1)
        self.s.answered(1, "OK", "jog", 0.0, St())
        self.assertEqual(self.s.step(1.0, St(state="MANUAL", actual=11.0)), -25)
        self.s.sent(2)
        self.s.answered(2, "OK", "jog", 1.0, St())
        self.assertEqual(self.s.step(2.0, St(state="MANUAL", actual=9.0)), -10)  # near center: careful again
        s = EndSweep()
        s.start(+1, 0, St())
        self.assertEqual(s.step(0.0, St(state="MANUAL", actual=-60.0)), 25)  # and the right sweep from the left
        s2 = EndSweep()
        s2.start(+1, 0, St())
        self.assertEqual(s2.step(0.0, St(state="MANUAL", actual=40.0)), 10)  # already on its side: 10 us

    def test_one_jog_in_flight_at_a_time(self) -> None:
        self.s.start(+1, 0, St())
        self.assertEqual(self.s.step(0.0, St()), 10)
        self.s.sent(1)
        for k in range(20):
            self.assertIsNone(self.s.step(0.1 * k, St(state="MANUAL", pulse_us=1450)))
        self.s.answered(2, "OK", "jog", 2.0, St())  # an answer to another request changes nothing
        self.assertEqual(self.s.awaiting, 1)


if __name__ == "__main__":
    unittest.main()
