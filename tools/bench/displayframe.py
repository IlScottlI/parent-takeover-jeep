"""Lines the workstation bench bridge sends to the TP-003 bench display.

Pure formatting, tested by the gate. Every line ends with '*' and two hex digits:
the XOR of every character before the '*'. The display drops a line whose
checksum does not match, so a garbled line is never shown as a reading.
"""

from __future__ import annotations

MAX_LINE = 250  # the display's line buffer is 256 bytes


def checksum(body: str) -> str:
    value = 0
    for ch in body.encode("ascii"):
        value ^= ch
    return f"{value:02X}"


def framed(fields: list[str]) -> str:
    body = ",".join(fields)
    if "*" in body or "\n" in body:
        raise ValueError("a field may not contain '*' or a newline")
    line = f"{body}*{checksum(body)}"
    if len(line) > MAX_LINE:
        raise ValueError(f"line too long for the display: {len(line)}")
    return line + "\n"


def _opt(value: float | int | None, scale: int = 1) -> str:
    return "-" if value is None else str(int(round(value * scale)))


def reading_line(
    seq: int,
    b1_age_ms: int | None,
    raw: int,
    raw_min: int,
    raw_max: int,
    mv: int,
    rail_mv: float | None,
    position_pct: float | None,
    stable: bool,
    pp_pct: float,
    sd_counts: float,
    band: str,
    rate_hz: float,
    observed_min: int,
    observed_max: int,
    calibration: str,
) -> str:
    """The P line: one reading with everything the display shows about it."""
    return framed(
        [
            "P",
            str(seq),
            _opt(b1_age_ms),
            str(raw),
            str(raw_min),
            str(raw_max),
            str(mv),
            _opt(rail_mv),
            _opt(position_pct, 10),
            "1" if stable else "0",
            _opt(pp_pct, 100),
            _opt(sd_counts, 10),
            band.replace(" ", "_"),
            _opt(rate_hz, 10),
            str(observed_min),
            str(observed_max),
            calibration.replace(" ", "_"),
        ]
    )


MODULE_STATES = {"INITIALIZING", "ONLINE", "ONLINE_WARN", "ONLINE_FAULT", "DEGRADED", "STALE", "OFFLINE", "UNKNOWN", "NOT_INSTALLED"}


def module_line(
    module_id: str,
    state: str,
    firmware: str | None = None,
    uptime_s: float | None = None,
    age_ms: float | None = None,
    rate_hz: float | None = None,
    errors: int | None = None,
    restarts: int | None = None,
    reset_reason: str | None = None,
) -> str:
    """The M line: one module's observed status. Unknown values are sent as '-', never invented."""
    if state not in MODULE_STATES:
        raise ValueError(f"unknown module state {state}")

    def text(value: str | None) -> str:
        return "-" if not value else value.replace(",", " ").replace("*", " ")[:15]

    return framed(
        [
            "M",
            module_id,
            state,
            text(firmware),
            _opt(uptime_s),
            _opt(age_ms),
            _opt(rate_hz, 10) if rate_hz is not None else "-",
            _opt(errors),
            _opt(restarts),
            text(reset_reason),
        ]
    )


# ---------------------------------------------------------------------------------------------------------------
# Feature 005: touchscreen steering sensor calibration. The bench display now also sends two kinds of line back
# (H heartbeat, K request), checksummed the same way. Requests carry the display's boot id and a request id that
# only increases (R30); the bridge answers each once with an A line.

def _txt(value: str | None, limit: int) -> str:
    if value is None or value == "":
        return "-"
    return value.replace(",", ";").replace("*", " ").replace("\n", " ")[:limit]


def sensor_line(seq: int, sensor_id: str, live) -> str:
    """The S line: one sensor's live signal (a calservice.Live)."""
    s = live.sample
    stab = live.stab
    return framed([
        "S", str(seq), sensor_id, live.data_state, _opt(live.age_ms),
        _opt(s.raw_mean if s else None), _opt(s.raw_min if s else None), _opt(s.raw_max if s else None),
        _opt(s.mv_mean if s else None), _opt(live.filtered),
        "-" if stab is None else ("1" if stab.stable else "0"),
        "-" if stab is None else _opt(stab.means_peak_to_peak_pct, 100),
        "-" if stab is None else _opt(stab.peak_to_peak_pct, 100),
        _txt(live.band, 15).replace(" ", "_") if live.band else "-",
        _opt(live.position, 10), live.position_source,
    ])


