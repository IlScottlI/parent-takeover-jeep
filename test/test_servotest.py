"""The servo shaft test (TP-010 R4): parsing B1's report, the starting reading, test moves and their record."""

import json
import os
import subprocess
import sys
import tempfile
import threading
import time
import tty
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "bench"))

from displayframe import checksum, servo_line, servo_move_line  # noqa: E402
from servo_console import allowed_command  # noqa: E402
from servotest import ServoStatus, ServoTest, parse_servo_line  # noqa: E402

try:
    import serial  # noqa: F401  (the bridge needs pyserial)
    HAVE_SERIAL = True
except ImportError:
    HAVE_SERIAL = False


def status(t_ms, shaft=2000, on=False, pulse=None, last=1500, has_last=True):
    return ServoStatus(t_ms, on, pulse, 19000 if on else None, 1200, 2100, shaft, last, has_last)


def feed_steady(test, now, shaft, n=6, on=True, pulse=None, last=1500, t0=None):
    """n reports 200 ms apart ending at ``now``; pulses ON at the last commanded pulse unless told otherwise."""
    t0 = int((now - 0.2 * (n - 1)) * 1000) if t0 is None else t0
    pulse = (last if on else None) if pulse is None else pulse
    for k in range(n):
        test.feed(status(t0 + 200 * k, shaft, on, pulse, last), now - 0.2 * (n - 1 - k))


class Parsing(unittest.TestCase):
    def test_current_firmware_line(self):
        st = parse_servo_line("S,1234,ON,1550,18800,1210,2140,2051,1550")
        self.assertEqual((st.on, st.pulse_us, st.shaft, st.last_us, st.has_last), (True, 1550, 2051, 1550, True))

    def test_off_and_no_pulse_yet(self):
        st = parse_servo_line("S,10,OFF,-,-,1210,2140,2051,-")
        self.assertEqual((st.on, st.pulse_us, st.off_in_ms, st.last_us, st.has_last), (False, None, None, None, True))

    def test_build_without_the_shaft_field_reads_unavailable_not_zero(self):
        st = parse_servo_line("S,10,OFF,-,-,1210,2140")  # 0e71384: six values after S
        self.assertIsNone(st.shaft)
        self.assertFalse(st.has_last)

    def test_shaft_without_last_pulse(self):
        st = parse_servo_line("S,10,OFF,-,-,1210,2140,2051")  # ddf8b11
        self.assertEqual((st.shaft, st.has_last), (2051, False))

    def test_other_lines(self):
        self.assertEqual(parse_servo_line("I,fw_rev,abc"), {"fw_rev": "abc"})
        for line in ("", "D,1,2,3,4,5,6,7", "S,1,MAYBE,-,-,1,2", "S,x,OFF,-,-,1,2", "L,1a2b,1*00"):
            self.assertIsNone(parse_servo_line(line))


class Baseline(unittest.TestCase):
    def test_recorded_when_steady_and_moves_nothing(self):
        t = ServoTest()
        feed_steady(t, 10.0, 2040)
        result, text = t.record_baseline(10.0)
        self.assertEqual(result, "OK", text)
        self.assertEqual((t.baseline, t.baseline_us), (2040, 1500))
        self.assertIn("nothing moved", text)

    def test_refused_while_the_reading_moves(self):
        t = ServoTest()
        for k, v in enumerate((2000, 2030, 2060, 2090, 2120)):
            t.feed(status(k * 200, v), 9.2 + 0.2 * k)
        self.assertEqual(t.record_baseline(10.0)[0], "REFUSED")
        self.assertIsNone(t.baseline)

    def test_refused_without_the_shaft_field(self):
        t = ServoTest()
        for k in range(5):
            t.feed(ServoStatus(k * 200, False, None, None, 1, 2, None, None, False), 9.2 + 0.2 * k)
        result, text = t.record_baseline(10.0)
        self.assertEqual(result, "REFUSED")
        self.assertIn("unavailable", text)
        self.assertEqual(t.shaft_state(10.0), "NO_FIELD")

    def test_refused_without_a_current_report(self):
        t = ServoTest()
        feed_steady(t, 10.0, 2040)
        self.assertEqual(t.record_baseline(11.0)[0], "REFUSED")


