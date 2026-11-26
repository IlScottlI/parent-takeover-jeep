#!/usr/bin/env python3
"""Steering bench monitor for Feature 003, Step 0 (TP-001, TP-002).

Reads the bench firmware's lines from a serial port (or simulates them) and
shows a live terminal view: raw ADC, millivolts, calibrated position, signal
stability and band state. It only reads; the one thing it sends to the board
is the character 'i' (print identity again), or 'r' (restart) when asked.

Usage:
  pot_monitor.py --port /dev/ttyUSB1 [--log run.csv] [--rail-divider 2.0] [--band LOW HIGH]
  pot_monitor.py --simulate
  pot_monitor.py --port /dev/ttyUSB1 --raw       # print lines as received

Keys: l c r capture left, center, right · x clear calibration · i identity ·
      R restart the board · f toggle a simulated wiper fault (--simulate) · q quit
"""

from __future__ import annotations

import argparse
import math
import os
import random
import select
import sys
import termios
import time
import tty
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from benchmath import (  # noqa: E402
    Calibration,
    Sample,
    band_state,
    parse_line,
    rail_ratio,
    stability,
)

STALE_S = 0.5


class SerialSource:
    def __init__(self, port: str, baud: int):
        import serial  # pyserial, from the project's virtualenv

        # Opening some USB serial bridges pulses the reset lines; keep them released.
        self.ser = serial.Serial()
        self.ser.port = port
        self.ser.baudrate = baud
        self.ser.timeout = 0
        self.ser.dtr = False
        self.ser.rts = False
        self.ser.open()
        self.buffer = b""

    def lines(self) -> list[str]:
        self.buffer += self.ser.read(4096)
        *complete, self.buffer = self.buffer.split(b"\n")
        return [c.decode("ascii", "replace") for c in complete]

    def send(self, text: str) -> None:
        self.ser.write(text.encode("ascii"))


class SimulatedSource:
    """A potentiometer turned slowly back and forth, with noise; 'f' opens the wiper."""

    def __init__(self) -> None:
        self.start = time.monotonic()
        self.last = 0.0
        self.fault = False
        self.sent_identity = False

    def lines(self) -> list[str]:
        out = []
        if not self.sent_identity:
            out += ["I,fw_rev,simulated", "I,chip,simulated ESP32-S3", "I,reset_reason,POWERON"]
            self.sent_identity = True
        now = time.monotonic() - self.start
        while self.last + 0.05 <= now:
            self.last += 0.05
            phase = math.sin(self.last / 4.0)
            # dwell at the ends and the middle so captures can be practised
            level = 2048 + 1500 * max(-1.0, min(1.0, 1.6 * phase))
            raw = 3 if self.fault else int(level)
            noise = [raw + random.randint(-6, 6) for _ in range(50)]
            noise = [max(0, min(4095, v)) for v in noise]
            mean = sum(noise) // 50
            out.append(f"D,{int(self.last * 1000)},50,{mean},{min(noise)},{max(noise)},{mean * 3100 // 4095},1650")
        return out

    def send(self, text: str) -> None:
        if text == "f":
            self.fault = not self.fault


