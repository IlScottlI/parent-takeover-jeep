"""Tests of the bench steering sensor calibration service and its display lines (Feature 005)."""

from __future__ import annotations

import json
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools" / "bench"))

from benchmath import Sample  # noqa: E402
from calservice import CalibrationService, Live  # noqa: E402
from displayframe import ack_line, checksum, config_line, parse_display_line, parts_line, sensor_line  # noqa: E402


def window(t: int, value: int, noise: int = 30) -> Sample:
    return Sample(t, 50, value, value - noise, value + noise, value * 3100 // 4095, 0)


class Bench:
    """A service with a temporary store and a fake clock, fed like the bridge feeds it."""

    def __init__(self, store: Path | None = None):
        self.dir = tempfile.TemporaryDirectory()
        self.store = store or Path(self.dir.name) / "cal.json"
        self.now = 1000.0
        self.svc = CalibrationService(self.store, clock=lambda: self.now)
        self.t_ms = 0
        self.req = 0

    def hold(self, value: int, windows: int = 12, step: int = 0, sensor: str = "upper") -> None:
        for i in range(windows):
            self.t_ms += 50
            self.now += 0.05
            self.svc.feed(sensor, window(self.t_ms, value + step * i), self.now)

    def touch(self, command: str, arg: str = "-", sensor: str = "upper") -> tuple[str, str]:
        self.req += 1
        return self.svc.request("b00t", self.req, command, sensor, arg, self.now)

    def calibrate(self, left: int = 3885, center: int = 2071, right: int = 170, sensor: str = "upper") -> None:
        for code, value in (("L", left), ("C", center), ("R", right)):
            self.hold(value, sensor=sensor)
            result, msg = self.touch("CAP", code, sensor=sensor)
            assert result == "OK", msg


class BenchCase(unittest.TestCase):
    def bench(self) -> Bench:
        b = Bench()
        self.addCleanup(b.dir.cleanup)
        return b


class Captures(BenchCase):
    def test_guided_calibration_saves_a_profile_and_shows_position(self) -> None:
        b = self.bench()
        b.calibrate()
        self.assertEqual(b.svc.sensors["upper"].status, "DRAFT")
        self.assertEqual(b.svc.live("upper", b.now).position_source, "PREVIEW")
        result, msg = b.touch("SAVE")
        self.assertEqual(result, "OK", msg)
        self.assertEqual(b.svc.sensors["upper"].status, "SAVED")
        b.hold(2071)
        live = b.svc.live("upper", b.now)
        self.assertEqual(live.position_source, "SAVED")
        self.assertAlmostEqual(live.position, 0.0)
        b.hold(3885)
        self.assertAlmostEqual(b.svc.live("upper", b.now).position, -100.0)
        b.hold(170)
        self.assertAlmostEqual(b.svc.live("upper", b.now).position, 100.0)

    def test_capture_refused_while_moving(self) -> None:
        b = self.bench()
        b.hold(2000, step=5)  # 5 counts per 50 ms: 45 counts over 0.5 s
        result, msg = b.touch("CAP", "L")
        self.assertEqual(result, "REFUSED")
        self.assertIn("MOVING", msg)
        self.assertIsNone(b.svc.sensors["upper"].draft)

    def test_capture_refused_when_saturated(self) -> None:
        b = self.bench()
        b.hold(4095)
        result, msg = b.touch("CAP", "L")
        self.assertEqual(result, "REFUSED")
        self.assertIn("SATURATED HIGH", msg)

    def test_capture_refused_without_current_data(self) -> None:
        b = self.bench()
        self.assertEqual(b.touch("CAP", "L")[0], "REFUSED")  # nothing received
        b.hold(2000)
        b.now += 0.6  # B1 stopped reporting
        result, msg = b.touch("CAP", "L")
        self.assertEqual(result, "REFUSED")
        self.assertIn("STALE", msg)

    def test_capture_uses_the_filtered_value(self) -> None:
        b = self.bench()
        b.hold(2000, windows=5)
        b.hold(2010, windows=5)
        b.touch("CAP", "C")
        self.assertEqual(b.svc.sensors["upper"].draft.points["center"], 2005)

    def test_one_point_recaptured_over_a_saved_profile(self) -> None:
        b = self.bench()
        b.calibrate()
        b.touch("SAVE")
        b.hold(3700)
        b.touch("CAP", "L")
        sensor = b.svc.sensors["upper"]
        self.assertEqual(sensor.status, "SAVED_DRAFT")
        self.assertEqual(sensor.draft.points, {"left": 3700, "center": 2071, "right": 170})
        self.assertEqual(sensor.saved.points["left"], 3885)  # the saved profile is untouched until SAVE
        self.assertEqual(b.touch("SAVE")[0], "OK")
        self.assertEqual(sensor.saved.points["left"], 3700)
        self.assertEqual(sensor.saved.profile_id, 2)


class Validation(BenchCase):
    def test_invalid_calibration_is_not_saved_and_previous_is_kept(self) -> None:
        b = self.bench()
        b.calibrate()
        b.touch("SAVE")
        b.touch("RESTART")
        b.calibrate(left=3885, center=3600, right=170)  # center too close to left
        result, msg = b.touch("SAVE")
        self.assertEqual(result, "REFUSED")
        self.assertIn("center margin", msg)
        sensor = b.svc.sensors["upper"]
        self.assertEqual(sensor.saved.points["center"], 2071)
        b.hold(2071)
        self.assertEqual(b.svc.live("upper", b.now).position_source, "SAVED")

    def test_wrong_order_and_small_span_are_refused(self) -> None:
        for points, rule in (((2071, 3885, 170), "order"), ((2140, 2071, 2000), "span")):
            with self.subTest(rule=rule):
                b = self.bench()
                b.calibrate(*points)
                result, msg = b.touch("SAVE")
                self.assertEqual(result, "REFUSED")
                self.assertIn(rule, msg)

    def test_incomplete_draft_is_not_saved(self) -> None:
        b = self.bench()
        b.hold(3885)
        b.touch("CAP", "L")
        result, msg = b.touch("SAVE")
        self.assertEqual(result, "REFUSED")
        self.assertIn("all points", msg)


class Sensors(BenchCase):
    def test_lower_sensor_needs_its_part_declared_before_saving(self) -> None:
        """Feature 007: the lower sensor is installed on GPIO2; its fitted part is never assumed."""
        b = self.bench()
        lower = b.svc.sensors["lower"]
        self.assertEqual(lower.status, "UNCALIBRATED")
        self.assertIsNone(lower.part_id)
        self.assertEqual(b.svc.live("lower", b.now).data_state, "NO_DATA")
        result, msg = b.touch("CAP", "L", sensor="lower")
        self.assertEqual(result, "REFUSED")
        self.assertIn("no current reading", msg)
        b.calibrate(300, 2000, 3800, sensor="lower")
        result, msg = b.touch("SAVE", sensor="lower")
        self.assertEqual(result, "REFUSED")
        self.assertIn("REPLACE SENSOR", msg)
        self.assertEqual(b.touch("PART", "cosmos-rv24yn", sensor="lower")[0], "OK")
        b.calibrate(300, 2000, 3800, sensor="lower")
        result, msg = b.touch("SAVE", sensor="lower")
        self.assertEqual(result, "OK", msg)
        self.assertEqual(lower.saved.channel, "B1 GPIO2")
        self.assertEqual(lower.saved.part_id, "cosmos-rv24yn")
        self.assertEqual(b.svc.sensors["upper"].status, "UNCALIBRATED")  # never one for the other

    def test_calibrating_upper_does_not_calibrate_lower(self) -> None:
        b = self.bench()
        b.calibrate()
        b.touch("SAVE")
        lower = b.svc.sensors["lower"]
        self.assertIsNone(lower.saved)
        self.assertIsNone(lower.draft)
        self.assertEqual(lower.status, "UNCALIBRATED")
        self.assertIsNone(b.svc.live("lower", b.now).position)
        stored = json.loads(b.store.read_text())
        self.assertIsNone(stored["sensors"]["lower"]["profile"])
        self.assertEqual(stored["sensors"]["upper"]["profile"]["channel"], "B1 GPIO1")


class Persistence(BenchCase):
    def test_saved_profile_is_restored_after_a_restart(self) -> None:
        b = self.bench()
        b.calibrate()
        b.touch("SAVE")
        again = CalibrationService(b.store)
        upper = again.sensors["upper"]
        self.assertEqual(upper.status, "SAVED")
        self.assertEqual(upper.saved.points, {"left": 3885, "center": 2071, "right": 170})
        self.assertEqual(upper.saved.part_id, "kit-b10k")
        self.assertEqual(again.next_profile_id, 2)

    def test_open_draft_is_not_persisted(self) -> None:
        b = self.bench()
        b.calibrate()
        again = CalibrationService(b.store)
        self.assertEqual(again.sensors["upper"].status, "UNCALIBRATED")

    def test_tampered_or_corrupt_file_is_not_used(self) -> None:
        b = self.bench()
        b.calibrate()
        b.touch("SAVE")
        doc = json.loads(b.store.read_text())
        doc["sensors"]["upper"]["profile"]["points"]["center"] = 2500
        b.store.write_text(json.dumps(doc))
        again = CalibrationService(b.store)
        self.assertEqual(again.sensors["upper"].status, "LOAD_ERROR")
        self.assertIsNone(again.sensors["upper"].saved)
        b.store.write_text("{ not json")
        self.assertEqual(CalibrationService(b.store).sensors["upper"].status, "LOAD_ERROR")

    def test_unreadable_file_is_kept_aside_when_a_new_calibration_is_saved(self) -> None:
        b = self.bench()
        b.store.write_text("{ not json")
        b.svc = CalibrationService(b.store, clock=lambda: b.now)
        b.calibrate()
        self.assertEqual(b.touch("SAVE")[0], "OK")
        self.assertTrue(list(b.store.parent.glob("cal.json.unreadable-*")))
        self.assertEqual(CalibrationService(b.store).sensors["upper"].status, "SAVED")

    def test_profile_saved_for_another_channel_is_not_used(self) -> None:
        b = self.bench()
        b.calibrate()
        b.touch("SAVE")
        doc = json.loads(b.store.read_text())
        doc["sensors"]["upper"]["profile"]["channel"] = "B1 GPIO2"
        from calservice import _checksum
        doc["sha256"] = _checksum(doc["sensors"])
        b.store.write_text(json.dumps(doc))
        again = CalibrationService(b.store)
        self.assertEqual(again.sensors["upper"].status, "LOAD_ERROR")
        self.assertIn("GPIO2", again.sensors["upper"].load_error)

    def test_clear_and_replace_sensor_remove_the_profile(self) -> None:
        b = self.bench()
        b.calibrate()
        b.touch("SAVE")
        self.assertEqual(b.touch("CLEAR")[0], "OK")
        self.assertEqual(CalibrationService(b.store).sensors["upper"].status, "UNCALIBRATED")
        b.calibrate()
        b.touch("SAVE")
        result, msg = b.touch("PART", "cosmos-rv24yn")
        self.assertEqual(result, "OK", msg)
        again = CalibrationService(b.store)
        self.assertEqual(again.sensors["upper"].status, "UNCALIBRATED")
        self.assertEqual(again.sensors["upper"].part_id, "cosmos-rv24yn")
        events = [json.loads(line)["event"] for line in b.svc.history.read_text().splitlines()]
        self.assertEqual(events, ["saved", "cleared", "saved", "sensor_replaced"])


class Requests(BenchCase):
    def test_a_repeated_request_id_is_not_executed_twice(self) -> None:
        b = self.bench()
        b.hold(3885)
        self.assertEqual(b.svc.request("b00t", 7, "CAP", "upper", "L", b.now)[0], "OK")
        b.hold(3000)
        self.assertEqual(b.svc.request("b00t", 7, "CAP", "upper", "L", b.now)[0], "IGNORED")
        self.assertEqual(b.svc.request("b00t", 6, "CAP", "upper", "L", b.now)[0], "IGNORED")
        self.assertEqual(b.svc.sensors["upper"].draft.points["left"], 3885)
        self.assertEqual(b.svc.request("n3w", 1, "CAP", "upper", "L", b.now)[0], "OK")  # display restarted

    def test_terminal_fallback_needs_no_request_id(self) -> None:
        b = self.bench()
        b.hold(3885)
        self.assertEqual(b.svc.request(None, None, "CAP", "upper", "L", b.now)[0], "OK")


class Lines(BenchCase):
    def test_lines_fit_the_display_buffer_and_carry_the_state(self) -> None:
        b = self.bench()
        b.calibrate()
        b.touch("SAVE")
        b.touch("RESTART")
        for sid in ("upper", "lower"):
            c = config_line(b.svc.sensors[sid])
            self.assertLess(len(c), 250)
            s = sensor_line(1, sid, b.svc.live(sid, b.now))
            self.assertLess(len(s), 250)
        fields = config_line(b.svc.sensors["upper"]).split("*")[0].split(",")
        self.assertEqual(len(fields), 24)
        self.assertEqual(fields[6], "SAVED_DRAFT")
        self.assertEqual(fields[10:13], ["3885", "2071", "170"])
        lower = config_line(b.svc.sensors["lower"]).split("*")[0].split(",")
        self.assertEqual(lower[2], "1")
        self.assertEqual(lower[6], "UNCALIBRATED")
        s = sensor_line(2, "upper", Live("STALE", 700)).split("*")[0].split(",")
        self.assertEqual(len(s), 16)
        self.assertEqual(s[3], "STALE")
        self.assertLess(len(ack_line("b00t", 3, "REFUSED", "x" * 300)), 250)
        self.assertLess(len(parts_line({"a": "b" * 60, "c": "d" * 60})), 250)

    def test_display_requests_are_parsed_only_with_a_good_checksum(self) -> None:
        body = "K,1a2b,5,CAP,upper,L"
        self.assertEqual(parse_display_line(f"{body}*{checksum(body)}"),
                         {"kind": "K", "boot": "1a2b", "request_id": 5, "command": "CAP", "sensor": "upper", "arg": "L"})
        self.assertIsNone(parse_display_line(f"{body}*00"))
        self.assertIsNone(parse_display_line("bench-display f69e348 starting; PSRAM 8388608 bytes"))
        hb = "H,1a2b,abc1234,5D,CAL,upper,12,0"
        self.assertEqual(parse_display_line(f"{hb}*{checksum(hb)}")["touch"], "5D")


if __name__ == "__main__":
    unittest.main()
