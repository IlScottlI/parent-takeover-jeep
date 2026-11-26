"""Finding the steering's ends from the CrowPanel (Feature 007 D34). Pure logic, tested by the gate.

A controlled sweep: the bench service jogs B1 10 us at a time toward one side, about every 0.7 s, so B1's own jog stop
check (the wheels stop following: B1 eases off and stops that way) runs between steps. The sweep ends at that stop, at
B1's calibrated-lock refusal or at the jog range limit; the servo then holds where it is. SET END HERE turns the held
pulse into that side's window end (reach_for). Any other loop command, SERVO OFF, a B1 restart or a silent B1 stops it.
"""

from __future__ import annotations

import math

STEP_US = 10  # each jog, us of pulse toward the side
RETURN_STEP_US = 25  # D36: while the wheels are still on the other side of center, coming back: no stop is expected there
RETURN_PCT = 10.0  # "the other side": more than this % of the calibrated range past center the other way
STEP_GAP_S = 0.7  # between an answer and the next jog: B1's stop check settles 0.6 s after the last jog
MAX_S = 90.0  # a sweep never runs longer (500 us at 10 us per 0.7 s is about 35 s)
MAX_WAITS = 6  # "not followed yet" refusals in a row without a stop: give up (B1 should have found a stop)
END_MIN_US, END_MAX_US = 100, 500  # the window end settings' range (b1link.SETTINGS)


def reach_for(side: int, pulse: int, center: int, direction: int) -> int:
    """The end setting (us from center toward ``side``: +1 right, -1 left) that puts the window end at ``pulse``,
    rounded outward to the setting's 10 us step so the servo, held at ``pulse``, is inside the new end."""
    return int(math.ceil(side * (pulse - center) * direction / 10.0) * 10)


class EndSweep:
    def __init__(self) -> None:
        self.side = 0  # +1 right, -1 left, 0 none
        self.active = False
        self.state = "IDLE"  # IDLE, RIGHT, LEFT (sweeping), FOUND, STOPPED
        self.text = "No sweep yet."
        self.found_pulse: int | None = None
        self.found_side = 0
        self.started_at = 0.0
        self.next_at = 0.0
        self.awaiting: int | None = None  # the request id of the jog in flight
        self.jogged = False
        self.last_jog_id = 0  # B1's L lines judge the sweep only once they show this jog handled (last_id)
        self.waits = 0
        self.boot: str | None = None

    @staticmethod
    def name(side: int) -> str:
        return "right" if side > 0 else "left"

    def start(self, side: int, now: float, st) -> str | None:
        """Begin a sweep toward ``side``. Returns why it cannot start, or None."""
        if self.active:
            return "a sweep is already running; STOP SWEEP first"
        if st is None:
            return "no report from B1's steering loop firmware"
        if st.state not in ("OFF", "MANUAL", "HOLD"):
            return "the steering loop is running; HOLD or SERVO OFF first"
        if not st.gen:
            return "B1 holds no calibration: the sweep stops at the calibrated locks, so calibrate first"
        self.side, self.active, self.state = side, True, "RIGHT" if side > 0 else "LEFT"
        self.found_pulse, self.found_side = None, 0
        self.started_at, self.next_at, self.awaiting, self.jogged, self.waits = now, now, None, False, 0
        self.boot = st.boot
        self.text = (f"Sweeping {self.name(side)}: 25 us steps back to center, then 10 us until the wheels stop "
                     "following.")
        return None

    def stop(self, why: str) -> None:
        if self.active:
            self.active, self.state, self.awaiting = False, "STOPPED", None
            self.text = f"Sweep {self.name(self.side)} stopped: {why}"

    def _found(self, pulse: int | None, why: str) -> None:
        self.active, self.awaiting = False, None
        if pulse is None:
            self.state, self.text = "STOPPED", f"Sweep {self.name(self.side)} ended ({why}) with no pulse reported."
            return
        self.state, self.found_pulse, self.found_side = "FOUND", pulse, self.side
        self.text = f"{self.name(self.side).upper()} end found: {why}; servo holding at {pulse} us. SET END HERE to use it."

    def step(self, now: float, st) -> int | None:
        """The jog to send now (us toward the right), or None. Call every pass of the service loop."""
        if not self.active:
            return None
        if st is None:
            self.stop("B1 stopped reporting")
            return None
        if st.boot != self.boot:
            self.stop("B1 restarted")
            return None
        if now - self.started_at > MAX_S:
            self.stop(f"no stop found within {MAX_S:.0f} s")
            return None
        current = st.last_id >= self.last_jog_id  # this L line already reflects the last jog
        if self.jogged and current and st.state == "OFF":
            self.stop("the servo pulses are OFF")
            return None
        if st.state in ("TRACKING", "ON_TARGET"):
            self.stop("the steering loop was started")
            return None
        if self.jogged and current and st.state == "MANUAL" and st.reason == "STALL":
            self._found(st.pulse_us, "the wheels stopped following and B1 eased off")
            return None
        if self.awaiting is not None or now < self.next_at:
            return None
        actual = getattr(st, "actual", None)
        if actual is not None and self.side * actual < -RETURN_PCT:
            return self.side * RETURN_STEP_US  # back toward center first, faster (B1's stop check still applies)
        return self.side * STEP_US

    def sent(self, request_id: int) -> None:
        self.awaiting = request_id

    def answered(self, request_id: int, result: str, message: str, now: float, st) -> None:
        """B1's answer to a sweep jog."""
        if request_id != self.awaiting:
            return
        self.awaiting = None
        self.next_at = now + STEP_GAP_S
        self.last_jog_id = request_id
        if result == "OK":
            self.jogged, self.waits = True, 0
            return
        pulse = st.pulse_us if st is not None else None
        if "not followed" in message:
            self.waits += 1  # B1's stop check fires 0.6 s after the last jog; wait for it
            if self.waits > MAX_WAITS:
                self._found(pulse, "the wheels stopped following")
            return
        if "calibrated lock" in message:
            self._found(pulse, "reached the calibrated lock (25 counts inside it)")
        elif "jog range" in message:
            self._found(pulse, "reached the jog range limit (100 us past the current end): set it, then sweep again")
        elif "at a stop" in message or "nudged as far" in message:
            self._found(pulse, "already at a stop")
        else:
            self.stop(f"B1 refused the jog: {message}")

    def no_answer(self, request_id: int) -> None:
        if request_id == self.awaiting:
            self.stop("B1 did not answer a jog")
