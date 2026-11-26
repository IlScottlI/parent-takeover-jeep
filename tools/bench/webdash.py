"""Local web dashboard for the bench bridge (Feature 006).

Serves the bench dashboard to browsers on the laptop and on a phone on the same local
network or hotspot, with no internet: every file it serves is in tools/bench/web/, and the
page's Content-Security-Policy forbids loading anything from another origin.

Browsers get live state by Server-Sent Events (GET /api/stream, ten snapshots a second) and
send requests by JSON POST. A request is never executed here: it is queued to the bridge's
main loop, which executes it with the same calibration service the CrowPanel uses, one at a
time, and answers it once. The only requests accepted are the calibration requests below; the
bridge has no write path to B1 and nothing here can command an actuator.

Calibration controls need a commissioning lease. A browser starts read-only; entering bench
commissioning mode takes the one lease, which binds requests to that browser and expires when
it stops sending keepalives. While a browser holds it, the CrowPanel and the terminal keys are
refused, and while the CrowPanel was used in the last 30 s no browser may take it.
"""

from __future__ import annotations

import json
import queue
import re
import secrets
import sys
import threading
import time
from dataclasses import dataclass
from http import HTTPStatus
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path

from benchmath import POINTS
from calservice import PARTS, CalibrationService

WEB_DIR = Path(__file__).resolve().parent / "web"
STATIC = {  # an explicit list: nothing outside it is ever served
    "/": ("index.html", "text/html; charset=utf-8"),
    "/index.html": ("index.html", "text/html; charset=utf-8"),
    "/app.js": ("app.js", "text/javascript; charset=utf-8"),
    "/app.css": ("app.css", "text/css; charset=utf-8"),
    "/manifest.webmanifest": ("manifest.webmanifest", "application/manifest+json"),
    "/icon.svg": ("icon.svg", "image/svg+xml"),
}
CSP = "default-src 'self'; connect-src 'self'; img-src 'self'; style-src 'self'; script-src 'self'; base-uri 'none'; form-action 'none'; frame-ancestors 'none'"
WEB_COMMANDS = {"CAP", "SAVE", "RESTART", "CANCEL", "CLEAR"}  # calibration only; nothing else is accepted
SENSORS = {"upper", "lower"}
ARGS = {"L", "C", "R", "-"}
MAX_BODY = 4096
MAX_STREAMS = 20
ANSWER_TIMEOUT_S = 3.0


# ---------------------------------------------------------------------------------------------------- lease
@dataclass
class Lease:
    client_id: str
    name: str
    token: str
    since: float
    last_seen: float
    last_request: float


