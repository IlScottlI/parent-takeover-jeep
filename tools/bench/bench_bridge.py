#!/usr/bin/env python3
"""Workstation bench bridge and bench calibration service: B1 <-> this process <-> the CrowPanel.

One process owns B1's serial port. It feeds B1's readings of both steering sensors to the
calibration service (calservice, Feature 005), sends each sensor's live signal, its
calibration state and B1's steering loop to the bench display, and executes the requests
the display's touchscreen sends back (capture, save, start over, cancel, clear, replace
sensor; start, hold and servo off for the loop), each answered once. Calibration is saved
on this workstation, labeled bench-only.

Feature 007: the only lines written to B1 are those b1link builds: the saved calibration
of both sensors (sent only while B1's loop is OFF), start, hold, servo off and a
heartbeat. Start comes only from the CrowPanel; hold and servo off also from the terminal
keys. Browsers cannot reach B1. While the loop is not OFF, calibration requests are refused.

This is a temporary bench arrangement, not the future B2 telemetry bridge.

Usage:
  bench_bridge.py --b1 /dev/ttyUSB1 --display /dev/ttyUSB0 [--log run.csv] [--cal-file F]
  bench_bridge.py --simulate-b1 --display /dev/ttyUSB0      # no B1: simulated readings, labeled
  bench_bridge.py ... --headless                             # no terminal: status and events on stdout
  bench_bridge.py ... --web-port 8094                        # local web dashboard (default; 0 turns it off)
Keys (diagnostic fallback, upper sensor): l c r capture · s save · x start over · h hold servo · o servo off · q quit
"""

from __future__ import annotations

import argparse
import json
import os
import select
import signal
import subprocess
import sys
import termios
import time
import tty
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
from endsweep import END_MAX_US, END_MIN_US, EndSweep, reach_for  # noqa: E402
from b1link import (DRIVE_COMMANDS, WIRE_AMPS, feed_budget, JOG_STEPS, LOOP_COMMANDS, SETTINGS, SOURCES, Answer, B1Link, LoopStatus, MotorStatus, cal_gen, mapping_text, mapping_valid,  # noqa: E402
                    gen_label, parse_b1_line)
from benchmath import Sample  # noqa: E402
from calservice import PARTS, POINT_NAMES, CalibrationService  # noqa: E402
from displayframe import (ack_line, config_line, loop_line, module_line, parse_display_line, parts_line,  # noqa: E402
                          motors_line, pedal_line, sensor_line, servo_geometry, sweep_line)
import pot_monitor  # noqa: E402
import webdash  # noqa: E402

STALE_MS = 500
OFFLINE_MS = 3000
REOPEN_S = 1.0


def bridge_revision() -> str:
    try:
        rev = subprocess.run(["git", "log", "-1", "--format=%h", "--", str(HERE)], capture_output=True, text=True, cwd=HERE).stdout.strip()
        dirty = subprocess.run(["git", "diff", "--quiet", "HEAD", "--", str(HERE)], cwd=HERE).returncode != 0
        return (rev or "unknown") + ("-dirty" if dirty else "")
    except OSError:
        return "unknown"


class Port:
    """A serial port that reopens itself after an unplug. Reset lines are left released."""

    def __init__(self, path: str, baud: int = 115200):
        self.path, self.baud, self.ser, self.next_try, self.buffer = path, baud, None, 0.0, b""
        self.errors = 0

    def _open(self) -> None:
        import serial

        if self.ser is not None or time.monotonic() < self.next_try:
            return
        try:
            s = serial.Serial()
            s.port, s.baudrate, s.timeout, s.write_timeout = self.path, self.baud, 0, 0.2
            s.dtr = False
            s.rts = False
            s.exclusive = True  # a second bridge cannot open the same port (two readers on B1, 2026-11-17)
            s.open()
            self.ser = s
        except (OSError, serial.SerialException):
            self.next_try = time.monotonic() + REOPEN_S

    def _drop(self) -> None:
        try:
            if self.ser:
                self.ser.close()
        except OSError:
            pass
        self.ser, self.buffer = None, b""
        self.errors += 1
        self.next_try = time.monotonic() + REOPEN_S

    @property
    def connected(self) -> bool:
        self._open()
        return self.ser is not None

    def read_lines(self) -> list[str]:
        if not self.connected:
            return []
        try:
            self.buffer += self.ser.read(4096)
        except OSError:
            self._drop()
            return []
        *complete, self.buffer = self.buffer.split(b"\n")
        return [c.decode("ascii", "replace") for c in complete]

    def write(self, text: str) -> bool:
        if not self.connected:
            return False
        try:
            self.ser.write(text.encode("ascii"))
            return True
        except OSError:
            self._drop()
            return False


class B1Reader:
    """B1's port. The only write is ``send`` of a line built by b1link (P, S, H, X or B)."""

    def __init__(self, path: str | None, simulate: bool):
        self.port = None if simulate else Port(path)
        self.sim = pot_monitor.SimulatedSource() if simulate else None

    def lines(self) -> list[str]:
        return self.sim.lines() if self.sim else self.port.read_lines()

    def send(self, line: str | None) -> bool:
        if not line or self.sim:
            return False
        assert line[0] in "PSHXCJVTYZOGMBANUKQFED" and line.endswith("\n"), line  # never W (E4 is e4.py's)
        return self.port.write(line)

    @property
    def connected(self) -> bool:
        return True if self.sim else self.port.connected


DEFAULT_CAL = Path.home() / ".local" / "share" / "powerwheels-bench" / "steering-calibration.json"
DISPLAY_SILENT_S = 3.0