def config_line(sensor) -> str:
    """The C line: one sensor's configuration, calibration state and validation (a calservice.Sensor)."""
    from calservice import PARTS  # local import keeps displayframe usable on its own

    draft = sensor.draft.points if sensor.draft is not None else {}
    saved = sensor.saved.points if sensor.saved else {}
    source, cal = sensor.rules_source()
    order = span = span_ok = m_left = m_right = margin_ok = "-"
    valid = "0"
    if cal is not None and cal.complete():
        left, center, right = (cal.points[p] for p in ("left", "center", "right"))
        order = "1" if (left < center < right or left > center > right) else "0"
        width = abs(right - left)
        span = str(round(1000 * width / 4095))
        span_ok = "1" if 100 * width / 4095 >= cal.min_span_pct else "0"
        if width:
            fl, fr = 100 * abs(center - left) / width, 100 * abs(right - center) / width
            m_left, m_right = str(round(fl)), str(round(fr))
            margin_ok = "1" if min(fl, fr) >= cal.center_margin_pct else "0"
        valid = "1" if cal.valid() else "0"
    note = sensor.config.not_installed_reason if not sensor.config.installed else sensor.load_error
    return framed([
        "C", sensor.config.sensor_id, "1" if sensor.config.installed else "0", _txt(sensor.config.channel, 15),
        _txt(sensor.part_id, 15), _txt(PARTS.get(sensor.part_id or "", None), 34), sensor.status,
        *(_opt(draft.get(p)) for p in ("left", "center", "right")),
        *(_opt(saved.get(p)) for p in ("left", "center", "right")),
        source, order, span, span_ok, m_left, m_right, margin_ok, valid,
        _opt(sensor.saved.profile_id if sensor.saved else None),
        _txt(sensor.saved.saved_at[:16].replace("T", " ") if sensor.saved else None, 16),
        _txt(note, 52),
    ])


def loop_line(link_state: str, st, b1_cal: str, saved_cal: str, startable: bool, note: str,
              servo: dict | None = None) -> str:
    """The Q line: B1's steering loop as B1 itself reports it (a b1link.LoopStatus, or None) (Feature 007).

    Then the servo's position for the CrowPanel's servo bars (Feature 007 D24), from ``servo``: the last pulse B1
    sent (it holds there when the pulses stop), the loop's window and the jog range from B1's identity lines, the
    direction and the servo's own center; then the steering speed B1 uses and the one set (D28), the max travel likewise (D29), the steering source and the Xbox controller's state (Feature 008), and the
    pairing status B1 last reported (I,xbox_ctrl: PAIRING, CONNECTED <address> <battery>%, NOT_CONNECTED <address>),
    the button mapping B1 uses and the one set, and the enable button ('-' none mapped, 1 held, 0 released) (D20);
    then the pulse window's right and left ends B1 uses and as set, us from the center (D33); then the pickup: after
    the View button handed the steering back to the steering wheel, R or L, the way to turn it to take over (Feature 009
    D7), '-' none;
    '-' where unknown. The note is cut to the room left, so the line always fits (a bench crash, 2026-11-21)."""
    import re

    g = servo or {}
    pairing = re.sub(r"\b(?:[0-9A-Fa-f]{2}:){4}", "..", g.get("pairing") or "-")  # the address's last two bytes
    fields = [
        "Q", _txt(link_state, 12), st.state if st else "-", st.reason if st else "-",
        _opt(st.pulse_us if st else None), _opt(st.requested if st else None, 10), _opt(st.actual if st else None, 10),
        _opt(st.error if st else None, 10), str(st.moving) if st else "0", "1" if st and st.at_limit else "0",
        _txt(b1_cal, 15), _txt(saved_cal, 15), "1" if startable else "0", "",
        _opt(g.get("held")), _opt(g.get("win_min")), _opt(g.get("win_max")), _opt(g.get("jog_min")), _opt(g.get("jog_max")),
        _opt(g.get("dir")), _opt(g.get("center")), _opt(g.get("speed")), _opt(g.get("speed_set")),
        _opt(g.get("travel")), _opt(g.get("travel_set")), g.get("source") or "-", g.get("controller") or "-",
        _txt(pairing, 30), _opt(g.get("map")), _opt(g.get("map_set")), g.get("enable") or "-",
        _opt(g.get("right_end")), _opt(g.get("right_end_set")), _opt(g.get("left_end")), _opt(g.get("left_end_set")),
        g.get("pickup") or "-",
    ]
    # The note gets what room is left (at most 90 characters), so the line always fits the display's buffer.
    room = MAX_LINE - len(",".join(fields)) - 3
    fields[13] = _txt(note, max(1, min(90, room)))
    return framed(fields)


