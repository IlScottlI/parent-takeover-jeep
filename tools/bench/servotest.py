"""Servo shaft test on the bench (TP-010 R4): what a longer pulse does to the bare output spline.

Pure logic, tested by the gate. B1 runs experiments/servo-center, which reports both steering potentiometers and the
bench shaft potentiometer (a spare pot coupled to the servo's output spline) every 200 ms:

    S,<t_ms>,<ON|OFF>,<pulse_us|->,<off_in_ms|->,<upper_raw>,<lower_raw>[,<shaft_raw>[,<last_us|->]]

Older builds send fewer fields; a missing shaft field means the shaft reading is unavailable, never zero.

The test: center the servo with the shaft pot detached, couple the pot, center again and record the starting reading
(no movement), then make test moves one 50 us step at a time. The starting reading belongs to one unbroken run of
pulses: OFF (sent, or seen in B1's report, including its own 20 s limit), a new center, a B1 restart, a gap in B1's
reports and a CrowPanel restart or silence all clear it, and a new one needs a fresh second of shaft readings taken
after the clear and a new tap. For each move this records the previous and new pulse, the shaft
reading before and after, the signed change in counts, and the rotation the owner saw from the spline end. Only the
lines servo_console.ALLOWED permits are ever built for B1.
"""

from __future__ import annotations

from dataclasses import dataclass, field

CENTER_US = 1500
MIN_US, MAX_US, STEP_US = 1400, 1600, 50
STEADY_WINDOW_S = 1.0  # a reading is steady when every report over this window ...
STEADY_COUNTS = 8  # ... lies within this many counts of the others
MIN_STEADY_REPORTS = 5  # B1 reports every 200 ms: at least five reports in the window
# ... and the window must lie wholly after the last clear (or the move's confirmation): a full fresh second.
CONFIRM_TIMEOUT_S = 1.0  # B1 must report the new pulse this soon after the command
SETTLE_TIMEOUT_S = 4.0  # after which the after-reading is taken anyway and marked not settled
STALE_S = 0.6
ROTATIONS = {"CW": "clockwise", "CCW": "counterclockwise", "NONE": "no rotation seen"}


@dataclass(frozen=True)
class ServoStatus:
    t_ms: int
    on: bool
    pulse_us: int | None
    off_in_ms: int | None
    upper: int
    lower: int
    shaft: int | None  # None: the firmware does not send the shaft field
    last_us: int | None  # None: no pulse commanded since B1's boot, or the firmware does not send it
    has_last: bool  # the firmware sends last_us (MOVE is possible only then)


def _opt(s: str) -> int | None:
    return None if s == "-" else int(s)


def parse_servo_line(line: str):
    """S -> ServoStatus; I -> {key: value}; anything else -> None."""
    f = line.strip().split(",")
    if f[0] == "I" and len(f) >= 3:
        return {f[1]: ",".join(f[2:])}
    if f[0] != "S" or len(f) not in (7, 8, 9) or f[2] not in ("ON", "OFF"):
        return None
    try:
        return ServoStatus(int(f[1]), f[2] == "ON", _opt(f[3]), _opt(f[4]), int(f[5]), int(f[6]),
                           int(f[7]) if len(f) >= 8 else None, _opt(f[8]) if len(f) == 9 else None, len(f) == 9)
    except ValueError:
        return None


@dataclass
class Move:
    index: int
    prev_us: int
    new_us: int
    before: int
    started_at: float
    confirmed_at: float | None = None
    after: int | None = None
    settled: bool | None = None
    note: str = ""
    rotation: str | None = None  # CW, CCW or NONE, as the owner saw it from the spline end

    @property
    def delta(self) -> int | None:
        return None if self.after is None else self.after - self.before

    @property
    def done(self) -> bool:
        return self.after is not None

    def record(self) -> dict:
        return {"index": self.index, "prev_us": self.prev_us, "new_us": self.new_us, "before": self.before,
                "after": self.after, "delta": self.delta, "settled": self.settled, "note": self.note,
                "rotation": self.rotation}


