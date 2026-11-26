"""Pure calculations for the steering bench monitor (Feature 003, Step 0).

Nothing here touches a serial port or a terminal, so the gate can test it.
The thresholds are *proposed* bench values (stability: 0.5 % of full scale on the 50 ms averages, owner's
decision 2026-11-17); the bench
monitor takes them as options so a test procedure can record what it used.
"""

from __future__ import annotations

from dataclasses import dataclass, field
from statistics import pstdev

FULL_SCALE = 4095
SATURATION_MARGIN = 8  # counts from either end that read as saturated

POINTS = ("left", "center", "right")


@dataclass(frozen=True)
class Sample:
    """One D line from the bench firmware: statistics of a 50 ms window."""

    t_ms: int
    n: int
    raw_mean: int
    raw_min: int
    raw_max: int
    mv_mean: int
    rail_mv: int


def parse_line(line: str) -> Sample | dict | None:
    """A D line becomes a Sample, an I line a {key: value}, anything else None."""
    parts = line.strip().split(",")
    if parts[0] == "D" and len(parts) == 8:
        try:
            values = [int(p) for p in parts[1:]]
        except ValueError:
            return None
        return Sample(*values)
    if parts[0] == "I" and len(parts) >= 3:
        return {parts[1]: ",".join(parts[2:])}
    return None


@dataclass(frozen=True)
class Stability:
    """Stability of the recent readings.

    ``stable`` is judged on the 50 ms averages (the filtered signal): their peak to peak
    over the last ``min_windows`` windows must be within ``stable_pct`` of full scale.
    The spread of the individual raw samples is reported alongside, for noise
    diagnostics only; it does not decide stability. (TP-002 run 1a showed single
    samples spiking to 3 % of full scale while the averages moved by under 0.15 %.)
    """

    peak_to_peak: int  # individual raw samples, all windows (diagnostic)
    peak_to_peak_pct: float
    stdev_counts: float  # of the window averages
    stable: bool
    windows: int
    means_peak_to_peak: int = 0  # of the window averages (decides stability)
    means_peak_to_peak_pct: float = 0.0


def stability(samples: list[Sample], stable_pct: float = 0.5, min_windows: int = 10) -> Stability:
    """Stable when at least ``min_windows`` windows (0.5 s at 50 ms) exist and the
    peak to peak of their averages is within ``stable_pct`` of full scale.
    """
    if not samples:
        return Stability(0, 0.0, 0.0, False, 0)
    recent = samples[-min_windows:]
    pp = max(s.raw_max for s in recent) - min(s.raw_min for s in recent)
    means = [s.raw_mean for s in recent]
    mpp = max(means) - min(means)
    mpct = 100.0 * mpp / FULL_SCALE
    sd = pstdev(means) if len(recent) > 1 else 0.0
    return Stability(pp, 100.0 * pp / FULL_SCALE, sd, len(recent) >= min_windows and mpct <= stable_pct, len(recent), mpp, mpct)


def band_state(raw: int, band: tuple[int, int] | None = None) -> str:
    """OK, SATURATED LOW/HIGH (at the ADC's ends), or OUT OF BAND LOW/HIGH."""
    if raw <= SATURATION_MARGIN:
        return "SATURATED LOW"
    if raw >= FULL_SCALE - SATURATION_MARGIN:
        return "SATURATED HIGH"
    if band is not None:
        low, high = band
        if raw < low:
            return "OUT OF BAND LOW"
        if raw > high:
            return "OUT OF BAND HIGH"
    return "OK"


@dataclass(frozen=True)
class Rule:
    name: str
    passed: bool
    detail: str


@dataclass
class Calibration:
    """Left, center and right captures of one potentiometer, held in memory only."""

    min_span_pct: float = 5.0
    center_margin_pct: float = 25.0
    points: dict[str, int] = field(default_factory=dict)

    def capture(self, point: str, value: int, stab: Stability, band: str) -> tuple[bool, str]:
        if point not in POINTS:
            return False, f"unknown point {point}"
        if not stab.stable:
            return False, f"refused: not stable (p-p {stab.peak_to_peak_pct:.2f} % over {stab.windows} windows)"
        if band != "OK":
            return False, f"refused: reading is {band}"
        self.points[point] = value
        return True, f"captured {point.upper()} at {value}"

    def clear(self) -> None:
        self.points.clear()

    def complete(self) -> bool:
        return all(p in self.points for p in POINTS)

    def validate(self) -> list[Rule]:
        rules: list[Rule] = []
        missing = [p for p in POINTS if p not in self.points]
        rules.append(Rule("all points", not missing, "missing " + ", ".join(missing) if missing else "left, center, right"))
        if missing:
            return rules
        left, center, right = (self.points[p] for p in POINTS)
        increasing = left < center < right
        decreasing = left > center > right
        rules.append(Rule("order", increasing or decreasing, f"{left}, {center}, {right}"))
        span = abs(right - left)
        span_pct = 100.0 * span / FULL_SCALE
        rules.append(Rule("span", span_pct >= self.min_span_pct, f"{span_pct:.1f} % of full scale, minimum {self.min_span_pct:.0f} %"))
        if span:
            from_left = 100.0 * abs(center - left) / span
            from_right = 100.0 * abs(right - center) / span
            ok = min(from_left, from_right) >= self.center_margin_pct
            rules.append(Rule("center margin", ok, f"{from_left:.0f} % from left, {from_right:.0f} % from right, minimum {self.center_margin_pct:.0f} %"))
        return rules

    def valid(self) -> bool:
        return all(rule.passed for rule in self.validate())

    def position(self, raw: float) -> float | None:
        """Position in percent: -100 at left, 0 at center, +100 at right; None if not valid.

        Piecewise linear through the three points. Values beyond the calibrated
        ends are returned unclamped so the monitor can show them as beyond the limit.
        """
        if not self.valid():
            return None
        left, center, right = (self.points[p] for p in POINTS)
        if (raw - center) * (left - center) > 0:  # on the left side of center
            return -100.0 * (raw - center) / (left - center)
        return 100.0 * (raw - center) / (right - center)


def rail_ratio(mv: int, rail_mv: int, divider: float | None) -> float | None:
    """Wiper voltage as a fraction of the measured sensor rail, if the rail is wired."""
    if not divider or rail_mv <= 0:
        return None
    return mv / (rail_mv * divider)
