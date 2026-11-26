"""Tests of the bench web dashboard (Feature 006): the commissioning lease, and the real bridge
with fake B1 and CrowPanel serial ports and several HTTP clients at once."""

from __future__ import annotations

import http.client
import json
import os
import select
import socket
import subprocess
import sys
import tempfile
import threading
import time
import tty
import unittest
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "bench"))

from displayframe import checksum  # noqa: E402
from webdash import Commissioning, compare_snapshot  # noqa: E402

try:
    import serial  # noqa: F401  (the bridge needs pyserial)
    HAVE_SERIAL = True
except ImportError:
    HAVE_SERIAL = False


class Lease(unittest.TestCase):
    def test_read_only_until_entered(self) -> None:
        c = Commissioning()
        ok, msg = c.check_browser("aaaaaa", None, 0)
        self.assertFalse(ok)
        self.assertIn("read-only", msg)

    def test_one_holder_at_a_time_and_local_interfaces_refused(self) -> None:
        c = Commissioning()
        ok, _, token = c.enter("aaaaaa", "Laptop", 0)
        self.assertTrue(ok)
        ok, msg, other = c.enter("bbbbbb", "Phone", 1)
        self.assertFalse(ok)
        self.assertIsNone(other)
        self.assertIn("Laptop", msg)
        self.assertTrue(c.check_browser("aaaaaa", token, 2)[0])
        self.assertFalse(c.check_browser("bbbbbb", token, 2)[0])  # another client cannot borrow the token
        self.assertFalse(c.check_browser("aaaaaa", "wrong", 2)[0])
        ok, msg = c.check_local("CrowPanel", 3)
        self.assertFalse(ok)
        self.assertIn("held by Laptop", msg)
        self.assertTrue(c.exit("aaaaaa", token, 4))
        self.assertTrue(c.check_local("CrowPanel", 5)[0])

    def test_lease_expires_without_keepalive_or_when_idle(self) -> None:
        c = Commissioning()
        _, _, token = c.enter("aaaaaa", "Laptop", 0)
        self.assertTrue(c.keepalive("aaaaaa", token, 10))
        self.assertIsNone(c.expire(20))
        self.assertIn("stopped responding", c.expire(10 + Commissioning.KEEPALIVE_S + 1))
        self.assertFalse(c.check_browser("aaaaaa", token, 40)[0])
        _, _, token = c.enter("aaaaaa", "Laptop", 100)
        t = 100
        while t < 100 + Commissioning.IDLE_S + 10:
            t += 5
            c.keepalive("aaaaaa", token, t)
        self.assertIsNone(c.lease)  # keepalives alone do not hold the controls forever

    def test_recent_crowpanel_use_blocks_a_browser_from_taking_over(self) -> None:
        c = Commissioning()
        c.check_local("CrowPanel", 100)
        ok, msg, _ = c.enter("aaaaaa", "Phone", 110)
        self.assertFalse(ok)
        self.assertIn("CrowPanel", msg)
        self.assertTrue(c.enter("aaaaaa", "Phone", 100 + Commissioning.PANEL_QUIET_S + 1)[0])


class Compare(unittest.TestCase):
    def sensor(self, installed=True, state="LIVE", pos=None, src="NONE") -> dict:
        return {"installed": installed, "live": {"state": state, "position": pos, "position_source": src}}

    def test_error_needs_both_saved_and_live(self) -> None:
        c = compare_snapshot({"upper": self.sensor(pos=12.0, src="SAVED"), "lower": self.sensor(installed=False)})
        self.assertEqual(c["requested"], 12.0)
        self.assertIsNone(c["actual"])
        self.assertEqual(c["actual_reason"], "NOT INSTALLED")
        self.assertIsNone(c["error"])
        c = compare_snapshot({"upper": self.sensor(pos=12.0, src="PREVIEW"), "lower": self.sensor(pos=2.0, src="SAVED")})
        self.assertIsNone(c["requested"])  # a preview is never compared
        c = compare_snapshot({"upper": self.sensor(pos=12.0, src="SAVED"), "lower": self.sensor(pos=2.5, src="SAVED")})
        self.assertEqual(c["error"], 9.5)


# ------------------------------------------------------------------------------------------- integration
class FakeB1(threading.Thread):
    """Writes the bench firmware's D lines to a pseudo-terminal at 20 Hz while running."""

    def __init__(self) -> None:
        super().__init__(daemon=True)
        self.master, slave = os.openpty()
        tty.setraw(self.master)
        tty.setraw(slave)
        self.path = os.ttyname(slave)
        self.slave = slave
        self.value = 2048
        self.sending = True
        self.stop = False
        self.t_ms = 0

    def run(self) -> None:
        os.write(self.master, b"I,fw_rev,test-b1\n")
        while not self.stop:
            if self.sending:
                self.t_ms += 50
                v = self.value
                os.write(self.master, f"D,{self.t_ms},50,{v},{v - 20},{v + 20},{v * 3100 // 4095},0\n".encode())
            time.sleep(0.05)