@dataclass
class ServoTest:
    status: ServoStatus | None = None
    status_at: float | None = None
    history: list = field(default_factory=list)  # (now, shaft) of recent reports
    baseline: int | None = None
    baseline_us: int | None = None
    moves: list = field(default_factory=list)
    active: Move | None = None
    restarts: int = 0
    fresh_since: float | None = None  # readings before this time never count towards steadiness
    sensor: str = "shaft"  # the reading steadiness follows: "shaft", or "lower" while the linkage sweep runs (R5)

    def use_sensor(self, name: str, now: float) -> list[str]:
        """Follow another reading for steadiness; clears the starting reading and every reading so far."""
        self.sensor = name
        return self.clear_baseline(now, f"steadiness now follows the {name} reading")

    def clear_baseline(self, now: float, why: str) -> list[str]:
        """Forget the starting reading and every reading so far. Returns event texts."""
        events = [f"starting reading {self.baseline} cleared ({why}); a new one needs a fresh second of readings and a new tap"] \
            if self.baseline is not None else []
        self.baseline = self.baseline_us = None
        self.history.clear()
        self.fresh_since = now
        return events

    # ---------------------------------------------------------------- readings
    def feed(self, st: ServoStatus, now: float) -> list[str]:
        """Record one S line. Returns event texts."""
        events = []
        prev, prev_at = self.status, self.status_at
        if prev is not None and st.t_ms < prev.t_ms:
            self.restarts += 1
            events.append("B1 restarted (its clock went back): pulses OFF, a center is needed before the next move")
            if self.active is not None and not self.active.done:
                events += self._finish(self.active, now, settled=False, note="B1 restarted during the move")
            events += self.clear_baseline(now, "B1 restarted")
        elif prev_at is not None and now - prev_at > STALE_S:
            events += self.clear_baseline(now, f"B1's reports stopped for {now - prev_at:.1f} s")
        elif prev is not None and prev.on and not st.on:
            events += self.clear_baseline(now, "pulses OFF")
        self.status, self.status_at = st, now
        value = st.shaft if self.sensor == "shaft" else getattr(st, self.sensor)
        if value is not None:
            self.history.append((now, value))
        self.history = [(t, v) for t, v in self.history if now - t <= STEADY_WINDOW_S + 0.3]
        return events

    def live(self, now: float) -> ServoStatus | None:
        if self.status is None or self.status_at is None or now - self.status_at > STALE_S:
            return None
        return self.status

    def shaft_state(self, now: float) -> str:
        """OK, NO_FIELD (the firmware sends no shaft reading) or NO_DATA."""
        st = self.live(now)
        if st is None:
            return "NO_DATA"
        return "NO_FIELD" if st.shaft is None else "OK"

    def window_mean(self, now: float) -> int | None:
        """The mean of the readings in the last window (the steadiness window), or None."""
        window = [v for t, v in self.history if now - t <= STEADY_WINDOW_S]
        return round(sum(window) / len(window)) if window else None

    def steadiness(self, now: float, since: float | None = None, limit: int = STEADY_COUNTS) -> tuple[bool, int | None]:
        """(steady, spread in counts) over the last window, counting only reports after ``since`` and the last clear.

        Steady needs the whole window to lie after both: at least STEADY_WINDOW_S since then, MIN_STEADY_REPORTS
        reports in it, and every report within STEADY_COUNTS of the others."""
        starts = [t for t in (since, self.fresh_since) if t is not None]
        start = max(starts) if starts else None
        window = [v for t, v in self.history if now - t <= STEADY_WINDOW_S and (start is None or t > start)]
        spread = max(window) - min(window) if window else None
        if len(window) < MIN_STEADY_REPORTS or (start is not None and now - start < STEADY_WINDOW_S):
            return False, spread
        return spread <= limit, spread

    # ---------------------------------------------------------------- requests
    def record_baseline(self, now: float) -> tuple[str, str]:
        """'Pot connected and held steady': record the starting reading. Never moves anything."""
        state = self.shaft_state(now)
        if state == "NO_DATA":
            return "REFUSED", "no current report from B1"
        if state == "NO_FIELD":
            return "REFUSED", "shaft reading unavailable: B1's firmware does not send it"
        if self.active is not None and not self.active.done:
            return "REFUSED", "a test move is still being measured"
        if not self.status.on:
            return "REFUSED", "pulses are OFF: tap CENTER, wait a second, then tap again"
        steady, spread = self.steadiness(now)
        if not steady:
            return "REFUSED", ("the shaft reading is not steady yet" + (f" (spread {spread} counts)" if spread is not None else "")
                               + "; hold still a moment and tap again")
        self.baseline = self.status.shaft
        self.baseline_us = self.status.last_us
        pulse = f"{self.baseline_us} us" if self.baseline_us else "no pulse commanded yet"
        return "OK", f"starting reading {self.baseline} recorded (last pulse {pulse}); nothing moved"

    def center_line(self, now: float) -> tuple[str, str, str | None]:
        if self.live(now) is None:
            return "REFUSED", "no current report from B1", None
        note = ""
        if self.active is not None and not self.active.done:
            self._finish(self.active, now, settled=False, note="superseded by a center")
            note = "; the move being measured was ended"
        if self.baseline is not None:
            note += "; starting reading cleared"
        self.clear_baseline(now, "center")
        return "OK", "center sent: pulses ON at 1500 us for at most 20 s" + note, "ENABLE CENTER\n"

    def off_line(self, now: float) -> tuple[str, str, str]:
        """OFF is always sent, whatever is known. It ends the starting reading."""
        note = "; starting reading cleared" if self.baseline is not None else ""
        self.clear_baseline(now, "OFF")
        return "OK", "pulses OFF sent" + note, "OFF\n"

    def move_blocker(self, step: int, now: float) -> str | None:
        st = self.live(now)
        if step not in (STEP_US, -STEP_US):
            return f"a test move is {STEP_US} us, one step"
        if st is None:
            return "no current report from B1"
        if not st.has_last:
            return "B1's firmware has no test moves; flash the servo-center build that sends the last pulse"
        if st.shaft is None:
            return "shaft reading unavailable"
        if not st.on:
            return "pulses are OFF; tap CENTER and record a new starting reading"
        if self.baseline is None:
            return "record the starting reading first (Pot connected and held steady)"
        if self.active is not None and not self.active.done:
            return "the previous move is still being measured"
        if st.last_us is None:
            return "no center since B1 started; tap CENTER first"
        target = st.last_us + step
        if not MIN_US <= target <= MAX_US:
            return f"{target} us is outside the test range {MIN_US}..{MAX_US} us"
        steady, spread = self.steadiness(now)
        if not steady:
            return "the shaft reading is not steady" + (f" (spread {spread} counts)" if spread is not None else "")
        return None

    def move_line(self, step: int, now: float) -> tuple[str, str, str | None]:
        """One test move. Returns (result, message, line for B1 or None)."""
        why = self.move_blocker(step, now)
        if why:
            return "REFUSED", why, None
        st = self.status
        target = st.last_us + step
        self.active = Move(len(self.moves) + 1, st.last_us, target, st.shaft, now)
        self.moves.append(self.active)
        return "OK", f"move {self.active.index}: {st.last_us} -> {target} us sent; measuring", f"MOVE {target}\n"

    def record_rotation(self, arg: str) -> tuple[str, str]:
        """The rotation the owner saw for the latest finished move, viewed from the spline end."""
        if arg not in ROTATIONS:
            return "REFUSED", f"unknown rotation {arg}"
        done = [m for m in self.moves if m.done]
        if not done:
            return "REFUSED", "no finished test move to record it for"
        m = done[-1]
        m.rotation = arg
        return "OK", f"move {m.index} ({m.prev_us} -> {m.new_us} us): {ROTATIONS[arg]}"

    # ---------------------------------------------------------------- measuring
    def update(self, now: float) -> list[str]:
        """Advance the move being measured. Returns event texts."""
        m = self.active
        if m is None or m.done:
            return []
        st = self.live(now)
        if m.confirmed_at is None:
            if st is not None and st.on and st.pulse_us == m.new_us and self.status_at > m.started_at:
                m.confirmed_at = now
                return [f"move {m.index}: B1 reports {m.new_us} us"]
            if now - m.started_at > CONFIRM_TIMEOUT_S:
                self.moves.remove(m)
                self.active = None
                return [f"move to {m.new_us} us not applied: B1 did not report it within {CONFIRM_TIMEOUT_S:.0f} s; not recorded"]
            return []
        if st is None:
            return self._finish(m, now, settled=False, note="B1 reports stopped")
        if not st.on:
            return self._finish(m, now, settled=False, note="pulses stopped before the shaft settled")
        steady, _ = self.steadiness(now, since=m.confirmed_at)
        if steady:
            return self._finish(m, now, settled=True)
        if now - m.confirmed_at > SETTLE_TIMEOUT_S:
            return self._finish(m, now, settled=False, note=f"not steady after {SETTLE_TIMEOUT_S:.0f} s")
        return []

    def _finish(self, m: Move, now: float, settled: bool, note: str = "") -> list[str]:
        m.after = self.status.shaft if self.status is not None and self.status.shaft is not None else m.before
        m.settled, m.note = settled, note
        if self.active is m:
            self.active = None
        return [f"move {m.index}: {m.prev_us} -> {m.new_us} us, shaft {m.before} -> {m.after} ({m.delta:+d} counts)"
                + ("" if settled else f", NOT SETTLED: {note}")]

    def summary(self) -> str:
        """What a longer pulse did, from the settled moves so far."""
        longer = [m for m in self.moves if m.done and m.settled and m.new_us > m.prev_us]
        if not longer:
            return "No settled longer-pulse move yet."
        signs = {("UP" if m.delta > STEADY_COUNTS else "DOWN" if m.delta < -STEADY_COUNTS else "NO CHANGE") for m in longer}
        counts = "counts " + (signs.pop() if len(signs) == 1 else "MIXED")
        seen = [m.rotation for m in longer if m.rotation]
        if not seen:
            rot = "rotation not recorded"
        elif len(set(seen)) == 1:
            rot = f"seen {ROTATIONS[seen[0]]} {len(seen)} of {len(longer)}"
        else:
            rot = "rotation MIXED: " + ", ".join(f"{ROTATIONS[r]} {seen.count(r)}" for r in ROTATIONS if r in seen)
        avg = round(sum(m.delta for m in longer) / len(longer))
        return f"Longer pulse (+{STEP_US} us, {len(longer)} moves): {counts}, average {avg:+d}; {rot}."


