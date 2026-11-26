#!/usr/bin/env python3
"""Servo test bridge (TP-010 R4): B1 running servo-center <-> this process <-> the CrowPanel's SERVO TEST screen.

Use it instead of the bench service (bench.sh), never beside it: both open B1's and the CrowPanel's ports. It
sends the CrowPanel B1's report of the steering wheel, front wheel and servo shaft potentiometers and the shaft
test's state (V and W lines), and carries out the screen's requests (K lines with sensor "servo"):

  SCENTER  "ENABLE CENTER" to B1 (1500 us, at most 20 s)
  SOFF     "OFF" to B1; always sent
  SBASE    record the starting shaft reading; nothing moves
  SMOVE    one test move, +50 or -50 us from the last pulse, within 1400..1600 us; B1 checks the same limits
  SROT     the rotation seen from the spline end for the latest move: CW, CCW or NONE

Sweeps, started from the PC only, by one line in the command file (default <log-dir>/servo-sweep.cmd):
  SWEEP                          range sweep of the bare spline, 50 us steps, shaft pot (TP-010 R4.13)
  LINK <left> <right> <straight> linkage sweep, servo on the tie rod, 10 us steps, front-wheel pot, kept clear of the
                                 lock readings given (TP-010 R5)
OFF in that file, or SERVO OFF on the CrowPanel, ends either at once with OFF. While one runs
the CrowPanel's CENTER, starting-reading and TEST MOVE requests are refused. servotest.Sweep holds the stop rules.

The only lines written to B1 are those servo_console.ALLOWED permits. Choosing which reading the screen shows is the
screen's own business and never reaches B1. The steering loop (steer-loop firmware, bench_bridge.py) is not touched.
If the CrowPanel goes silent for 3 s while pulses are on, and when this bridge stops, it sends OFF (never a center).
The starting reading is cleared by OFF, a center, a B1 restart or report gap (servotest.ServoTest), and by the
CrowPanel restarting or going silent for 3 s. If this process dies outright, B1 stops its own pulses within 20 s of
the last center or move (experiments/servo-center).

  servo_bench.py --b1 /dev/serial/by-path/... --display /dev/serial/by-path/... [--log-dir DIR]
"""

from __future__ import annotations

import argparse
import json
import signal
import sys
import time
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
from bench_bridge import Port, bridge_revision  # noqa: E402
from displayframe import ack_line, module_line, parse_display_line, servo_line, servo_move_line  # noqa: E402
from servo_console import allowed_command  # noqa: E402
from servotest import LinkageSweep, ServoStatus, ServoTest, Sweep, parse_servo_line  # noqa: E402