class FakePanel(threading.Thread):
    """Reads what the bridge sends to the CrowPanel, and sends heartbeats and requests like it."""

    def __init__(self) -> None:
        super().__init__(daemon=True)
        self.master, slave = os.openpty()
        tty.setraw(self.master)
        tty.setraw(slave)
        self.path = os.ttyname(slave)
        self.slave = slave
        self.lines: list[str] = []
        self.stop = False
        self.buf = b""

    def run(self) -> None:
        last_hb = 0.0
        while not self.stop:
            r, _, _ = select.select([self.master], [], [], 0.05)
            if r:
                self.buf += os.read(self.master, 65536)
                *done, self.buf = self.buf.split(b"\n")
                self.lines += [d.decode(errors="replace") for d in done]
                del self.lines[:-2000]
            if time.time() - last_hb > 1.0:
                self.send("H,beef,test-ic,5D,CAL,upper,1,0")
                last_hb = time.time()

    def send(self, body: str) -> None:
        os.write(self.master, f"{body}*{checksum(body)}\n".encode())

    def answer(self, request_id: int, timeout: float = 3.0) -> str | None:
        end = time.time() + timeout
        while time.time() < end:
            for line in reversed(self.lines):
                if line.startswith(f"A,beef,{request_id},"):
                    return line
            time.sleep(0.05)
        return None


class Stream(threading.Thread):
    """A browser's EventSource: keeps the newest snapshot."""

    def __init__(self, port: int) -> None:
        super().__init__(daemon=True)
        self.port = port
        self.latest: dict | None = None
        self.count = 0
        self.conn = http.client.HTTPConnection("127.0.0.1", port, timeout=5)

    def run(self) -> None:
        try:
            self.conn.request("GET", "/api/stream")
            resp = self.conn.getresponse()
            while True:
                line = resp.fp.readline()
                if not line:
                    return
                if line.startswith(b"data: "):
                    self.latest = json.loads(line[6:])
                    self.count += 1
        except (OSError, ValueError, AttributeError):
            return

    def close(self) -> None:
        try:
            self.conn.sock.shutdown(socket.SHUT_RDWR)
        except (OSError, AttributeError):
            pass
        self.conn.close()


def free_port() -> int:
    with socket.socket() as s:
        s.bind(("127.0.0.1", 0))
        return s.getsockname()[1]