# ------------------------------------------------------------------------------------------------ range sweep
# TP-010 R4.13: find the range over which the shaft follows the pulse. From a center, one 50 us step at a time, each
# held until the shaft reading is steady: up until the wiper stops, the pot's end nears or the window ends, back to
# 1500 us, the same downward, back to 1500 us, then OFF. Any doubt ends it at once with OFF.
SWEEP_LO_US, SWEEP_HI_US = 500, 2500  # B1's MOVE window (servo listing: 500..2500 us)
SWEEP_STOPPED_COUNTS = 20  # a step that moves the shaft less than this (about 80 expected): the wiper has stopped
SWEEP_WRONG_COUNTS = 20  # a step this far the wrong way: end the sweep with OFF
SWEEP_EDGE_COUNTS = 100  # a reading within this of 0 or 4095: the pot's own end is near
SWEEP_SIGN = +1  # measured 2026-11-21 (R4.9): a longer pulse raises the shaft reading


@dataclass
class Sweep:
    lo: int = SWEEP_LO_US
    hi: int = SWEEP_HI_US
    sign: int = SWEEP_SIGN
    phase: str = "idle"  # idle, center, up, back_down, down, back_up, done, aborted
    target: int | None = None
    sent_at: float | None = None
    confirmed_at: float | None = None
    prev: int | None = None  # the settled reading one step before, in the current direction
    steps: list = field(default_factory=list)  # one dict per settled step
    ends: dict = field(default_factory=dict)  # "up" / "down" -> where and why that direction ended
    outcome: str = ""
    reported: bool = False  # the bridge has logged this sweep's result

    @property
    def running(self) -> bool:
        return self.phase not in ("idle", "done", "aborted")

    def start(self, test: ServoTest, now: float) -> tuple[str, str, str | None]:
        """Returns (result, message, line for B1 or None)."""
        if self.running:
            return "REFUSED", "a sweep is already running", None
        st = test.live(now)
        if st is None:
            return "REFUSED", "no current report from B1", None
        if st.shaft is None:
            return "REFUSED", "shaft reading unavailable", None
        if not st.has_last:
            return "REFUSED", "B1's firmware has no test moves", None
        if test.active is not None and not test.active.done:
            return "REFUSED", "a test move is still being measured", None
        self.phase, self.prev, self.steps, self.ends, self.outcome, self.reported = "center", None, [], {}, "", False
        test.clear_baseline(now, "range sweep")
        return "OK", "range sweep started: center 1500 us first", self._send(CENTER_US, now, "ENABLE CENTER\n")

    def abort(self, why: str) -> tuple[list[str], str | None]:
        """End the sweep now. Returns (events, 'OFF' line or None when nothing was running)."""
        if not self.running:
            return [], None
        self.phase, self.outcome = "aborted", f"sweep ended early at {self.target} us: {why}; pulses OFF"
        return [self.outcome], "OFF\n"

    def _send(self, us: int, now: float, line: str | None = None) -> str:
        self.target, self.sent_at, self.confirmed_at = us, now, None
        return line or f"MOVE {us}\n"

    def update(self, test: ServoTest, now: float) -> tuple[list[str], str | None]:
        """Advance the sweep. Returns (events, the next line for B1 or None)."""
        if not self.running:
            return [], None
        st = test.live(now)
        if st is None:
            return self.abort("B1's reports stopped")
        if self.confirmed_at is None:
            if st.on and st.pulse_us == self.target and test.status_at > self.sent_at:
                self.confirmed_at = now
            elif now - self.sent_at > CONFIRM_TIMEOUT_S:
                return self.abort(f"B1 did not report {self.target} us within {CONFIRM_TIMEOUT_S:.0f} s")
            return [], None
        if not st.on:
            return self.abort("pulses stopped")
        if st.pulse_us != self.target:
            return self.abort(f"B1 reports {st.pulse_us} us, not {self.target} us")
        if st.shaft is None:
            return self.abort("shaft reading unavailable")
        steady, spread = test.steadiness(now, since=self.confirmed_at)
        if not steady:
            if now - self.confirmed_at > SETTLE_TIMEOUT_S:
                return self.abort(f"shaft not steady after {SETTLE_TIMEOUT_S:.0f} s (spread {spread} counts)")
            return [], None
        return self._settled(st.shaft, now)

    def _record(self, us: int, shaft: int, delta: int | None) -> None:
        self.steps.append({"phase": self.phase, "us": us, "shaft": shaft, "delta": delta})

    def _settled(self, r: int, now: float) -> tuple[list[str], str | None]:
        p, step = self.target, STEP_US
        if self.phase == "center":
            self._record(p, r, None)
            self.phase, self.prev = "up", r
            return [f"sweep: centered at {p} us, shaft {r}; stepping up"], self._send(p + step, now)
        if self.phase in ("up", "down"):
            up = self.phase == "up"
            d = r - self.prev
            self._record(p, r, d)
            along = self.sign * d * (1 if up else -1)  # positive when the shaft moved the expected way
            if along <= -SWEEP_WRONG_COUNTS:
                return self.abort(f"the shaft moved the wrong way ({d:+d} counts for {'+' if up else '-'}{step} us)")
            reason = None
            if along < SWEEP_STOPPED_COUNTS:
                reason = f"wiper stopped ({d:+d} counts for {'+' if up else '-'}{step} us)"
            elif r <= SWEEP_EDGE_COUNTS or r >= 4095 - SWEEP_EDGE_COUNTS:
                reason = f"near the pot's end (shaft {r})"
            elif (up and p >= self.hi) or (not up and p <= self.lo):
                reason = "window end"
            if reason is None:
                self.prev = r
                return [], self._send(p + step if up else p - step, now)
            moving_us = (p - step if up else p + step) if reason.startswith("wiper") else p
            self.ends[self.phase] = {"stopped_us": p, "last_moving_us": moving_us, "shaft": r, "reason": reason}
            self.phase = "back_down" if up else "back_up"
            return ([f"sweep {'up' if up else 'down'} ended at {p} us, shaft {r}: {reason}; stepping back to 1500 us"],
                    self._send(p - step if up else p + step, now))
        # back_down (after the upward end) or back_up (after the downward end): one step at a time towards 1500 us
        self._record(p, r, None)
        if p != CENTER_US:
            return [], self._send(p - step if self.phase == "back_down" else p + step, now)
        if self.phase == "back_down":
            self.phase, self.prev = "down", r
            return [f"sweep: back at 1500 us, shaft {r}; stepping down"], self._send(p - step, now)
        self.phase = "done"
        self.outcome = "sweep done: " + self.summary()
        return [self.outcome + "; pulses OFF"], "OFF\n"

    def summary(self) -> str:
        if self.phase == "idle":
            return ""
        parts = []
        for name in ("up", "down"):
            e = self.ends.get(name)
            if e:
                parts.append(f"{name} to {e['last_moving_us']} us (shaft {e['shaft']}, {e['reason']})")
        if self.phase == "aborted":
            return self.outcome
        text = "; ".join(parts) if parts else "no end found yet"
        return ("SWEEP " + self.phase + f" at {self.target} us: " if self.running else "") + text


