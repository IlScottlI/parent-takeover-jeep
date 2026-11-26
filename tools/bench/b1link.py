"""The bench bridge's link to B1's steering loop firmware (Feature 007).

Pure logic, tested by the gate. B1 (experiments/steer-loop) reports the upper sensor (D),
the lower sensor (E), the accelerator pedal's pin (F, read only, Feature 009 S10), its loop (L) and the answer to each command (R). The bridge sends
B1 exactly nine kinds of line, all checksummed: the saved calibration of both sensors (P),
start (S), hold (H), servo off (X), servo center for fitting the horn (C), a manual jog of 5 or
25 us left or right (J), the steering speed (V), the max steering travel (T), the pulse window's right and left
ends (Y, Z; D33), the control source
(O: the steering wheel or the Xbox controller), pair a new Xbox controller (G), the controller's button mapping (M)
propulsion (Feature 010): ARM / DISARM (A), MAX POWER (N), BOOST POWER (U), the pedal's released and full-press
readings (K, Q) and the fuse rating (F, D13); and a heartbeat (B). B1 reports propulsion and the RoboClaw link in its M line.
Nothing else can reach B1 (the E4 test's W comes only from tools/roboclaw/e4.py, with the bench service stopped).

Commands carry B1's boot id and an id that only increases; B1 refuses a command for an
earlier boot and ignores a repeated id (R30), so a command is never executed twice and
never carried across a B1 restart.
"""

from __future__ import annotations

from dataclasses import dataclass, field

from benchmath import Sample
from displayframe import checksum

LOOP_COMMANDS = {"START": "S", "HOLD": "H", "OFF": "X", "CENTER": "C"}
DRIVE_COMMANDS = {"ARM": "1", "DISARM": "0"}  # Feature 010: sent as A,boot,id,1|0; B1 decides ARM against its rules
JOG_STEPS = {"+5": 5, "-5": -5, "+25": 25, "-25": -25}  # the CrowPanel's JOG arguments: us toward the right
SOURCES = ("WHEEL", "XBOX")  # the control source (Feature 008, 009 D8): the kid (steering wheel, later the pedal) or the Xbox controller
SPEED_MIN, SPEED_MAX, SPEED_STEP, SPEED_DEFAULT = 100, 2000, 100, 300  # steering speed, us/s (D28, D30, D32; B1 checks it)
SPEED_RETRY_S = 1.0
# The CrowPanel's settings (D28, D29): name -> (B1 command, LoopStatus field, min, max, step, default, unit).
SETTINGS = {
    "SPEED": ("V", "speed", SPEED_MIN, SPEED_MAX, SPEED_STEP, SPEED_DEFAULT, "us/s"),
    "TRAVEL": ("T", "travel", 20, 100, 5, 60, "%"),
    # D33: the pulse window's ends, us of pulse from the servo's center toward each side (larger: more travel); the
    # defaults are linkageConfig()'s 1120..1880 us, the owner's proven 380 / 380 (D37). Re-set after the suspension,
    # horn or linkage changes.
    "RIGHT_END": ("Y", "right_end", 100, 500, 10, 380, "us"),
    "LEFT_END": ("Z", "left_end", 100, 500, 10, 380, "us"),
    # Feature 008 D20, D21, Feature 010 D16: throttle*10000 + resume*1000 + stick*100 + enable*10 + stop; set, never
    # stepped. Kept as "buttons" (the D20 key "map" had no resume digit and is not read).
    "BUTTONS": ("M", "mapping", 0, 34143, 1, 1010, ""),
    # Feature 010 D9, D11: reported in B1's M line, not its L line.
    "MAX_POWER": ("N", "max_power", 5, 50, 5, 20, "%"),
    "BOOST_POWER": ("U", "boost_power", 20, 100, 10, 100, "%"),
    # The pedal's raw readings released and at full press, captured from the PEDAL tab (0 and 0: not calibrated).
    "PEDAL_LO": ("K", "pedal_lo", 0, 4095, 1, 0, "raw"),
    "PEDAL_HI": ("Q", "pedal_hi", 0, 4095, 1, 0, "raw"),
    "KID_MAX_POWER": ("E", "kid_max_power", 5, 50, 5, 20, "%"),  # D14: caps the pedal; MAX_POWER caps the stick
    # D13, D15: the fuse and the wire gauge of the RoboClaw's feed. B1 gets the current budget, the lower of the fuse
    # and the wire's rating (feed_budget), as F, and limits each motor to (budget - 2) / 2 A. The gauge itself is
    # never sent (no B1 command).
    "FUSE": ("F", "fuse", 10, 60, 5, 30, "A"),
    "WIRE_AWG": ("", "wire_awg", 8, 18, 2, 12, "AWG"),
    "SHIFTER": ("D", "shifter", 0, 1, 1, 0, ""),  # D17: the stock shifter picks the pedal's direction (0: forward
    # only, the default until it is wired)
}
MOTOR_SETTINGS = ("MAX_POWER", "BOOST_POWER", "PEDAL_LO", "PEDAL_HI", "FUSE", "KID_MAX_POWER", "SHIFTER")
# D15: typical continuous ratings for short automotive runs (chosen conservatively; check the wire's own rating).
WIRE_AMPS = {18: 10, 16: 15, 14: 20, 12: 30, 10: 40, 8: 55}