def render(svc: CalibrationService, now: float, b1_state: str, display_state: str, display_info: dict, message: str,
           args) -> str:
    out = [f"Bench bridge + calibration service   B1 {args.b1 or 'simulated'} [{b1_state}]   display {args.display} [{display_state}]",
           f"Display fw {display_info.get('fw', '?')}  touch {display_info.get('touch', '?')}  screen {display_info.get('screen', '?')}  "
           f"Calibration file {svc.store}", "-" * 100]
    for sid, sensor in svc.sensors.items():
        live = svc.live(sid, now)
        c = sensor.config
        out.append(f"{c.title.upper()} ({c.role}) · {c.channel} · part {PARTS.get(sensor.part_id or '', '-')} · {sensor.status}")
        if live.data_state == "LIVE":
            pos = f"{live.position:+.1f} % ({live.position_source})" if live.position is not None else "not calibrated"
            out.append(f"   raw {live.sample.raw_mean:4d}  filtered {live.filtered:4d}  {live.sample.mv_mean} mV  "
                       f"{'STABLE' if live.stab.stable else 'MOVING'} (avg p-p {live.stab.means_peak_to_peak_pct:.2f} %)  "
                       f"{live.band}  position {pos}")
        else:
            out.append(f"   {live.data_state.replace('_', ' ')}" + (f": {c.not_installed_reason}" if not c.installed else ""))
        draft = sensor.draft.points if sensor.draft is not None else {}
        saved = sensor.saved.points if sensor.saved else {}
        out.append("   draft " + "  ".join(f"{POINT_NAMES[p]} {draft.get(p, '-')}" for p in ("left", "center", "right"))
                   + "   saved " + ("  ".join(f"{saved[p]}" for p in ("left", "center", "right")) + f" (#{sensor.saved.profile_id})" if saved else "none"))
        _, cal = sensor.rules_source()
        if cal is not None and cal.points:
            out.append("   " + "  ".join(f"{r.name}: {'pass' if r.passed else 'FAIL'}" for r in cal.validate()))
        if sensor.load_error:
            out.append(f"   load error: {sensor.load_error}")
    out.append("-" * 100)
    out.append("Normal calibration is on the touchscreen. Fallback keys (upper sensor): l c r capture · s save · x start over · q quit")
    out.append(f"Last: {message}")
    return "\x1b[H\x1b[J" + "\r\n".join(out)


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--b1")
    ap.add_argument("--simulate-b1", action="store_true")
    ap.add_argument("--display", required=True)
    ap.add_argument("--log", help="CSV of every B1 reading")
    ap.add_argument("--events", help="log of every request, answer and link change (default: next to --log)")
    ap.add_argument("--cal-file", type=Path, default=DEFAULT_CAL)
    ap.add_argument("--stable-pct", type=float, default=0.5, help="stability: peak to peak of the 50 ms averages over 0.5 s, %% of full scale")
    ap.add_argument("--rate", type=float, default=20.0, help="upper sensor lines per second to the display")
    ap.add_argument("--headless", action="store_true", help="no keyboard or screen; status every 10 s on stdout")
    ap.add_argument("--web-port", type=int, default=8094, help="local web dashboard port; 0 turns it off")
    ap.add_argument("--web-bind", default="0.0.0.0", help="address the dashboard listens on")
    args = ap.parse_args()
    if not args.simulate_b1 and not args.b1:
        ap.error("give --b1 or --simulate-b1")
    headless = args.headless or not sys.stdin.isatty()

    def on_term(signum, frame):  # 'bench.sh stop' sends SIGTERM: stop like Ctrl-C, closing logs and the dashboard
        raise KeyboardInterrupt

    signal.signal(signal.SIGTERM, on_term)

    b1 = B1Reader(args.b1, args.simulate_b1)
    display = Port(args.display)
    svc = CalibrationService(args.cal_file, stable_pct=args.stable_pct)
    # Steering settings (D28, D29): kept beside the calibration and sent to B1 whenever B1 reports another value.
    settings_path = args.cal_file.with_name("steering-settings.json")
    try:
        saved_settings = json.loads(settings_path.read_text())
    except (OSError, ValueError):
        saved_settings = {}
    settings = {}
    for name, (_, _, lo_v, hi_v, _, default, _) in SETTINGS.items():
        try:
            settings[name] = min(hi_v, max(lo_v, int(saved_settings.get(name.lower(), default))))
        except (TypeError, ValueError):
            settings[name] = default
    if "speed_us_s" in saved_settings:  # the D28 file's key
        settings["SPEED"] = min(SETTINGS["SPEED"][3], max(SETTINGS["SPEED"][2], int(saved_settings["speed_us_s"])))
    sweep = EndSweep()  # the controlled end sweep from the CrowPanel's STEERING ENDS page (D34)
    sweep_shown = None
    log = open(args.log, "a", encoding="ascii", buffering=1) if args.log else None  # line-buffered: the file stays current
    if log and log.tell() == 0:
        log.write("host_time,t_ms,n,raw_mean,raw_min,raw_max,mv_mean,rail_mv\n")
    loop_log = open(str(Path(args.log).with_suffix("")) + "-loop.csv", "a", encoding="ascii", buffering=1) if args.log else None
    if loop_log and loop_log.tell() == 0:
        loop_log.write("host_time,boot,t_ms,state,reason,pulse_us,req_pct,act_pct,err_pct,moving,at_limit,gen,upper_ok,lower_ok,last_id,lower_raw\n")
    pedal_log = open(str(Path(args.log).with_suffix("")) + "-pedal.csv", "a", encoding="ascii", buffering=1) if args.log else None
    if pedal_log and pedal_log.tell() == 0:
        pedal_log.write("host_time,t_ms,n,raw_mean,raw_min,raw_max,mv_mean\n")
    pedal_sample, pedal_at = None, None
    link = B1Link()
    loop_last_request: dict[str, int] = {}  # display boot -> last loop request id handled (R30)
    events_path = args.events or (str(Path(args.log).with_suffix("")) + "-events.log" if args.log else None)
    events = open(events_path, "a", encoding="utf-8", buffering=1) if events_path else None
    revision = bridge_revision()
    started = time.monotonic()
    commission = webdash.Commissioning()
    hub = webdash.Hub()
    activity: list[dict] = []
    server = None
    if args.web_port:
        try:
            server = webdash.start(hub, args.web_bind, args.web_port)
        except OSError as exc:
            print(f"web dashboard not started on {args.web_bind}:{args.web_port}: {exc}", file=sys.stderr)
            return 2

    motors_log = open(str(Path(args.log).with_suffix("")) + "-motors.csv", "a", encoding="ascii", buffering=1) if args.log else None
    if motors_log and motors_log.tell() == 0:
        motors_log.write("host_time,boot,t_ms,online,batt_v,m1_a,m2_a,temp_c,status,status_seen,reads,timeouts,crc_errors,"
                         "resets,reply_us,reply_us_max,settings_ok,duty1,duty2,armed,reason,out_pct,req_pct,cap,boost,"
                         "max_power,boost_power,pedal_lo,pedal_hi,pedal_raw,stick_pct,source\n")
    motors_online: bool | None = None

    def event(text: str) -> None:
        line = f"{time.strftime('%Y-%m-%d %H:%M:%S')} {text}"
        if events:
            events.write(line + "\n")
        if headless:
            print(line, flush=True)

    event(f"bridge {revision} started; B1 {args.b1 or 'simulated'}; display {args.display}; "
          f"calibration file {svc.store}" + (f"; {svc.file_error}" if svc.file_error else "")
          + (f"; web dashboard on {args.web_bind}:{args.web_port}" if server else "; web dashboard off"))
    for sid, sensor in svc.sensors.items():
        event(f"{sid}: {sensor.status}" + (f" profile #{sensor.saved.profile_id} {sensor.saved.points}" if sensor.saved else "")
              + (f" ({sensor.load_error})" if sensor.load_error else ""))

    identity: dict = {}
    seq, restarts, b1_errors = 0, 0, 0
    last_t_ms = None
    arrivals: list[float] = []
    sent: list[float] = []
    display_info: dict = {}
    display_last = None
    display_boot = None
    message = "ready"
    last_loop_key = None
    lower_raw = None
    held_pulse = None  # the last pulse B1 reported this boot: its servo holds there when the pulses stop (D21)
    next_upper = next_slow = next_module = next_parts = next_draw = next_status = next_publish = 0.0
    push_config = True

    fd = saved_tty = None
    if not headless:
        fd = sys.stdin.fileno()
        saved_tty = termios.tcgetattr(fd)
        tty.setcbreak(fd)
    keys = {"l": ("CAP", "L"), "c": ("CAP", "C"), "r": ("CAP", "R"), "s": ("SAVE", "-"), "x": ("RESTART", "-")}
    loop_keys = {"h": "HOLD", "o": "OFF", "d": "DISARM"}  # never START or ARM from the terminal: only from the touchscreen

    def note(origin: str, what: str, result: str, text: str) -> None:
        activity.append({"at": time.time(), "origin": origin, "what": what, "result": result, "message": text})
        del activity[:-20]

    def execute(requester, request_id, command, sensor_id, arg, now, origin) -> tuple[str, str]:
        """Every calibration request, from any interface, comes through here, one at a time."""
        if requester is None or not requester.startswith("web-"):
            allowed, why = commission.check_local(origin, now)
            if not allowed:
                event(f"{origin} request {request_id if request_id is not None else '-'} {command} {sensor_id} {arg} -> REFUSED: {why}")
                note(origin, f"{command} {sensor_id} {arg}", "REFUSED", why)
                return "REFUSED", why
        if command != "CANCEL" and not link.calibration_open(now):
            why = "the servo loop is running; tap HOLD or SERVO OFF on the STEERING LOOP screen first (jogging is fine)"
            event(f"{origin} request {request_id if request_id is not None else '-'} {command} {sensor_id} {arg} -> REFUSED: {why}")
            note(origin, f"{command} {sensor_id} {arg}", "REFUSED", why)
            return "REFUSED", why
        svc.b1_fw = identity.get("fw_rev")
        result, text = svc.request(requester, request_id, command, sensor_id, arg, now)
        event(f"{origin} request {request_id if request_id is not None else '-'} {command} {sensor_id} {arg} -> {result}: {text}")
        note(origin, f"{command} {sensor_id} {arg}", result, text)
        return result, text

    def desired_gen() -> int:
        u, lo = svc.sensors["upper"].saved, svc.sensors["lower"].saved
        return cal_gen(u.profile_id if u else None, lo.profile_id if lo else None)

    def start_blocker(now: float) -> str | None:
        """Why the bridge will not forward START now; B1 checks the rest (centered, sensors valid, link)."""
        st = link.live_status(now)
        if st is None:
            return "no report from B1's steering loop firmware"
        gen = desired_gen()
        if not gen:
            return "calibrate and SAVE both sensors first"
        if st.gen != gen:
            return f"B1 does not hold the saved calibration yet (B1 {gen_label(st.gen)}, saved {gen_label(gen)})"
        if any(s.draft is not None for s in svc.sensors.values()):
            return "a calibration draft is open; SAVE or CANCEL it first"
        if commission.public(now)["held"]:
            return "calibration controls are held in a browser; exit commissioning mode there first"
        return None

    def jog_blocker(now: float, arg: str) -> str | None:
        """Why the bridge will not forward a JOG now; B1 checks the rest (not running, sensors valid, the stop)."""
        if arg not in JOG_STEPS:
            return f"unknown jog step {arg!r}"
        st = link.live_status(now)
        if st is None:
            return "no report from B1's steering loop firmware"
        if commission.public(now)["held"]:
            return "calibration controls are held in a browser; exit commissioning mode there first"
        return None

    def center_blocker(now: float) -> str | None:
        """Why the bridge will not forward CENTER (servo center for fitting the horn); B1 refuses it while steering."""
        if link.live_status(now) is None:
            return "no report from B1's steering loop firmware"
        if commission.public(now)["held"]:
            return "calibration controls are held in a browser; exit commissioning mode there first"
        return None

    def loop_command(command: str, now: float, reply_to: tuple | None, origin: str, arg: str = "-") -> tuple[str, str] | None:
        """Send START, HOLD, OFF or JOG to B1. Returns (result, text) if answered here, None if B1 will answer."""
        kind = ("J" if command == "JOG" else "O" if command == "SOURCE" else "G" if command == "PAIR"
                else "A" if command in DRIVE_COMMANDS else LOOP_COMMANDS[command])
        why = (start_blocker(now) if kind == "S" else jog_blocker(now, arg) if kind == "J"
               else center_blocker(now) if kind in ("C", "G")
               else (None if arg in SOURCES else f"unknown control source {arg!r}") if kind == "O" else None)
        if why:
            event(f"{origin} loop {command} {arg} -> REFUSED: {why}")
            note(origin, f"loop {command}", "REFUSED", why)
            return "REFUSED", why
        tail = (str(JOG_STEPS[arg]) if kind == "J" else arg if kind == "O" else DRIVE_COMMANDS[command] if kind == "A"
                else "")
        line = link.command(kind, now, reply_to, origin, tail)
        if line is None or not b1.send(line):
            why = "B1's steering loop firmware is not reachable"
            event(f"{origin} loop {command} -> REFUSED: {why}")
            note(origin, f"loop {command}", "REFUSED", why)
            return "REFUSED", why
        event(f"{origin} loop {command} -> sent to B1 as id {link.next_id - 1}")
        return None

    def loop_link_state(now: float) -> str:
        if link.live_status(now) is not None:
            return "LIVE"
        if link.status is not None:
            return "STALE"
        return "NO_LOOP_FW" if b1_state_at(now) == "ONLINE" else "OFFLINE"

    def loop_snapshot(now: float) -> dict:
        st = link.live_status(now)
        why = start_blocker(now)
        return {"link": loop_link_state(now), "state": st.state if st else None, "reason": st.reason if st else None,
                "pulse_us": st.pulse_us if st else None, "requested": st.requested if st else None,
                "actual": st.actual if st else None, "error": st.error if st else None,
                "moving": st.moving if st else 0, "at_limit": st.at_limit if st else False,
                "b1_calibration": gen_label(st.gen) if st else None, "saved_calibration": gen_label(desired_gen()),
                "startable": why is None, "source": st.source if st else None,
                "controller": st.controller if st else None, "pairing": identity.get("xbox_ctrl"),
                "xbox_link": identity.get("xbox_link"), "mapping": st.mapping if st else None,
                "enable": st.enable if st else None, "pickup": st.pickup if st else None,
                "note": ("JOG STOP: the wheels stopped following, so B1 eased off; tap 5 us to nudge up to 25 us "
                         "further (it eases off again after 2 s), or jog the other way" if st and st.state == "MANUAL"
                         and st.reason == "STALL"
                         else "STALL: the wheels stopped following that way (a stop or resistance), so the servo stopped "
                         "pushing; jog or steer the other way to release" if st and st.reason == "STALL"
                         else "JOG: the servo moves only on the jog buttons; START continues from here, SERVO OFF "
                         "stops the pulses" if st and st.state == "MANUAL"
                         else why or "Ready: center both pots, then START on the CrowPanel")}

    def handle_web(kind: str, p: dict) -> dict:
        now = time.monotonic()
        nonlocal push_config
        if kind == "commission":
            if p["action"] == "enter":
                ok, text, token = commission.enter(p["client_id"], p["name"], now)
                event(f"browser {p['name']} enter commissioning -> {'OK' if ok else 'REFUSED'}: {text}")
                note(f"browser {p['name']}", "enter commissioning mode", "OK" if ok else "REFUSED", text)
                return {"result": "OK" if ok else "REFUSED", "message": text, "token": token}
            if p["action"] == "exit":
                ok = commission.exit(p["client_id"], p["token"], now)
                if ok:
                    event(f"browser {p['name']} left commissioning mode")
                    note(f"browser {p['name']}", "exit commissioning mode", "OK", "read-only again")
                return {"result": "OK" if ok else "IGNORED", "message": "read-only again" if ok else "not in commissioning mode"}
            ok = commission.keepalive(p["client_id"], p["token"], now)
            return {"result": "OK" if ok else "LOST", "message": "" if ok else "commissioning mode has ended; enter it again"}
        allowed, why = commission.check_browser(p["client_id"], p["token"], now)
        origin = f"browser {p['name']}"
        if not allowed:
            note(origin, f"{p['command']} {p['sensor']} {p['arg']}", "REFUSED", why)
            return {"result": "REFUSED", "message": why}
        result, text = execute(f"web-{p['client_id']}", p["request_id"], p["command"], p["sensor"], p["arg"], now, origin)
        push_config = True
        return {"result": result, "message": text}

    def b1_state_at(now: float) -> str:
        last_rx = svc.sensors["upper"].last_rx
        if last_rx is None:
            return "UNKNOWN" if b1.connected else "OFFLINE"
        age = (now - last_rx) * 1000
        return "ONLINE" if age <= STALE_MS else "STALE" if age <= OFFLINE_MS else "OFFLINE"

    def display_state_now() -> str:
        return "ONLINE" if display_info else ("NOT CONNECTED" if not display.connected else "SILENT")

    def publish_now() -> None:
        now = time.monotonic()
        hub.publish(snapshot(now, b1_state_at(now), display_state_now()))

    def snapshot(now: float, b1_state: str, display_state: str) -> dict:
        sensors = {sid: webdash.sensor_snapshot(svc, sid, now) for sid in svc.sensors}
        rate = len([t for t in arrivals if now - t <= 1.0])
        b1_age = None if svc.sensors["upper"].last_rx is None else round((now - svc.sensors["upper"].last_rx) * 1000)
        return {
            "kind": "BENCH ONLY", "server_time": time.time(), "revision": revision,
            "notice": "Bench only. The steering servo loop is started, held and stopped only from the CrowPanel; browsers cannot reach B1. Positions are percent of calibrated range, not degrees.",
            "sensors": sensors, "compare": webdash.compare_snapshot(sensors), "loop": loop_snapshot(now),
            "commission": commission.public(now),
            "modules": [
                {"id": "B1", "name": "B1 vehicle controller (bench firmware)", "state": b1_state,
                 "fw": identity.get("fw_rev"), "uptime_s": round(last_t_ms / 1000) if (last_t_ms is not None and b1_state == "ONLINE") else None,
                 "age_ms": b1_age, "rate_hz": rate if b1_state == "ONLINE" else None, "errors": b1_errors, "restarts": restarts,
                 "reset": identity.get("reset_reason")},
                {"id": "BRIDGE", "name": "Workstation bridge + calibration service", "state": "ONLINE", "fw": revision,
                 "uptime_s": round(now - started), "display_lines_per_s": len(sent), "display_port_errors": display.errors,
                 "browsers": hub.streams},
                {"id": "CROWPANEL", "name": "CrowPanel 7-inch display", "state": display_state, "fw": display_info.get("fw"),
                 "boot": display_info.get("boot"), "touch": display_info.get("touch"), "screen": display_info.get("screen"),
                 "selected": display_info.get("selected"), "uptime_s": display_info.get("uptime_s"),
                 "heartbeat_age_ms": round((now - display_last) * 1000) if display_last is not None else None,
                 "bad_lines": display_info.get("bad_lines")},
                {"id": "B2", "name": "B2 telemetry bridge", "state": "NOT_INSTALLED"},
            ],
            "activity": activity[-12:],
            "pedal": None if pedal_sample is None else {
                "age_ms": round((now - pedal_at) * 1000), "raw_mean": pedal_sample.raw_mean,
                "raw_min": pedal_sample.raw_min, "raw_max": pedal_sample.raw_max, "mv_mean": pedal_sample.mv_mean},
            "calibration_file": str(svc.store),
        }

    try:
        while True:
            now = time.monotonic()
            for line in b1.lines():
                parsed = parse_b1_line(line)
                if isinstance(parsed, tuple) and parsed[0] == "pedal":  # report only: nothing acts on it
                    pedal_sample, pedal_at = parsed[1], now
                    if pedal_log:
                        s = parsed[1]
                        pedal_log.write(f"{time.time():.3f},{s.t_ms},{s.n},{s.raw_mean},{s.raw_min},{s.raw_max},{s.mv_mean}\n")
                elif isinstance(parsed, tuple):
                    which, sample = parsed
                    if which == "upper":
                        if last_t_ms is not None and sample.t_ms < last_t_ms:
                            restarts += 1
                            event("B1 restarted (its clock went back)")
                        last_t_ms = sample.t_ms
                        arrivals = [t for t in arrivals if now - t <= 1.0] + [now]
                        if log:
                            log.write(f"{time.time():.3f},{sample.t_ms},{sample.n},{sample.raw_mean},{sample.raw_min},{sample.raw_max},{sample.mv_mean},{sample.rail_mv}\n")
                    else:
                        lower_raw = sample.raw_mean
                    svc.feed(which, sample, now)
                elif isinstance(parsed, LoopStatus):
                    text = link.feed_status(parsed, now)
                    if text:
                        event(text)
                        push_config = True
                        if "restarted" in text:
                            held_pulse = None  # unknown after a B1 reset (the servo itself still holds)
                    key = (parsed.state, parsed.reason, parsed.gen)
                    if key != last_loop_key:
                        pos = lambda v: "--" if v is None else f"{v:+.1f}%"  # noqa: E731
                        event(f"loop {parsed.state} {parsed.reason} pulse {parsed.pulse_us if parsed.pulse_us is not None else '-'} us "
                              f"requested {pos(parsed.requested)} actual {pos(parsed.actual)} calibration {gen_label(parsed.gen)}")
                        note("B1", "steering loop", parsed.state, f"{parsed.reason}; calibration {gen_label(parsed.gen)}")
                        last_loop_key = key
                    if loop_log:
                        f = lambda v: "" if v is None else str(v)  # noqa: E731
                        loop_log.write(f"{time.time():.3f},{parsed.boot},{parsed.t_ms},{parsed.state},{parsed.reason},{f(parsed.pulse_us)},"
                                       f"{f(parsed.requested)},{f(parsed.actual)},{f(parsed.error)},{parsed.moving},{int(parsed.at_limit)},"
                                       f"{parsed.gen},{int(parsed.upper_ok)},{int(parsed.lower_ok)},{parsed.last_id},{f(lower_raw)}\n")
                elif isinstance(parsed, MotorStatus):  # Feature 010: the RoboClaw link and propulsion
                    link.feed_motors(parsed, now)
                    if parsed.online != motors_online:
                        motors_online = parsed.online
                        event(f"RoboClaw {'online' if parsed.online else 'not answering'}: battery "
                              f"{parsed.batt_v if parsed.batt_v is not None else '-'} V; reads {parsed.reads}, "
                              f"timeouts {parsed.timeouts}, CRC errors {parsed.crc_errors}")
                    if motors_log:
                        g = lambda v: "" if v is None else str(v)  # noqa: E731
                        motors_log.write(f"{time.time():.3f},{parsed.boot},{parsed.t_ms},{int(parsed.online)},{g(parsed.batt_v)},"
                                         f"{g(parsed.m1_a)},{g(parsed.m2_a)},{g(parsed.temp_c)},"
                                         f"{'' if parsed.status is None else f'{parsed.status:08x}'},{parsed.status_seen:08x},"
                                         f"{parsed.reads},{parsed.timeouts},{parsed.crc_errors},{parsed.resets},{parsed.reply_us},"
                                         f"{parsed.reply_us_max},{g(None if parsed.settings_ok is None else int(parsed.settings_ok))},"
                                         f"{parsed.duty1},{parsed.duty2},{g(None if parsed.armed is None else int(parsed.armed))},"
                                         f"{g(parsed.reason)},{g(parsed.out_pct)},{g(parsed.req_pct)},{g(parsed.cap)},"
                                         f"{int(parsed.boost)},{g(parsed.max_power)},{g(parsed.boost_power)},{g(parsed.pedal_lo)},"
                                         f"{g(parsed.pedal_hi)},{g(parsed.pedal_raw)},{g(parsed.stick_pct)},{g(parsed.source)}\n")
                elif isinstance(parsed, Answer):
                    pend = link.answer(parsed)
                    if pend is not None:
                        if pend.origin == "sweep":
                            sweep.answered(pend.request_id, parsed.result, parsed.message, now, link.live_status(now))
                        event(f"B1 answered {pend.kind} id {pend.request_id} ({pend.origin}): {parsed.result} {parsed.message}")
                        note(pend.origin, f"loop {pend.kind}", parsed.result, parsed.message)
                        if pend.reply_to:
                            # A jog the wheels did not follow is done, but shown as a warning (amber) on the CrowPanel.
                            shown = "WARN" if parsed.result == "OK" and "WARNING" in parsed.message else parsed.result
                            display.write(ack_line(pend.reply_to[0], pend.reply_to[1], shown, parsed.message))
                        push_config = True
                elif isinstance(parsed, dict):
                    identity.update(parsed)
                    if "event" in parsed:
                        event(f"B1: {parsed['event']}")
                elif line.strip():
                    b1_errors += 1

            for line in display.read_lines():
                msg = parse_display_line(line)
                if msg is None:
                    continue  # boot log or noise: never acted on
                if msg["kind"] == "H":
                    if display_last is None or now - display_last > DISPLAY_SILENT_S or msg["boot"] != display_boot:
                        event(f"display online: boot {msg['boot']} fw {msg['fw']} touch {msg['touch']}")
                        push_config = True
                    display_boot, display_last, display_info = msg["boot"], now, msg
                elif msg["kind"] == "K" and msg["command"] in ("SWEEP", "SETEND") and msg["sensor"] == "loop":
                    # D34: the controlled end sweep, and SET END HERE (the held pulse becomes that side's end).
                    display_last = now
                    boot, rid = msg["boot"], msg["request_id"]
                    if rid <= loop_last_request.get(boot, 0):
                        display.write(ack_line(boot, rid, "IGNORED", "repeated or old request id; not executed"))
                        continue
                    loop_last_request[boot] = rid
                    side = {"RIGHT": +1, "LEFT": -1}.get(msg["arg"])
                    live_now = link.live_status(now)
                    if msg["command"] == "SWEEP" and msg["arg"] == "STOP":
                        was = sweep.active
                        sweep.stop("STOP SWEEP on the CrowPanel")
                        answer = ("OK", "sweep stopped; the servo holds where it is") if was else ("OK", "no sweep running")
                    elif side is None:
                        answer = ("REFUSED", f"unknown side {msg['arg']!r}")
                    elif commission.public(now)["held"]:
                        answer = ("REFUSED", "calibration controls are held in a browser; exit commissioning mode there first")
                    elif msg["command"] == "SWEEP":
                        why = sweep.start(side, now, live_now)
                        answer = ("REFUSED", why) if why else ("OK", sweep.text)
                    else:
                        geo = servo_geometry(identity)
                        pulse = live_now.pulse_us if live_now and live_now.pulse_us is not None else held_pulse
                        name = "RIGHT_END" if side > 0 else "LEFT_END"
                        if sweep.active:
                            answer = ("REFUSED", "a sweep is running; wait for it or STOP SWEEP")
                        elif pulse is None:
                            answer = ("REFUSED", "the servo's position is not known yet: jog or sweep first")
                        elif "center" not in geo or "dir" not in geo:
                            answer = ("REFUSED", "B1 has not reported its servo center and direction")
                        else:
                            reach = reach_for(side, pulse, geo["center"], geo["dir"])
                            if not END_MIN_US <= reach <= END_MAX_US:
                                answer = ("REFUSED", f"the servo at {pulse} us is {reach} us toward the "
                                                     f"{sweep.name(side)}; an end must be {END_MIN_US}..{END_MAX_US}")
                            else:
                                settings[name] = reach
                                try:
                                    settings_path.write_text(json.dumps({k.lower(): v for k, v in settings.items()}, indent=1) + "\n")
                                except OSError as exc:
                                    event(f"settings not saved: {exc}")
                                answer = ("OK", f"{sweep.name(side)} end {reach} us (the servo is at {pulse} us)")
                    display.write(ack_line(boot, rid, *answer))
                    event(f"CrowPanel {msg['command']} {msg['arg']} -> {answer[0]}: {answer[1]}")
                    note("CrowPanel", f"{msg['command'].lower()} {msg['arg'].lower()}", answer[0], answer[1])
                elif msg["kind"] == "K" and msg["command"] in SETTINGS and msg["sensor"] == "loop":
                    # A setting one step up or down: kept here, sent to B1 by setting_line; answered at once.
                    display_last = now
                    boot, rid = msg["boot"], msg["request_id"]
                    if rid <= loop_last_request.get(boot, 0):
                        display.write(ack_line(boot, rid, "IGNORED", "repeated or old request id; not executed"))
                        continue
                    loop_last_request[boot] = rid
                    name = msg["command"]
                    _, _, lo_v, hi_v, step_v, _, unit = SETTINGS[name]
                    label = {"SPEED": "steering speed", "TRAVEL": "max steering travel", "RIGHT_END": "right end",
                             "LEFT_END": "left end", "BUTTONS": "controller buttons", "MAX_POWER": "max power",
                             "BOOST_POWER": "boost power", "PEDAL_LO": "pedal released reading",
                             "PEDAL_HI": "pedal full-press reading", "FUSE": "fuse rating",
                             "KID_MAX_POWER": "kid max power", "WIRE_AWG": "wire gauge", "SHIFTER": "shifter"}[name]
                    step = {"+": step_v, "-": -step_v}.get(msg["arg"])
                    new = None if step is None else settings[name] + step
                    if name in ("PEDAL_LO", "PEDAL_HI"):  # captured: the pedal's reading now (Feature 010), or CLEAR
                        step = None
                        fresh = pedal_sample is not None and pedal_at is not None and now - pedal_at <= 1.0
                        if msg["arg"] == "CLEAR":
                            new = 0
                        elif msg["arg"] == "HERE" and fresh:
                            new = pedal_sample.raw_mean
                        else:
                            why = "no fresh pedal reading from B1" if msg["arg"] == "HERE" else f"unknown {msg['arg']!r}"
                            display.write(ack_line(boot, rid, "REFUSED", why))
                            continue
                    if name == "BUTTONS":  # chosen, not stepped: the code itself (Feature 008 D20)
                        step = None
                        new = int(msg["arg"]) if msg["arg"].isdigit() and mapping_valid(int(msg["arg"])) else None
                        if new is None:
                            display.write(ack_line(boot, rid, "REFUSED", f"unknown button mapping {msg['arg']!r}"))
                            continue
                    if new is None or not lo_v <= new <= hi_v:
                        why = (f"{label} stays {settings[name]} {unit} (range {lo_v}..{hi_v})" if step
                               else f"unknown step {msg['arg']!r}")
                        display.write(ack_line(boot, rid, "REFUSED", why))
                        event(f"CrowPanel {label} {msg['arg']} -> REFUSED: {why}")
                        continue
                    settings[name] = new
                    try:
                        settings_path.write_text(json.dumps({k.lower(): v for k, v in settings.items()}, indent=1) + "\n")
                    except OSError as exc:
                        event(f"settings not saved: {exc}")
                    shown = (mapping_text(new) if name == "BUTTONS" else ("used" if new else "not used (pedal forward only)")
                             if name == "SHIFTER" else f"{new} {unit}")
                    if name in ("FUSE", "WIRE_AWG"):  # D15: what the motors get from the two together
                        budget = feed_budget(settings)
                        shown += (f"; budget {budget} A ({'the wire' if WIRE_AMPS[settings['WIRE_AWG']] < settings['FUSE'] else 'the fuse'}"
                                  f" limits); {(budget - 2) // 2} A per motor")
                    event(f"CrowPanel {label} -> {shown}")
                    display.write(ack_line(boot, rid, "OK", f"{label}: {shown}" if name == "BUTTONS" else f"{label} {shown}"))
                elif msg["kind"] == "K" and (msg["command"] in LOOP_COMMANDS or msg["command"] in DRIVE_COMMANDS
                                             or msg["command"] in ("JOG", "SOURCE", "PAIR")):
                    display_last = now
                    boot, rid = msg["boot"], msg["request_id"]
                    if rid <= loop_last_request.get(boot, 0):
                        display.write(ack_line(boot, rid, "IGNORED", "repeated or old request id; not executed"))
                        continue
                    loop_last_request[boot] = rid
                    if sweep.active:
                        sweep.stop(f"{msg['command']} pressed on the CrowPanel")
                    answered = loop_command(msg["command"], now, (boot, rid), "CrowPanel", msg["arg"])
                    if answered:
                        display.write(ack_line(boot, rid, *answered))
                    message = f"touch loop {msg['command']}: " + (" ".join(answered) if answered else "sent to B1")
                elif msg["kind"] == "K":
                    display_last = now
                    result, text = execute(msg["boot"], msg["request_id"], msg["command"], msg["sensor"], msg["arg"], now, "CrowPanel")
                    display.write(ack_line(msg["boot"], msg["request_id"], result, text))
                    message = f"touch {msg['command']} {msg['sensor']} {msg['arg']}: {result} {text}"
                    push_config = True
            for pend in link.expired(now):
                if pend.origin == "sweep":
                    sweep.no_answer(pend.request_id)
                why = "no answer from B1; check the loop state on the screen"
                event(f"B1 did not answer {pend.kind} id {pend.request_id} ({pend.origin})")
                note(pend.origin, f"loop {pend.kind}", "NO_ANSWER", why)
                if pend.reply_to:
                    display.write(ack_line(pend.reply_to[0], pend.reply_to[1], "NO_ANSWER", why))
            if link.boot is not None:
                b1.send(link.heartbeat(now))
                sweep_step = sweep.step(now, link.live_status(now))
                if sweep_step is not None:
                    sweep_id = link.next_id
                    if b1.send(link.command("J", now, None, "sweep", str(sweep_step))):
                        sweep.sent(sweep_id)
                    else:
                        sweep.stop("B1's steering loop firmware is not reachable")
                if (sweep.state, sweep.text) != sweep_shown:
                    sweep_shown = (sweep.state, sweep.text)
                    event(f"end sweep {sweep.state}: {sweep.text}")
                u_saved, l_saved = svc.sensors["upper"].saved, svc.sensors["lower"].saved
                gen = desired_gen()
                cal = link.cal_line(gen, u_saved.points if u_saved else None, l_saved.points if l_saved else None, now)
                if cal and b1.send(cal):
                    event(f"calibration {gen_label(gen)} sent to B1")
                for name, value in settings.items():
                    if not SETTINGS[name][0]:
                        continue  # kept here only (the wire gauge, D15)
                    if name == "FUSE":
                        value = feed_budget(settings)  # B1 gets the lower of the fuse and the wire's rating
                    speed = link.setting_line(name, value, now)
                    if speed and b1.send(speed):
                        event(f"setting {name} {value} {SETTINGS[name][6]} sent to B1")
            hub.drain(handle_web, publish_now if server else None)
            ended = commission.expire(now)
            if ended:
                event(ended)
                note("bridge", "commissioning mode ended", "OK", ended)
            if display_last is not None and now - display_last > DISPLAY_SILENT_S and display_info:
                event("display silent for 3 s (unplugged, restarting or not running Feature 005 firmware)")
                display_info = {}

            if now >= next_upper:
                seq += 1
                if display.write(sensor_line(seq, "upper", svc.live("upper", now))):
                    sent = [t for t in sent if now - t <= 1.0] + [now]
                ls = loop_snapshot(now)
                live_st = link.live_status(now)
                if live_st is not None and live_st.pulse_us is not None:
                    held_pulse = live_st.pulse_us  # B1's servo holds the last pulse when the pulses stop (D21)
                display.write(loop_line(ls["link"], live_st, ls["b1_calibration"] or "-", ls["saved_calibration"],
                                        ls["startable"], ls["note"],
                                        {"held": held_pulse, **servo_geometry(identity),
                                         "speed": live_st.speed if live_st else None, "speed_set": settings["SPEED"],
                                         "travel": live_st.travel if live_st else None, "travel_set": settings["TRAVEL"],
                                         "right_end": live_st.right_end if live_st else None,
                                         "right_end_set": settings["RIGHT_END"],
                                         "left_end": live_st.left_end if live_st else None,
                                         "left_end_set": settings["LEFT_END"],
                                         "source": live_st.source if live_st else None,
                                         "controller": live_st.controller if live_st else None,
                                         "pairing": identity.get("xbox_ctrl"),
                                         "map": live_st.mapping if live_st else None, "map_set": settings["BUTTONS"],
                                         "enable": live_st.enable if live_st else None,
                                         "pickup": live_st.pickup if live_st else None}))
                pedal_age = None if pedal_at is None else round((now - pedal_at) * 1000)
                display.write(pedal_line(pedal_age, pedal_sample if pedal_age is not None and pedal_age <= 1000 else None))
                display.write(sweep_line(sweep.state, sweep.found_side, sweep.found_pulse, sweep.text))
                live_m = link.live_motors(now)
                display.write(motors_line("LIVE" if live_m else "STALE" if link.motors else "NONE", live_m,
                                          {**settings, "BUDGET": feed_budget(settings)}))
                next_upper = now + 1.0 / args.rate
            if push_config or now >= next_slow:
                seq += 1
                display.write(sensor_line(seq, "lower", svc.live("lower", now)))
                for sensor in svc.sensors.values():
                    display.write(config_line(sensor))
                next_slow = now + 0.5
            if push_config or now >= next_parts:
                display.write(parts_line(PARTS))
                next_parts = now + 5.0
            push_config = False

            age_ms = None if svc.sensors["upper"].last_rx is None else (now - svc.sensors["upper"].last_rx) * 1000
            b1_state = b1_state_at(now)
            if now >= next_module:
                rate = len([t for t in arrivals if now - t <= 1.0])
                uptime = (last_t_ms / 1000) if (last_t_ms is not None and b1_state == "ONLINE") else None
                display.write(module_line("B1", b1_state, identity.get("fw_rev"), uptime, age_ms, rate if b1_state == "ONLINE" else None,
                                          b1_errors, restarts, identity.get("reset_reason")))
                display.write(module_line("WSB", "ONLINE", revision, now - started, 0, len(sent), display.errors, None, None))
                display.write(module_line("B2", "NOT_INSTALLED"))
                next_module = now + 1.0

            display_state = display_state_now()
            if server and now >= next_publish:
                publish_now()
                next_publish = now + 0.1
            if headless:
                if now >= next_status:
                    u = svc.live("upper", now)
                    sig = (f"raw {u.sample.raw_mean} filt {u.filtered} {'STABLE' if u.stab.stable else 'MOVING'} {u.band} "
                           + (f"pos {u.position:+.1f}% {u.position_source}" if u.position is not None else "uncalibrated")) if u.data_state == "LIVE" else u.data_state
                    st = link.live_status(now)
                    loop_text = (f"loop {st.state} {st.reason} pulse {st.pulse_us if st.pulse_us is not None else '-'} cal {gen_label(st.gen)}"
                                 if st else f"loop {loop_link_state(now)}")
                    event(f"status: B1 {b1_state}; display {display_state} (screen {display_info.get('screen', '-')}); "
                          f"upper {svc.sensors['upper'].status} {sig}; lower {svc.sensors['lower'].status}; {loop_text}")
                    next_status = now + 10.0
            else:
                if select.select([sys.stdin], [], [], 0)[0]:
                    key = os.read(fd, 1).decode("ascii", "ignore")
                    if key == "q":
                        break
                    if key in loop_keys:
                        answered = loop_command(loop_keys[key], now, None, "terminal")
                        message = f"terminal loop {loop_keys[key]}: " + (" ".join(answered) if answered else "sent to B1")
                    elif key in keys:
                        command, arg = keys[key]
                        result, text = execute(None, None, command, "upper", arg, now, "terminal")
                        message = f"terminal {command} {arg}: {result} {text}"
                        push_config = True
                if now >= next_draw:
                    sys.stdout.write(render(svc, now, b1_state, display_state, display_info, message, args))
                    sys.stdout.flush()
                    next_draw = now + 0.2
            time.sleep(0.005)
    except KeyboardInterrupt:
        pass
    finally:
        if link.hold_at_stop(time.monotonic()):  # running, or a START sent that B1 may not have reported yet
            b1.send(link.command("H", time.monotonic(), None, "bridge stopping"))  # hold, never center
            event("bridge stopping: HOLD sent to B1")
        hub.close()
        if server:
            server.shutdown()
        if saved_tty is not None:
            termios.tcsetattr(fd, termios.TCSADRAIN, saved_tty)
        event("bridge stopped")
        if log:
            log.close()
        if loop_log:
            loop_log.close()
        if motors_log:
            motors_log.close()
        if events:
            events.close()
        print()
    return 0


if __name__ == "__main__":
    sys.exit(main())