def sweep_line(state: str, side: int, pulse: int | None, text: str) -> str:
    """The G line: the STEERING ENDS page's end sweep (Feature 007 D34): IDLE, RIGHT or LEFT (sweeping), FOUND or
    STOPPED; the side found (+1 right, -1 left, 0 none) and the pulse the servo holds there; a short text."""
    return framed(["G", _txt(state, 8), str(side), _opt(pulse), _txt(text, 150)])


def pedal_line(age_ms: int | None, sample) -> str:
    """The N line: the accelerator pedal's pin as B1 reads it (Feature 009 S10, report only): the age of the reading,
    and the 50 ms window's mean, minimum and maximum raw ADC counts and mean pin millivolts; '-' when none."""
    s = sample
    return framed(["N", _opt(age_ms), _opt(s.raw_mean if s else None), _opt(s.raw_min if s else None),
                   _opt(s.raw_max if s else None), _opt(s.mv_mean if s else None)])


def motors_line(link: str, st, settings: dict) -> str:
    """The P line (Feature 010): propulsion and the RoboClaw link as B1 reports them in its M line, and the drive
    settings as set here. link: LIVE (a fresh M line), STALE or NONE. Percentages x10 where noted.
      P,link,online,settings_ok,armed,reason,out_x10,req_x10,cap,boost,source,batt_dv,m1_ca,m2_ca,temp_dc,status,
        max_b1,max_set,boost_b1,boost_set,pedal_lo,pedal_hi,pedal_lo_set,pedal_hi_set,pedal_raw,stick_x10,
        fuse_b1,fuse_set,motor_limit_a (D13; fuse_b1 is the budget B1 uses),kid_b1,kid_set,wire_awg_set,budget_set
        (D14, D15),gear,shifter_b1,shifter_set (D17),rail_mv,five_mv (D26; 0 = no divider)"""
    s = st
    g = (lambda name: getattr(s, name, None)) if s is not None else (lambda name: None)
    flag = lambda v: "-" if v is None else ("1" if v else "0")  # noqa: E731
    return framed(["P", _txt(link, 6), flag(g("online")), flag(g("settings_ok")), flag(g("armed")), _txt(g("reason"), 24),
                   _opt(g("out_pct"), 10), _opt(g("req_pct"), 10), _opt(g("cap")), flag(g("boost") if s else None),
                   _txt(g("source"), 4), _opt(g("batt_v"), 10), _opt(g("m1_a"), 100), _opt(g("m2_a"), 100),
                   _opt(g("temp_c"), 10), "-" if g("status") is None else f"{g('status'):08x}",
                   _opt(g("max_power")), _opt(settings.get("MAX_POWER")), _opt(g("boost_power")),
                   _opt(settings.get("BOOST_POWER")), _opt(g("pedal_lo")), _opt(g("pedal_hi")),
                   _opt(settings.get("PEDAL_LO")), _opt(settings.get("PEDAL_HI")), _opt(g("pedal_raw")),
                   _opt(g("stick_pct"), 10), _opt(g("fuse")), _opt(settings.get("FUSE")), _opt(g("motor_limit")),
                   _opt(g("kid_max_power")), _opt(settings.get("KID_MAX_POWER")), _opt(settings.get("WIRE_AWG")),
                   _opt(settings.get("BUDGET")), _txt(g("gear"), 1), _opt(g("shifter")), _opt(settings.get("SHIFTER")),
                   _opt(g("rail_mv")), _opt(g("five_mv"))])


