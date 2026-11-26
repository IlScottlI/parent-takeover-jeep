"""Bench steering sensor calibration service (Feature 005).

Pure logic, tested by the gate: two independent steering sensors (upper, the steering
wheel; lower, the tie rod), each with its own fitted part, its own draft of left,
center and right captures, and its own saved profile. Requests come from the bench
display's touchscreen (through the bench bridge) or from the bridge's terminal keys;
both go through ``request``. Nothing here commands any actuator, and a saved
calibration enables nothing: it only turns a raw reading into a percentage.

Captures reuse benchmath: the stability rule judges the 50 ms averages, and the
captured value is the mean of the same averages (the filtered value).

Calibrations are kept on the workstation in one JSON file, written atomically, with a
checksum; each event is also appended to a history file. This is bench calibration,
not vehicle calibration: on the vehicle the vehicle controller owns calibration (R17).
"""

from __future__ import annotations

import hashlib
import json
import os
import time
from dataclasses import dataclass, field
from pathlib import Path
from statistics import mean

from benchmath import FULL_SCALE, POINTS, Calibration, Sample, Stability, band_state, stability

SCHEMA = 1
KIND = "BENCH steering sensor calibration (Feature 005); not vehicle calibration"
STALE_MS = 500
FILTER_WINDOWS = 10  # 0.5 s of 50 ms averages, the same windows the stability rule judges
KEEP_SAMPLES = 200

PARTS: dict[str, str] = {
    "kit-b10k": "Kit B10K pot (TP-002 variant A)",
    "cosmos-rv24yn": "Tokyo Cosmos RV24YN20S B103",
}

POINT_CODES = {"L": "left", "C": "center", "R": "right"}
POINT_NAMES = {"left": "FULL LEFT", "center": "CENTER", "right": "FULL RIGHT"}


@dataclass(frozen=True)
class SensorConfig:
    sensor_id: str
    title: str
    role: str
    channel: str
    installed: bool
    default_part: str | None
    not_installed_reason: str = ""


SENSORS: tuple[SensorConfig, ...] = (
    SensorConfig("upper", "Upper steering sensor", "Steering wheel (requested)", "B1 GPIO1", True, "kit-b10k"),
    # Feature 007: wired to GPIO2 and read by the steering loop firmware. No default part: the owner declares the
    # fitted part with REPLACE SENSOR before a calibration can be saved (a replaced pot is never assumed).
    SensorConfig("lower", "Lower steering sensor", "Tie rod / linkage (actual)", "B1 GPIO2", True, None),
)


@dataclass
class Profile:
    """A saved calibration of one sensor, as it was validated and stored."""

    profile_id: int
    sensor_id: str
    channel: str
    part_id: str
    points: dict[str, int]
    saved_at: str
    b1_fw: str | None = None
    captures: dict[str, dict] = field(default_factory=dict)

    def calibration(self) -> Calibration:
        return Calibration(points=dict(self.points))

    def to_json(self) -> dict:
        return {
            "profile_id": self.profile_id, "sensor_id": self.sensor_id, "channel": self.channel, "part_id": self.part_id,
            "points": dict(self.points), "saved_at": self.saved_at, "b1_fw": self.b1_fw, "captures": self.captures,
        }

    @classmethod
    def from_json(cls, d: dict) -> Profile:
        points = {p: int(d["points"][p]) for p in POINTS}
        return cls(int(d["profile_id"]), str(d["sensor_id"]), str(d["channel"]), str(d["part_id"]), points,
                   str(d["saved_at"]), d.get("b1_fw"), dict(d.get("captures") or {}))


@dataclass
class Live:
    """What the service knows about one sensor's signal right now."""

    data_state: str  # LIVE, STALE, NO_DATA, NOT_INSTALLED
    age_ms: int | None = None
    sample: Sample | None = None
    filtered: int | None = None
    stab: Stability | None = None
    band: str | None = None
    position: float | None = None
    position_source: str = "NONE"  # SAVED, PREVIEW, NONE