class Commissioning:
    """Who may make calibration requests right now. Pure logic; the clock is passed in."""

    KEEPALIVE_S = 15.0  # a holder that sends no keepalive for this long loses the lease
    IDLE_S = 300.0  # a holder that makes no request for this long loses the lease
    PANEL_QUIET_S = 30.0  # after a CrowPanel or terminal request, no browser may take the lease for this long

    def __init__(self) -> None:
        self.lease: Lease | None = None
        self.local_last: float | None = None
        self.local_origin: str | None = None

    def expire(self, now: float) -> str | None:
        lease = self.lease
        if lease is None:
            return None
        if now - lease.last_seen > self.KEEPALIVE_S:
            self.lease = None
            return f"commissioning mode of {lease.name} ended: browser stopped responding"
        if now - lease.last_request > self.IDLE_S:
            self.lease = None
            return f"commissioning mode of {lease.name} ended: idle for {int(self.IDLE_S / 60)} min"
        return None

    def enter(self, client_id: str, name: str, now: float) -> tuple[bool, str, str | None]:
        self.expire(now)
        lease = self.lease
        if lease is not None and lease.client_id != client_id:
            return False, f"calibration controls are held by {lease.name} since {time.strftime('%H:%M:%S', time.localtime(lease.since))}", None
        if lease is not None:
            lease.last_seen = now
            return True, "already in bench commissioning mode", lease.token
        if self.local_last is not None and now - self.local_last < self.PANEL_QUIET_S:
            ago = int(now - self.local_last)
            return False, f"the {self.local_origin} was used for calibration {ago} s ago; try again in {int(self.PANEL_QUIET_S) - ago} s", None
        self.lease = Lease(client_id, name, secrets.token_hex(16), now, now, now)
        return True, f"{name} entered bench commissioning mode", self.lease.token

    def _holds(self, client_id: str, token: str | None) -> bool:
        return self.lease is not None and self.lease.client_id == client_id and token is not None and secrets.compare_digest(self.lease.token, token)

    def keepalive(self, client_id: str, token: str | None, now: float) -> bool:
        self.expire(now)
        if not self._holds(client_id, token):
            return False
        self.lease.last_seen = now
        return True

    def exit(self, client_id: str, token: str | None, now: float) -> bool:
        if not self._holds(client_id, token):
            return False
        self.lease = None
        return True

    def check_browser(self, client_id: str, token: str | None, now: float) -> tuple[bool, str]:
        self.expire(now)
        if not self._holds(client_id, token):
            if self.lease is not None:
                return False, f"read-only: calibration controls are held by {self.lease.name}"
            return False, "read-only: enter bench commissioning mode first"
        self.lease.last_seen = self.lease.last_request = now
        return True, ""

    def check_local(self, origin: str, now: float) -> tuple[bool, str]:
        """A request from the CrowPanel or the terminal keys."""
        self.expire(now)
        if self.lease is not None:
            return False, f"calibration controls are held by {self.lease.name} in a browser; exit commissioning mode there first"
        self.local_last, self.local_origin = now, origin
        return True, ""

    def public(self, now: float) -> dict:
        lease = self.lease
        return {
            "held": lease is not None,
            "holder": lease.name if lease else None,
            "holder_id": lease.client_id[:6] if lease else None,  # a short prefix, so a browser can tell it is the holder
            "since": lease.since if lease else None,
            "idle_s": round(now - lease.last_request) if lease else None,
            "local_origin": self.local_origin,
            "local_age_s": round(now - self.local_last) if self.local_last is not None else None,
            "panel_quiet_s": self.PANEL_QUIET_S,
        }


# ---------------------------------------------------------------------------------------------------- snapshot
def sensor_snapshot(svc: CalibrationService, sensor_id: str, now: float) -> dict:
    s = svc.sensors[sensor_id]
    c = s.config
    live = svc.live(sensor_id, now)
    smp, stab = live.sample, live.stab
    source, cal = s.rules_source()
    rules = [{"name": r.name, "passed": r.passed, "detail": r.detail} for r in cal.validate()] if cal is not None and cal.points else []
    return {
        "id": sensor_id, "title": c.title, "role": c.role, "channel": c.channel, "installed": c.installed,
        "not_installed_reason": c.not_installed_reason or None, "part_id": s.part_id, "part_label": PARTS.get(s.part_id or ""),
        "status": s.status, "load_error": s.load_error,
        "live": {
            "state": live.data_state, "age_ms": live.age_ms,
            "raw": smp.raw_mean if smp else None, "raw_min": smp.raw_min if smp else None, "raw_max": smp.raw_max if smp else None,
            "mv": smp.mv_mean if smp else None, "filtered": live.filtered,
            "stable": stab.stable if stab else None,
            "means_pp_pct": round(stab.means_peak_to_peak_pct, 2) if stab else None,
            "raw_pp_pct": round(stab.peak_to_peak_pct, 2) if stab else None,
            "band": live.band, "position": None if live.position is None else round(live.position, 1),
            "position_source": live.position_source,
        },
        "draft": {p: s.draft.points.get(p) for p in POINTS} if s.draft is not None else None,
        "saved": ({"profile_id": s.saved.profile_id, "points": dict(s.saved.points), "saved_at": s.saved.saved_at,
                   "part_id": s.saved.part_id} if s.saved else None),
        "rules_source": source, "rules": rules, "valid": bool(cal is not None and cal.valid()),
    }