class Moves(unittest.TestCase):
    def ready(self):
        t = ServoTest()
        feed_steady(t, 10.0, 2040)
        self.assertEqual(t.record_baseline(10.0)[0], "OK")
        return t

    def test_move_needs_the_starting_reading(self):
        t = ServoTest()
        feed_steady(t, 10.0, 2040)
        result, text, line = t.move_line(50, 10.0)
        self.assertEqual((result, line), ("REFUSED", None))
        self.assertIn("starting reading", text)

    def test_move_is_one_step_inside_the_range(self):
        t = self.ready()
        for step in (0, 100, -100, 25):
            self.assertEqual(t.move_line(step, 10.0)[0], "REFUSED", step)
        result, _, line = t.move_line(50, 10.0)
        self.assertEqual((result, line), ("OK", "MOVE 1550\n"))
        self.assertEqual(allowed_command(line), "MOVE 1550")

    def test_move_refused_at_the_test_range_edge(self):
        t = ServoTest()
        feed_steady(t, 10.0, 2040, last=1600)
        t.record_baseline(10.0)
        self.assertIn("outside", t.move_line(50, 10.0)[1])
        self.assertEqual(t.move_line(-50, 10.0)[2], "MOVE 1550\n")

    def test_move_refused_before_a_center_since_b1_started(self):
        t = ServoTest()
        feed_steady(t, 10.0, 2040, last=None)
        t.record_baseline(10.0)
        self.assertIn("CENTER", t.move_line(50, 10.0)[1])

    def test_move_refused_on_a_build_without_moves(self):
        t = ServoTest()
        for k in range(5):
            t.feed(ServoStatus(k * 200, False, None, None, 1, 2, 2040, None, False), 9.2 + 0.2 * k)
        t.record_baseline(10.0)
        self.assertIn("no test moves", t.move_line(50, 10.0)[1])

    def test_a_move_is_measured_before_and_after(self):
        t = self.ready()
        t.move_line(50, 10.0)
        self.assertEqual(t.move_line(50, 10.05)[0], "REFUSED")  # one at a time
        now, t_ms = 10.0, 10_000
        for k in range(1, 4):  # moving
            now += 0.2
            t_ms += 200
            t.feed(status(t_ms, 2040 + 25 * k, True, 1550, 1550), now)
            t.update(now)
        self.assertIsNotNone(t.active.confirmed_at)
        for _ in range(6):  # settled at 2102
            now += 0.2
            t_ms += 200
            t.feed(status(t_ms, 2102, True, 1550, 1550), now)
            t.update(now)
        m = t.moves[0]
        self.assertTrue(m.done)
        self.assertTrue(m.settled)
        self.assertEqual((m.prev_us, m.new_us, m.before, m.after, m.delta), (1500, 1550, 2040, 2102, 62))
        self.assertIsNone(t.active)

    def test_a_move_b1_never_applies_is_not_recorded(self):
        t = self.ready()
        t.move_line(50, 10.0)
        now = 10.0
        for k in range(1, 8):
            now += 0.2
            t.feed(status(10_000 + 200 * k, 2040, True, 1500, 1500), now)  # still 1500: the move never applied
            events = t.update(now)
        self.assertEqual(t.moves, [])
        self.assertIsNone(t.active)
        self.assertTrue(any("not applied" in e for e in events) or t.moves == [])

    def test_pulses_stopping_mid_move_marks_it_not_settled(self):
        t = self.ready()
        t.move_line(50, 10.0)
        t.feed(status(10_200, 2060, True, 1550, 1550), 10.2)
        t.update(10.2)
        t.feed(status(10_400, 2070, False, None, 1550), 10.4)
        t.update(10.4)
        m = t.moves[0]
        self.assertEqual((m.after, m.settled), (2070, False))
        self.assertIn("pulses stopped", m.note)

    def test_rotation_is_recorded_for_the_latest_finished_move_and_summarised(self):
        t = self.ready()
        self.assertEqual(t.record_rotation("CW")[0], "REFUSED")  # nothing finished yet
        t.move_line(50, 10.0)
        now, t_ms = 10.0, 10_000
        for _ in range(7):  # confirmed at the first report, steady after a full second more
            now += 0.2
            t_ms += 200
            t.feed(status(t_ms, 2110, True, 1550, 1550), now)
            t.update(now)
        self.assertEqual(t.record_rotation("SIDEWAYS")[0], "REFUSED")
        result, text = t.record_rotation("CW")
        self.assertEqual(result, "OK", text)
        self.assertEqual(t.moves[0].rotation, "CW")
        self.assertIn("counts UP", t.summary())
        self.assertIn("seen clockwise 1 of 1", t.summary())

    def test_b1_restart_ends_a_move_and_needs_a_center(self):
        t = self.ready()
        t.move_line(50, 10.0)
        t.feed(status(10_200, 2060, True, 1550, 1550), 10.2)
        t.update(10.2)
        events = t.feed(status(150, 2061, False, None, None), 10.4)
        self.assertTrue(any("restarted" in e for e in events))
        self.assertFalse(t.moves[0].settled)
        self.assertEqual(t.restarts, 1)

    def test_center_and_off_lines_are_allowed_commands(self):
        t = self.ready()
        self.assertEqual(allowed_command(t.center_line(10.0)[2]), "ENABLE CENTER")
        self.assertEqual(allowed_command(t.off_line(10.0)[2]), "OFF")