@dataclass
class Sensor:
    config: SensorConfig
    part_id: str | None
    saved: Profile | None = None
    draft: Calibration | None = None
    draft_captures: dict[str, dict] = field(default_factory=dict)
    load_error: str | None = None
    samples: list[Sample] = field(default_factory=list)
    last_rx: float | None = None

    @property
    def status(self) -> str:
        if not self.config.installed:
            return "NOT_INSTALLED"
        if self.saved and self.draft is not None:
            return "SAVED_DRAFT"
        if self.saved:
            return "SAVED"
        if self.draft is not None:
            return "DRAFT"
        if self.load_error:
            return "LOAD_ERROR"
        return "UNCALIBRATED"

    def rules_source(self) -> tuple[str, Calibration | None]:
        """The calibration the validation line describes: the draft if one is open, else the saved one."""
        if self.draft is not None:
            return "DRAFT", self.draft
        if self.saved:
            return "SAVED", self.saved.calibration()
        return "NONE", None


def filtered_value(samples: list[Sample], windows: int = FILTER_WINDOWS) -> int | None:
    recent = samples[-windows:]
    return round(mean(s.raw_mean for s in recent)) if recent else None


def _checksum(sensors: dict) -> str:
    return hashlib.sha256(json.dumps(sensors, sort_keys=True, separators=(",", ":")).encode()).hexdigest()


def _iso(t: float) -> str:
    return time.strftime("%Y-%m-%dT%H:%M:%S%z", time.localtime(t))


