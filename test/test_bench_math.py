"""Tests of the steering bench monitor's calculations (Feature 003, Step 0)."""

from __future__ import annotations

import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools" / "bench"))

from benchmath import Calibration, Sample, band_state, parse_line, rail_ratio, stability  # noqa: E402


def still(value: int, noise: int = 5, count: int = 10) -> list[Sample]:
    return [Sample(i * 50, 50, value, value - noise, value + noise, value * 3100 // 4095, 1650) for i in range(count)]


class ParseLine(unittest.TestCase):
    def test_data_line(self) -> None:
        self.assertEqual(parse_line("D,100,50,2048,2040,2056,1550,1650"), Sample(100, 50, 2048, 2040, 2056, 1550, 1650))

    def test_identity_line_keeps_commas_in_the_value(self) -> None:
        self.assertEqual(parse_line("I,chip,ESP32-S3 rev 0, 2 cores"), {"chip": "ESP32-S3 rev 0, 2 cores"})

    def test_garbage_is_ignored(self) -> None:
        for line in ("", "D,1,2", "D,a,b,c,d,e,f,g", "hello", "\x00\x01"):
            with self.subTest(line=line):
                self.assertIsNone(parse_line(line))


class StabilityTests(unittest.TestCase):
    """Stability is judged on the 50 ms averages; raw-sample spikes are reported, not judged."""

    def test_still_reading_is_stable(self) -> None:
        self.assertTrue(stability(still(2000, noise=10)).stable)

    def test_still_reading_with_raw_spikes_is_stable(self) -> None:
        # TP-002 run 1a: single samples spread 123 counts while the averages moved 3 to 5
        spiky = [Sample(i * 50, 50, 2025 + (i % 3), 1965, 2088, 1744, 0) for i in range(10)]
        stab = stability(spiky)
        self.assertTrue(stab.stable)
        self.assertEqual(stab.peak_to_peak, 123)  # still reported for diagnostics
        self.assertEqual(stab.means_peak_to_peak, 2)

    def test_moving_reading_is_unstable(self) -> None:
        moving = [Sample(i * 50, 50, 1000 + 100 * i, 990 + 100 * i, 1010 + 100 * i, 0, 0) for i in range(10)]
        self.assertFalse(stability(moving).stable)

    def test_slow_movement_is_unstable(self) -> None:
        # 3 counts per 50 ms is a slow creep: 27 counts over 0.5 s, above the 20-count limit
        creeping = [Sample(i * 50, 50, 2000 + 3 * i, 1995 + 3 * i, 2005 + 3 * i, 0, 0) for i in range(10)]
        self.assertFalse(stability(creeping).stable)

    def test_too_few_windows_is_not_stable(self) -> None:
        self.assertFalse(stability(still(2000, count=5)).stable)

    def test_threshold_is_half_a_percent_of_full_scale_on_the_averages(self) -> None:
        def averages_spread(spread: int) -> list[Sample]:
            return [Sample(i * 50, 50, 2000 + (spread if i == 5 else 0), 1990, 2010 + spread, 0, 0) for i in range(10)]

        self.assertTrue(stability(averages_spread(20)).stable)  # 20 counts = 0.49 %
        self.assertFalse(stability(averages_spread(21)).stable)  # 21 counts = 0.51 %


class BandTests(unittest.TestCase):
    def test_saturation_at_both_ends(self) -> None:
        self.assertEqual(band_state(0), "SATURATED LOW")
        self.assertEqual(band_state(4095), "SATURATED HIGH")
        self.assertEqual(band_state(2000), "OK")

    def test_configured_band(self) -> None:
        self.assertEqual(band_state(150, (200, 3800)), "OUT OF BAND LOW")
        self.assertEqual(band_state(3900, (200, 3800)), "OUT OF BAND HIGH")
        self.assertEqual(band_state(2000, (200, 3800)), "OK")


class CalibrationTests(unittest.TestCase):
    def captured(self, left: int, center: int, right: int) -> Calibration:
        cal = Calibration()
        for point, value in (("left", left), ("center", center), ("right", right)):
            ok, _ = cal.capture(point, value, stability(still(value)), "OK")
            self.assertTrue(ok)
        return cal

    def test_capture_refused_while_moving(self) -> None:
        moving = [Sample(i * 50, 50, 1000 + 100 * i, 990 + 100 * i, 1010 + 100 * i, 0, 0) for i in range(10)]
        ok, msg = Calibration().capture("left", 1900, stability(moving), "OK")
        self.assertFalse(ok)
        self.assertIn("not stable", msg)

    def test_capture_refused_out_of_band(self) -> None:
        ok, msg = Calibration().capture("left", 0, stability(still(0)), "SATURATED LOW")
        self.assertFalse(ok)
        self.assertIn("SATURATED LOW", msg)

    def test_valid_increasing_and_decreasing(self) -> None:
        self.assertTrue(self.captured(400, 2000, 3700).valid())
        self.assertTrue(self.captured(3700, 2000, 400).valid())

    def test_wrong_order_fails(self) -> None:
        rules = {r.name: r.passed for r in self.captured(2000, 400, 3700).validate()}
        self.assertFalse(rules["order"])

    def test_small_span_fails(self) -> None:
        rules = {r.name: r.passed for r in self.captured(2000, 2070, 2140).validate()}
        self.assertFalse(rules["span"])

    def test_center_too_close_to_an_end_fails(self) -> None:
        rules = {r.name: r.passed for r in self.captured(400, 600, 3700).validate()}
        self.assertFalse(rules["center margin"])

    def test_position_is_piecewise_linear_and_left_is_negative(self) -> None:
        for cal in (self.captured(400, 2000, 3700), self.captured(3700, 2000, 400)):
            with self.subTest(left=cal.points["left"]):
                self.assertAlmostEqual(cal.position(cal.points["left"]), -100.0)
                self.assertAlmostEqual(cal.position(cal.points["center"]), 0.0)
                self.assertAlmostEqual(cal.position(cal.points["right"]), 100.0)
                midway_left = (cal.points["left"] + cal.points["center"]) / 2
                self.assertAlmostEqual(cal.position(midway_left), -50.0)

    def test_position_beyond_the_ends_is_not_clamped(self) -> None:
        cal = self.captured(400, 2000, 3700)
        self.assertLess(cal.position(300), -100.0)

    def test_no_position_until_valid(self) -> None:
        cal = Calibration()
        cal.capture("left", 400, stability(still(400)), "OK")
        self.assertIsNone(cal.position(1000))


class RailRatio(unittest.TestCase):
    def test_ratio_with_divider(self) -> None:
        self.assertAlmostEqual(rail_ratio(1650, 1650, 2.0), 0.5)

    def test_no_divider_means_no_ratio(self) -> None:
        self.assertIsNone(rail_ratio(1650, 1650, None))
        self.assertIsNone(rail_ratio(1650, 0, 2.0))


if __name__ == "__main__":
    unittest.main()
