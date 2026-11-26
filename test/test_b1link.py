"""Tests of the bridge's link to B1's steering loop firmware (Feature 007): the line formats against
B1's own C++ parser and formatter, the link logic, and the real bridge with a fake loop B1 and a fake
CrowPanel on pseudo-terminals."""

from __future__ import annotations

import http.client
import json
import os
import select
import shutil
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
sys.path.insert(0, str(Path(__file__).resolve().parent))

from b1link import Answer, B1Link, LoopStatus, MotorStatus, cal_gen, framed, gen_label, parse_b1_line  # noqa: E402
from benchmath import Sample  # noqa: E402
from calservice import CalibrationService  # noqa: E402
from displayframe import checksum  # noqa: E402

try:
    import serial  # noqa: F401
    HAVE_SERIAL = True
except ImportError:
    HAVE_SERIAL = False

UPPER = {"left": 3904, "center": 2353, "right": 27}
LOWER = {"left": 300, "center": 2000, "right": 3800}


def status(state="OFF", gen=0, boot="1a2b", last_id=0) -> LoopStatus:
    return LoopStatus(boot, 100, state, "-", None, 0.0, 0.0, 0.0, 0, False, gen, True, True, last_id)


class Lines(unittest.TestCase):
    def test_parse_sensor_loop_and_answer_lines(self) -> None:
        self.assertEqual(parse_b1_line("D,50,50,2048,2000,2100,1550,0"), ("upper", Sample(50, 50, 2048, 2000, 2100, 1550, 0)))
        self.assertEqual(parse_b1_line("E,50,50,1000,990,1010,760,0")[0], "lower")
        body = "L,1a2b,130,TRACKING,-,1502,100,0,100,1,0,65538,1,1,4"
        st = parse_b1_line(f"{body}*{checksum(body)}")
        self.assertIsInstance(st, LoopStatus)
        self.assertEqual((st.state, st.pulse_us, st.requested, st.actual, st.moving, st.gen), ("TRACKING", 1502, 10.0, 0.0, 1, 65538))
        self.assertIsNone(parse_b1_line(f"{body}*00"))  # bad checksum: never acted on
        body = "L,1a2b,130,TRACKING,-,1502,100,0,100,1,0,65538,1,1,4,2000,100,WHEEL,OK,1010,1,350,300,R"
        st = parse_b1_line(f"{body}*{checksum(body)}")
        self.assertEqual((st.source, st.left_end, st.pickup), ("WHEEL", 300, "R"))  # Feature 009 D7
        body = "L,1a2b,100,OFF,-,-,-,-,-,0,0,0,0,0,0"
        st = parse_b1_line(f"{body}*{checksum(body)}")
        self.assertIsNone(st.pulse_us)
        self.assertIsNone(st.requested)
        which, sample = parse_b1_line("F,1000,50,1234,1200,1260,1010,0")  # the pedal's pin (Feature 009 S10)
        self.assertEqual((which, sample.raw_mean, sample.mv_mean), ("pedal", 1234, 1010))
        body = "R,1a2b,5,REFUSED,center both pots first (within 5 %)"
        self.assertEqual(parse_b1_line(f"{body}*{checksum(body)}"), Answer("1a2b", 5, "REFUSED", "center both pots first (within 5 %)"))
        self.assertEqual(parse_b1_line("I,boot,1a2b"), {"boot": "1a2b"})

    def test_motor_line(self) -> None:  # Feature 010 Step 2: the RoboClaw link
        body = "M,1a2b,5000,1,128,123,-10,234,03000000,23073000,250,0,0,1,640,900"
        st = parse_b1_line(f"{body}*{checksum(body)}")
        self.assertIsInstance(st, MotorStatus)
        self.assertEqual((st.online, st.batt_v, st.m1_a, st.m2_a, st.temp_c), (True, 12.8, 1.23, -0.1, 23.4))
        self.assertEqual((st.status, st.status_seen, st.reads, st.resets, st.reply_us_max), (0x03000000, 0x23073000, 250, 1, 900))
        body = "M,1a2b,100,0,-,-,-,-,-,00000000,0,5,0,0,0,0"  # nothing read yet
        st = parse_b1_line(f"{body}*{checksum(body)}")
        self.assertEqual((st.online, st.batt_v, st.status, st.timeouts), (False, None, None, 5))
        self.assertIsNone(parse_b1_line(f"{body}*00"))  # bad checksum
        body = "M,1a2b,200,1,128,0,0,234,03000000,03000000,40,0,0,1,900,1200,1,6553,6553"  # with settings and duty
        st = parse_b1_line(f"{body}*{checksum(body)}")
        self.assertEqual((st.settings_ok, st.duty1, st.duty2), (True, 6553, 6553))
        body = ("M,1a2b,300,1,127,93,-121,279,03000000,c3000000,400,0,0,1,1200,9000,1,6553,6553,"
                "1,-,200,1000,20,0,20,100,700,2700,1234,-1000,XBOX")  # Feature 010 propulsion
        st = parse_b1_line(f"{body}*{checksum(body)}")
        self.assertEqual((st.armed, st.reason, st.out_pct, st.req_pct, st.cap, st.boost, st.source),
                         (True, "-", 20.0, 100.0, 20, False, "XBOX"))
        self.assertEqual((st.max_power, st.boost_power, st.pedal_lo, st.pedal_hi, st.pedal_raw, st.stick_pct),
                         (20, 100, 700, 2700, 1234, -100.0))

    def test_motor_settings_follow_the_m_line(self) -> None:  # Feature 010: MAX_POWER and friends live in M
        from b1link import B1Link
        from displayframe import motors_line
        link = B1Link()
        body = "L,1a2b,100,OFF,-,-,-,-,-,0,0,0,1,1,0"
        link.feed_status(parse_b1_line(f"{body}*{checksum(body)}"), 0.0)
        self.assertIsNone(link.setting_line("MAX_POWER", 25, 0.0))  # no M line yet: nothing to compare
        body = ("M,1a2b,300,1,127,0,0,279,03000000,03000000,400,0,0,1,1200,9000,1,0,0,"
                "0,NOT_ARMED,0,0,20,0,20,100,0,0,700,0,KID")
        link.feed_motors(parse_b1_line(f"{body}*{checksum(body)}"), 0.0)
        line = link.setting_line("MAX_POWER", 25, 0.0)
        self.assertTrue(line and line.startswith("N,1a2b,") and line.split("*")[0].endswith(",25"))
        self.assertIsNone(link.setting_line("BOOST_POWER", 100, 0.0))  # B1 already has it
        p = motors_line("LIVE", link.live_motors(0.1), {"MAX_POWER": 25, "BOOST_POWER": 100, "PEDAL_LO": 0, "PEDAL_HI": 0})
        self.assertTrue(p.startswith("P,LIVE,1,1,0,NOT_ARMED,0,0,20,0,KID,127,"))
        self.assertIsNone(link.live_motors(5.0))  # stale

    def test_calibration_generation_needs_both_sensors(self) -> None:
        self.assertEqual(cal_gen(1, None), 0)
        self.assertEqual(cal_gen(None, 2), 0)
        self.assertEqual(cal_gen(1, 2), 65538)
        self.assertEqual(gen_label(65538), "U#1/L#2")
        self.assertEqual(gen_label(0), "none")