class FreshBaselineAfterInterruption(unittest.TestCase):
    """Any break in the run of pulses or in the links clears the starting reading; moves then need a new one, taken
    from a full fresh second of readings and a new tap. An old or missing reading never allows a move."""

    def ready(self):
        t = ServoTest()
        feed_steady(t, 10.0, 2040)
        self.assertEqual(t.record_baseline(10.0)[0], "OK")
        self.assertIsNone(t.move_blocker(50, 10.0))
        return t

    def assert_cleared(self, t, now):
        self.assertIsNone(t.baseline)
        self.assertIsNone(t.baseline_us)
        for step in (50, -50):
            self.assertIsNotNone(t.move_blocker(step, now))
            self.assertEqual(t.move_line(step, now)[0], "REFUSED")

    def test_off_sent_clears_it(self):
        t = self.ready()
        result, text, line = t.off_line(10.0)
        self.assertEqual(line, "OFF\n")
        self.assertIn("starting reading cleared", text)
        self.assertEqual(t.steadiness(10.0), (False, None))  # no reading survives the clear
        self.assert_cleared(t, 10.0)

    def test_off_seen_in_b1_report_clears_it(self):
        t = self.ready()  # e.g. B1's own 20 s limit, or OFF sent by someone else
        events = t.feed(status(10_200, 2040, False, None, 1500), 10.2)
        self.assertTrue(any("cleared (pulses OFF)" in e for e in events), events)
        self.assert_cleared(t, 10.2)

    def test_while_off_no_baseline_and_no_move(self):
        t = ServoTest()
        feed_steady(t, 10.0, 2040, on=False)
        self.assertIn("pulses are OFF", t.record_baseline(10.0)[1])
        t.baseline, t.baseline_us = 2040, 1500  # even with a starting reading somehow present
        self.assertIn("pulses are OFF", t.move_blocker(50, 10.0))

    def test_recenter_clears_it_and_a_new_one_needs_a_fresh_second(self):
        t = self.ready()
        result, text, line = t.center_line(10.0)
        self.assertEqual(line, "ENABLE CENTER\n")
        self.assertIn("starting reading cleared", text)
        self.assert_cleared(t, 10.0)
        now, t_ms = 10.0, 10_000
        for k in range(1, 5):  # four steady reports: 0.8 s, not yet a fresh second
            now, t_ms = 10.0 + 0.2 * k, t_ms + 200
            t.feed(status(t_ms, 2040, True, 1500, 1500), now)
            self.assertEqual(t.record_baseline(now)[0], "REFUSED", now)
        self.assert_cleared(t, now)
        now, t_ms = 11.05, t_ms + 250  # a full second after the clear
        t.feed(status(t_ms, 2040, True, 1500, 1500), now)
        self.assertIsNone(t.baseline)  # readings alone never record it: it takes the tap
        self.assertEqual(t.record_baseline(now)[0], "OK")
        self.assertIsNone(t.move_blocker(50, now))

    def test_b1_restart_clears_it(self):
        t = self.ready()
        events = t.feed(status(150, 2040, False, None, None), 10.2)
        self.assertTrue(any("cleared (B1 restarted)" in e for e in events), events)
        self.assert_cleared(t, 10.2)

    def test_b1_report_gap_clears_it(self):
        t = self.ready()
        self.assertIsNotNone(t.move_blocker(50, 10.7))  # old reading (0.7 s): no move even before reports resume
        events = t.feed(status(11_000, 2040, True, 1500, 1500), 11.0)
        self.assertTrue(any("reports stopped" in e for e in events), events)
        self.assert_cleared(t, 11.0)

    def test_missing_reading_never_allows_a_move(self):
        t = self.ready()
        t.feed(ServoStatus(10_200, True, 1500, 19000, 1200, 2100, None, 1500, True), 10.2)  # shaft field gone
        self.assertEqual(t.move_line(50, 10.2)[0], "REFUSED")
        self.assertEqual(t.move_line(50, 99.0)[0], "REFUSED")  # no report at all