def feed_budget(settings: dict) -> int:
    """The RoboClaw feed's current budget, A: the lower of the fuse and the wire's rating (D13, D15)."""
    return min(int(settings.get("FUSE", 30)), WIRE_AMPS.get(int(settings.get("WIRE_AWG", 12)), 10))
MAP_STICKS = ("right", "left")
MAP_ENABLES = ("none", "LB", "RB", "LT", "RT")
MAP_STOPS = ("B", "A", "X", "Y")
MAP_RESUMES = ("none", "A", "X", "Y", "Menu")
MAP_THROTTLES = ("left stick", "right stick", "triggers (RT forward, LT back)", "A forward, X back")  # D16


def mapping_valid(code: int) -> bool:
    """A button mapping code B1 accepts: throttle 0..3, resume 0..4, stick 0..1, enable 0..4, stop 0..3; the stop and
    resume buttons differ (Feature 008 D20, D21); the A / X throttle leaves A and X free of stop and resume, and the
    trigger throttle needs an enable button other than LT or RT (Feature 010 D16)."""
    if not 0 <= code <= 34143:
        return False
    th, rs, st, en, sp = code // 10000, (code // 1000) % 10, (code // 100) % 10, (code // 10) % 10, code % 10
    if th > 3 or rs > 4 or st > 1 or en > 4 or sp > 3 or MAP_RESUMES[rs] == MAP_STOPS[sp]:
        return False
    if th == 3 and (MAP_STOPS[sp] in ("A", "X") or MAP_RESUMES[rs] in ("A", "X")):
        return False
    return not (th == 2 and MAP_ENABLES[en] in ("LT", "RT"))


def mapping_text(code: int) -> str:
    return (f"{MAP_STICKS[(code // 100) % 10]} stick steers; enable {MAP_ENABLES[(code // 10) % 10]}; "
            f"{MAP_STOPS[code % 10]} stops; resume {MAP_RESUMES[(code // 1000) % 10]}; "
            f"throttle {MAP_THROTTLES[code // 10000]}")
ANSWER_TIMEOUT_S = 1.2
CAL_RETRY_S = 1.0
HEARTBEAT_S = 0.2
LOOP_STALE_S = 0.5


@dataclass(frozen=True)
class LoopStatus:
    """One L line: B1's own view of the loop. Percentages are B1's, computed from the calibration it holds."""

    boot: str
    t_ms: int
    state: str  # OFF, TRACKING, ON_TARGET, HOLD, MANUAL (jogging)
    reason: str  # '-', OPERATOR, UPPER_INVALID, LOWER_INVALID, UPPER_STEP, LOWER_STEP, LINK, NO_PROGRESS, STALL (running, or a stop while jogging)
    pulse_us: int | None
    requested: float | None
    actual: float | None
    error: float | None
    moving: int  # +1 steering right, -1 left, 0 still
    at_limit: bool
    gen: int
    upper_ok: bool
    lower_ok: bool
    last_id: int
    speed: int | None = None  # the steering speed B1 uses (us/s); None from builds before D28
    travel: int | None = None  # the max steering travel B1 uses (%); None from builds before D29
    source: str | None = None  # WHEEL or XBOX (Feature 008); None from older builds
    controller: str | None = None  # the Xbox controller: NONE (never heard), OK (link up) or STALE
    mapping: int | None = None  # the button mapping code B1 uses (Feature 008 D20); None from older builds
    enable: str | None = None  # the enable button: '-' (none mapped), '1' held, '0' released
    right_end: int | None = None  # the window's right end, us from the center (D33); None from older builds
    left_end: int | None = None  # and its left end
    pickup: str | None = None  # after View hands back to the steering wheel: R or L, the way to turn it to take over;
    # '-' none (Feature 009 D7); None from older builds