# ------------------------------------------------------------------------------------------------ linkage sweep
# TP-010 R5: the servo on the tie rod. From a center with the front wheels straight, 10 us steps, each held until the
# front-wheel (lower) reading is steady: up until a further step could bring the wheels within LINK_MARGIN counts of a
# lock, the wheels stop responding, or the window ends; back to 1500 us; the same downward; back to 1500 us; OFF. The
# lock readings and straight-ahead are measured by hand first (R5.1). A wrong-way step, a reading already inside the
# margin, an unsteady reading and every loss of B1 or the CrowPanel end it at once with OFF, never a move to center.
LINK_STEP_US = 10
LINK_LO_US, LINK_HI_US = 1100, 1900  # the steering loop's bench window
LINK_MARGIN = 80  # counts kept from each lock (about 3 degrees at about 27 counts per degree, R2.8a)
LINK_FIRST_EST = 100  # counts one 10 us step is assumed able to move the wheels; never assumed smaller
LINK_STRAIGHT_TOL = 80  # the sweep starts only with the wheels this close to straight ahead
LINK_NO_RESPONSE_US, LINK_NO_RESPONSE_COUNTS = 50, 10  # 50 us of steps moving the wheels less than 10 counts
LINK_WRONG_COUNTS = 20
LINK_MIN_BAND = 300
LINK_STEADY_COUNTS = 20  # the front-wheel pot wanders about +-10 counts in parts of its travel, even at rest (R5.5, 18:39)