@unittest.skipUnless(shutil.which("g++"), "g++ not installed")
class SameProtocolAsB1(unittest.TestCase):
    """The lines the bridge builds are the lines B1's C++ parser accepts, and the reverse."""

    def test_round_trip_with_b1_code(self) -> None:
        project = ROOT / "experiments" / "steer-loop"
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / "proto"
            build = subprocess.run(["g++", "-std=c++17", "-I", str(project / "lib/steerloop"), str(project / "lib/steerloop/steerloop.cpp"),
                                    str(project / "test/host/protocol_tool.cpp"), "-o", str(exe)], capture_output=True, text=True)
            self.assertEqual(build.returncode, 0, build.stderr)
            link = B1Link()
            link.feed_status(status(), 0.0)
            lines = [link.cal_line(65538, UPPER, LOWER, 0.0), link.command("S", 0.1, None, "t"), link.command("H", 0.2, None, "t"),
                     link.command("X", 0.3, None, "t"), link.heartbeat(0.4), framed("P,1a2b,9,0"), "S,1a2b,3*00\n"]
            run = subprocess.run([str(exe)], input="".join(lines), capture_output=True, text=True, timeout=10)
            out = run.stdout.splitlines()
            self.assertEqual(out[0], "P 1a2b 1 65538 3904 2353 27 300 2000 3800")
            self.assertEqual(out[1].split()[:3], ["S", "1a2b", "2"])
            self.assertEqual(out[2].split()[:3], ["H", "1a2b", "3"])
            self.assertEqual(out[3].split()[:3], ["X", "1a2b", "4"])
            self.assertEqual(out[4].split()[:3], ["B", "0", "1"])
            self.assertEqual(out[5].split()[:4], ["P", "1a2b", "9", "0"])
            self.assertEqual(out[6], "BAD")
            off, tracking, answer = (parse_b1_line(x) for x in out[7:10])
            self.assertEqual((off.state, off.pulse_us, off.gen), ("OFF", None, 0))
            self.assertEqual((tracking.state, tracking.moving, tracking.gen, tracking.last_id), ("TRACKING", 1, 65538, 4))
            self.assertAlmostEqual(tracking.requested, 10.0, places=0)
            self.assertEqual(answer, Answer("1a2b", 5, "REFUSED", "center both pots first (within 5 %)"))