class DisplayLines(unittest.TestCase):
    def check(self, line):
        body, _, cs = line.rstrip("\n").rpartition("*")
        self.assertEqual(checksum(body), cs)
        return body.split(",")

    def test_v_line(self):
        st = ServoStatus(1, True, 1550, 18800, 1200, 2100, 2051, 1550, True)
        f = self.check(servo_line("LIVE", st, "OK", True, 3, 2040, 1500, False, "a, b * c"))
        self.assertEqual(len(f), 16)
        self.assertEqual(f[:10], ["V", "LIVE", "ON", "1550", "19", "1550", "1200", "2100", "2051", "OK"])
        self.assertEqual(f[15], "a; b   c")

    def test_v_line_without_data(self):
        f = self.check(servo_line("OFFLINE", None, "NO_DATA", False, None, None, None, False, ""))
        self.assertEqual(f[2:9], ["-"] * 7)

    def test_w_lines(self):
        from servotest import Move
        m = Move(2, 1550, 1600, 2102, 0.0, 0.1, 2160, True, "", "CCW")
        self.assertEqual(self.check(servo_move_line(0, m)), ["W", "0", "2", "1550", "1600", "2102", "2160", "58", "1", "CCW"])
        self.assertEqual(self.check(servo_move_line(3, None))[2:], ["-"] * 8)


class FakeServoCenter(threading.Thread):
    """Speaks experiments/servo-center's protocol on a pseudo-terminal, with the same MOVE rules."""

    def __init__(self, shaft_field=True, window=(1400, 1600), travel=(None, None), linkage_k=None):
        super().__init__(daemon=True)
        self.window, self.travel, self.linkage_k = window, travel, linkage_k
        self.max_step = 50
        self.lower = 2141 if linkage_k is not None else 2100
        self.master, slave = os.openpty()
        tty.setraw(self.master)
        tty.setraw(slave)
        self.path, self.slave = os.ttyname(slave), slave
        self.on, self.pulse, self.last, self.shaft = False, None, None, 2040
        self.received, self.stop, self.buf, self.t0 = [], False, b"", time.monotonic()
        self.shaft_field = shaft_field
        self.lock = threading.Lock()

    def handle(self, line):
        with self.lock:
            self.received.append(line)
        if line == "ENABLE CENTER":
            self.on, self.pulse, self.last = True, 1500, 1500
            if self.linkage_k is not None:
                self.lower = 2141
        elif line == "OFF":
            self.on, self.pulse = False, None
        elif line.startswith("MOVE "):
            us = int(line[5:])
            if self.on and self.window[0] <= us <= self.window[1] and 0 < abs(us - self.last) <= self.max_step:
                self.on, self.pulse, self.last = True, us, us
                lo, hi = self.travel
                pos = max(lo or 0, min(hi or 9999, us))  # the spline stops at its travel ends
                self.shaft = 2040 + (pos - 1500) * 12 // 10  # +60 counts per +50 us
                if self.linkage_k is not None:  # the servo on the tie rod: the front wheels follow
                    self.lower = round(2141 + self.linkage_k * (us - 1500))
            else:
                os.write(self.master, b"I,refused,not allowed\n")

    def run(self):
        next_report = 0.0
        while not self.stop:
            try:
                import select
                if select.select([self.master], [], [], 0.02)[0]:
                    self.buf += os.read(self.master, 1024)
                    *lines, self.buf = self.buf.split(b"\n")
                    for raw in lines:
                        self.handle(raw.decode().strip())
                now = time.monotonic()
                if now >= next_report:
                    t = int((now - self.t0) * 1000)
                    head = f"S,{t},{'ON' if self.on else 'OFF'},{self.pulse or '-'},{15000 if self.on else '-'},1200,{self.lower}"
                    tail = f",{self.shaft},{self.last or '-'}" if self.shaft_field else ""
                    os.write(self.master, (head + tail + "\n").encode())
                    if t // 200 % 5 == 0:  # identity now and then, as at B1's boot
                        os.write(self.master, f"I,moves,MOVE <us>: up to 50 us from the last pulse, "
                                              f"{self.window[0]}..{self.window[1]} us, only while pulses are ON\n".encode())
                    next_report = now + 0.2
            except OSError:
                return