def bar(position: float | None, width: int = 41) -> str:
    if position is None:
        return "[" + " " * width + "]"
    cells = [" "] * width
    cells[width // 2] = "|"
    index = round((max(-110.0, min(110.0, position)) + 100.0) / 200.0 * (width - 1))
    cells[max(0, min(width - 1, index))] = "#"
    return "[" + "".join(cells) + "]"


def render(state: dict) -> str:
    sample: Sample | None = state["samples"][-1] if state["samples"] else None
    ident = state["identity"]
    age = time.monotonic() - state["last_rx"] if state["last_rx"] else None
    stale = age is None or age > STALE_S
    out = []
    mode = "SIMULATED" if state["simulated"] else "LIVE"
    out.append(f"Steering bench monitor  [{mode}]  source {state['source_name']}  fw {ident.get('fw_rev', '?')}")
    out.append(f"Board  {ident.get('chip', '?')} · flash {ident.get('flash_bytes', '?')} B · PSRAM {ident.get('psram_bytes', '?')} B · reset {ident.get('reset_reason', '?')}")
    out.append("-" * 78)
    if stale or sample is None:
        out.append("NO DATA" + (f"  (last line {age:.1f} s ago)" if age is not None else "  (nothing received yet)"))
    else:
        stab = stability(state["samples"], state["stable_pct"])
        band = band_state(sample.raw_mean, state["band"])
        ratio = rail_ratio(sample.mv_mean, sample.rail_mv, state["rail_divider"])
        position = state["cal"].position(sample.raw_mean)
        out.append(f"Raw ADC     {sample.raw_mean:5d}   (min {sample.raw_min}, max {sample.raw_max} in the last 50 ms)")
        rail = f"rail {sample.rail_mv * state['rail_divider']:.0f} mV, ratio {ratio:.4f}" if ratio is not None else "rail not wired"
        out.append(f"Voltage     {sample.mv_mean:5d} mV   ({rail})")
        if position is None:
            out.append("Position    not calibrated: hold still and press l, c, r")
        else:
            beyond = "  BEYOND LIMIT" if abs(position) > 100.0 else ""
            out.append(f"Position    {position:+7.1f} %  {bar(position)}{beyond}")
        out.append(f"Stability   {'STABLE  ' if stab.stable else 'UNSTABLE'}  averages p-p {stab.means_peak_to_peak} counts = {stab.means_peak_to_peak_pct:.2f} % FS over {stab.windows * 50} ms (limit {state['stable_pct']:.2f} %)")
        out.append(f"Noise       raw samples p-p {stab.peak_to_peak} counts = {stab.peak_to_peak_pct:.2f} % FS, sd of averages {stab.stdev_counts:.1f}")
        out.append(f"Band        {band}")
    cal = state["cal"]
    pts = "  ".join(f"{p[0].upper()} {cal.points.get(p, '-')}" for p in ("left", "center", "right"))
    out.append(f"Calibration {pts}")
    if cal.points:
        out.append("            " + "  ".join(f"{r.name}: {'pass' if r.passed else 'FAIL'}" for r in cal.validate()))
    out.append("-" * 78)
    out.append("Keys: l c r capture · x clear · i identity · R restart board · q quit" + (" · f wiper fault" if state["simulated"] else ""))
    out.append(f"Message: {state['message']}")
    return "\x1b[H\x1b[J" + "\r\n".join(out)


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--port")
    ap.add_argument("--baud", type=int, default=115200)
    ap.add_argument("--simulate", action="store_true")
    ap.add_argument("--raw", action="store_true", help="print received lines only")
    ap.add_argument("--log", help="write every D line to this CSV file")
    ap.add_argument("--rail-divider", type=float, default=None, help="rail divider ratio, e.g. 2.0 for 10k/10k on GPIO7")
    ap.add_argument("--band", type=int, nargs=2, metavar=("LOW", "HIGH"), help="valid band in raw counts")
    ap.add_argument("--stable-pct", type=float, default=0.5, help="stability threshold: peak to peak of the 50 ms averages over 0.5 s, %% of full scale")
    ap.add_argument("--min-span-pct", type=float, default=5.0)
    args = ap.parse_args()
    if not args.simulate and not args.port:
        ap.error("give --port or --simulate")

    source = SimulatedSource() if args.simulate else SerialSource(args.port, args.baud)
    log = open(args.log, "a", encoding="ascii") if args.log else None
    if log and log.tell() == 0:
        log.write("host_time,t_ms,n,raw_mean,raw_min,raw_max,mv_mean,rail_mv\n")

    if args.raw:
        try:
            while True:
                for line in source.lines():
                    print(line)
                time.sleep(0.02)
        except KeyboardInterrupt:
            return 0

    state = {
        "samples": [],
        "identity": {},
        "last_rx": None,
        "simulated": args.simulate,
        "source_name": "simulator" if args.simulate else args.port,
        "stable_pct": args.stable_pct,
        "band": tuple(args.band) if args.band else None,
        "rail_divider": args.rail_divider,
        "cal": Calibration(min_span_pct=args.min_span_pct),
        "message": "ready",
    }
    fd = sys.stdin.fileno()
    saved = termios.tcgetattr(fd)
    tty.setcbreak(fd)
    keys = {"l": "left", "c": "center", "r": "right"}
    try:
        next_draw = 0.0
        while True:
            for line in source.lines():
                parsed = parse_line(line)
                if isinstance(parsed, Sample):
                    state["samples"] = (state["samples"] + [parsed])[-200:]
                    state["last_rx"] = time.monotonic()
                    if log:
                        log.write(f"{time.time():.3f},{parsed.t_ms},{parsed.n},{parsed.raw_mean},{parsed.raw_min},{parsed.raw_max},{parsed.mv_mean},{parsed.rail_mv}\n")
                elif isinstance(parsed, dict):
                    state["identity"].update(parsed)
                    if "event" in parsed:
                        state["message"] = parsed["event"]
            if select.select([sys.stdin], [], [], 0)[0]:
                key = os.read(fd, 1).decode("ascii", "ignore")
                if key == "q":
                    break
                if key in keys:
                    samples = state["samples"]
                    fresh = state["last_rx"] and time.monotonic() - state["last_rx"] <= STALE_S
                    if not samples or not fresh:
                        state["message"] = "refused: no data"
                    else:
                        stab = stability(samples, state["stable_pct"])
                        ok, msg = state["cal"].capture(keys[key], samples[-1].raw_mean, stab, band_state(samples[-1].raw_mean, state["band"]))
                        state["message"] = msg
                elif key == "x":
                    state["cal"].clear()
                    state["message"] = "calibration cleared"
                elif key == "i":
                    source.send("i")
                elif key == "R":
                    source.send("r")
                    state["message"] = "restart requested"
                elif key == "f" and args.simulate:
                    source.send("f")
                    state["message"] = "simulated wiper fault toggled"
            now = time.monotonic()
            if now >= next_draw:
                sys.stdout.write(render(state))
                sys.stdout.flush()
                next_draw = now + 0.1
            time.sleep(0.01)
    finally:
        termios.tcsetattr(fd, termios.TCSADRAIN, saved)
        if log:
            log.close()
        print()
    return 0


if __name__ == "__main__":
    sys.exit(main())