@dataclass(frozen=True)
class MotorStatus:
    """B1's M line: the RoboClaw link (Feature 010 Step 2). Values are None until B1 has read them."""
    boot: str
    t_ms: int
    online: bool
    batt_v: float | None
    m1_a: float | None
    m2_a: float | None
    temp_c: float | None
    status: int | None
    status_seen: int
    reads: int
    timeouts: int
    crc_errors: int
    resets: int
    reply_us: int
    reply_us_max: int
    settings_ok: bool | None = None  # 19-field line (Step 2 settings): None from the read-only build
    duty1: int = 0
    duty2: int = 0
    # 32-field line (Feature 010 propulsion); None / defaults from earlier builds
    armed: bool | None = None
    reason: str | None = None
    out_pct: float | None = None  # the output, % of full
    req_pct: float | None = None  # what the throttle asks for, % of its travel
    cap: int | None = None  # the cap in use, %
    boost: bool = False
    max_power: int | None = None
    boost_power: int | None = None
    pedal_lo: int | None = None
    pedal_hi: int | None = None
    pedal_raw: int | None = None
    stick_pct: float | None = None
    source: str | None = None  # KID or XBOX
    fuse: int | None = None  # 34-field line (D13): the current budget B1 uses (fuse and wire, D15), A
    motor_limit: int | None = None  # and each motor's current limit it derived, A
    kid_max_power: int | None = None  # 35-field line (D14)
    gear: str | None = None  # 37-field line (D17): N, F, R or X (both switches: a wiring fault)
    shifter: int | None = None  # 1 used, 0 not used
    rail_mv: int | None = None  # 39-field line (D26): B1's 3.3 V and 5 V, mV; 0 = no divider fitted
    five_mv: int | None = None


@dataclass(frozen=True)
class Answer:
    boot: str
    request_id: int
    result: str
    message: str


def _verified(line: str) -> list[str] | None:
    line = line.strip()
    if "*" not in line:
        return None
    body, _, cs = line.rpartition("*")
    try:
        if len(cs) != 2 or checksum(body) != cs.upper():
            return None
    except UnicodeEncodeError:
        return None
    return body.split(",")


def _opt(s: str, scale: float = 1.0) -> float | None:
    return None if s == "-" else int(s) / scale


