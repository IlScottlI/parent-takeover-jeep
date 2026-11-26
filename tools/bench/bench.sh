#!/usr/bin/env bash
# Start, stop or check the bench service: the bench bridge, its calibration service, its link to
# B1's steering loop (Feature 007) and the local web dashboard (Features 005 and 006). Runs in the
# background; no terminal stays open.
#
#   bash tools/bench/bench.sh start     # (re)start: finds B1 and the CrowPanel, prints the dashboard addresses
#   bash tools/bench/bench.sh stop
#   bash tools/bench/bench.sh status    # running?, live summary, addresses
#   bash tools/bench/bench.sh urls
#   bash tools/bench/bench.sh servo     # instead of the bench service: the servo shaft test (TP-010 R4), B1 on
#                                       # servo-center; the CrowPanel's SERVO TEST tab. 'stop' stops either one.
#
# B1 (Lonely Binary, UART connector): CH340 1a86:7522. CrowPanel: CH340 1a86:7523.
# Bench only. The bridge sends B1 only the saved calibration, START (from the CrowPanel), HOLD, OFF
# and a heartbeat; stopping the service sends HOLD to a running loop, never toward center.
set -euo pipefail
cd "$(dirname "${BASH_SOURCE[0]}")/../.."

PORT="${BENCH_WEB_PORT:-8094}"
RUNDIR="$HOME/bench-logs"
PIDFILE="$RUNDIR/bench-bridge.pid"
SERVO_PIDFILE="$RUNDIR/servo-bench.pid"
PY="$HOME/.venvs/powerwheels/bin/python"
[[ -x "$PY" ]] || PY="$(command -v python3)"