SERVO_COMMANDS = {"SCENTER", "SOFF", "SBASE", "SMOVE", "SROT"}
DISPLAY_SILENT_S = 3.0
LINE_SEEN_S = 2.0


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--b1", required=True)
    ap.add_argument("--display", required=True)
    ap.add_argument("--log-dir", type=Path, default=Path.home() / "bench-logs" / f"{time.strftime('%F')}-servo-test")
    ap.add_argument("--commands", type=Path, help="command file for SWEEP / OFF (default <log-dir>/servo-sweep.cmd)")
    args = ap.parse_args()

    def on_term(signum, frame):
        raise KeyboardInterrupt

    signal.signal(signal.SIGTERM, on_term)
    args.log_dir.mkdir(parents=True, exist_ok=True)
    stamp = time.strftime("%H%M%S")
    events = open(args.log_dir / f"servo-test-{stamp}-events.log", "a", encoding="utf-8", buffering=1)
    readings = open(args.log_dir / f"servo-test-{stamp}-readings.csv", "a", encoding="ascii", buffering=1)
    readings.write("host_time,t_ms,state,pulse_us,off_in_ms,upper_raw,lower_raw,shaft_raw,last_us\n")
    records = open(args.log_dir / f"servo-test-{stamp}-moves.jsonl", "a", encoding="utf-8", buffering=1)
    cmd_path = args.commands or args.log_dir / "servo-sweep.cmd"
    cmd_path.write_text("")

    b1, display = Port(args.b1), Port(args.display)
    test = ServoTest()
    sweep = Sweep()
    recorded_steps = 0
    next_cmd = 0.0
    revision = bridge_revision()
    started = time.monotonic()
    identity: dict = {}
    last_b1_line = None
    display_last = None
    display_boot = None
    last_request: dict[str, int] = {}
    written: set[int] = set()
    next_v = next_w = next_m = 0.0

    def event(text: str) -> None:
        line = f"{time.strftime('%Y-%m-%d %H:%M:%S')} {text}"
        events.write(line + "\n")
        print(line, flush=True)

    def send_b1(line: str) -> bool:
        if allowed_command(line) != line.strip():
            raise ValueError(f"not an allowed servo-center command: {line!r}")
        ok = b1.write(line)
        event(f"to B1: {line.strip()}" + ("" if ok else " (NOT SENT: B1 port unavailable)"))
        return ok

    def record(kind: str, data: dict) -> None:
        records.write(json.dumps({"at": time.strftime("%Y-%m-%dT%H:%M:%S"), "kind": kind, **data}) + "\n")

    def link_state(now: float) -> str:
        if test.live(now) is not None:
            return "LIVE"
        if test.status is not None:
            return "STALE"
        if last_b1_line is not None and now - last_b1_line <= LINE_SEEN_S:
            return "NO_FW"  # B1 talks, but not servo-center's S lines
        return "OFFLINE"

    def handle(cmd: str, arg: str, now: float) -> tuple[str, str]:
        if sweep.running and cmd != "SOFF" and cmd != "SROT":
            return "REFUSED", "a sweep is running; SERVO OFF stops it"
        if cmd == "SOFF":
            for text in sweep.abort("SERVO OFF on the CrowPanel")[0]:
                event(text)
            result, text, line = test.off_line(now)
            return (result, text) if send_b1(line) else ("REFUSED", "B1's port is unavailable; use the servo supply switch")
        if cmd == "SCENTER":
            result, text, line = test.center_line(now)
            sweep.phase = "idle"  # a manual center: the screen's summary goes back to the test moves
        elif cmd == "SMOVE":
            result, text, line = test.move_line({"+50": 50, "-50": -50}.get(arg, 0), now)
        elif cmd == "SBASE":
            (result, text), line = test.record_baseline(now), None
            if result == "OK":
                record("baseline", {"shaft": test.baseline, "last_us": test.baseline_us})
        else:  # SROT
            (result, text), line = test.record_rotation(arg), None
            if result == "OK":
                done = [m for m in test.moves if m.done]
                record("rotation", done[-1].record())
        if line is not None and not send_b1(line):
            if cmd == "SMOVE" and test.active is not None:
                test.moves.remove(test.active)
                test.active = None
            return "REFUSED", "B1's port is unavailable; nothing sent"
        return result, text

    def pc_command(now: float) -> None:
        nonlocal recorded_steps, sweep
        try:
            text = cmd_path.read_text().strip()
        except OSError:
            return
        if not text:
            return
        cmd_path.write_text("")
        if text == "OFF":
            for t in sweep.abort("OFF from the PC")[0]:
                event(t)
            send_b1("OFF\n")
            return
        words = text.split()
        linkage = words[0] == "LINK" and len(words) == 4 and all(w.isdigit() for w in words[1:])
        if text != "SWEEP" and not linkage:
            event(f"PC command refused: {text!r} (only SWEEP, LINK <left> <right> <straight> or OFF)")
            return
        if sweep.running:
            event(f"PC {words[0]} refused: a sweep is already running")
            return
        moves = identity.get("moves", "")
        if "500..2500" not in moves or (linkage and "up to 50 us" not in moves):
            event(f"PC {words[0]} refused: B1 has not reported the MOVE rules it needs ({moves or 'none'}); flash the matching servo-center")
            return
        if display_last is None:
            event(f"PC {words[0]} refused: the CrowPanel is not online (its SERVO OFF must be at hand)")
            return
        if linkage:
            sweep = LinkageSweep()
            result, msg, line = sweep.start(test, now, *(int(w) for w in words[1:]))
            if result == "OK":
                record("linkage_start", {"left": sweep.left, "right": sweep.right, "straight": sweep.straight})
        else:
            sweep = Sweep()
            result, msg, line = sweep.start(test, now)
        event(f"PC {text} -> {result}: {msg}")
        if result == "OK":
            recorded_steps = 0
        if line is not None and not send_b1(line):
            sweep.abort("B1's port is unavailable")

    event(f"servo test bridge {revision} started; B1 {args.b1}; display {args.display}; logs {args.log_dir}/servo-test-{stamp}-*; "
          f"commands {cmd_path}")
    try:
        while True:
            now = time.monotonic()
            for line in b1.read_lines():
                if not line.strip():
                    continue
                last_b1_line = now
                parsed = parse_servo_line(line)
                if isinstance(parsed, ServoStatus):
                    for text in test.feed(parsed, now):
                        event(text)
                    f = lambda v: "" if v is None else str(v)  # noqa: E731
                    readings.write(f"{time.time():.3f},{parsed.t_ms},{'ON' if parsed.on else 'OFF'},{f(parsed.pulse_us)},"
                                   f"{f(parsed.off_in_ms)},{parsed.upper},{parsed.lower},{f(parsed.shaft)},{f(parsed.last_us)}\n")
                elif isinstance(parsed, dict):
                    identity.update(parsed)
                    key = next(iter(parsed))
                    if key in ("event", "refused", "ignored", "fw_rev", "reset_reason", "firmware"):
                        event(f"B1 {key}: {parsed[key]}")

            for line in display.read_lines():
                msg = parse_display_line(line)
                if msg is None:
                    continue
                display_last = now
                if msg["kind"] == "H":
                    if msg["boot"] != display_boot:
                        event(f"display online: boot {msg['boot']} fw {msg['fw']} touch {msg['touch']}")
                        if display_boot is not None:
                            for text in test.clear_baseline(now, "the CrowPanel restarted"):
                                event(text)
                        display_boot = msg["boot"]
                    continue
                boot, rid = msg["boot"], msg["request_id"]
                if msg["command"] not in SERVO_COMMANDS:
                    display.write(ack_line(boot, rid, "REFUSED", "the servo test bridge is running, not the steering bench service"))
                    continue
                if rid <= last_request.get(boot, 0):
                    display.write(ack_line(boot, rid, "IGNORED", "repeated or old request id; not executed"))
                    continue
                last_request[boot] = rid
                result, text = handle(msg["command"], msg["arg"], now)
                event(f"CrowPanel {msg['command']} {msg['arg']} -> {result}: {text}")
                display.write(ack_line(boot, rid, result, text))

            for text in test.update(now):
                event(text)
            if now >= next_cmd:
                pc_command(now)
                next_cmd = now + 0.2
            texts, line = sweep.update(test, now)
            for text in texts:
                event(text)
            if line is not None and not send_b1(line) and sweep.running:
                for text in sweep.abort("B1's port is unavailable")[0]:
                    event(text)
            while recorded_steps < len(sweep.steps):
                record("sweep_step", sweep.steps[recorded_steps])
                recorded_steps += 1
            if sweep.phase in ("done", "aborted") and not sweep.reported:
                record("sweep_result", {"sweep": type(sweep).__name__, "phase": sweep.phase, "ends": sweep.ends,
                                        "sign": getattr(sweep, "sign", None), "summary": sweep.summary(),
                                        "outcome": sweep.outcome})
                sweep.reported = True
            if test.sensor != "shaft" and not sweep.running:
                test.use_sensor("shaft", now)
                event("steadiness follows the shaft reading again (the screen's test moves)")
            for m in test.moves:
                if m.done and m.index not in written:
                    written.add(m.index)
                    record("move", m.record())

            st = test.live(now)
            if display_last is not None and now - display_last > DISPLAY_SILENT_S:
                for text in sweep.abort("the CrowPanel went silent for 3 s")[0]:
                    event(text)
                if st is not None and st.on:
                    event("CrowPanel silent for 3 s with pulses on: OFF")
                    send_b1("OFF\n")
                for text in test.clear_baseline(now, "the CrowPanel went silent for 3 s"):
                    event(text)
                display_last = None

            if now >= next_v:
                steady, spread = test.steadiness(now)
                display.write(servo_line(link_state(now), st, test.shaft_state(now), steady, spread, test.baseline,
                                         test.baseline_us, test.active is not None or sweep.running,
                                         sweep.summary() if sweep.phase != "idle" else test.summary()))
                next_v = now + 0.1
            if now >= next_w:
                newest = list(reversed(test.moves))[:4]
                for slot in range(4):
                    display.write(servo_move_line(slot, newest[slot] if slot < len(newest) else None))
                next_w = now + 0.5
            if now >= next_m:
                state = {"LIVE": "ONLINE", "STALE": "STALE", "NO_FW": "ONLINE_WARN"}.get(link_state(now), "OFFLINE")
                age = None if test.status_at is None else (now - test.status_at) * 1000
                display.write(module_line("B1", state, identity.get("fw_rev"), st.t_ms / 1000 if st else None, age, 5.0 if st else None,
                                          None, test.restarts, identity.get("reset_reason")))
                display.write(module_line("WSB", "ONLINE", f"servo {revision}", now - started, 0, None, display.errors, None, None))
                display.write(module_line("B2", "NOT_INSTALLED"))
                next_m = now + 1.0
            time.sleep(0.005)
    except KeyboardInterrupt:
        pass
    finally:
        if test.status is not None:  # B1 runs servo-center: leaving never leaves pulses on
            send_b1("OFF\n")
        event("servo test bridge stopped")
        for f in (events, readings, records):
            f.close()
    return 0


if __name__ == "__main__":
    sys.exit(main())