class FakeDisplay:
    def __init__(self):
        self.master, slave = os.openpty()
        tty.setraw(self.master)
        tty.setraw(slave)
        self.path, self.slave, self.buf, self.lines, self.rid = os.ttyname(slave), slave, b"", [], 0
        self.boot, self.quiet = "ab12", False

    def send(self, body):
        os.write(self.master, f"{body}*{checksum(body)}\n".encode())

    def heartbeat(self):
        if not self.quiet:
            self.send(f"H,{self.boot},test,5D,SERVO,upper,1,0")

    def request(self, cmd, arg="-"):
        self.rid += 1
        self.send(f"K,{self.boot},{self.rid},{cmd},servo,{arg}")
        return self.rid

    def pump(self):
        import select
        while select.select([self.master], [], [], 0)[0]:
            self.buf += os.read(self.master, 65536)
        *done, self.buf = self.buf.split(b"\n")
        self.lines += [d.decode() for d in done]

    def wait(self, pred, timeout=6.0):
        end = time.monotonic() + timeout
        while time.monotonic() < end:
            self.heartbeat()
            self.pump()
            for line in self.lines:
                if pred(line):
                    return line
            time.sleep(0.05)
        return None

    def answer(self, rid, timeout=4.0):
        return self.wait(lambda line: line.startswith(f"A,{self.boot},{rid},"), timeout)

    def baseline(self):
        """The starting reading the latest V line shows ('-' when none)."""
        self.wait(lambda line: False, 0.3)
        return self.latest("V")[12]

    def latest(self, kind):
        self.pump()
        found = [line for line in self.lines if line.startswith(kind + ",")]
        return found[-1].rpartition("*")[0].split(",") if found else None