port_for() {  # $1 = vendor:product -> a stable /dev/serial/by-path name when there is one
  local dev
  for dev in /dev/ttyUSB* /dev/ttyACM*; do
    [[ -e "$dev" ]] || continue
    local props
    props="$(udevadm info -q property -n "$dev" 2>/dev/null || true)"
    if grep -q "ID_VENDOR_ID=${1%%:*}" <<<"$props" && grep -q "ID_MODEL_ID=${1##*:}" <<<"$props"; then
      local link
      for link in /dev/serial/by-path/*; do
        [[ -e "$link" && "$(readlink -f "$link")" == "$dev" && "$link" != *usbv2* ]] && { echo "$link"; return 0; }
      done
      echo "$dev"; return 0
    fi
  done
  return 1
}

running_pid() {
  [[ -f "$PIDFILE" ]] || return 1
  local pid; pid="$(cat "$PIDFILE")"
  [[ -n "$pid" ]] && kill -0 "$pid" 2>/dev/null && grep -q bench_bridge "/proc/$pid/cmdline" 2>/dev/null && { echo "$pid"; return 0; }
  return 1
}

servo_pid() {
  [[ -f "$SERVO_PIDFILE" ]] || return 1
  local pid; pid="$(cat "$SERVO_PIDFILE")"
  [[ -n "$pid" ]] && kill -0 "$pid" 2>/dev/null && grep -q servo_bench "/proc/$pid/cmdline" 2>/dev/null && { echo "$pid"; return 0; }
  return 1
}

stop_servo() {
  local pid
  if pid="$(servo_pid)"; then
    kill "$pid"  # it sends OFF to B1 as it stops
    for _ in $(seq 1 50); do kill -0 "$pid" 2>/dev/null || break; sleep 0.1; done
    echo "Stopped servo test bridge (PID $pid)."
  fi
  rm -f "$SERVO_PIDFILE"
}

ports() {  # sets b1 and ic, or exits
  b1="$(port_for 1a86:7522)" || { echo "B1 not found: plug it into its UART connector (CH340)." >&2; exit 1; }
  ic="$(port_for 1a86:7523)" || { echo "CrowPanel not found: plug in its USB cable." >&2; exit 1; }
  for dev in "$b1" "$ic"; do
    if [[ ! -r "$dev" || ! -w "$dev" ]]; then
      echo "No access to $dev. Run once after plugging in:  sudo setfacl -m u:$USER:rw $(readlink -f "$dev")" >&2
      exit 1
    fi
  done
}

servo() {
  stop >/dev/null
  stop_servo >/dev/null
  local b1 ic
  ports
  local dir="$RUNDIR/$(date +%F)-servo-test"
  mkdir -p "$dir"
  local stamp; stamp="$(date +%H%M%S)"
  setsid nohup "$PY" tools/bench/servo_bench.py --b1 "$b1" --display "$ic" --log-dir "$dir" \
    >"$dir/servo-bench-$stamp.stdout" 2>&1 </dev/null &
  echo $! >"$SERVO_PIDFILE"
  sleep 1
  if ! servo_pid >/dev/null; then echo "The servo test bridge stopped at start; see $dir/servo-bench-$stamp.stdout" >&2; tail -5 "$dir/servo-bench-$stamp.stdout" >&2; exit 1; fi
  echo "Servo test bridge started (PID $(cat "$SERVO_PIDFILE")). B1 $b1, CrowPanel $ic."
  echo "Open the SERVO TEST tab on the CrowPanel. Logs: $dir/servo-test-*  (B1 restarts once when its port opens; expected)"
}

urls() {
  echo "Dashboard addresses (port $PORT):"
  echo "  this laptop:          http://localhost:$PORT"
  local name addr
  while read -r name _ addr _; do
    addr="${addr%%/*}"
    case "$name" in
      lo|docker*|br-*|veth*) continue ;;
      tailscale*) echo "  tailnet (needs internet on both): http://$addr:$PORT" ;;
      *) if [[ "$addr" == 10.42.0.1 ]]; then echo "  laptop hotspot (offline): http://$addr:$PORT"
         else echo "  local network $name:  http://$addr:$PORT"; fi ;;
    esac
  done < <(ip -4 -br addr show up 2>/dev/null)
  if systemctl is-active --quiet ufw 2>/dev/null; then
    echo "The firewall (ufw) is on. If a phone cannot connect, allow the port once (see TP-009):"
    echo "  sudo ufw allow from 10.42.0.0/24 to any port $PORT proto tcp"
    local net
    for net in $(ip -4 route show scope link 2>/dev/null | awk '$3 !~ /^(docker|br-|veth|tailscale)/ && $1 ~ /\// && $1 != "10.42.0.0/24" {print $1}'); do
      echo "  sudo ufw allow from $net to any port $PORT proto tcp"
    done
  fi
}

UNIT=powerwheels-bench  # the on-board host's start-at-boot service (systemd/powerwheels-bench.service)
has_unit() { [[ -f "/etc/systemd/system/$UNIT.service" ]]; }

stop() {
  local pid
  if has_unit && systemctl is-active --quiet "$UNIT"; then  # on the Jeep: systemd owns the service
    sudo systemctl stop "$UNIT" && echo "Stopped bench service ($UNIT)."
    stop_servo
    return 0
  fi
  if pid="$(running_pid)"; then
    kill "$pid"
    for _ in $(seq 1 50); do kill -0 "$pid" 2>/dev/null || break; sleep 0.1; done
    echo "Stopped bench service (PID $pid)."
  else
    echo "Bench service not running."
  fi
  rm -f "$PIDFILE"
  stop_servo
}

# The on-board host (Feature 010 D20): run in the foreground for systemd. Waits for B1 and the CrowPanel to appear,
# then replaces itself with the bench service, so systemd sees it exit and restarts it.
run() {
  local b1 ic
  until b1="$(port_for 1a86:7522)" && ic="$(port_for 1a86:7523)" && [[ -r "$b1" && -w "$b1" && -r "$ic" && -w "$ic" ]]; do
    sleep 2
  done
  local dir="$RUNDIR/$(date +%F)-bench"
  mkdir -p "$dir"
  local stamp; stamp="$(date +%H%M%S)"
  echo "B1 $b1, CrowPanel $ic; logs $dir/bridge-$stamp.*"
  exec "$PY" tools/bench/bench_bridge.py --b1 "$b1" --display "$ic" --headless --web-port "$PORT" \
    --log "$dir/bridge-$stamp.csv"
}

start() {
  if has_unit; then  # on the Jeep: systemd owns the service
    sudo systemctl start "$UNIT" && echo "Bench service started ($UNIT)."
    return 0
  fi
  stop >/dev/null
  local b1 ic
  ports
  local dir="$RUNDIR/$(date +%F)-bench"
  mkdir -p "$dir"
  local stamp; stamp="$(date +%H%M%S)"
  setsid nohup "$PY" tools/bench/bench_bridge.py --b1 "$b1" --display "$ic" --headless --web-port "$PORT" \
    --log "$dir/bridge-$stamp.csv" >"$dir/bridge-$stamp.stdout" 2>&1 </dev/null &
  echo $! >"$PIDFILE"
  for _ in $(seq 1 80); do
    if curl -fs "http://127.0.0.1:$PORT/api/state" 2>/dev/null | grep -q '"sensors"'; then break; fi
    if ! running_pid >/dev/null; then echo "The bench service stopped at start; see $dir/bridge-$stamp.stdout" >&2; tail -5 "$dir/bridge-$stamp.stdout" >&2; exit 1; fi
    sleep 0.1
  done
  echo "Bench service started (PID $(cat "$PIDFILE")). B1 $b1, CrowPanel $ic."
  echo "Logs: $dir/bridge-$stamp.*  (B1 restarts once when its port opens; expected)"
  urls
}

status() {
  local pid
  if pid="$(running_pid)"; then
    echo "Bench service running (PID $pid)."
    curl -fs "http://127.0.0.1:$PORT/api/state" | "$PY" -c '
import json, sys
s = json.load(sys.stdin)
u = s["sensors"]["upper"]
l = u["live"]
pos = "--" if l["position"] is None else "%+.1f %% (%s)" % (l["position"], l["position_source"])
print("  upper: %s, %s, raw %s, position %s" % (u["status"], l["state"], l["raw"], pos))
print("  lower: %s" % s["sensors"]["lower"]["status"])
for m in s["modules"]:
    print("  %s: %s" % (m["id"], m["state"]))
lp = s.get("loop") or {}
if lp.get("link") == "LIVE":
    print("  steering loop: %s %s, pulse %s us, calibration in B1 %s (saved %s)" % (lp["state"], lp["reason"], lp["pulse_us"] if lp["pulse_us"] is not None else "-", lp["b1_calibration"], lp["saved_calibration"]))
else:
    print("  steering loop: %s" % lp.get("link", "unknown"))
if lp.get("note"):
    print("  " + lp["note"])
c = s["commission"]
print("  calibration controls: " + ("held by %s" % c["holder"] if c["held"] else "free (browsers read-only)"))
' || echo "  (dashboard not answering on port $PORT)"
  elif pid="$(servo_pid)"; then
    echo "Servo test bridge running (PID $pid); the bench service is not. Last events:"
    tail -3 "$(ls -t "$RUNDIR"/*-servo-test/servo-test-*-events.log 2>/dev/null | head -1)" 2>/dev/null | sed 's/^/  /'
    return 0
  else
    echo "Bench service not running. Start it with: bash tools/bench/bench.sh start"
  fi
  urls
}

pin_reset() {  # Feature 010 D19: clear the CrowPanel's parent PIN over its USB cable
  local was_running="" ic
  { running_pid >/dev/null || { has_unit && systemctl is-active --quiet "$UNIT"; }; } && was_running=1
  [[ -n "$was_running" ]] && stop
  ic="$(port_for 1a86:7523)" || { echo "CrowPanel (1a86:7523) not found on USB" >&2; return 1; }
  "$PY" - "$ic" <<'PYEOF'
import sys, time
import serial
sys.path.insert(0, sys.path[0] or ".")
s = serial.Serial()
s.port, s.baudrate, s.timeout = sys.argv[1], 115200, 0.2
s.dtr = False  # as the bench service opens it: no reset
s.rts = False
s.open()
time.sleep(2.0)  # in case opening the port restarted the panel
body = "Z,PINRESET"
cs = 0
for ch in body.encode():
    cs ^= ch
for _ in range(3):
    s.write(f"{body}*{cs:02X}\n".encode())
    time.sleep(0.3)
seen = b""
end = time.time() + 2
while time.time() < end:
    seen += s.read(4096)
s.close()
print("parent PIN cleared" if b"parent PIN cleared" in seen else "sent the PIN reset (no confirmation seen; check the panel)")
PYEOF
  [[ -n "$was_running" ]] && start
  return 0
}

case "${1:-status}" in
  run) run ;;
  pin-reset) pin_reset ;;
  start) start ;;
  stop) stop ;;
  status) status ;;
  urls) urls ;;
  servo) servo ;;
  *) echo "usage: $0 start|stop|status|urls|servo|pin-reset|run" >&2; exit 2 ;;
esac