@unittest.skipUnless(HAVE_SERIAL and os.name == "posix", "needs pyserial and pseudo-terminals")
class Dashboard(unittest.TestCase):
    def setUp(self) -> None:
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.cal = Path(self.tmp.name) / "cal.json"
        self.b1 = FakeB1()
        self.panel = FakePanel()
        self.b1.start()
        self.panel.start()
        self.addCleanup(self._stop_fakes)
        self.start_bridge()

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
        self.port = free_port()
        self.proc = subprocess.Popen(
            [sys.executable, str(ROOT / "tools/bench/bench_bridge.py"), "--b1", self.b1.path, "--display", self.panel.path,
             "--headless", "--cal-file", str(self.cal), "--web-port", str(self.port), "--web-bind", "127.0.0.1"],
            stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        self.addCleanup(self.stop_bridge)
        end = time.time() + 10
        while time.time() < end:
            try:
                st = self.get_json("/api/state")
                if st.get("sensors", {}).get("upper", {}).get("live", {}).get("state") == "LIVE":
                    return
            except (OSError, ValueError):
                pass
            time.sleep(0.1)
        self.fail("bridge did not come up with live data")

    def stop_bridge(self) -> None:
        if self.proc.poll() is None:
            self.proc.terminate()
            self.proc.wait(5)

    def get(self, path: str) -> tuple[int, dict, bytes]:
        c = http.client.HTTPConnection("127.0.0.1", self.port, timeout=5)
        c.request("GET", path)
        r = c.getresponse()
        body = r.read()
        c.close()
        return r.status, dict(r.getheaders()), body

    def get_json(self, path: str) -> dict:
        return json.loads(self.get(path)[2])

    def post(self, path: str, body: dict, ctype: str = "application/json") -> tuple[int, dict]:
        c = http.client.HTTPConnection("127.0.0.1", self.port, timeout=6)
        data = json.dumps(body).encode()
        c.request("POST", path, body=data, headers={"Content-Type": ctype, "Content-Length": str(len(data))})
        r = c.getresponse()
        out = r.read()
        c.close()
        try:
            return r.status, json.loads(out)
        except ValueError:
            return r.status, {}

    def enter(self, client: str, name: str) -> tuple[bool, str | None, str]:
        _, a = self.post("/api/commission", {"client_id": client, "name": name, "action": "enter"})
        return a["result"] == "OK", a.get("token"), a["message"]

    def req(self, client: str, token: str | None, rid: int, command: str, arg: str = "-", sensor: str = "upper") -> dict:
        return self.post("/api/request", {"client_id": client, "token": token, "request_id": rid, "command": command,
                                          "sensor": sensor, "arg": arg, "name": "test"})[1]

    def hold(self, value: int, seconds: float = 0.8) -> None:
        self.b1.value = value
        time.sleep(seconds)

    def wait_for(self, predicate, timeout: float = 3.0) -> dict:
        end = time.time() + timeout
        st = {}
        while time.time() < end:
            st = self.get_json("/api/state")
            if predicate(st):
                return st
            time.sleep(0.1)
        self.fail(f"condition not reached; last state {json.dumps(st)[:400]}")

    # ------------------------------------------------------------------ tests
    def test_offline_assets_and_no_path_escape(self) -> None:
        for path in ("/", "/app.js", "/app.css", "/manifest.webmanifest", "/icon.svg"):
            status, headers, body = self.get(path)
            self.assertEqual(status, 200, path)
            self.assertIn("default-src 'self'", headers.get("Content-Security-Policy", ""))
            text = body.decode()
            for marker in ("http://", "https://", "//cdn", "fonts.googleapis"):
                self.assertNotIn(marker, text.replace("http://www.w3.org/2000/svg", ""), f"{path} refers to {marker}")
        for path in ("/../calservice.py", "/%2e%2e/calservice.py", "/web/../calservice.py", "/app.js/..", "/etc/passwd"):
            self.assertEqual(self.get(path)[0], 404, path)

    def test_two_browsers_see_the_same_live_position(self) -> None:
        a, b = Stream(self.port), Stream(self.port)
        a.start()
        b.start()
        self.addCleanup(a.close)
        self.addCleanup(b.close)
        self.hold(3000)
        time.sleep(0.5)
        for s in (a, b):
            self.assertGreater(s.count, 3)
            self.assertEqual(s.latest["sensors"]["upper"]["live"]["raw"], 3000)
            self.assertEqual(s.latest["sensors"]["lower"]["status"], "UNCALIBRATED")
            self.assertEqual(s.latest["kind"], "BENCH ONLY")
        self.hold(1000)
        time.sleep(0.3)
        self.assertEqual(a.latest["sensors"]["upper"]["live"]["raw"], 1000)
        self.assertEqual(b.latest["sensors"]["upper"]["live"]["raw"], 1000)
        self.assertGreaterEqual(a.latest["modules"][1]["browsers"], 2)

    def test_reconnecting_browser_gets_current_state_at_once(self) -> None:
        s = Stream(self.port)
        s.start()
        time.sleep(0.4)
        s.close()
        self.hold(2500)
        s2 = Stream(self.port)
        s2.start()
        self.addCleanup(s2.close)
        time.sleep(0.3)
        self.assertEqual(s2.latest["sensors"]["upper"]["live"]["raw"], 2500)

    def test_read_only_by_default_and_only_calibration_requests_exist(self) -> None:
        a = self.req("cccccc", None, 1, "CAP", "L")
        self.assertEqual(a["result"], "REFUSED")
        self.assertIn("read-only", a["message"])
        ok, token, _ = self.enter("cccccc", "Laptop")
        self.assertTrue(ok)
        for command in ("SERVO", "MOTOR", "PART", "RESTART_B1", "r", ""):
            status, a = self.post("/api/request", {"client_id": "cccccc", "token": token, "request_id": 50, "command": command,
                                                   "sensor": "upper", "arg": "-"})
            self.assertEqual(status, 400, command)
            self.assertEqual(a["result"], "REFUSED")
        status, _ = self.post("/api/request", {"client_id": "cccccc"}, ctype="text/plain")
        self.assertEqual(status, 415)  # a cross-site form post cannot reach the service

    def test_full_calibration_from_a_browser_is_seen_everywhere_and_survives_restart(self) -> None:
        ok, token, _ = self.enter("dddddd", "Phone")
        self.assertTrue(ok)
        for rid, (value, point) in enumerate(((3700, "L"), (2050, "C"), (300, "R")), start=1):
            self.hold(value)
            a = self.req("dddddd", token, rid, "CAP", point)
            self.assertEqual(a["result"], "OK", a)
        a = self.req("dddddd", token, 4, "SAVE")
        self.assertEqual(a["result"], "OK", a)
        self.hold(2050, 0.5)
        st = self.get_json("/api/state")
        self.assertEqual(st["sensors"]["upper"]["status"], "SAVED")
        self.assertAlmostEqual(st["sensors"]["upper"]["live"]["position"], 0.0, delta=1.0)
        self.assertEqual(st["compare"]["requested"], st["sensors"]["upper"]["live"]["position"])
        self.assertIsNone(st["compare"]["error"])
        # the CrowPanel was told: its C line carries the saved points
        self.assertTrue(any(l.startswith("C,upper,") and ",SAVED," in l and ",3700,2050,300," in l for l in self.panel.lines[-200:]))
        # restart the service: the calibration is restored for every interface
        self.stop_bridge()
        self.start_bridge()
        st = self.wait_for(lambda s: s["sensors"]["upper"]["status"] == "SAVED")
        self.assertEqual(st["sensors"]["upper"]["saved"]["points"], {"left": 3700, "center": 2050, "right": 300})

    def test_duplicate_and_concurrent_requests_execute_once_each(self) -> None:
        ok, token, _ = self.enter("eeeeee", "Laptop")
        self.assertTrue(ok)
        self.hold(3700)
        with ThreadPoolExecutor(8) as pool:
            answers = list(pool.map(lambda rid: self.req("eeeeee", token, rid, "CAP", "L"), [7, 7, 7, 7, 7, 7, 7, 7]))
        self.assertEqual(sorted(a["result"] for a in answers), ["IGNORED"] * 7 + ["OK"])
        self.assertEqual(self.req("eeeeee", token, 6, "CAP", "L")["result"], "IGNORED")  # an older id
        # a second browser and the CrowPanel are refused while the first holds the controls
        ok, other, msg = self.enter("ffffff", "Phone")
        self.assertFalse(ok)
        self.assertIn("Laptop", msg)
        self.assertEqual(self.req("ffffff", token, 1, "CAP", "C")["result"], "REFUSED")
        self.panel.send("K,beef,1,CAP,upper,C")
        line = self.panel.answer(1)
        self.assertIsNotNone(line)
        self.assertIn("REFUSED", line)
        self.assertIn("held by Laptop", line)
        st = self.get_json("/api/state")
        self.assertEqual(st["sensors"]["upper"]["draft"], {"left": 3700, "center": None, "right": None}, json.dumps(st["activity"], indent=1))
        # after exit the CrowPanel works again, and then a browser must wait its turn
        self.assertEqual(self.post("/api/commission", {"client_id": "eeeeee", "token": token, "action": "exit"})[1]["result"], "OK")
        self.hold(2050)
        self.panel.send("K,beef,2,CAP,upper,C")
        self.assertIn(",OK,", self.panel.answer(2) or "")
        ok, _, msg = self.enter("ffffff", "Phone")
        self.assertFalse(ok)
        self.assertIn("CrowPanel", msg)

    def test_stale_telemetry_is_shown_and_refuses_captures(self) -> None:
        ok, token, _ = self.enter("gggggg", "Laptop")
        self.b1.sending = False
        st = self.wait_for(lambda s: s["sensors"]["upper"]["live"]["state"] == "STALE")
        self.assertIsNone(st["sensors"]["upper"]["live"]["raw"])
        self.assertEqual(st["modules"][0]["state"], "STALE")
        a = self.req("gggggg", token, 1, "CAP", "L")
        self.assertEqual(a["result"], "REFUSED")
        self.assertIn("no current reading", a["message"])
        self.wait_for(lambda s: s["modules"][0]["state"] == "OFFLINE", timeout=5)
        self.b1.sending = True
        self.wait_for(lambda s: s["sensors"]["upper"]["live"]["state"] == "LIVE")

    def test_bench_only_marking_and_display_module(self) -> None:
        st = self.wait_for(lambda s: s["modules"][2]["state"] == "ONLINE")
        self.assertEqual(st["kind"], "BENCH ONLY")
        self.assertIn("browsers cannot reach B1", st["notice"])
        self.assertEqual(st["loop"]["link"], "NO_LOOP_FW")  # the fake B1 sends no loop lines
        self.assertFalse(st["loop"]["startable"])
        self.assertEqual(st["modules"][2]["touch"], "5D")
        self.assertEqual(st["modules"][3]["state"], "NOT_INSTALLED")


if __name__ == "__main__":
    unittest.main()