class CalibrationService:
    def __init__(self, store: Path, history: Path | None = None, sensors: tuple[SensorConfig, ...] = SENSORS,
                 stable_pct: float = 0.5, clock=time.time):
        self.store = Path(store)
        self.history = Path(history) if history else self.store.with_name(self.store.stem + "-history.jsonl")
        self.stable_pct = stable_pct
        self.clock = clock
        self.sensors: dict[str, Sensor] = {c.sensor_id: Sensor(c, c.default_part) for c in sensors}
        self.next_profile_id = 1
        self.file_error: str | None = None
        self.last_request: dict[str, int] = {}  # requester boot id -> last request id executed
        self.b1_fw: str | None = None
        self.load()

    # ------------------------------------------------------------------ persistence
    def load(self) -> None:
        if not self.store.exists():
            return
        try:
            doc = json.loads(self.store.read_text(encoding="utf-8"))
            if doc.get("schema") != SCHEMA:
                raise ValueError(f"schema {doc.get('schema')} is not {SCHEMA}")
            if doc.get("sha256") != _checksum(doc["sensors"]):
                raise ValueError("checksum mismatch")
            self.next_profile_id = int(doc.get("next_profile_id", 1))
        except (OSError, ValueError, KeyError, TypeError) as exc:
            self.file_error = f"saved calibration file unreadable: {exc}"[:80]
            for s in self.sensors.values():
                if s.config.installed:
                    s.load_error = "saved file unreadable; recalibrate"
            return
        for sid, entry in doc["sensors"].items():
            sensor = self.sensors.get(sid)
            if sensor is None:
                continue
            part = entry.get("part_id")
            sensor.part_id = part if part in PARTS else sensor.part_id
            prof = entry.get("profile")
            if not prof:
                continue
            try:
                profile = Profile.from_json(prof)
            except (KeyError, TypeError, ValueError):
                sensor.load_error = "saved profile malformed; recalibrate"
                continue
            if profile.sensor_id != sid:
                sensor.load_error = f"saved profile belongs to {profile.sensor_id}"
            elif profile.channel != sensor.config.channel:
                sensor.load_error = f"saved for {profile.channel}, sensor is on {sensor.config.channel}"
            elif profile.part_id != sensor.part_id:
                sensor.load_error = "saved for a different part; recalibrate"
            elif not profile.calibration().valid():
                sensor.load_error = "saved points fail validation; recalibrate"
            else:
                sensor.saved = profile
                self.next_profile_id = max(self.next_profile_id, profile.profile_id + 1)

    def _write(self) -> None:
        sensors = {
            sid: {"part_id": s.part_id, "channel": s.config.channel, "profile": s.saved.to_json() if s.saved else None}
            for sid, s in self.sensors.items()
        }
        doc = {"schema": SCHEMA, "kind": KIND, "written_at": _iso(self.clock()), "next_profile_id": self.next_profile_id,
               "sensors": sensors, "sha256": _checksum(sensors)}
        self.store.parent.mkdir(parents=True, exist_ok=True)
        if self.file_error and self.store.exists():  # keep the unreadable file for inspection
            self.store.replace(self.store.with_name(self.store.name + f".unreadable-{int(self.clock())}"))
        tmp = self.store.with_name(self.store.name + ".tmp")
        with open(tmp, "w", encoding="utf-8") as f:
            json.dump(doc, f, indent=2)
            f.write("\n")
            f.flush()
            os.fsync(f.fileno())
        os.replace(tmp, self.store)  # atomic: a crash leaves the old file or the new one, never half of one
        self.file_error = None

    def _event(self, sensor: Sensor, event: str, **details) -> None:
        record = {"at": _iso(self.clock()), "sensor": sensor.config.sensor_id, "channel": sensor.config.channel,
                  "part_id": sensor.part_id, "event": event, **details}
        self.history.parent.mkdir(parents=True, exist_ok=True)
        with open(self.history, "a", encoding="utf-8", buffering=1) as f:
            f.write(json.dumps(record) + "\n")

    # ------------------------------------------------------------------ signal
    def feed(self, sensor_id: str, sample: Sample, now: float) -> None:
        s = self.sensors[sensor_id]
        s.samples = (s.samples + [sample])[-KEEP_SAMPLES:]
        s.last_rx = now

    def live(self, sensor_id: str, now: float) -> Live:
        s = self.sensors[sensor_id]
        if not s.config.installed:
            return Live("NOT_INSTALLED")
        if not s.samples or s.last_rx is None:
            return Live("NO_DATA")
        age_ms = int((now - s.last_rx) * 1000)
        if age_ms > STALE_MS:
            return Live("STALE", age_ms)
        sample = s.samples[-1]
        live = Live("LIVE", age_ms, sample, filtered_value(s.samples), stability(s.samples, self.stable_pct),
                    band_state(sample.raw_mean))
        if s.draft is not None and s.draft.valid():
            live.position, live.position_source = s.draft.position(sample.raw_mean), "PREVIEW"
        elif s.saved:
            live.position, live.position_source = s.saved.calibration().position(sample.raw_mean), "SAVED"
        return live

    # ------------------------------------------------------------------ requests
    def request(self, requester: str | None, request_id: int | None, command: str, sensor_id: str, arg: str,
                now: float) -> tuple[str, str]:
        """Execute one request once. Returns (result, message); result is OK, REFUSED or IGNORED.

        A request from the display carries its boot id and a request id that only increases; an id that
        is not above the last one executed for that boot is ignored (R30), never executed twice.
        """
        if requester is not None:
            if request_id is None or request_id <= self.last_request.get(requester, 0):
                return "IGNORED", "repeated or old request id; not executed"
            self.last_request[requester] = request_id
        sensor = self.sensors.get(sensor_id)
        if sensor is None:
            return "REFUSED", f"unknown sensor {sensor_id}"
        name = sensor.config.sensor_id.upper()
        handler = {"CAP": self._capture, "SAVE": self._save, "RESTART": self._restart, "CANCEL": self._cancel,
                   "CLEAR": self._clear, "PART": self._part}.get(command)
        if handler is None:
            return "REFUSED", f"unknown command {command}"
        if command in ("CAP", "SAVE", "RESTART") and not sensor.config.installed:
            return "REFUSED", f"{name} sensor is NOT INSTALLED; nothing captured"
        return handler(sensor, arg, now)

    def _capture(self, sensor: Sensor, arg: str, now: float) -> tuple[str, str]:
        point = POINT_CODES.get(arg)
        if point is None:
            return "REFUSED", f"unknown point {arg}"
        pname = POINT_NAMES[point]
        live = self.live(sensor.config.sensor_id, now)
        if live.data_state != "LIVE":
            return "REFUSED", f"{pname} not captured: no current reading ({live.data_state.replace('_', ' ')})"
        assert live.stab is not None and live.filtered is not None
        if not live.stab.stable:
            if live.stab.windows < FILTER_WINDOWS:
                return "REFUSED", f"{pname} not captured: not enough readings yet"
            return "REFUSED", (f"{pname} not captured: signal MOVING ({live.stab.means_peak_to_peak_pct:.2f} % in 0.5 s,"
                               f" limit {self.stable_pct:.2f} %). Hold still")
        band = band_state(live.filtered)
        if band != "OK" or live.band != "OK":
            return "REFUSED", f"{pname} not captured: signal {band if band != 'OK' else live.band}. Back off the end stop"
        if sensor.draft is None:
            sensor.draft = Calibration(points=dict(sensor.saved.points) if sensor.saved else {})
            sensor.draft_captures = dict(sensor.saved.captures) if sensor.saved else {}
        sensor.draft.points[point] = live.filtered
        sensor.draft_captures[point] = {"value": live.filtered, "at": _iso(self.clock()),
                                        "means_pp": live.stab.means_peak_to_peak, "raw_pp": live.stab.peak_to_peak}
        missing = [POINT_NAMES[p] for p in POINTS if p not in sensor.draft.points]
        tail = f"; next: {missing[0]}" if missing else ("; valid, tap SAVE" if sensor.draft.valid() else "; check validation")
        return "OK", f"Captured {pname} at {live.filtered}{tail}"

    def _save(self, sensor: Sensor, arg: str, now: float) -> tuple[str, str]:
        draft = sensor.draft
        if draft is None:
            return "REFUSED", "nothing to save: capture points first"
        failed = [r for r in draft.validate() if not r.passed]
        if failed:
            r = failed[0]
            return "REFUSED", f"not saved: {r.name} fails ({r.detail}); previous calibration kept"
        if sensor.part_id is None:
            return "REFUSED", "not saved: no sensor part recorded; use REPLACE SENSOR"
        if sensor.saved and sensor.saved.points == draft.points:
            sensor.draft, sensor.draft_captures = None, {}
            return "OK", f"no change from saved profile #{sensor.saved.profile_id}; draft closed"
        profile = Profile(self.next_profile_id, sensor.config.sensor_id, sensor.config.channel, sensor.part_id,
                          dict(draft.points), _iso(self.clock()), self.b1_fw, dict(sensor.draft_captures))
        previous = sensor.saved
        sensor.saved = profile
        self.next_profile_id += 1
        try:
            self._write()
        except OSError as exc:
            sensor.saved = previous
            return "REFUSED", f"not saved: file error {exc.strerror}; previous calibration kept"
        sensor.draft, sensor.draft_captures, sensor.load_error = None, {}, None
        self._event(sensor, "saved", profile=profile.to_json())
        return "OK", f"Saved profile #{profile.profile_id} for {sensor.config.sensor_id.upper()}"

    def _restart(self, sensor: Sensor, arg: str, now: float) -> tuple[str, str]:
        sensor.draft, sensor.draft_captures = Calibration(), {}
        kept = f"; saved profile #{sensor.saved.profile_id} stays active until a new one is saved" if sensor.saved else ""
        return "OK", f"Started over: no points captured{kept}"

    def _cancel(self, sensor: Sensor, arg: str, now: float) -> tuple[str, str]:
        if sensor.draft is None:
            return "OK", "no draft open"
        sensor.draft, sensor.draft_captures = None, {}
        return "OK", "Draft discarded; saved calibration unchanged" if sensor.saved else "Draft discarded"

    def _clear(self, sensor: Sensor, arg: str, now: float) -> tuple[str, str]:
        old = sensor.saved
        sensor.saved, sensor.draft, sensor.draft_captures, sensor.load_error = None, None, {}, None
        try:
            self._write()
        except OSError as exc:
            sensor.saved = old
            return "REFUSED", f"not cleared: file error {exc.strerror}"
        self._event(sensor, "cleared", profile_id=old.profile_id if old else None)
        return "OK", f"{sensor.config.sensor_id.upper()} calibration cleared" + (f" (profile #{old.profile_id})" if old else "")

    def _part(self, sensor: Sensor, arg: str, now: float) -> tuple[str, str]:
        if arg not in PARTS:
            return "REFUSED", f"unknown part {arg}"
        old_part, old = sensor.part_id, sensor.saved
        sensor.part_id = arg
        sensor.saved, sensor.draft, sensor.draft_captures, sensor.load_error = None, None, {}, None
        try:
            self._write()
        except OSError as exc:
            sensor.part_id, sensor.saved = old_part, old
            return "REFUSED", f"not changed: file error {exc.strerror}"
        self._event(sensor, "sensor_replaced", old_part=old_part, cleared_profile=old.profile_id if old else None)
        return "OK", f"{sensor.config.sensor_id.upper()} sensor set to {PARTS[arg]}; calibration cleared, calibrate it now"