def compare_snapshot(sensors: dict) -> dict:
    """Requested (upper) and actual (lower) from SAVED calibrations only, with the reason when either is missing."""

    def value(s: dict) -> tuple[float | None, str | None]:
        live = s["live"]
        if not s["installed"]:
            return None, "NOT INSTALLED"
        if live["state"] != "LIVE":
            return None, f"no current reading ({live['state'].replace('_', ' ')})"
        if live["position_source"] != "SAVED":
            return None, "calibration not saved yet" if live["position_source"] == "PREVIEW" else "NOT CALIBRATED"
        return live["position"], None

    req, req_why = value(sensors["upper"])
    act, act_why = value(sensors["lower"])
    error = round(req - act, 1) if req is not None and act is not None else None
    return {"requested": req, "requested_reason": req_why, "actual": act, "actual_reason": act_why, "error": error,
            "error_reason": None if error is not None else ("requested angle unavailable" if req is None else "actual angle unavailable"),
            "units": "percent of each sensor's calibrated range; not degrees"}


# ---------------------------------------------------------------------------------------------------- hub
class Hub:
    """Shared between the bridge's main loop (the only thread that touches the service) and the web threads."""

    def __init__(self) -> None:
        self.cond = threading.Condition()
        self.version = 0
        self.snapshot = "{}"
        self.requests: queue.Queue = queue.Queue()
        self.streams = 0
        self.closing = False

    def publish(self, snapshot: dict) -> None:
        data = json.dumps(snapshot, separators=(",", ":"))
        with self.cond:
            self.version += 1
            self.snapshot = data
            self.cond.notify_all()

    def wait(self, last_version: int, timeout: float) -> tuple[int, str | None]:
        with self.cond:
            if self.version == last_version and not self.closing:
                self.cond.wait(timeout)
            if self.version == last_version:
                return last_version, None
            return self.version, self.snapshot

    def submit(self, kind: str, payload: dict, timeout: float = ANSWER_TIMEOUT_S) -> dict:
        item = {"kind": kind, "payload": payload, "done": threading.Event(), "answer": None}
        self.requests.put(item)
        if not item["done"].wait(timeout):
            item["abandoned"] = True  # the main loop will not execute an item nobody waits for
            return {"result": "TIMEOUT", "message": "the bench service did not answer in time; check the values shown"}
        return item["answer"]

    def drain(self, handle, before_answering=None) -> None:
        """Execute every queued request in order, then call ``before_answering`` (the bridge publishes a
        fresh snapshot there), then release the answers: a browser never sees an answer before the state
        that answer produced."""
        done = []
        while True:
            try:
                item = self.requests.get_nowait()
            except queue.Empty:
                break
            if item.get("abandoned"):
                continue
            try:
                item["answer"] = handle(item["kind"], item["payload"])
            except Exception as exc:  # an answer must always come back; the bridge keeps running
                item["answer"] = {"result": "ERROR", "message": f"internal error: {type(exc).__name__}"}
            done.append(item)
        if done and before_answering is not None:
            before_answering()
        for item in done:
            item["done"].set()

    def close(self) -> None:
        with self.cond:
            self.closing = True
            self.cond.notify_all()


# ---------------------------------------------------------------------------------------------------- HTTP
_ID = re.compile(r"^[A-Za-z0-9_-]{6,40}$")


def _clean_name(value: object) -> str:
    text = re.sub(r"[^A-Za-z0-9 ._()-]", "", str(value or ""))[:24].strip()
    return text or "Browser"