class Link(unittest.TestCase):
    def test_calibration_is_sent_only_while_b1_is_off_and_differs(self) -> None:
        link = B1Link()
        self.assertIsNone(link.cal_line(65538, UPPER, LOWER, 0.0))  # B1 not seen yet
        link.feed_status(status("ON_TARGET", gen=1), 0.0)
        self.assertIsNone(link.cal_line(65538, UPPER, LOWER, 0.1))  # running: never changed underneath it
        link.feed_status(status("OFF", gen=1), 1.0)
        line = link.cal_line(65538, UPPER, LOWER, 1.0)
        self.assertTrue(line.startswith("P,1a2b,1,65538,3904,2353,27,300,2000,3800*"))
        self.assertIsNone(link.cal_line(65538, UPPER, LOWER, 1.1))  # one in flight
        link.feed_status(status("OFF", gen=65538), 1.2)
        self.assertIsNone(link.cal_line(65538, UPPER, LOWER, 5.0))  # B1 holds it
        self.assertEqual([p.kind for p in link.expired(5.0)], ["P"])  # B1 never answered that one
        self.assertIsNone(link.cal_line(0, None, None, 5.0))  # B1's last report is stale: nothing sent
        link.feed_status(status("OFF", gen=65538), 5.0)
        self.assertTrue(link.cal_line(0, None, None, 5.0).startswith("P,1a2b,2,0*"))  # cleared when a sensor is

    def test_answers_match_commands_and_unanswered_ones_expire(self) -> None:
        link = B1Link()
        self.assertIsNone(link.command("S", 0.0, ("beef", 1), "CrowPanel"))  # boot unknown: nothing sent
        link.feed_status(status(), 0.0)
        link.command("S", 0.0, ("beef", 1), "CrowPanel")
        link.command("H", 0.1, ("beef", 2), "CrowPanel")
        self.assertIsNone(link.answer(Answer("9999", 1, "OK", "")))  # another boot's answer
        self.assertEqual(link.answer(Answer("1a2b", 1, "OK", "")).reply_to, ("beef", 1))
        self.assertIsNone(link.answer(Answer("1a2b", 1, "OK", "")))  # answered once
        self.assertEqual([p.request_id for p in link.expired(2.0)], [2])

    def test_speed_is_read_from_b1_and_resent_only_when_it_differs(self) -> None:
        line = framed("L,1a2b,100,OFF,-,-,-,-,-,0,0,0,1,1,0,250")
        st = parse_b1_line(line)
        self.assertEqual(st.speed, 250)
        self.assertIsNone(parse_b1_line(framed("L,1a2b,100,OFF,-,-,-,-,-,0,0,0,1,1,0")).speed)  # an older build
        link = B1Link()
        link.feed_status(st, 1.0)
        self.assertIsNone(link.speed_line(250, 1.0))  # already so
        v = link.speed_line(300, 1.0)
        self.assertTrue(v.startswith("V,1a2b,1,300*"))
        self.assertIsNone(link.speed_line(300, 1.1))  # one at a time
        link.feed_status(parse_b1_line(framed("L,1a2b,200,OFF,-,-,-,-,-,0,0,0,1,1,1,300")), 1.2)
        self.assertIsNone(link.speed_line(300, 3.0))
        old = parse_b1_line(framed("L,1a2b,300,OFF,-,-,-,-,-,0,0,0,1,1,1"))
        link.feed_status(old, 3.1)
        self.assertIsNone(link.speed_line(300, 3.1))  # a build without speed: never sent

    def test_calibration_is_open_while_off_or_jogging_only(self) -> None:
        link = B1Link()
        self.assertTrue(link.calibration_open(0.0))  # no B1 loop firmware at all
        for state, open_ in (("OFF", True), ("MANUAL", True), ("ON_TARGET", False), ("TRACKING", False), ("HOLD", False)):
            link.feed_status(status(state), 1.0)
            self.assertEqual(link.calibration_open(1.0), open_, state)
        link.feed_status(status("MANUAL"), 1.0)
        self.assertFalse(link.calibration_open(5.0))  # a stale report: unknown counts as running

    def test_restart_resets_ids_and_unknown_state_locks_calibration(self) -> None:
        link = B1Link()
        link.feed_status(status("HOLD"), 0.0)
        link.command("S", 0.0, None, "t")
        self.assertTrue(link.running(0.1))
        self.assertTrue(link.running(9.0))  # stale but last seen running: calibration stays locked
        self.assertIn("restarted", link.feed_status(status("OFF", boot="7777"), 10.0))
        self.assertEqual(link.next_id, 1)
        self.assertEqual(link.pending, {})
        self.assertFalse(link.running(10.1))

    def test_hold_at_stop_covers_a_start_b1_has_not_reported(self) -> None:
        link = B1Link()
        self.assertFalse(link.hold_at_stop(0.0))  # B1 never seen: nothing to hold, nothing to send it to
        link.feed_status(status("OFF"), 0.0)
        self.assertFalse(link.hold_at_stop(0.0))  # known OFF, no START sent
        link.command("S", 0.0, ("beef", 1), "CrowPanel")  # id 1
        self.assertTrue(link.hold_at_stop(0.01))  # sent, not answered
        link.answer(Answer("1a2b", 1, "OK", "servo loop started"))
        link.feed_status(status("OFF", last_id=0), 0.02)  # an L line written before B1 processed it
        self.assertTrue(link.hold_at_stop(0.02))  # answered, but no L line reflects it yet: the race
        link.feed_status(status("ON_TARGET", last_id=1), 0.05)
        self.assertTrue(link.hold_at_stop(0.05))  # running
        link.command("X", 0.1, None, "CrowPanel")  # id 2
        link.feed_status(status("OFF", last_id=2), 0.15)
        self.assertFalse(link.hold_at_stop(0.15))  # B1 reports OFF after processing everything sent

    def test_a_refused_start_settles_and_a_restart_clears_it(self) -> None:
        link = B1Link()
        link.feed_status(status("OFF"), 0.0)
        link.command("S", 0.0, None, "CrowPanel")
        link.feed_status(status("OFF", last_id=1), 0.05)  # B1 processed it and stayed OFF (refused)
        self.assertFalse(link.hold_at_stop(0.05))
        link.command("S", 0.1, None, "CrowPanel")  # id 2, then B1 restarts before reporting it
        self.assertTrue(link.hold_at_stop(0.1))
        link.feed_status(status("OFF", boot="7777"), 0.2)
        self.assertFalse(link.hold_at_stop(0.2))  # a restarted B1 is OFF and refuses the earlier boot's START


