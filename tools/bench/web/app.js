// Bench dashboard (Feature 006). Read-only by default; calibration requests only after the
// person deliberately enters bench commissioning mode. Every request goes to the bench
// service on the laptop, which decides and answers; nothing here talks to B1 or any actuator.
"use strict";

const STALE_MS = 1500;
const KEEPALIVE_MS = 5000;
const POINT_NAMES = { L: "FULL LEFT", C: "CENTER", R: "FULL RIGHT" };
const POINT_KEYS = { L: "left", C: "center", R: "right" };

const clientId = (() => {
  const a = new Uint8Array(12);
  crypto.getRandomValues(a);
  return Array.from(a, (b) => b.toString(16).padStart(2, "0")).join("");
})(); // new for every page load: a reload must re-enter commissioning mode deliberately
let token = null;
let requestId = 0;
let inFlight = false;
let selected = "upper";
let state = null;
let lastMessage = 0;
let flash = null; // { point, ok, until }

const $ = (id) => document.getElementById(id);
const store = {
  get(k) { try { return localStorage.getItem(k); } catch (e) { return null; } },
  set(k, v) { try { localStorage.setItem(k, v); } catch (e) { /* private mode: fine */ } },
};
function deviceName() {
  const v = ($("devName").value || "").trim();
  return v || (/Android/i.test(navigator.userAgent) ? "Android phone" : "Laptop browser");
}
$("devName").value = store.get("benchDeviceName") || (/Android/i.test(navigator.userAgent) ? "Android phone" : "Laptop browser");
$("devName").addEventListener("change", () => store.set("benchDeviceName", deviceName()));

function fmtPos(v) { return v === null || v === undefined ? "--" : (v >= 0 ? "+" : "") + v.toFixed(1) + " %"; }
function setText(id, text, cls) { const el = $(id); el.textContent = text; if (cls !== undefined) el.className = cls; }
function setFill(id, pos, kind) {
  const el = $(id);
  if (pos === null || pos === undefined) { el.style.width = "0"; return; }
  const p = Math.max(-100, Math.min(100, pos));
  el.style.left = (p < 0 ? 50 + p / 2 : 50) + "%";
  el.style.width = Math.abs(p) / 2 + "%";
  el.className = "fill " + (Math.abs(pos) > 100 ? "beyond" : kind === "PREVIEW" ? "preview" : kind === "act" ? "act" : "");
}

async function post(path, body) {
  const ctl = new AbortController();
  const timer = setTimeout(() => ctl.abort(), 4000);
  try {
    const r = await fetch(path, { method: "POST", headers: { "Content-Type": "application/json" },
      body: JSON.stringify(Object.assign({ client_id: clientId, name: deviceName(), token }, body)), signal: ctl.signal });
    return await r.json();
  } catch (e) {
    return { result: "NO ANSWER", message: "no answer from the bench service; check the values shown before continuing" };
  } finally { clearTimeout(timer); }
}

function feedback(text, cls) { setText("c-feedback", text, "feedback " + cls); }

async function request(command, arg, label, point) {
  if (!token) { feedback("Read-only: enter bench commissioning mode first.", "warn"); return; }
  if (inFlight) { feedback("Still waiting for the answer to the previous request.", "warn"); return; }
  inFlight = true;
  render();
  requestId += 1;
  feedback("Sent: " + label + " (" + selected + " sensor). Waiting for the bench service...", "info");
  const a = await post("/api/request", { request_id: requestId, command, sensor: selected, arg });
  inFlight = false;
  const ok = a.result === "OK";
  feedback((ok ? "Done: " : a.result + ": ") + a.message, ok ? "ok" : a.result === "REFUSED" ? "warn" : "bad");
  if (point) flash = { point, ok, until: Date.now() + 1500 };
  if (/read-only/.test(a.message || "")) token = null;
  render();
}

async function toggleMode() {
  if (token) {
    await post("/api/commission", { action: "exit" });
    token = null;
    feedback("Read-only again.", "dimtext");
  } else {
    const ok = window.confirm("Enter BENCH COMMISSIONING mode?\n\nBench only: no actuators are connected and nothing here can move the steering. " +
      "Calibration requests from this device will be accepted; the CrowPanel and other browsers become read-only until you exit.");
    if (!ok) return;
    const a = await post("/api/commission", { action: "enter" });
    if (a.result === "OK" && a.token) { token = a.token; feedback(a.message, "ok"); } else { feedback("Not entered: " + a.message, "warn"); }
  }
  render();
}

