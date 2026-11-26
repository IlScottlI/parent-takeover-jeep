"""Tests of the lines the bench bridge sends to the TP-003 bench display."""

from __future__ import annotations

import ast
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "bench"))

from b1link import LoopStatus  # noqa: E402
from displayframe import MAX_LINE, checksum, loop_line, module_line, pedal_line, reading_line  # noqa: E402


def body_and_sum(line: str) -> tuple[str, str]:
    assert line.endswith("\n")
    body, _, digits = line.rstrip("\n").rpartition("*")
    return body, digits


def reading(**overrides):
    values = dict(seq=7, b1_age_ms=40, raw=2048, raw_min=2040, raw_max=2056, mv=1650, rail_mv=None, position_pct=None,
                  stable=True, pp_pct=0.39, sd_counts=2.25, band="OK", rate_hz=20.0, observed_min=410, observed_max=3700,
                  calibration="NOT_CALIBRATED")
    values.update(overrides)
    return reading_line(**values)


class Checksum(unittest.TestCase):
    def test_pedal_line(self) -> None:
        from benchmath import Sample

        line = pedal_line(40, Sample(1000, 50, 1234, 1200, 1260, 1010, 0))
        body, digits = body_and_sum(line)
        self.assertEqual(body, "N,40,1234,1200,1260,1010")
        self.assertEqual(digits, checksum(body))
        self.assertEqual(body_and_sum(pedal_line(None, None))[0], "N,-,-,-,-,-")

    def test_loop_line_always_fits_the_display(self) -> None:
        """Every field at its longest still makes a line the display accepts; the note is cut, never the line
        refused (the bench service stopped on a too-long Q line, 2026-11-21)."""
        st = LoopStatus("1a2b", 123456, "ON_TARGET", "UPPER_INVALID", 1500, -100.0, -100.0, -100.0, -1, True, 851982,
                        True, True, 12345, 1200, 100, "WHEEL", "STALE", 143, "0")
        g = dict(held=1500, win_min=1150, win_max=1800, jog_min=1050, jog_max=1900, dir=-1, center=1500, speed=1200,
                 speed_set=1200, travel=100, travel_set=100, source="WHEEL", controller="STALE",
                 pairing="NOT_CONNECTED ac:8e:bd:4b:46:ad", map=143, map_set=143, enable="0")
        line = loop_line("NO_LOOP_FW", st, "U#12/L#14", "U#12/L#14", True, "x" * 200, g)
        self.assertLessEqual(len(line) - 1, MAX_LINE)
        f = line.rstrip("\n").rpartition("*")[0].split(",")
        self.assertTrue(f[13].startswith("xxxx"))
        self.assertEqual(f[27], "NOT_CONNECTED ..46:ad")
        short = loop_line("LIVE", None, "-", "-", True, "y" * 200, {}).rstrip("\n").rpartition("*")[0].split(",")
        self.assertEqual(short[13], "y" * 90)

    def test_checksum_matches_the_display_rule(self) -> None:
        body, digits = body_and_sum(reading())
        value = 0
        for ch in body.encode():
            value ^= ch
        self.assertEqual(digits, f"{value:02X}")
        self.assertEqual(checksum(body), digits)


class ReadingLine(unittest.TestCase):
    def test_uncalibrated_reading_sends_no_position(self) -> None:
        fields = body_and_sum(reading())[0].split(",")
        self.assertEqual(fields[0], "P")
        self.assertEqual(len(fields), 17)
        self.assertEqual(fields[8], "-")
        self.assertEqual(fields[16], "NOT_CALIBRATED")

    def test_calibrated_position_is_tenths_of_a_percent(self) -> None:
        fields = body_and_sum(reading(position_pct=-12.34, calibration="BENCH_CAL_HOST_ONLY"))[0].split(",")
        self.assertEqual(fields[8], "-123")
        self.assertEqual(fields[16], "BENCH_CAL_HOST_ONLY")

    def test_unknown_age_is_sent_as_unknown_not_zero(self) -> None:
        self.assertEqual(body_and_sum(reading(b1_age_ms=None))[0].split(",")[2], "-")

    def test_band_with_spaces_fits_one_field(self) -> None:
        self.assertEqual(body_and_sum(reading(band="SATURATED HIGH"))[0].split(",")[12], "SATURATED_HIGH")

    def test_lines_fit_the_display_buffer(self) -> None:
        self.assertLessEqual(len(reading(position_pct=-110.0, raw=4095, observed_min=0, observed_max=4095)), MAX_LINE + 1)


class ModuleLine(unittest.TestCase):
    def test_unknown_values_are_dashes(self) -> None:
        fields = body_and_sum(module_line("B2", "NOT_INSTALLED"))[0].split(",")
        self.assertEqual(fields[:3], ["M", "B2", "NOT_INSTALLED"])
        self.assertEqual(fields[3:], ["-"] * 7)

    def test_invented_states_are_refused(self) -> None:
        with self.assertRaises(ValueError):
            module_line("B1", "HEALTHY")

    def test_text_cannot_break_the_framing(self) -> None:
        line = module_line("B1", "ONLINE", firmware="abc,def*12")
        body, digits = body_and_sum(line)
        self.assertEqual(len(body.split(",")), 10)
        self.assertEqual(checksum(body), digits)