def parse_b1_line(line: str):
    """D -> ('upper', Sample); E -> ('lower', Sample); F -> ('pedal', Sample); L -> LoopStatus; R -> Answer;
    M -> MotorStatus; I -> {key: value}; else None."""
    raw = line.strip()
    parts = raw.split(",")
    if parts[0] in ("D", "E", "F") and len(parts) == 8 and "*" not in raw:
        try:
            values = [int(p) for p in parts[1:]]
        except ValueError:
            return None
        return ({"D": "upper", "E": "lower", "F": "pedal"}[parts[0]], Sample(*values))
    if parts[0] == "I" and len(parts) >= 3:
        return {parts[1]: ",".join(parts[2:])}
    f = _verified(raw)
    if f is None:
        return None
    try:
        if f[0] == "L" and len(f) in (15, 16, 17, 19, 21, 23, 24):
            pulse = _opt(f[5])
            return LoopStatus(f[1], int(f[2]), f[3], f[4], None if pulse is None else int(pulse), _opt(f[6], 10),
                              _opt(f[7], 10), _opt(f[8], 10), int(f[9]), f[10] == "1", int(f[11]), f[12] == "1",
                              f[13] == "1", int(f[14]), int(f[15]) if len(f) >= 16 else None,
                              int(f[16]) if len(f) >= 17 else None, f[17] if len(f) >= 19 else None,
                              f[18] if len(f) >= 19 else None, int(f[19]) if len(f) >= 21 else None,
                              f[20] if len(f) >= 21 else None, int(f[21]) if len(f) >= 23 else None,
                              int(f[22]) if len(f) >= 23 else None, f[23] if len(f) >= 24 else None)
        if f[0] == "M" and len(f) in (16, 19, 32, 34, 35, 37, 39):
            extra = (f[16] == "1", int(f[17]), int(f[18])) if len(f) >= 19 else ()
            if len(f) >= 32:
                extra += (f[19] == "1", f[20], int(f[21]) / 10, int(f[22]) / 10, int(f[23]), f[24] == "1", int(f[25]),
                          int(f[26]), int(f[27]), int(f[28]), int(f[29]), int(f[30]) / 10, f[31])
            if len(f) >= 34:
                extra += (int(f[32]), int(f[33]))
            if len(f) >= 35:
                extra += (int(f[34]),)
            if len(f) >= 37:
                extra += (f[35], int(f[36]))
            if len(f) == 39:
                extra += (int(f[37]), int(f[38]))
            return MotorStatus(f[1], int(f[2]), f[3] == "1", _opt(f[4], 10), _opt(f[5], 100), _opt(f[6], 100),
                               _opt(f[7], 10), None if f[8] == "-" else int(f[8], 16), int(f[9], 16), int(f[10]),
                               int(f[11]), int(f[12]), int(f[13]), int(f[14]), int(f[15]), *extra)
        if f[0] == "R" and len(f) >= 5:
            return Answer(f[1], int(f[2]), f[3], ",".join(f[4:]))
    except ValueError:
        return None
    return None


def framed(body: str) -> str:
    return f"{body}*{checksum(body)}\n"


def cal_gen(upper_profile_id: int | None, lower_profile_id: int | None) -> int:
    """The calibration B1 should hold: both saved profiles, or 0 (none) if either is missing."""
    if not upper_profile_id or not lower_profile_id:
        return 0
    return (upper_profile_id << 16) | lower_profile_id


def gen_label(gen: int | None) -> str:
    if not gen:
        return "none"
    return f"U#{gen >> 16}/L#{gen & 0xFFFF}"


@dataclass
class Pending:
    request_id: int
    kind: str
    sent_at: float
    reply_to: tuple | None  # (display boot, display request id), or None (bridge or terminal)
    origin: str