setInterval(async () => {
  if (!token) return;
  const a = await post("/api/commission", { action: "keepalive" });
  if (a.result === "LOST") { token = null; feedback("Commissioning mode has ended: " + a.message, "warn"); render(); }
}, KEEPALIVE_MS);

$("modeBtn").addEventListener("click", toggleMode);
document.querySelectorAll(".segbtn").forEach((b) => b.addEventListener("click", () => {
  selected = b.dataset.sensor;
  document.querySelectorAll(".segbtn").forEach((x) => x.classList.toggle("on", x === b));
  render();
}));
document.querySelectorAll(".cap").forEach((b) => b.addEventListener("click", () =>
  request("CAP", b.dataset.point, "capture " + POINT_NAMES[b.dataset.point], b.dataset.point)));
document.querySelectorAll(".actions .btn").forEach((b) => b.addEventListener("click", () => {
  const cmd = b.dataset.cmd;
  if (cmd === "CLEAR" && !window.confirm("Clear the " + selected.toUpperCase() + " sensor's saved calibration? Its position shows NOT CALIBRATED until a new one is saved. The other sensor is not affected.")) return;
  request(cmd, "-", b.textContent.toLowerCase(), null);
}));

// ------------------------------------------------------------------ live state
let es = null;
function connect() {
  es = new EventSource("/api/stream");
  es.onmessage = (ev) => { try { state = JSON.parse(ev.data); lastMessage = Date.now(); render(); } catch (e) { /* ignore a bad frame */ } };
  es.onerror = () => { /* EventSource reconnects by itself; staleness is shown by the timer below */ };
}
connect();
setInterval(() => { if (Date.now() - lastMessage > STALE_MS) render(); }, 250);

function statusText(s) {
  return { SAVED: ["CALIBRATED (SAVED)", "ok"], SAVED_DRAFT: ["RECALIBRATING", "info"], DRAFT: ["CALIBRATING", "info"],
    UNCALIBRATED: ["NOT CALIBRATED", "warn"], NOT_INSTALLED: ["NOT INSTALLED", "dimtext"], LOAD_ERROR: ["SAVED DATA REJECTED", "bad"] }[s] || [s, "dimtext"];
}

function renderSensor(prefix, s, live) {
  const [st, cls] = statusText(s.status);
  setText(prefix + "-status", st + (s.saved && s.status === "SAVED" ? " #" + s.saved.profile_id : ""), "status " + cls);
  const L = s.live;
  const has = live && L.state === "LIVE";
  setText(prefix + "-pos", has ? fmtPos(L.position) : "--", "pos live-value" + (prefix === "l" ? " small" : "") + (has && L.position !== null ? "" : " dimtext"));
  let src = "";
  if (!live) src = "NO CONNECTION";
  else if (!s.installed) src = s.not_installed_reason || "NOT INSTALLED";
  else if (L.state !== "LIVE") src = "NO CURRENT READING (" + L.state.replace("_", " ") + ")";
  else if (L.position === null) src = "NOT CALIBRATED";
  else src = Math.abs(L.position) > 100 ? "BEYOND CAPTURED RANGE" : L.position_source === "PREVIEW" ? "PREVIEW, not saved" : "saved calibration";
  setText(prefix + "-src", src, "pos-src " + (!has ? "warn" : L.position_source === "PREVIEW" ? "info" : L.position !== null && Math.abs(L.position) > 100 ? "bad" : "dimtext"));
  const prof = s.saved ? "profile #" + s.saved.profile_id + ", saved " + s.saved.saved_at.slice(0, 16).replace("T", " ") : "no saved calibration";
  setText(prefix + "-ident", [s.channel, s.installed ? (s.part_label || "no part recorded") : "not installed", prof].join(" · ") + (s.load_error ? " · " + s.load_error : ""));
  if (prefix !== "u") return;
  setFill("u-fill", has ? L.position : null, L.position_source);
  setText("u-raw", has ? String(L.raw) : "--", "live-value");
  setText("u-mv", has ? L.mv + " mV" : "--", "live-value");
  setText("u-filt", has ? String(L.filtered) : "--", "live-value");
  setText("u-stab", has ? (L.stable ? "STABLE" : "MOVING " + L.means_pp_pct.toFixed(2) + " %") : "--", "live-value " + (has ? (L.stable ? "ok" : "warn") : ""));
  setText("u-band", has ? L.band : (live ? L.state.replace("_", " ") : "--"), "live-value " + (has ? (L.band === "OK" ? "ok" : "bad") : "bad"));
  setText("u-noise", has ? L.raw_pp_pct.toFixed(2) + " %" : "--", "live-value");
}