@unittest.skipUnless(HAVE_SERIAL and os.name == "posix", "needs pyserial and pseudo-terminals")
class BridgeEndToEnd(unittest.TestCase):
    def run_bridge(self, b1, disp):
        self.tmp = tempfile.TemporaryDirectory()
        self.cmd = Path(self.tmp.name) / "servo-sweep.cmd"
        proc = subprocess.Popen([sys.executable, str(ROOT / "tools/bench/servo_bench.py"), "--b1", b1.path, "--display",
                                 disp.path, "--log-dir", self.tmp.name], stdin=subprocess.DEVNULL,
                                stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        self.addCleanup(self.tmp.cleanup)
        self.addCleanup(lambda: (proc.poll() is None and proc.kill(), proc.wait()))
        return proc

    def test_center_baseline_move_rotation_and_off_at_stop(self):
        b1, disp = FakeServoCenter(), FakeDisplay()
        b1.start()
        self.addCleanup(setattr, b1, "stop", True)
        proc = self.run_bridge(b1, disp)
        self.assertIsNotNone(disp.wait(lambda line: line.startswith("V,LIVE,")), "no live V line")
        self.assertIn(",REFUSED,", disp.answer(disp.request("SMOVE", "+50")))  # no starting reading yet
        self.assertIn(",OK,", disp.answer(disp.request("SCENTER")))
        time.sleep(1.2)  # steady window
        self.assertIn(",OK,", disp.answer(disp.request("SBASE")))
        self.assertEqual(b1.received, ["ENABLE CENTER"])  # the starting reading moved nothing
        self.assertIn(",OK,", disp.answer(disp.request("SMOVE", "+50")))
        row = disp.wait(lambda line: line.startswith("W,0,1,1500,1550,2040,2100,60,1,"), 8.0)
        self.assertIsNotNone(row, disp.latest("W"))
        self.assertIn(",OK,", disp.answer(disp.request("SROT", "CW")))
        self.assertIsNotNone(disp.wait(lambda line: line.startswith("W,0,1,1500,1550,2040,2100,60,1,CW*")))
        v = disp.latest("V")
        self.assertIn("counts UP", v[15])
        self.assertIn(",REFUSED,", disp.answer(disp.request("START")))  # a steering-loop request never reaches B1
        proc.terminate()
        proc.wait(5)
        time.sleep(0.2)
        self.assertEqual(b1.received, ["ENABLE CENTER", "MOVE 1550", "OFF"])
        log = (Path(self.tmp.name)).glob("servo-test-*-moves.jsonl")
        text = "".join(p.read_text() for p in log)
        self.assertIn('"kind": "move"', text)
        self.assertIn('"rotation": "CW"', text)

    def test_old_firmware_shows_the_shaft_reading_unavailable(self):
        b1, disp = FakeServoCenter(shaft_field=False), FakeDisplay()
        b1.start()
        self.addCleanup(setattr, b1, "stop", True)
        self.run_bridge(b1, disp)
        v = disp.wait(lambda line: line.startswith("V,LIVE,"))
        self.assertIsNotNone(v)
        f = v.rpartition("*")[0].split(",")
        self.assertEqual((f[8], f[9]), ("-", "NO_FIELD"))
        self.assertIn(",REFUSED,", disp.answer(disp.request("SBASE")))

    def started(self):
        b1, disp = FakeServoCenter(), FakeDisplay()
        b1.start()
        self.addCleanup(setattr, b1, "stop", True)
        proc = self.run_bridge(b1, disp)
        self.assertIsNotNone(disp.wait(lambda line: line.startswith("V,LIVE,")), "no live V line")
        self.assertIn(",OK,", disp.answer(disp.request("SCENTER")))
        disp.wait(lambda line: False, 1.2)
        self.assertIn(",OK,", disp.answer(disp.request("SBASE")))
        self.assertEqual(disp.baseline(), "2040")
        return b1, disp, proc

    def test_off_and_recenter_clear_the_starting_reading(self):
        b1, disp, _ = self.started()
        self.assertIn(",OK,", disp.answer(disp.request("SOFF")))
        self.assertEqual(disp.baseline(), "-")
        self.assertIn(",REFUSED,", disp.answer(disp.request("SMOVE", "+50")))
        self.assertIn(",OK,", disp.answer(disp.request("SCENTER")))
        self.assertIn(",REFUSED,", disp.answer(disp.request("SBASE")))  # not a fresh second yet
        self.assertIn(",REFUSED,", disp.answer(disp.request("SMOVE", "+50")))
        disp.wait(lambda line: False, 1.2)
        self.assertIn(",OK,", disp.answer(disp.request("SBASE")))
        self.assertIn(",OK,", disp.answer(disp.request("SCENTER")))  # a re-center clears it again
        self.assertEqual(disp.baseline(), "-")
        self.assertIn(",REFUSED,", disp.answer(disp.request("SMOVE", "-50")))
        self.assertEqual(b1.received, ["ENABLE CENTER", "OFF", "ENABLE CENTER", "ENABLE CENTER"])

    def test_crowpanel_restart_or_silence_clears_the_starting_reading(self):
        b1, disp, _ = self.started()
        disp.boot = "cd34"  # the CrowPanel restarted: a new boot id
        self.assertEqual(disp.baseline(), "-")
        self.assertIn(",REFUSED,", disp.answer(disp.request("SMOVE", "+50")))
        disp.wait(lambda line: False, 1.2)
        self.assertIn(",OK,", disp.answer(disp.request("SBASE")))
        disp.quiet = True  # silent for 3 s with pulses on: OFF, and the reading is cleared
        time.sleep(3.6)
        disp.quiet = False
        self.assertEqual(disp.baseline(), "-")
        self.assertEqual(b1.received[-1], "OFF")
        self.assertIn(",REFUSED,", disp.answer(disp.request("SMOVE", "+50")))

    def sweep_ready(self, **fake):
        b1, disp = FakeServoCenter(**fake), FakeDisplay()
        b1.start()
        self.addCleanup(setattr, b1, "stop", True)
        proc = self.run_bridge(b1, disp)
        self.assertIsNotNone(disp.wait(lambda line: line.startswith("V,LIVE,")), "no live V line")
        disp.wait(lambda line: False, 1.5)  # identity seen
        return b1, disp, proc

    def test_range_sweep_from_the_pc(self):
        b1, disp, _ = self.sweep_ready(window=(500, 2500), travel=(1400, 1600))
        self.cmd.write_text("SWEEP\n")
        self.assertIsNotNone(disp.wait(lambda line: b1.received[-1:] == ["MOVE 1550"], 4.0), b1.received)
        self.assertIn("a sweep is running", disp.answer(disp.request("SCENTER")))  # manual requests refused
        self.assertIsNotNone(disp.wait(lambda line: b1.received[-1:] == ["OFF"], 45.0), b1.received)
        self.assertEqual(b1.received, ["ENABLE CENTER"] + [f"MOVE {us}" for us in (
            1550, 1600, 1650, 1600, 1550, 1500, 1450, 1400, 1350, 1400, 1450, 1500)] + ["OFF"])
        text = "".join(p.read_text() for p in Path(self.tmp.name).glob("servo-test-*-moves.jsonl"))
        result = [json.loads(x) for x in text.splitlines() if '"sweep_result"' in x][-1]
        self.assertEqual(result["phase"], "done")
        self.assertEqual((result["ends"]["up"]["last_moving_us"], result["ends"]["down"]["last_moving_us"]), (1600, 1400))

    def test_servo_off_on_the_crowpanel_ends_the_sweep(self):
        b1, disp, _ = self.sweep_ready(window=(500, 2500))
        self.cmd.write_text("SWEEP\n")
        self.assertIsNotNone(disp.wait(lambda line: b1.received[-1:] == ["MOVE 1600"], 8.0), b1.received)
        self.assertIn(",OK,", disp.answer(disp.request("SOFF")))
        disp.wait(lambda line: False, 2.5)
        self.assertEqual(b1.received[-1], "OFF")
        self.assertEqual(b1.received.count("OFF"), 1)
        self.assertNotIn("MOVE 1650", b1.received)

    def test_sweep_refused_without_the_wide_window(self):
        b1, disp, _ = self.sweep_ready()  # the d83f8d0 window, 1400..1600
        for command in ("SWEEP", "LINK 2516 1813 2141"):
            self.cmd.write_text(command + "\n")
            disp.wait(lambda line: False, 1.0)
        self.assertEqual(b1.received, [])

    def test_linkage_sweep_from_the_pc(self):
        b1, disp, _ = self.sweep_ready(window=(500, 2500), linkage_k=-5)  # 50 counts per 10 us, towards the right
        self.cmd.write_text("LINK 2516 1813 2141\n")
        self.assertIsNotNone(disp.wait(lambda line: b1.received[-1:] == ["OFF"], 40.0), b1.received)
        self.assertEqual(b1.received, ["ENABLE CENTER"] + [f"MOVE {us}" for us in (
            1510, 1520, 1530, 1520, 1510, 1500, 1490, 1480, 1470, 1460, 1470, 1480, 1490, 1500)] + ["OFF"])
        logs = Path(self.tmp.name)
        text = "".join(p.read_text() for p in logs.glob("servo-test-*-moves.jsonl"))
        result = [json.loads(x) for x in text.splitlines() if '"sweep_result"' in x][-1]
        self.assertEqual((result["sweep"], result["phase"], result["sign"]), ("LinkageSweep", "done", -1))
        self.assertIn("turns the wheels RIGHT", result["summary"])
        events = "".join(p.read_text() for p in logs.glob("servo-test-*-events.log"))
        self.assertIn("steadiness follows the shaft reading again", events)  # back to the shaft afterwards

    def test_bridge_killed_outright_sends_nothing_more(self):
        """SIGKILL: no clean-up runs, so no OFF is sent. Stopping the pulses then rests on B1's own 20 s limit
        (proved on the host by test_servo_center_host.py)."""
        b1, disp, proc = self.started()
        proc.kill()
        proc.wait(5)
        time.sleep(0.5)
        self.assertEqual(b1.received, ["ENABLE CENTER"])
        self.assertTrue(b1.on)


if __name__ == "__main__":
    unittest.main()