def make_handler(hub: Hub):
    class Handler(BaseHTTPRequestHandler):
        server_version = "BenchDashboard/1"
        sys_version = ""

        def log_message(self, fmt, *args) -> None:  # quiet: the bridge logs requests itself
            return

        def _headers(self, status: int, ctype: str, length: int | None = None) -> None:
            self.send_response(status)
            self.send_header("Content-Type", ctype)
            self.send_header("Cache-Control", "no-store")
            self.send_header("X-Content-Type-Options", "nosniff")
            self.send_header("Content-Security-Policy", CSP)
            self.send_header("Referrer-Policy", "no-referrer")
            if length is not None:
                self.send_header("Content-Length", str(length))
            self.end_headers()

        def _json(self, status: int, obj: dict) -> None:
            body = json.dumps(obj).encode()
            self._headers(status, "application/json", len(body))
            self.wfile.write(body)

        def do_GET(self) -> None:
            path = self.path.split("?", 1)[0]
            if path == "/api/stream":
                return self._stream()
            if path == "/api/state":
                with hub.cond:
                    body = hub.snapshot.encode()
                self._headers(200, "application/json", len(body))
                self.wfile.write(body)
                return
            entry = STATIC.get(path)
            if entry is None:
                return self._json(404, {"error": "not found"})
            body = (WEB_DIR / entry[0]).read_bytes()
            self._headers(200, entry[1], len(body))
            self.wfile.write(body)

        def _stream(self) -> None:
            with hub.cond:
                if hub.streams >= MAX_STREAMS:
                    return self._json(503, {"error": "too many dashboard connections"})
                hub.streams += 1
            try:
                self._headers(200, "text/event-stream")
                self.wfile.write(b"retry: 1000\n\n")
                last = 0
                while not hub.closing:
                    last, data = hub.wait(last, 1.0)
                    self.wfile.write(f"data: {data}\n\n".encode() if data is not None else b": keepalive\n\n")
                    self.wfile.flush()
            except (BrokenPipeError, ConnectionResetError, TimeoutError, OSError):
                pass
            finally:
                with hub.cond:
                    hub.streams -= 1

        def do_POST(self) -> None:
            path = self.path.split("?", 1)[0]
            if path not in ("/api/request", "/api/commission"):
                return self._json(404, {"error": "not found"})
            if self.headers.get("Content-Type", "").split(";")[0].strip() != "application/json":
                return self._json(415, {"error": "JSON only"})
            try:
                length = int(self.headers.get("Content-Length", "0"))
            except ValueError:
                length = -1
            if not 0 < length <= MAX_BODY:
                return self._json(413, {"error": "body missing or too large"})
            try:
                body = json.loads(self.rfile.read(length))
            except (ValueError, UnicodeDecodeError):
                return self._json(400, {"error": "bad JSON"})
            if not isinstance(body, dict) or not _ID.match(str(body.get("client_id", ""))):
                return self._json(400, {"error": "client_id missing or malformed"})
            token = body.get("token")
            token = token if isinstance(token, str) and len(token) <= 64 else None
            if path == "/api/commission":
                action = body.get("action")
                if action not in ("enter", "exit", "keepalive"):
                    return self._json(400, {"error": "unknown action"})
                payload = {"client_id": body["client_id"], "name": _clean_name(body.get("name")), "action": action, "token": token}
                return self._json(200, hub.submit("commission", payload))
            command, sensor, arg, request_id = body.get("command"), body.get("sensor"), body.get("arg", "-"), body.get("request_id")
            if command not in WEB_COMMANDS:
                return self._json(400, {"result": "REFUSED", "message": f"not a calibration request: {str(command)[:20]}"})
            if sensor not in SENSORS or arg not in ARGS or not isinstance(request_id, int) or isinstance(request_id, bool) or request_id < 1:
                return self._json(400, {"result": "REFUSED", "message": "malformed request"})
            payload = {"client_id": body["client_id"], "token": token, "command": command, "sensor": sensor, "arg": arg,
                       "request_id": request_id, "name": _clean_name(body.get("name"))}
            return self._json(200, hub.submit("request", payload))

    return Handler


class DashboardServer(ThreadingHTTPServer):
    daemon_threads = True
    allow_reuse_address = True

    def handle_error(self, request, client_address):
        # A phone dropping an idle or preconnected socket is normal (TP-009); keep tracebacks for real errors.
        if isinstance(sys.exc_info()[1], (ConnectionResetError, BrokenPipeError, ConnectionAbortedError)):
            return
        super().handle_error(request, client_address)


def start(hub: Hub, bind: str, port: int) -> DashboardServer:
    server = DashboardServer((bind, port), make_handler(hub))
    threading.Thread(target=server.serve_forever, name="dashboard", daemon=True).start()
    return server