function renderCalibration(live) {
  const s = state.sensors[selected];
  const L = s.live;
  const draft = s.draft;
  const isDraft = draft !== null;
  const c = state.commission;
  const mine = token !== null;
  const usable = mine && live && !inFlight;
  setText("c-who", mine ? "Bench commissioning mode: this device (" + deviceName() + ")" :
    c.held ? "Read-only. Controls held by " + c.holder : "Read-only", mine ? "sub ok" : "sub");
  $("c-ro").hidden = mine;
  // guidance
  let g, gc = "guide";
  const missing = isDraft ? ["L", "C", "R"].find((p) => draft[POINT_KEYS[p]] === null) : (s.saved ? null : "L");
  if (!live) { g = "No connection to the bench service: nothing can be captured."; gc += " bad"; }
  else if (!s.installed) { g = "Not installed: " + (s.not_installed_reason || "") + ". Nothing to calibrate."; gc += " dimtext"; }
  else if (L.state !== "LIVE") { g = "No current reading from B1: captures are refused."; gc += " bad"; }
  else if (!isDraft && s.saved) { g = "Calibrated. Turn through the range to check -100 / 0 / +100. Capture one point again to change it, or START OVER."; gc += " ok"; }
  else if (missing) {
    const step = { L: 1, C: 2, R: 3 }[missing];
    g = "Step " + step + " of 3: turn to " + POINT_NAMES[missing] + (missing === "C" ? "" : " (near, not against, the end stop)") +
      " and hold still until STABLE, then tap " + POINT_NAMES[missing] + "." + (!L.stable ? "  Now: MOVING." : L.band !== "OK" ? "  Now: SATURATED, back off." : "");
  } else if (s.valid) { g = "All three points pass validation. Check the preview, then SAVE CALIBRATION."; gc += " ok"; }
  else { g = "Validation fails (below). Recapture the wrong point, or START OVER."; gc += " bad"; }
  setText("c-guide", g, gc);
  // capture buttons
  document.querySelectorAll(".cap").forEach((b) => {
    const p = b.dataset.point, key = POINT_KEYS[p];
    const d = isDraft ? draft[key] : null;
    const sv = s.saved ? s.saved.points[key] : null;
    let text = s.installed ? "not captured" : "not installed", cls = "cap";
    if (d !== null && d !== undefined) { text = d + (sv !== null && sv !== d ? " (new)" : sv !== null ? " (as saved)" : ""); cls += " draft"; }
    else if (!isDraft && sv !== null) { text = sv + " saved"; cls += " saved"; }
    if (isDraft && p === missing) cls += " next";
    if (flash && flash.point === p && Date.now() < flash.until) cls += flash.ok ? " flash-ok" : " flash-no";
    b.className = cls;
    $("cap-" + p).textContent = text;
    b.disabled = !usable;
  });
  // validation
  const ul = $("c-rules");
  ul.textContent = "";
  if (!s.rules.length || s.rules.length === 1) {
    const li = document.createElement("li");
    const n = isDraft ? Object.values(draft).filter((v) => v !== null).length : s.saved ? 3 : 0;
    li.textContent = "Validation needs all three points (" + n + " of 3).";
    li.className = "dimtext";
    ul.appendChild(li);
  } else {
    s.rules.filter((r) => r.name !== "all points").forEach((r) => {
      const li = document.createElement("li");
      const name = { order: "Order", span: "Range", "center margin": "Separation" }[r.name] || r.name;
      li.textContent = (s.rules_source === "DRAFT" ? "Draft " : "Saved ") + name + ": " + (r.passed ? "✓ " : "✗ ") + r.detail;
      li.className = r.passed ? "ok" : "bad";
      ul.appendChild(li);
    });
  }
  document.querySelectorAll(".actions .btn").forEach((b) => {
    const cmd = b.dataset.cmd;
    b.disabled = !usable || (cmd === "SAVE" && !(isDraft && s.valid)) || (cmd === "CANCEL" && !isDraft) || (cmd === "CLEAR" && !s.saved);
    if (cmd === "SAVE") b.classList.toggle("ready", isDraft && s.valid);
  });
}