class ServoPosition(unittest.TestCase):
    """Feature 007 D24: the Q line carries the servo's held pulse and limits, read from B1's identity lines."""

    IDENTITY = {"servo": "50 Hz; start where the servo is (raw 2174 at 1390 us, 0.85 counts/us); window 1020..1810 us; "
                         "dir -1; center 1500 us",
                "jog": "needs calibration; 25 counts inside its locks; 0.85 counts/us; stop after 30 us without movement; "
                       "5 us nudges to 25 us past; ease after 2000 ms; range 920..1910 us"}

    def test_geometry_from_identity(self) -> None:
        from displayframe import servo_geometry

        self.assertEqual(servo_geometry(self.IDENTITY),
                         {"win_min": 1020, "win_max": 1810, "dir": -1, "center": 1500, "jog_min": 920, "jog_max": 1910})
        self.assertEqual(servo_geometry({}), {})  # an older B1 build: nothing invented

    def test_q_line_fields(self) -> None:
        from displayframe import loop_line, servo_geometry

        line = loop_line("LIVE", None, "-", "-", False, "note, with a comma", {"held": 1499, **servo_geometry(self.IDENTITY)})
        f = line.rstrip("\n").rpartition("*")[0].split(",")
        self.assertEqual(len(f), 36)
        self.assertEqual(f[13], "note; with a comma")  # the note stays one field
        self.assertEqual(f[14:21], ["1499", "1020", "1810", "920", "1910", "-1", "1500"])
        f = loop_line("LIVE", None, "-", "-", False, "n").rstrip("\n").rpartition("*")[0].split(",")
        self.assertEqual(f[14:], ["-"] * 22)
        f = loop_line("LIVE", None, "-", "-", False, "n", {"right_end": 350, "right_end_set": 360, "left_end": 300,
                                                           "left_end_set": 300}).rstrip("\n").rpartition("*")[0].split(",")
        self.assertEqual(f[31:35], ["350", "360", "300", "300"])  # D33: the window ends B1 uses and as set
        f = loop_line("LIVE", None, "-", "-", False, "n", {"pickup": "L"}).rstrip("\n").rpartition("*")[0].split(",")
        self.assertEqual(f[35], "L")  # Feature 009 D7: the way to turn the steering wheel to take over


class DisplayKeepsEveryField(unittest.TestCase):
    def test_the_crowpanel_splits_at_least_as_many_fields_as_the_q_line_has(self) -> None:
        """D33's window ends were fields 31 to 34 while the CrowPanel kept 32 fields: shown as '--', buttons dead."""
        import re

        from displayframe import loop_line

        src = (ROOT / "experiments" / "bench-display" / "src" / "main.cpp").read_text()
        m = re.search(r"char \*f\[(\d+)\];[^\n]*\n\s*int n = split\(line, f, (\d+)\)", src)
        self.assertIsNotNone(m, "handleLine's field array not found")
        kept = min(int(m[1]), int(m[2]))
        fields = len(loop_line("LIVE", None, "-", "-", False, "n").rstrip("\n").rpartition("*")[0].split(","))
        self.assertGreaterEqual(kept, fields)


class BridgeIsOneWay(unittest.TestCase):
    def test_b1_writes_are_only_b1link_lines(self) -> None:
        """Feature 007: B1Reader has one write, send(); every call passes a line built by b1link (P, S, H, X, C, J, V, T,
        Y, Z, O, G, M, B). J (manual jog) was added by D20, C (servo center) by D23, V (steering speed) by D28, T (max
        travel) by D29, Y and Z (the window's right and left ends) by D33, O (steering source), G (pair a controller)
        and M (button mapping) by Feature 008; A (arm / disarm), N (max power), U (boost power), K and Q (the pedal's
        readings) by Feature 010. W (the E4 test) is never sent by the bench service."""
        source = (ROOT / "tools" / "bench" / "bench_bridge.py").read_text()
        tree = ast.parse(source)
        reader = next(n for n in tree.body if isinstance(n, ast.ClassDef) and n.name == "B1Reader")
        methods = {n.name for n in reader.body if isinstance(n, ast.FunctionDef)}
        self.assertEqual({"write", "send"} & methods, {"send"})
        self.assertIn('assert line[0] in "PSHXCJVTYZOGMBANUKQFED"', source)  # + Feature 010: A N U K Q F E D; never W
        sends = [n for n in ast.walk(tree) if isinstance(n, ast.Call) and isinstance(n.func, ast.Attribute)
                 and n.func.attr == "send" and isinstance(n.func.value, ast.Name) and n.func.value.id == "b1"]
        self.assertGreater(len(sends), 0)
        for call in sends:
            arg = ast.unparse(call.args[0])
            self.assertTrue(arg in ("line", "cal", "speed") or arg.startswith("link."), arg)
        self.assertEqual(source.count("line = link.command("), 1)
        self.assertEqual(source.count("speed = link.setting_line("), 1)  # the settings lines, built by b1link (D28)
        writes_to_b1_port = [n for n in ast.walk(tree) if isinstance(n, ast.Attribute) and ast.unparse(n) == "b1.port.write"]
        self.assertEqual(writes_to_b1_port, [])

    def test_browsers_cannot_send_loop_commands(self) -> None:
        sys.path.insert(0, str(ROOT / "tools" / "bench"))
        import webdash
        from b1link import LOOP_COMMANDS

        self.assertFalse(set(LOOP_COMMANDS) & set(webdash.WEB_COMMANDS))

    def test_display_firmware_never_writes_to_serial_after_boot(self) -> None:
        """The display's only Serial output is its boot log in setup()."""
        source = (ROOT / "experiments" / "bench-display" / "src" / "main.cpp").read_text()
        loop_body = source[source.index("void loop()"):]
        self.assertNotIn("Serial.print", loop_body)
        self.assertNotIn("Serial.write", loop_body)


if __name__ == "__main__":
    unittest.main()