@dataclass
class B1Link:
    """What the bridge knows about B1's loop, and the commands in flight. The caller writes the lines it returns."""

    boot: str | None = None
    status: LoopStatus | None = None
    status_at: float | None = None
    next_id: int = 1
    pending: dict[int, Pending] = field(default_factory=dict)
    last_cal_sent: float = -1e9
    last_setting_sent: dict = field(default_factory=dict)
    last_heartbeat: float = -1e9
    heartbeat_n: int = 0
    unsettled_start: int | None = None  # id of the last START that no L line has yet shown B1 processing
    motors: MotorStatus | None = None  # B1's last M line (Feature 010)
    motors_at: float | None = None

    def feed_motors(self, st: MotorStatus, now: float) -> None:
        self.motors, self.motors_at = st, now

    def live_motors(self, now: float) -> MotorStatus | None:
        if self.motors is None or self.motors_at is None or now - self.motors_at > LOOP_STALE_S:
            return None
        if self.boot is not None and self.motors.boot != self.boot:
            return None
        return self.motors

    def feed_status(self, st: LoopStatus, now: float) -> str | None:
        """Record an L line. Returns an event text when B1 restarted (new boot id)."""
        changed = self.boot is not None and st.boot != self.boot
        first = self.boot is None
        self.boot, self.status, self.status_at = st.boot, st, now
        if self.unsettled_start is not None and st.last_id >= self.unsettled_start:
            self.unsettled_start = None  # this L line already reflects that START, whatever its answer was
        if changed:
            self.next_id = 1
            self.pending.clear()  # a restarted B1 refuses them anyway
            self.unsettled_start = None  # a restarted B1 comes up OFF and refuses commands for its earlier boot
            return f"B1 loop firmware restarted (boot {st.boot}); loop OFF, calibration to be sent again"
        if first:
            return f"B1 loop firmware seen (boot {st.boot})"
        return None

    def live_status(self, now: float) -> LoopStatus | None:
        if self.status is None or self.status_at is None or now - self.status_at > LOOP_STALE_S:
            return None
        return self.status

    def running(self, now: float) -> bool:
        """True unless B1 is known to be OFF. Unknown counts as running, so calibration stays locked."""
        st = self.live_status(now)
        if st is None:
            return self.status is not None and self.status.state != "OFF"
        return st.state != "OFF"

    def calibration_open(self, now: float) -> bool:
        """Calibration may be captured and saved: B1 is OFF, or jogging (MANUAL) to bring the wheels to a point.
        B1 itself takes the new calibration (P) only once it is OFF."""
        if not self.running(now):
            return True
        st = self.live_status(now)
        return st is not None and st.state == "MANUAL"

    def hold_at_stop(self, now: float) -> bool:
        """True when the bridge must send HOLD as it stops: the loop is, or may be, running.

        A START counts from the moment it is sent until an L line shows B1 has processed it, because B1's
        answer and its next L line can both arrive after the bridge decides to stop. B1's own one-second
        line check (Feature 007) stays the fallback for a bridge that dies without sending anything.
        """
        if self.boot is None:
            return False
        return self.running(now) or self.unsettled_start is not None

    def command(self, kind: str, now: float, reply_to: tuple | None, origin: str, body_tail: str = "") -> str | None:
        """The line for one command (S, H, X, C, J, V, T, O, G, M or P) to B1's current boot, or None when B1's boot is unknown."""
        if self.boot is None:
            return None
        rid = self.next_id
        self.next_id += 1
        self.pending[rid] = Pending(rid, kind, now, reply_to, origin)
        if kind == "S":
            self.unsettled_start = rid
        return framed(f"{kind},{self.boot},{rid}" + (f",{body_tail}" if body_tail else ""))

    def cal_line(self, gen: int, upper: dict | None, lower: dict | None, now: float) -> str | None:
        """The P line that makes B1 hold calibration ``gen``, if one is due now."""
        st = self.live_status(now)
        if st is None or st.state != "OFF" or st.gen == gen:
            return None
        if any(p.kind == "P" for p in self.pending.values()) or now - self.last_cal_sent < CAL_RETRY_S:
            return None
        self.last_cal_sent = now
        tail = str(gen)
        if gen:
            tail += "," + ",".join(str(pts[p]) for pts in (upper, lower) for p in ("left", "center", "right"))
        return self.command("P", now, None, "bridge", tail)

    def speed_line(self, speed: int, now: float) -> str | None:
        """The V line that makes B1 use steering speed ``speed``, if one is due now (B1 reports another speed)."""
        return self.setting_line("SPEED", speed, now)

    def setting_line(self, name: str, value: int, now: float) -> str | None:
        """The line that makes B1 use ``value`` for setting ``name`` (SETTINGS), if one is due now: B1 reports another
        value, none of that kind is waiting for an answer, and the last was sent over a second ago."""
        kind, field_name = SETTINGS[name][0], SETTINGS[name][1]
        st = self.live_motors(now) if name in MOTOR_SETTINGS else self.live_status(now)
        reported = getattr(st, field_name) if st is not None else None
        if reported is None or reported == value:
            return None
        if any(p.kind == kind for p in self.pending.values()) or now - self.last_setting_sent.get(kind, -1e9) < SPEED_RETRY_S:
            return None
        self.last_setting_sent[kind] = now
        return self.command(kind, now, None, "bridge", str(value))

    def heartbeat(self, now: float) -> str | None:
        if now - self.last_heartbeat < HEARTBEAT_S:
            return None
        self.last_heartbeat = now
        self.heartbeat_n += 1
        return framed(f"B,{self.heartbeat_n}")

    def answer(self, ans: Answer) -> Pending | None:
        """Match an R line to the command it answers."""
        if ans.boot != self.boot:
            return None
        return self.pending.pop(ans.request_id, None)

    def expired(self, now: float) -> list[Pending]:
        out = [p for p in self.pending.values() if now - p.sent_at > ANSWER_TIMEOUT_S]
        for p in out:
            del self.pending[p.request_id]
        return out