@dataclass
class LinkageSweep:
    left: int = 0  # front-wheel reading at the left lock
    right: int = 0  # ... at the right lock
    straight: int = 0  # ... straight ahead
    step: int = LINK_STEP_US
    lo: int = LINK_LO_US
    hi: int = LINK_HI_US
    sign: int | None = None  # +1: a longer pulse raises the front-wheel reading
    phase: str = "idle"  # idle, center, up, back_down, down, back_up, done, aborted
    target: int | None = None
    sent_at: float | None = None
    confirmed_at: float | None = None
    prev: int | None = None
    dir_start: int | None = None
    ref: tuple | None = None  # (pulse, reading) where the wheels last moved
    per_step: int = 0  # the largest change one step has made so far
    center_reading: int | None = None
    steps: list = field(default_factory=list)
    ends: dict = field(default_factory=dict)
    outcome: str = ""
    reported: bool = False

    @property
    def running(self) -> bool:
        return self.phase not in ("idle", "done", "aborted")

    @property
    def band(self) -> tuple[int, int]:
        return min(self.left, self.right) + LINK_MARGIN, max(self.left, self.right) - LINK_MARGIN

    def start(self, test: ServoTest, now: float, left: int, right: int, straight: int) -> tuple[str, str, str | None]:
        if self.running:
            return "REFUSED", "a sweep is already running", None
        if not all(0 <= v <= 4095 for v in (left, right, straight)):
            return "REFUSED", "lock and straight readings must be 0..4095", None
        if abs(left - right) < LINK_MIN_BAND:
            return "REFUSED", f"the locks are less than {LINK_MIN_BAND} counts apart", None
        self.left, self.right, self.straight = left, right, straight
        b_lo, b_hi = self.band
        if not b_lo + LINK_FIRST_EST <= straight <= b_hi - LINK_FIRST_EST:
            return "REFUSED", "straight ahead is too close to a lock for a first step", None
        st = test.live(now)
        if st is None:
            return "REFUSED", "no current report from B1", None
        if not st.has_last:
            return "REFUSED", "B1's firmware has no test moves", None
        if test.active is not None and not test.active.done:
            return "REFUSED", "a test move is still being measured", None
        if abs(st.lower - straight) > LINK_STRAIGHT_TOL:
            return "REFUSED", (f"front wheels read {st.lower}, not within {LINK_STRAIGHT_TOL} of straight ahead ({straight}); "
                               "straighten them first"), None
        self.phase, self.sign, self.prev, self.dir_start, self.ref = "center", None, None, None, None
        self.per_step, self.center_reading, self.steps, self.ends, self.outcome, self.reported = 0, None, [], {}, "", False
        test.use_sensor("lower", now)
        return "OK", "linkage sweep started: center 1500 us first", self._send(CENTER_US, now, "ENABLE CENTER\n")

    def abort(self, why: str) -> tuple[list[str], str | None]:
        if not self.running:
            return [], None
        self.phase, self.outcome = "aborted", f"linkage sweep ended early at {self.target} us: {why}; pulses OFF"
        return [self.outcome], "OFF\n"

    def _send(self, us: int, now: float, line: str | None = None) -> str:
        self.target, self.sent_at, self.confirmed_at = us, now, None
        return line or f"MOVE {us}\n"

    def update(self, test: ServoTest, now: float) -> tuple[list[str], str | None]:
        if not self.running:
            return [], None
        st = test.live(now)
        if st is None:
            return self.abort("B1's reports stopped")
        if self.confirmed_at is None:
            if st.on and st.pulse_us == self.target and test.status_at > self.sent_at:
                self.confirmed_at = now
            elif now - self.sent_at > CONFIRM_TIMEOUT_S:
                return self.abort(f"B1 did not report {self.target} us within {CONFIRM_TIMEOUT_S:.0f} s")
            return [], None
        if not st.on:
            return self.abort("pulses stopped")
        if st.pulse_us != self.target:
            return self.abort(f"B1 reports {st.pulse_us} us, not {self.target} us")
        steady, spread = test.steadiness(now, since=self.confirmed_at, limit=LINK_STEADY_COUNTS)
        if not steady:
            if now - self.confirmed_at > SETTLE_TIMEOUT_S:
                return self.abort(f"front wheels not steady after {SETTLE_TIMEOUT_S:.0f} s (spread {spread} counts)")
            return [], None
        return self._settled(test.window_mean(now), now)  # the mean of a steady second: less noise than one reading

    def _record(self, us: int, reading: int, delta: int | None) -> None:
        self.steps.append({"phase": self.phase, "us": us, "lower": reading, "delta": delta})

    def _inside(self, r: int) -> bool:
        """The wheels have not come closer than half the margin to either lock."""
        lo, hi = min(self.left, self.right), max(self.left, self.right)
        return lo + LINK_MARGIN // 2 <= r <= hi - LINK_MARGIN // 2

    def _settled(self, r: int, now: float) -> tuple[list[str], str | None]:
        p = self.target
        if not self._inside(r):
            self._record(p, r, None if self.prev is None else r - self.prev)
            return self.abort(f"front wheels at {r}, within {LINK_MARGIN // 2} counts of a lock")
        if self.phase == "center":
            self._record(p, r, None)
            self.center_reading = r
            self.phase, self.prev, self.dir_start, self.ref = "up", r, r, (p, r)
            return self._next(r, +1, now, [f"linkage: centered at {p} us, front wheels {r}; stepping up"])
        if self.phase in ("up", "down"):
            d = 1 if self.phase == "up" else -1
            dc = r - self.prev
            self._record(p, r, dc)
            self.per_step = max(self.per_step, abs(dc))
            if self.sign is None and abs(r - self.dir_start) >= LINK_WRONG_COUNTS:
                self.sign = (1 if r > self.dir_start else -1) * d
            if self.sign is not None and self.sign * d * dc <= -LINK_WRONG_COUNTS:
                return self.abort(f"the wheels moved the wrong way ({dc:+d} counts for {d * self.step:+d} us)")
            self.prev = r
            if abs(r - self.ref[1]) >= LINK_NO_RESPONSE_COUNTS:
                self.ref = (p, r)
            elif abs(p - self.ref[0]) >= LINK_NO_RESPONSE_US:
                return self._end_dir(p, r, f"no response over {abs(p - self.ref[0])} us (free play, a slipping horn or binding)", now)
            return self._next(r, d, now, [])
        self._record(p, r, None)  # back_down or back_up
        if p != CENTER_US:
            return [], self._send(p - self.step if self.phase == "back_down" else p + self.step, now)
        return self._at_center(r, now)

    def _next(self, r: int, d: int, now: float, events: list[str]) -> tuple[list[str], str | None]:
        p = self.target
        nxt = p + d * self.step
        if not self.lo <= nxt <= self.hi:
            return self._end_dir(p, r, "window end", now, events)
        est = max(int(self.per_step * 1.5), LINK_FIRST_EST)
        b_lo, b_hi = self.band
        if self.sign is not None:
            pred = r + self.sign * d * est
            if not b_lo <= pred <= b_hi:
                side = "left" if (pred > b_hi) == (self.left > self.right) else "right"
                return self._end_dir(p, r, f"lock margin: a further step could come within {LINK_MARGIN} counts of the {side} lock", now, events)
        elif not (b_lo <= r - est and r + est <= b_hi):
            return self._end_dir(p, r, f"lock margin: a further step could come within {LINK_MARGIN} counts of a lock", now, events)
        return events, self._send(nxt, now)

    def _end_dir(self, p: int, r: int, reason: str, now: float, events: list[str] | None = None) -> tuple[list[str], str | None]:
        name = self.phase
        self.ends[name] = {"last_us": p, "lower": r, "reason": reason}
        self.phase = "back_down" if name == "up" else "back_up"
        events = (events or []) + [f"linkage {name} ended at {p} us, front wheels {r}: {reason}; stepping back to 1500 us"]
        if p == CENTER_US:
            more, line = self._at_center(r, now)
            return events + more, line
        return events, self._send(p - self.step if name == "up" else p + self.step, now)

    def _at_center(self, r: int, now: float) -> tuple[list[str], str | None]:
        if self.phase == "back_down":
            self.phase, self.prev, self.dir_start, self.ref = "down", r, r, (CENTER_US, r)
            return self._next(r, -1, now, [f"linkage: back at 1500 us, front wheels {r}; stepping down"])
        self.phase = "done"
        self.outcome = "linkage sweep done: " + self.summary()
        return [self.outcome + "; pulses OFF"], "OFF\n"

    def summary(self) -> str:
        if self.phase == "idle":
            return ""
        if self.phase == "aborted":
            return self.outcome
        parts = []
        if self.sign is not None:
            # the front-wheel reading decreases towards the right (TP-010 R2.8a)
            turn = "LEFT" if self.sign > 0 else "RIGHT"
            parts.append(f"a longer pulse turns the wheels {turn} (steering loop dir +1 expects RIGHT: "
                         f"{'matches' if turn == 'RIGHT' else 'OPPOSITE'})")
        for name in ("up", "down"):
            e = self.ends.get(name)
            if e and self.center_reading is not None and e["last_us"] != CENTER_US:
                rate = (e["lower"] - self.center_reading) * 10 / (e["last_us"] - CENTER_US)
                parts.append(f"{name} to {e['last_us']} us, wheels {e['lower']} ({rate:+.1f} counts per 10 us; {e['reason']})")
            elif e:
                parts.append(f"{name}: {e['reason']}")
        text = "; ".join(parts) if parts else "no response measured yet"
        return (f"LINKAGE {self.phase} at {self.target} us: " if self.running else "") + text