function renderCompare(live) {
  const c = state.compare;
  setText("cmp-req", live ? fmtPos(c.requested) : "--", "v live-value");
  setText("cmp-act", live ? fmtPos(c.actual) : "--", "v live-value");
  setText("cmp-err", live && c.error !== null ? (c.error >= 0 ? "+" : "") + c.error.toFixed(1) + " pts" : "--", "v live-value");
  setText("cmp-req-why", live ? (c.requested_reason || "") : "no connection");
  setText("cmp-act-why", live ? (c.actual_reason || "") : "no connection");
  setText("cmp-err-why", live ? (c.error_reason || "percentage points of calibrated range") : "no connection");
  setFill("cmp-req-fill", live ? c.requested : null, "req");
  setFill("cmp-act-fill", live ? c.actual : null, "act");
}

function renderModules(live) {
  const box = $("modules");
  box.textContent = "";
  for (const m of state.modules) {
    const div = document.createElement("div");
    div.className = "mod";
    const b = document.createElement("b");
    b.textContent = m.name + ": ";
    const st = document.createElement("span");
    st.textContent = live ? m.state.replace("_", " ") : "UNKNOWN (no connection)";
    st.className = !live ? "bad" : m.state === "ONLINE" ? "ok" : m.state === "NOT_INSTALLED" ? "dimtext" : "warn";
    b.appendChild(st);
    div.appendChild(b);
    const parts = [];
    const add = (k, v, unit) => { if (v !== null && v !== undefined && v !== "") parts.push(k + " " + v + (unit || "")); };
    add("fw", m.fw); add("uptime", m.uptime_s, " s"); add("age", m.age_ms, " ms"); add("rate", m.rate_hz, " Hz");
    add("errors", m.errors); add("restarts", m.restarts); add("reset", m.reset); add("heartbeat age", m.heartbeat_age_ms, " ms");
    add("boot", m.boot); add("touch", m.touch); add("screen", m.screen); add("bad lines", m.bad_lines);
    add("display lines/s", m.display_lines_per_s); add("display port errors", m.display_port_errors); add("browsers", m.browsers);
    const p = document.createElement("div");
    p.className = "dimtext";
    p.textContent = parts.join(" · ") || (m.state === "NOT_INSTALLED" ? "not part of this bench" : "");
    div.appendChild(p);
    box.appendChild(div);
  }
}

function renderActivity() {
  const ol = $("activity");
  ol.textContent = "";
  for (const a of state.activity.slice().reverse()) {
    const li = document.createElement("li");
    const t = new Date(a.at * 1000).toLocaleTimeString();
    li.textContent = t + " · " + a.origin + " · " + a.what + " → " + a.result + ": " + a.message;
    li.className = a.result === "OK" ? "" : "warn";
    ol.appendChild(li);
  }
}

function render() {
  const live = state !== null && Date.now() - lastMessage <= STALE_MS;
  document.body.classList.toggle("stale", !live);
  $("lost").hidden = live || state === null;
  const link = $("link");
  if (state === null) { link.textContent = "CONNECTING"; link.className = "chip dim"; }
  else if (!live) { link.textContent = "NO DATA - SERVICE"; link.className = "chip bad"; }
  else if (state.sensors.upper.live.state !== "LIVE") { link.textContent = "NO DATA - B1"; link.className = "chip warn"; }
  else { link.textContent = "LIVE"; link.className = "chip ok"; }
  if (state === null) return;
  const c = state.commission;
  const mode = $("mode"), btn = $("modeBtn");
  if (token) { mode.textContent = "COMMISSIONING (this device)"; mode.className = "chip info"; btn.textContent = "Exit commissioning"; btn.className = "btn small exit"; }
  else { mode.textContent = c.held ? "READ-ONLY · held by " + c.holder : "READ-ONLY"; mode.className = "chip dim"; btn.textContent = "Enter bench commissioning"; btn.className = "btn small"; }
  btn.disabled = !live && !token;
  renderSensor("u", state.sensors.upper, live);
  renderSensor("l", state.sensors.lower, live);
  renderCalibration(live);
  renderCompare(live);
  renderModules(live);
  renderActivity();
  setText("foot-info", "Bench service " + state.revision + " · " + (live ? "updated " + new Date(state.server_time * 1000).toLocaleTimeString() : "not updating"));
}
