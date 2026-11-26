#!/usr/bin/env bash
# Resume the TP-003 bench: find B1 and the CrowPanel by their USB-serial chips,
# check access, and start the one-way bench bridge in this terminal.
# B1 (Lonely Binary, UART connector): CH340 1a86:7522. CrowPanel: CH340 1a86:7523.
# Run from the repository root:  bash tools/bench/resume_bench.sh [--log FILE]
set -euo pipefail
cd "$(dirname "${BASH_SOURCE[0]}")/../.."

port_for() {  # $1 = vendor:product
  local dev
  for dev in /dev/ttyUSB* /dev/ttyACM*; do
    [[ -e "$dev" ]] || continue
    local props
    props="$(udevadm info -q property -n "$dev" 2>/dev/null || true)"
    if grep -q "ID_VENDOR_ID=${1%%:*}" <<<"$props" && grep -q "ID_MODEL_ID=${1##*:}" <<<"$props"; then
      echo "$dev"; return 0
    fi
  done
  return 1
}

b1="$(port_for 1a86:7522)" || { echo "B1 not found: plug it into its UART connector (CH340)." >&2; exit 1; }
ic="$(port_for 1a86:7523)" || { echo "CrowPanel not found: plug in its USB cable." >&2; exit 1; }
echo "B1        $b1"
echo "CrowPanel $ic"

for dev in "$b1" "$ic"; do
  if [[ ! -r "$dev" || ! -w "$dev" ]]; then
    echo "No access to $dev. Run:  sudo setfacl -m u:$USER:rw $dev   (or install the udev rule in the TP-003 notes)" >&2
    exit 1
  fi
done

log="$HOME/bench-logs/$(date +%F)-tp003/bridge-$(date +%H%M%S).csv"
if [[ "${1:-}" == "--log" ]]; then log="${2:?--log needs a file}"; fi
mkdir -p "$(dirname "$log")"
echo "Log       $log"
echo "B1 restarts once when the bridge opens its port (RK19); that is expected."
exec "$HOME/.venvs/powerwheels/bin/python" tools/bench/bench_bridge.py --b1 "$b1" --display "$ic" --log "$log"