def servo_geometry(identity: dict) -> dict:
    """The servo's limits from B1's identity lines (steer-loop): I,servo '... window A..B us; dir D; center C us' and
    I,jog '... range A..B us'. Missing values are left out."""
    import re

    out: dict = {}
    servo, jog = identity.get("servo", ""), identity.get("jog", "")
    if m := re.search(r"window (\d+)\.\.(\d+) us", servo):
        out["win_min"], out["win_max"] = int(m[1]), int(m[2])
    if m := re.search(r"dir ([+-]?\d+)", servo):
        out["dir"] = int(m[1])
    if m := re.search(r"center (\d+) us", servo):
        out["center"] = int(m[1])
    if m := re.search(r"range (\d+)\.\.(\d+) us", jog):
        out["jog_min"], out["jog_max"] = int(m[1]), int(m[2])
    return out


def ack_line(boot: str, request_id: int, result: str, message: str) -> str:
    """The A line: the one answer to one request."""
    return framed(["A", _txt(boot, 8), str(request_id), result, _txt(message, 150)])


def parts_line(parts: dict[str, str]) -> str:
    """The T line: the sensor parts the owner may declare as fitted."""
    fields = ["T"]
    for part_id, label in parts.items():
        fields += [_txt(part_id, 15), _txt(label, 34)]
    return framed(fields)


def parse_display_line(line: str) -> dict | None:
    """An H or K line from the display, checksum verified; anything else (boot log, noise) is None."""
    line = line.strip()
    if "*" not in line:
        return None
    body, _, cs = line.rpartition("*")
    try:
        if len(cs) != 2 or checksum(body) != cs.upper():
            return None
    except UnicodeEncodeError:
        return None
    f = body.split(",")
    try:
        if f[0] == "H" and len(f) == 8:
            return {"kind": "H", "boot": f[1], "fw": f[2], "touch": f[3], "screen": f[4], "selected": f[5],
                    "uptime_s": int(f[6]), "bad_lines": int(f[7])}
        if f[0] == "K" and len(f) == 6:
            return {"kind": "K", "boot": f[1], "request_id": int(f[2]), "command": f[3], "sensor": f[4], "arg": f[5]}
    except ValueError:
        return None
    return None


# ---------------------------------------------------------------------------------------------------------------
# TP-010 R4: the servo shaft test. The servo test bridge (servo_bench.py) sends V, B1's servo-center report with the
# test's state, and W, one row of the test-move table. The display sends K requests with sensor "servo":
# SCENTER, SOFF, SBASE, SMOVE (+50 or -50) and SROT (CW, CCW or NONE).

def servo_line(link: str, st, shaft_state: str, steady: bool, spread: int | None, baseline: int | None,
               baseline_us: int | None, measuring: bool, summary: str) -> str:
    """The V line: what B1's servo-center firmware reports (a servotest.ServoStatus, or None) and the test's state."""
    return framed([
        "V", _txt(link, 10), ("ON" if st.on else "OFF") if st else "-", _opt(st.pulse_us if st else None),
        _opt(round(st.off_in_ms / 1000) if st and st.off_in_ms is not None else None),
        _opt(st.last_us if st else None), _opt(st.upper if st else None), _opt(st.lower if st else None),
        _opt(st.shaft if st else None), shaft_state, "1" if steady else "0", _opt(spread), _opt(baseline),
        _opt(baseline_us), "1" if measuring else "0", _txt(summary, 120),
    ])


def servo_move_line(slot: int, move) -> str:
    """The W line: one test move (a servotest.Move), slot 0 the newest; an empty slot when ``move`` is None."""
    if move is None:
        return framed(["W", str(slot), "-", "-", "-", "-", "-", "-", "-", "-"])
    return framed([
        "W", str(slot), str(move.index), str(move.prev_us), str(move.new_us), str(move.before), _opt(move.after),
        _opt(move.delta), "-" if move.settled is None else ("1" if move.settled else "0"), move.rotation or "-",
    ])
