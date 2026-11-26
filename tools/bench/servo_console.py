#!/usr/bin/env python3
"""Hold B1's serial port for the servo center test and log everything it prints.

Opening B1's CH340 port restarts B1 (RK19), so one process holds the port for the whole session. Commands reach it
through a small file: write one allowed command into the command file and the console sends it, logs it, and empties
the file. Only the commands the servo-center firmware understands are ever sent.

    python3 tools/bench/servo_console.py --port /dev/serial/by-path/... --log ~/bench-logs/<day>/servo-center.log \
        --commands ~/bench-logs/<day>/servo-center.cmd
    echo "ENABLE CENTER" > ~/bench-logs/<day>/servo-center.cmd
"""

from __future__ import annotations

import argparse
import time
from pathlib import Path

# MOVE: any multiple of 10 us within B1's window, 500..2500 us. B1 itself refuses a step of more than 50 us from its
# last pulse and any MOVE while its pulses are OFF. The CrowPanel's manual moves (50 us, 1400..1600 us) and the sweeps'
# steps (R4.13: 50 us; R5: 10 us) are chosen in servotest.
MOVES = tuple(f"MOVE {us}" for us in range(500, 2501, 10))
ALLOWED = ("ENABLE CENTER", "OFF", "STATUS") + MOVES


def allowed_command(text: str) -> str | None:
    """The command to send for this file content, or None. Exact match after trimming; nothing else gets through."""
    line = text.strip()
    return line if line in ALLOWED else None


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--port", required=True)
    ap.add_argument("--log", required=True)
    ap.add_argument("--commands", required=True)
    args = ap.parse_args()

    import serial  # pyserial, from the project venv

    log_path, cmd_path = Path(args.log).expanduser(), Path(args.commands).expanduser()
    cmd_path.write_text("")
    def open_port():
        """Wait for the port to exist, then open it. Opening restarts the board; its pulses are OFF at boot."""
        while True:
            try:
                p = serial.Serial(args.port, 115200, timeout=0.05)
                p.dtr = False
                p.rts = False
                return p
            except (serial.SerialException, OSError):
                time.sleep(0.5)

    with log_path.open("a", buffering=1) as log:
        def note(kind: str, text: str) -> None:
            log.write(f"{time.time():.3f} {kind} {text}\n")

        note("#", f"console started on {args.port}")
        port = open_port()
        note("#", "port open")
        buf = b""
        try:
            while True:
                try:
                    buf += port.read(4096)
                    *lines, buf = buf.split(b"\n")
                    for raw in lines:
                        note("<", raw.decode(errors="replace").rstrip("\r"))
                    try:
                        pending = cmd_path.read_text()
                    except OSError:
                        pending = ""
                    if pending:
                        cmd_path.write_text("")
                        cmd = allowed_command(pending)
                        if cmd is None:
                            note("#", f"refused command file content {pending.strip()!r}")
                        else:
                            port.write((cmd + "\n").encode())
                            note(">", cmd)
                except (serial.SerialException, OSError) as exc:
                    note("#", f"port lost ({exc}); waiting for it to come back")
                    try:
                        port.close()
                    except Exception:
                        pass
                    buf = b""
                    port = open_port()
                    note("#", "port open again (the board restarted; pulses OFF at boot)")
        except KeyboardInterrupt:
            pass
        finally:
            try:
                port.write(b"OFF\n")  # leaving the session never leaves pulses on
                note(">", "OFF (console stopping)")
                port.close()
            except Exception:
                note("#", "console stopping; port already gone")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
