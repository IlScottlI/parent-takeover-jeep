"""Feature 010 E4: the RoboClaw's serial timeout, run by B1 with the MOTORS CONNECTED and the wheels up.

(With open outputs the RoboClaw's current offset reads as regeneration and blocks every decrease in duty, so an
open-output E4 is meaningless: found 2026-11-22.) Stop the bench service first (it owns B1's port):
`bash tools/bench/bench.sh stop`. This opens B1's port (B1 restarts), waits until B1 reports the RoboClaw online with
its safety settings written and checked, then sends E4 (W, code 4). B1 drives 20 % on both motors, goes silent 0.25 s
(outputs must stay on), drives again, goes silent 1.0 s (the timeout must stop them), then drives again for 0.3 s (the
RoboClaw must take commands after a timeout) and stops. Watch the wheels: they stop during the long silence.

    ~/.venvs/powerwheels/bin/python tools/roboclaw/e4.py [--spin] [B1 port]

--spin (W 6) runs the spin test instead: forward 20 %, coast, reverse 20 %, coast, forward 40 %, coast, with each
step's motor currents (wheels up).

Prints B1's RoboClaw lines and the result, and logs everything to ~/bench-logs/<date>-bench/e4-<time>.log.
"""

from __future__ import annotations

import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "bench"))

from b1link import Answer, MotorStatus, framed, parse_b1_line  # noqa: E402


def b1_port() -> str:
    """B1's CH340 is 1a86:7522 (the CrowPanel's is 1a86:7523)."""
    from serial.tools import list_ports
    found = [p.device for p in list_ports.comports() if (p.vid, p.pid) == (0x1A86, 0x7522)]
    if len(found) != 1:
        raise SystemExit(f"expected one B1 (1a86:7522), found {found}; pass the port")
    return found[0]


def main(argv: list[str]) -> int:
    import serial  # pyserial, from ~/.venvs/powerwheels

    code = (6 if "--spin" in argv else 7 if "--spin-m1" in argv else 8 if "--spin-m2" in argv
            else 5 if "--no-current-guard" in argv else 4)
    args = [a for a in argv[1:] if not a.startswith("--")]
    port = args[0] if args else b1_port()
    logdir = Path.home() / "bench-logs" / time.strftime("%Y-%m-%d-bench")
    logdir.mkdir(parents=True, exist_ok=True)
    log = open(logdir / time.strftime("e4-%H%M%S.log"), "w", encoding="utf-8")

    def say(text: str) -> None:
        stamp = time.strftime("%H:%M:%S")
        print(f"{stamp} {text}", flush=True)
        log.write(f"{stamp} {text}\n")

    boot = None
    sent = False
    result = None
    deadline = time.monotonic() + 45
    b1 = serial.Serial()  # as the bench service opens it: DTR and RTS low, or B1 is held in reset
    b1.port, b1.baudrate, b1.timeout = port, 115200, 0.05
    b1.dtr = False
    b1.rts = False
    b1.exclusive = True
    b1.open()
    with b1:
        say(f"opened {port}; B1 restarts")
        buf = b""
        while time.monotonic() < deadline and result is None:
            buf += b1.read(512)
            *lines, buf = buf.split(b"\n")
            for raw in lines:
                line = raw.decode("ascii", "replace").strip()
                parsed = parse_b1_line(line)
                if isinstance(parsed, dict):
                    if "boot" in parsed:
                        boot = parsed["boot"]
                    if any(k in parsed for k in ("fw_rev", "roboclaw", "roboclaw_link", "e4", "spin")) or (
                            "event" in parsed and ("RoboClaw" in parsed["event"] or "E4" in parsed["event"])):
                        say(line)
                    if "e4" in parsed:
                        result = parsed["e4"]
                    if "spin" in parsed and parsed["spin"].startswith(("DONE", "ABORTED")):
                        result = "PASSED: " + parsed["spin"] if parsed["spin"] == "DONE" else parsed["spin"]
                elif isinstance(parsed, MotorStatus):
                    if code < 6 and (parsed.duty1 or parsed.duty2 or (sent and int(time.monotonic() * 10) % 5 == 0)):
                        say(f"M online {int(parsed.online)} settings {parsed.settings_ok} duty {parsed.duty1}/{parsed.duty2} "
                            f"battery {parsed.batt_v} V currents {parsed.m1_a}/{parsed.m2_a} A")
                    if not sent and boot and parsed.boot == boot and parsed.online and parsed.settings_ok:
                        say(f"RoboClaw online, settings checked (battery {parsed.batt_v} V); sending E4")
                        b1.write(framed(f"W,{boot},1,{code}").encode("ascii"))
                        sent = True
                elif isinstance(parsed, Answer):
                    say(f"B1 answered: {parsed.result} {parsed.message}")
                    if parsed.result != "OK":
                        result = f"NOT RUN: {parsed.message}"
    if result is None:
        say("no result within 30 s" + ("" if sent else " (B1 never reported the RoboClaw ready)"))
        return 1
    say(f"E4 result: {result}")
    say("restart the bench service: bash tools/bench/bench.sh start")
    return 0 if result.startswith("PASSED") else 1


if __name__ == "__main__":
    sys.exit(main(sys.argv))