# ------------------------------------------------------------------------------------------- integration
def make_calibration(path: Path, lower: bool = True) -> None:
    svc = CalibrationService(path)
    t = [0]
    now = [100.0]

    def hold(sensor: str, value: int) -> None:
        for _ in range(12):
            t[0] += 50
            now[0] += 0.05
            svc.feed(sensor, Sample(t[0], 50, value, value - 20, value + 20, value * 3100 // 4095, 0), now[0])

    rid = [0]

    def req(cmd: str, sensor: str, arg: str = "-") -> None:
        rid[0] += 1
        result, msg = svc.request("setup", rid[0], cmd, sensor, arg, now[0])
        assert result == "OK", msg

    sensors = [("upper", UPPER)] + ([("lower", LOWER)] if lower else [])
    for sensor, pts in sensors:
        if sensor == "lower":
            req("PART", "lower", "cosmos-rv24yn")
        for code, point in (("L", "left"), ("C", "center"), ("R", "right")):
            hold(sensor, pts[point])
            req("CAP", sensor, code)
        req("SAVE", sensor)


class FakeLoopB1(threading.Thread):
    """Speaks B1's steering loop protocol on a pseudo-terminal, like experiments/steer-loop does."""

    def __init__(self) -> None:
        super().__init__(daemon=True)
        self.master, slave = os.openpty()
        tty.setraw(self.master)
        tty.setraw(slave)
        self.path = os.ttyname(slave)
        self.slave = slave
        self.boot = "1a2b"
        self.state, self.reason, self.gen, self.pulse = "OFF", "-", 0, None
        self.speed = 300  # a D28 build boots at linkageConfig()'s speed
        self.travel = 60  # and travel (D29)
        self.ends = {"Y": 380, "Z": 380}  # and the window's right and left ends, us from the center (D33, D37)
        self.right_stop: int | None = None  # a pulse the wheels stop following at: B1's jog stop, eased 30 us (D34)
        self.source = "WHEEL"  # and the control source (Feature 008, 009 D8)
        self.mapping = 1010  # and the button mapping (Feature 008 D20, D21)
        self.armed, self.max_power, self.boost_power, self.pedal = False, 20, 100, {"K": 0, "Q": 0}  # Feature 010
        self.fuse, self.kid_max, self.shifter = 30, 20, 0  # D13 (the budget), D14, D17
        self.last_id = 0
        self.received: list[str] = []
        self.answering = True
        self.frozen_report: tuple[str, int] | None = None  # (state, last_id) to report instead of the real ones
        self.stop = False
        self.buf = b""
        self.t_ms = 0
        self.lock = threading.Lock()

    def write(self, text: str) -> None:
        os.write(self.master, text.encode())

    def handle(self, line: str) -> None:
        body, _, cs = line.rpartition("*")
        if not body or checksum(body) != cs:
            return
        f = body.split(",")
        with self.lock:
            self.received.append(body)
        if f[0] == "B" or not self.answering:
            return
        if f[1] != self.boot:
            return self.write(framed(f"R,{f[1]},{f[2]},REFUSED,for an earlier B1 boot; not executed"))
        rid = int(f[2])
        if rid <= self.last_id:
            return self.write(framed(f"R,{self.boot},{rid},IGNORED,repeated or old request id; not executed"))
        self.last_id = rid
        result, msg = "OK", ""
        if f[0] == "P":
            if self.state != "OFF":
                result, msg = "REFUSED", "servo loop is running; turn the servo OFF before changing calibration"
            else:
                self.gen, msg = int(f[3]), "calibration loaded"
        elif f[0] == "S":
            if not self.gen:
                result, msg = "REFUSED", "no calibration of both sensors from the bench service"
            else:
                self.state, self.reason, self.pulse = "ON_TARGET", "-", self.pulse or 1500
                msg = "servo loop started"
        elif f[0] == "H":
            if self.state != "OFF":
                self.state, self.reason = "HOLD", "OPERATOR"
            msg = "holding the current pulse"
        elif f[0] == "X":
            self.state, self.reason, self.pulse, msg = "OFF", "-", None, "servo pulses stopped"
        elif f[0] == "V":
            if 100 <= int(f[3]) <= 2000:
                self.speed, msg = int(f[3]), f"steering speed {f[3]} us/s"
            else:
                result, msg = "REFUSED", "steering speed must be 100..2000 us/s"
        elif f[0] == "M":
            if self.state != "OFF":
                result, msg = "REFUSED", "turn the steering OFF before changing the buttons"
            else:
                self.mapping, msg = int(f[3]), "controller mapping set"
        elif f[0] == "A":  # Feature 010: ARM needs the steering loop running
            if f[3] == "0":
                self.armed, msg = False, "DISARMED"
            elif self.state not in ("TRACKING", "ON_TARGET"):
                result, msg = "REFUSED", "the steering loop is not running: START it first"
            else:
                self.armed, msg = True, "ARMED: hold the enable button and push the stick"
        elif f[0] == "N":
            self.max_power, msg = int(f[3]), "max power set"
        elif f[0] == "U":
            self.boost_power, msg = int(f[3]), "boost power set"
        elif f[0] in ("K", "Q"):
            self.pedal[f[0]], msg = int(f[3]), "pedal reading set"
        elif f[0] == "E":
            self.kid_max, msg = int(f[3]), "kid max power set"
        elif f[0] == "D":
            self.shifter, msg = int(f[3]), "shifter set"
        elif f[0] == "F":
            if self.armed:
                result, msg = "REFUSED", "DISARM before changing the fuse rating"
            else:
                self.fuse, msg = int(f[3]), "fuse rating set; motor current limit rewritten"
        elif f[0] == "G":
            msg = "pairing: hold the controller's pair button until its logo flashes fast"
            self.write("I,xbox_ctrl,PAIRING\n")
        elif f[0] == "O":
            if self.state == "MANUAL":  # on the fly, but not while jogging (Feature 009 D8)
                result, msg = "REFUSED", "jogging: START or SERVO OFF first"
            else:
                self.source, msg = f[3], f"control source: {f[3]}"
        elif f[0] == "T":
            if 20 <= int(f[3]) <= 100:
                self.travel, msg = int(f[3]), f"max steering travel {f[3]} %"
            else:
                result, msg = "REFUSED", "max steering travel must be 20..100 %"
        elif f[0] in ("Y", "Z"):
            side = "right" if f[0] == "Y" else "left"
            if not 100 <= int(f[3]) <= 500:
                result, msg = "REFUSED", f"{side} end must be 100..500 us from the center"
            elif self.state != "OFF" and self.pulse is not None and (
                    self.pulse < 1500 - int(f[3]) if f[0] == "Y" else self.pulse > 1500 + int(f[3])):
                result, msg = "REFUSED", f"the servo is beyond that {side} end now ({self.pulse} us): steer it inward or SERVO OFF first"
            else:
                self.ends[f[0]], msg = int(f[3]), f"{side} end {f[3]} us from the center"
                self.write(f"I,servo,50 Hz; window {1500 - self.ends['Y']}..{1500 + self.ends['Z']} us; dir -1; center 1500 us\n")
        elif f[0] == "C":
            if self.state in ("TRACKING", "ON_TARGET"):
                result, msg = "REFUSED", "the steering loop is running; HOLD or SERVO OFF first"
            else:
                self.state, self.reason, self.pulse = "MANUAL", "-", 1500
                msg = "servo at its center 1500 us: SERVO OFF; pull the fuse; then fit the horn"
        elif f[0] == "J":
            us = int(f[3])
            if self.state in ("TRACKING", "ON_TARGET"):
                result, msg = "REFUSED", "the steering loop is running; HOLD or SERVO OFF first"
            elif not self.gen:  # the locks are found by hand first (servo fuse out)
                result, msg = "REFUSED", "calibrate first: servo fuse out, wheels lock to lock by hand, SAVE"
            else:
                self.state, self.reason = "MANUAL", "-"
                self.pulse = (self.pulse or 1480) - us  # dir -1: right shortens the pulse
                if self.right_stop is not None and self.pulse <= self.right_stop:
                    self.pulse, self.reason = self.right_stop + 30, "STALL"
                msg = "jogged" if abs(us) < 25 or us > 0 else "jogged to 1505 us; WARNING: wheels not following the last 90 us (stop or play)"
        self.write(framed(f"R,{self.boot},{rid},{result},{msg}"))

    def commands(self, kind: str) -> list[str]:
        with self.lock:
            return [r for r in self.received if r.startswith(kind + ",")]

    def run(self) -> None:
        self.write(f"I,fw_rev,test-loop\nI,boot,{self.boot}\n")
        next_report = 0.0
        while not self.stop:
            r, _, _ = select.select([self.master], [], [], 0.01)
            if r:
                try:
                    self.buf += os.read(self.master, 4096)
                except OSError:
                    return
                *done, self.buf = self.buf.split(b"\n")
                for d in done:
                    self.handle(d.decode(errors="replace").strip())
            if time.time() >= next_report:
                self.t_ms += 50
                pulse = "-" if self.pulse is None else str(self.pulse)
                state, last_id = self.frozen_report or (self.state, self.last_id)
                self.write(f"D,{self.t_ms},50,2353,2340,2360,1780,0\nE,{self.t_ms},50,2000,1990,2010,1510,0\n"
                           f"F,{self.t_ms},50,1234,1200,1260,1010,0\n")
                self.write(framed(f"L,{self.boot},{self.t_ms},{state},{self.reason},{pulse},0,0,0,0,0,{self.gen},1,1,{last_id},"
                                  f"{self.speed},{self.travel},{self.source},NONE,{self.mapping},0,"
                                  f"{self.ends['Y']},{self.ends['Z']}"))
                self.write(framed(f"M,{self.boot},{self.t_ms},1,127,0,0,250,03000000,03000000,100,0,0,1,900,1200,1,0,0,"
                                  f"{int(self.armed)},{'-' if self.armed else 'NOT_ARMED'},0,0,{self.max_power},0,"
                                  f"{self.max_power},{self.boost_power},{self.pedal['K']},{self.pedal['Q']},1234,0,"
                                  f"{self.source if self.source == 'XBOX' else 'KID'},{self.fuse},{(self.fuse - 2) // 2},{self.kid_max},N,{self.shifter},3290,4710"))
                next_report = time.time() + 0.05


@unittest.skipUnless(HAVE_SERIAL and os.name == "posix", "needs pyserial and pseudo-terminals")
class BridgeWithLoopB1(unittest.TestCase):
    def setUp(self) -> None:
        from test_webdash import FakePanel, free_port

        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.cal = Path(self.tmp.name) / "cal.json"
        self.b1 = FakeLoopB1()
        self.panel = FakePanel()
        self.free_port = free_port
        self.b1.start()
        self.panel.start()
        self.addCleanup(self._stop_fakes)
        self.next_request = 0

    def _stop_fakes(self) -> None:
        self.b1.stop = self.panel.stop = True
        self.b1.join(1)
        self.panel.join(1)
        for fd in (self.b1.master, self.b1.slave, self.panel.master, self.panel.slave):
            try:
                os.close(fd)
            except OSError:
                pass

    def start_bridge(self) -> None:
        self.port = self.free_port()
        self.proc = subprocess.Popen(
            [sys.executable, str(ROOT / "tools/bench/bench_bridge.py"), "--b1", self.b1.path, "--display", self.panel.path,
             "--headless", "--cal-file", str(self.cal), "--web-port", str(self.port), "--web-bind", "127.0.0.1",
             "--log", str(Path(self.tmp.name) / "run.csv")],
            stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        self.addCleanup(self.stop_bridge)
        self.wait(lambda: self.state().get("loop", {}).get("link") == "LIVE", "bridge did not see the loop")

    def stop_bridge(self) -> None:
        if self.proc.poll() is None:
            self.proc.terminate()
            self.proc.wait(5)

    def state(self) -> dict:
        try:
            c = http.client.HTTPConnection("127.0.0.1", self.port, timeout=5)
            c.request("GET", "/api/state")
            data = json.loads(c.getresponse().read())
            c.close()
            return data
        except (OSError, ValueError):
            return {}

    def wait(self, cond, what: str, timeout: float = 6.0) -> None:
        end = time.time() + timeout
        while time.time() < end:
            if cond():
                return
            time.sleep(0.05)
        self.fail(what)

    def touch(self, command: str, sensor: str = "loop", arg: str = "-", request_id: int | None = None) -> str | None:
        if request_id is None:
            self.next_request += 1
            request_id = self.next_request
        self.panel.lines.clear()  # only an answer to this request counts, not an earlier one with the same id
        self.panel.send(f"K,beef,{request_id},{command},{sensor},{arg}")
        return self.panel.answer(request_id)

    def q_line(self) -> list[str]:
        for line in reversed(self.panel.lines):
            if line.startswith("Q,"):
                return line.split("*")[0].split(",")
        return []

    def test_pedal_reaches_the_crowpanel(self) -> None:
        """The pedal's pin (Feature 009 S10) is passed on as an N line; nothing is sent to B1 because of it."""
        self.start_bridge()

        def n_line() -> list[str]:
            for line in reversed(self.panel.lines):
                if line.startswith("N,"):
                    return line.split("*")[0].split(",")
            return []

        self.wait(lambda: n_line()[2:] == ["1234", "1200", "1260", "1010"], "the CrowPanel is not shown the pedal")
        self.assertEqual([c for c in self.b1.received if c[0] not in "BP"], [])

    def test_calibration_sent_to_b1_then_start_hold_off_from_the_crowpanel(self) -> None:
        make_calibration(self.cal)
        self.start_bridge()
        self.wait(lambda: self.b1.gen == 65538, "the saved calibration did not reach B1")
        p = self.b1.commands("P")[0].split(",")
        self.assertEqual(p[3:], ["65538", "3904", "2353", "27", "300", "2000", "3800"])
        self.wait(lambda: len(self.b1.commands("B")) >= 3, "no heartbeats")
        self.wait(lambda: self.q_line()[12:13] == ["1"], "START not offered on the CrowPanel")
        self.assertEqual(self.q_line()[1:3], ["LIVE", "OFF"])
        self.assertEqual(self.q_line()[10:12], ["U#1/L#2", "U#1/L#2"])

        self.assertIn(",OK,servo loop started", self.touch("START"))
        self.assertEqual(self.b1.state, "ON_TARGET")
        self.assertIn(",IGNORED,", self.touch("START", request_id=self.next_request))  # repeated id
        self.assertEqual(len(self.b1.commands("S")), 1)

        answer = self.touch("CAP", sensor="upper", arg="L")  # no calibration while the loop runs
        self.assertIn(",REFUSED,", answer)
        self.assertIn("SERVO OFF", answer)
        self.assertIn(",OK,holding", self.touch("HOLD"))
        self.assertEqual(self.b1.state, "HOLD")
        self.assertIn(",OK,servo pulses stopped", self.touch("OFF"))
        self.wait(lambda: self.state()["loop"]["state"] == "OFF", "loop not OFF")
        self.assertNotIn("SERVO OFF", self.touch("CAP", sensor="upper", arg="L"))

    def test_jog_from_the_crowpanel_and_calibration_while_jogging(self) -> None:
        make_calibration(self.cal)
        self.start_bridge()
        self.wait(lambda: self.b1.gen == 65538, "the saved calibration did not reach B1")
        self.assertIn(",REFUSED,unknown jog step", self.touch("JOG", arg="+100"))
        self.assertEqual(self.b1.commands("J"), [])  # never reaches B1
        self.assertIn(",OK,jogged", self.touch("JOG", arg="+25"))
        self.assertIn(",OK,jogged", self.touch("JOG", arg="-5"))
        self.assertEqual([c.split(",")[3] for c in self.b1.commands("J")], ["25", "-5"])
        warned = self.touch("JOG", arg="-25")  # the fake B1 warns on this one: done, shown as WARN (amber)
        self.assertIn(",WARN,jogged to 1505 us; WARNING", warned)
        self.assertEqual(self.b1.state, "MANUAL")
        self.wait(lambda: self.q_line()[2:3] == ["MANUAL"], "MANUAL not shown on the CrowPanel")
        self.assertIn("JOG", self.q_line()[13])
        # Calibration can be captured while jogging the wheels to a point...
        self.assertNotIn("servo loop is running", self.touch("CAP", sensor="lower", arg="L"))  # reaches the service
        self.touch("CANCEL", sensor="lower")
        # ...but not while the loop steers, and no jog then either (B1 refuses it).
        self.assertIn(",OK,servo loop started", self.touch("START"))
        self.assertIn("servo loop is running", self.touch("CAP", sensor="lower", arg="L"))
        self.assertIn(",REFUSED,the steering loop is running", self.touch("JOG", arg="+5"))
        self.assertIn(",OK,", self.touch("OFF"))

    def test_steering_speed_set_on_the_crowpanel_is_kept_and_sent_to_b1(self) -> None:
        make_calibration(self.cal)
        self.start_bridge()
        settings = self.cal.with_name("steering-settings.json")
        self.assertFalse(settings.exists())  # 300 by default, which B1 already uses: nothing sent
        self.assertIn(",OK,steering speed 400 us/s", self.touch("SPEED", arg="+"))
        self.wait(lambda: self.b1.speed == 400, "B1 did not get the new speed")
        self.assertEqual(json.loads(settings.read_text())["speed"], 400)
        for _ in range(16):
            self.touch("SPEED", arg="+")  # to the top: 2000 (D32)
        self.assertIn(",REFUSED,steering speed stays 2000", self.touch("SPEED", arg="+"))
        self.assertIn(",REFUSED,unknown step", self.touch("SPEED", arg="9"))
        self.wait(lambda: self.b1.speed == 2000, "B1 did not get 2000")
        self.wait(lambda: self.q_line()[21:23] == ["2000", "2000"], "the CrowPanel is not shown the speed")
        for _ in range(4):
            self.touch("TRAVEL", arg="+")  # 60 -> 80 %
        self.wait(lambda: self.b1.travel == 80, "B1 did not get the new travel")
        self.wait(lambda: self.q_line()[23:25] == ["80", "80"], "the CrowPanel is not shown the travel")
        self.assertEqual(json.loads(settings.read_text()),
                         {"speed": 2000, "travel": 80, "right_end": 380, "left_end": 380, "buttons": 1010,
                      "max_power": 20, "boost_power": 100, "pedal_lo": 0, "pedal_hi": 0, "kid_max_power": 20,
                      "fuse": 30, "wire_awg": 12, "shifter": 0})
        self.b1.speed = 300  # B1 restarted with its default: the kept speed goes back to it
        self.wait(lambda: self.b1.speed == 2000, "the kept speed was not resent")

    def test_window_ends_set_on_the_crowpanel_are_kept_and_sent_to_b1(self) -> None:
        make_calibration(self.cal)
        self.start_bridge()
        settings = self.cal.with_name("steering-settings.json")
        self.assertIn(",OK,right end 390 us", self.touch("RIGHT_END", arg="+"))  # from the 380 default (D37)
        self.assertIn(",OK,left end 370 us", self.touch("LEFT_END", arg="-"))
        self.wait(lambda: self.b1.ends == {"Y": 390, "Z": 370}, "B1 did not get the new ends")
        self.wait(lambda: self.q_line()[31:35] == ["390", "390", "370", "370"], "the CrowPanel is not shown the ends")
        self.wait(lambda: self.q_line()[15:17] == ["1110", "1870"], "the servo bar's window did not follow")
        kept = json.loads(settings.read_text())
        self.assertEqual((kept["right_end"], kept["left_end"]), (390, 370))
        for _ in range(11):
            self.touch("RIGHT_END", arg="+")  # to the top: 500
        self.assertIn(",REFUSED,right end stays 500 us (range 100..500)", self.touch("RIGHT_END", arg="+"))
        self.wait(lambda: self.b1.ends["Y"] == 500, "B1 did not get 500")
        self.b1.ends["Z"] = 380  # B1 restarted with its default: the kept end goes back to it
        self.wait(lambda: self.b1.ends["Z"] == 370, "the kept left end was not resent")

    def test_end_sweep_finds_the_right_stop_and_sets_the_end_there(self) -> None:
        make_calibration(self.cal)
        self.start_bridge()
        self.wait(lambda: self.b1.gen != 0, "B1 did not get the calibration")
        self.b1.write("I,servo,50 Hz; window 1150..1800 us; dir -1; center 1500 us\n")
        self.assertIn(",REFUSED,the servo's position is not known", self.touch("SETEND", arg="RIGHT"))
        self.b1.right_stop = 1400
        self.assertIn(",OK,Sweeping right", self.touch("SWEEP", arg="RIGHT"))
        self.assertIn(",REFUSED,a sweep is already running", self.touch("SWEEP", arg="LEFT"))
        self.wait(lambda: self.b1.reason == "STALL", "the sweep did not reach the stop", timeout=20)
        jogs = self.b1.commands("J")
        self.assertTrue(jogs and all(j.split(",")[3].split("*")[0] == "10" for j in jogs), jogs)  # 10 us steps only

        def g_line():
            return next((ln.split("*")[0].split(",") for ln in reversed(self.panel.lines) if ln.startswith("G,")), [])
        self.wait(lambda: g_line()[1:4] == ["FOUND", "1", "1430"], "the CrowPanel is not shown the found end")
        # 1430 us is only 70 us right of center: outside 100..500, refused; a real stop is further out.
        self.assertIn(",REFUSED,the servo at 1430 us is 70 us toward the right", self.touch("SETEND", arg="RIGHT"))
        self.b1.right_stop, self.b1.reason = 1040, "-"
        self.assertIn(",OK,Sweeping right", self.touch("SWEEP", arg="RIGHT"))
        self.wait(lambda: g_line()[1:4] == ["FOUND", "1", "1070"], "the second sweep did not find 1070", timeout=60)
        self.assertIn(",OK,right end 430 us (the servo is at 1070 us)", self.touch("SETEND", arg="RIGHT"))
        self.wait(lambda: self.b1.ends["Y"] == 430, "B1 did not get the new right end")
        settings = self.cal.with_name("steering-settings.json")
        self.assertEqual(json.loads(settings.read_text())["right_end"], 430)
        # A jog or SERVO OFF from the CrowPanel stops a running sweep.
        self.b1.reason = "-"
        self.assertIn(",OK,Sweeping left", self.touch("SWEEP", arg="LEFT"))
        self.touch("OFF")
        self.wait(lambda: g_line()[1:2] == ["STOPPED"], "OFF did not stop the sweep")

    def test_steering_source_from_the_crowpanel(self) -> None:
        make_calibration(self.cal)
        self.start_bridge()
        self.assertIn(",REFUSED,unknown control source", self.touch("SOURCE", arg="PS4"))
        self.assertIn(",OK,control source: XBOX", self.touch("SOURCE", arg="XBOX"))
        self.assertEqual(self.b1.source, "XBOX")
        self.wait(lambda: self.q_line()[25:27] == ["XBOX", "NONE"], "the CrowPanel is not shown the source")
        self.assertIn(",OK,servo loop started", self.touch("START"))
        self.assertIn(",OK,control source: WHEEL", self.touch("SOURCE", arg="WHEEL"))  # on the fly (Feature 009 D8)
        self.assertEqual(self.b1.source, "WHEEL")
        self.touch("OFF")

    def test_propulsion_from_the_crowpanel(self) -> None:  # Feature 010
        make_calibration(self.cal)
        settings = self.cal.with_name("steering-settings.json")
        self.start_bridge()
        p_line = lambda: next((ln.split("*")[0].split(",") for ln in reversed(self.panel.lines)  # noqa: E731
                               if ln.startswith("P,")), [])
        self.wait(lambda: p_line()[1:5] == ["LIVE", "1", "1", "0"], "the CrowPanel is not shown propulsion")
        self.assertIn(",REFUSED,the steering loop is not running", self.touch("ARM"))  # B1 decides
        self.assertIn(",OK,servo loop started", self.touch("START"))
        self.assertIn(",OK,ARMED", self.touch("ARM"))
        self.assertEqual(self.b1.commands("A")[-1].split(",")[3], "1")
        self.wait(lambda: p_line()[4] == "1", "the CrowPanel is not shown ARMED")
        self.assertIn(",OK,DISARMED", self.touch("DISARM"))
        self.assertFalse(self.b1.armed)
        self.assertIn(",OK,max power 25 %", self.touch("MAX_POWER", arg="+"))
        self.wait(lambda: self.b1.max_power == 25, "B1 did not get the new max power")
        for _ in range(5):
            self.touch("MAX_POWER", arg="+")
        self.assertIn(",REFUSED,max power stays 50 %", self.touch("MAX_POWER", arg="+"))
        self.assertIn(",OK,pedal released reading 1234 raw", self.touch("PEDAL_LO", arg="HERE"))
        self.wait(lambda: self.b1.pedal["K"] == 1234, "B1 did not get the pedal's released reading")
        self.assertIn(",REFUSED,unknown", self.touch("PEDAL_HI", arg="NOW"))
        self.assertIn(",OK,fuse rating 35 A; budget 30 A (the wire limits); 14 A per motor", self.touch("FUSE", arg="+"))
        # 12 AWG carries 30 A (D15): the wire limits a 35 A fuse to a 30 A budget, 14 A per motor.
        self.wait(lambda: p_line()[26:29] == ["30", "35", "14"], "the wire does not limit the budget")
        self.assertIn(",OK,wire gauge 10 AWG; budget 35 A (the fuse limits); 16 A per motor", self.touch("WIRE_AWG", arg="-"))
        self.wait(lambda: self.b1.fuse == 35, "B1 did not get the 35 A budget")
        self.wait(lambda: p_line()[26:29] == ["35", "35", "16"], "the CrowPanel is not shown the budget and the limit")
        self.assertIn(",OK,kid max power 15 %", self.touch("KID_MAX_POWER", arg="-"))  # D14
        self.assertIn(",OK,kid max power 10 %", self.touch("KID_MAX_POWER", arg="-"))
        self.wait(lambda: self.b1.kid_max == 10, "B1 did not get the kid max power")
        self.wait(lambda: p_line()[29:33] == ["10", "10", "10", "35"], "the CrowPanel is not shown kid max, wire, budget")
        self.assertIn(",OK,shifter used", self.touch("SHIFTER", arg="+"))  # D17
        self.wait(lambda: self.b1.shifter == 1, "B1 did not get the shifter setting")
        self.assertIn(",OK,shifter not used (pedal forward only)", self.touch("SHIFTER", arg="-"))
        self.wait(lambda: self.b1.shifter == 0, "B1 did not get the shifter setting back")
        self.wait(lambda: p_line()[33:36] == ["N", "0", "0"], "the CrowPanel is not shown the gear and shifter")
        self.wait(lambda: p_line()[36:38] == ["3290", "4710"], "the CrowPanel is not shown B1's supplies (D26)")
        saved = json.loads(settings.read_text())
        self.assertEqual((saved["max_power"], saved["pedal_lo"], saved["fuse"], saved["wire_awg"], saved["kid_max_power"],
                          saved["shifter"]), (50, 1234, 35, 10, 10, 0))
        self.touch("OFF")

    def test_button_mapping_from_the_crowpanel(self) -> None:
        make_calibration(self.cal)
        settings = self.cal.with_name("steering-settings.json")
        self.start_bridge()
        self.assertIn(",REFUSED,unknown button mapping", self.touch("BUTTONS", arg="150"))
        self.assertIn(",REFUSED,unknown button mapping", self.touch("BUTTONS", arg="+"))
        self.assertIn(",REFUSED,unknown button mapping", self.touch("BUTTONS", arg="1011"))  # A both stops and resumes
        self.assertIn(",OK,controller buttons: left stick steers; enable RT; Y stops; resume Menu",
                      self.touch("BUTTONS", arg="4143"))
        self.wait(lambda: self.b1.mapping == 4143, "B1 did not get the new mapping")
        self.wait(lambda: self.q_line()[28:31] == ["4143", "4143", "0"], "the CrowPanel is not shown the mapping")
        self.assertEqual(json.loads(settings.read_text())["buttons"], 4143)
        # Feature 010 D16: the throttle input is the fifth digit.
        self.assertIn(",REFUSED,unknown button mapping", self.touch("BUTTONS", arg="21030"))  # triggers drive, LT enables
        self.assertIn(",REFUSED,unknown button mapping", self.touch("BUTTONS", arg="31010"))  # A drives and resumes
        self.assertIn("; throttle triggers (RT forward; LT back)", self.touch("BUTTONS", arg="21010"))
        self.wait(lambda: self.b1.mapping == 21010, "B1 did not get the trigger throttle")
        self.assertEqual(json.loads(settings.read_text())["buttons"], 21010)
        self.touch("BUTTONS", arg="4143")
        self.b1.mapping = 1010  # B1 restarted with its default: the kept mapping goes back to it
        self.wait(lambda: self.b1.mapping == 4143, "the kept mapping was not resent")

    def test_pairing_from_the_crowpanel(self) -> None:
        make_calibration(self.cal)
        self.start_bridge()
        self.assertIn(",OK,pairing: hold the controller's pair button", self.touch("PAIR"))
        self.assertEqual(len(self.b1.commands("G")), 1)
        self.wait(lambda: self.q_line()[27:28] == ["PAIRING"], "the CrowPanel is not shown the pairing status")

    def test_servo_center_from_the_crowpanel(self) -> None:
        make_calibration(self.cal, lower=False)  # fitting the horn comes before calibrating: no calibration needed
        self.start_bridge()
        self.assertIn(",OK,servo at its center 1500 us", self.touch("CENTER"))
        self.assertEqual(len(self.b1.commands("C")), 1)
        self.assertEqual(self.b1.state, "MANUAL")
        self.assertIn(",OK,", self.touch("OFF"))

    def test_jog_refused_by_b1_until_calibrated(self) -> None:
        make_calibration(self.cal, lower=False)  # no saved lower profile: B1 holds no calibration
        self.start_bridge()
        self.assertIn(",REFUSED,calibrate first", self.touch("JOG", arg="+5"))  # B1's own answer, shown as is
        self.assertIn(",REFUSED,", self.touch("START"))

    def test_start_refused_without_both_saved_calibrations(self) -> None:
        make_calibration(self.cal, lower=False)
        self.start_bridge()
        answer = self.touch("START")
        self.assertIn(",REFUSED,calibrate and SAVE both sensors first", answer)
        self.assertEqual(self.b1.commands("S"), [])
        self.assertEqual(self.q_line()[12], "0")

    def test_no_answer_from_b1_is_reported_not_assumed(self) -> None:
        make_calibration(self.cal)
        self.start_bridge()
        self.wait(lambda: self.b1.gen == 65538, "the saved calibration did not reach B1")
        self.wait(lambda: self.state()["loop"]["startable"], "not startable")
        self.b1.answering = False
        self.assertIn(",NO_ANSWER,", self.touch("START"))

    def test_browsers_cannot_start_the_loop(self) -> None:
        make_calibration(self.cal)
        self.start_bridge()
        self.wait(lambda: self.b1.gen == 65538, "the saved calibration did not reach B1")
        c = http.client.HTTPConnection("127.0.0.1", self.port, timeout=5)
        c.request("POST", "/api/request", json.dumps({"client_id": "aaaaaa", "name": "Laptop", "request_id": 1, "command": "START",
                                                      "sensor": "loop", "arg": "-"}), {"Content-Type": "application/json"})
        status = c.getresponse().status
        c.close()
        self.assertNotEqual(status, 200)
        time.sleep(0.3)
        self.assertEqual(self.b1.commands("S"), [])

    def test_bridge_stopping_holds_a_running_loop(self) -> None:
        make_calibration(self.cal)
        self.start_bridge()
        self.wait(lambda: self.state().get("loop", {}).get("startable"), "not startable")
        self.assertIn(",OK,", self.touch("START"))
        self.wait(lambda: self.state().get("loop", {}).get("state") == "ON_TARGET", "bridge never saw the loop running")
        self.stop_bridge()
        self.wait(lambda: len(self.b1.commands("H")) == 1, "no HOLD at bridge stop")
        self.assertEqual(self.b1.state, "HOLD")
        loop_log = (Path(self.tmp.name) / "run-loop.csv").read_text().splitlines()
        self.assertTrue(loop_log[0].startswith("host_time,boot,t_ms,state"))
        self.assertGreater(len(loop_log), 1)


    def _start_then_stop_before_b1_reports(self, b1_answers: bool) -> None:
        """START reaches B1, then the bridge stops before any L line shows B1 running."""
        make_calibration(self.cal)
        self.start_bridge()
        self.wait(lambda: self.state().get("loop", {}).get("startable"), "not startable")
        self.b1.frozen_report = ("OFF", self.b1.last_id)  # B1's L lines keep saying OFF, as before it processes START
        self.b1.answering = b1_answers
        self.next_request += 1
        self.panel.send(f"K,beef,{self.next_request},START,loop,-")
        self.wait(lambda: len(self.b1.commands("S")) == 1, "START never reached B1")
        self.stop_bridge()
        self.wait(lambda: len(self.b1.commands("H")) == 1, "no HOLD at bridge stop")
        self.assertGreater(self.b1.received.index(self.b1.commands("H")[0]), self.b1.received.index(self.b1.commands("S")[0]))

    def test_bridge_stopping_holds_after_an_unanswered_start(self) -> None:
        self._start_then_stop_before_b1_reports(b1_answers=False)  # B1 receives START but neither answers nor runs it

    def test_bridge_stopping_holds_after_a_start_answered_but_not_yet_reported(self) -> None:
        self._start_then_stop_before_b1_reports(b1_answers=True)  # B1 answers OK at once; its L lines still say OFF
        self.assertEqual(self.b1.state, "HOLD")


if __name__ == "__main__":
    unittest.main()
