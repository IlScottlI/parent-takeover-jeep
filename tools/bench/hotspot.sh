#!/usr/bin/env bash
# A Wi-Fi hotspot from this laptop, so a phone can open the bench dashboard with no internet
# and no other network (Feature 006). The laptop is always 10.42.0.1 on it, so the address
# never changes: http://10.42.0.1:8094
#
#   bash tools/bench/hotspot.sh up       # start the hotspot; prints the network name and password
#   bash tools/bench/hotspot.sh down     # stop it and reconnect the laptop's usual Wi-Fi
#   bash tools/bench/hotspot.sh status
#
# While the hotspot is up, the laptop's Wi-Fi is the hotspot: it leaves its usual Wi-Fi network,
# so the laptop has no internet and no tailnet over Wi-Fi until 'down'. The password is generated
# once and kept outside the repository in ~/.config/powerwheels-bench/hotspot.env (mode 600).
set -euo pipefail

CONF_DIR="$HOME/.config/powerwheels-bench"
CONF="$CONF_DIR/hotspot.env"
CON="pw-bench-hotspot"
PORT="${BENCH_WEB_PORT:-8094}"

wifi_dev() { nmcli -t -f DEVICE,TYPE device | awk -F: '$2=="wifi"{print $1; exit}'; }

config() {
  mkdir -p "$CONF_DIR"
  if [[ ! -f "$CONF" ]]; then
    umask 077
    local pass; pass="$(tr -dc 'A-Za-z0-9' </dev/urandom | head -c 16)"
    printf 'SSID=PW-BENCH\nPASSWORD=%s\n' "$pass" >"$CONF"
  fi
  # shellcheck disable=SC1090
  source "$CONF"
}

up() {
  config
  local dev; dev="$(wifi_dev)"
  [[ -n "$dev" ]] || { echo "No Wi-Fi device found." >&2; exit 1; }
  local current; current="$(nmcli -t -f NAME,DEVICE connection show --active | awk -F: -v d="$dev" '$2==d{print $1; exit}')"
  if [[ -n "$current" && "$current" != "$CON" ]]; then echo "$current" >"$CONF_DIR/previous-wifi"; fi
  nmcli device wifi hotspot ifname "$dev" con-name "$CON" ssid "$SSID" band bg password "$PASSWORD" >/dev/null
  echo "Hotspot up on $dev."
  echo "  Wi-Fi network:  $SSID"
  echo "  Password:       $PASSWORD"
  echo "  Dashboard:      http://10.42.0.1:$PORT"
  echo "The laptop has left '${current:-its Wi-Fi}' until: bash tools/bench/hotspot.sh down"
}

down() {
  if nmcli -t -f NAME connection show --active | grep -qx "$CON"; then
    nmcli connection down "$CON" >/dev/null
    echo "Hotspot stopped."
  else
    echo "Hotspot was not running."
  fi
  if [[ -f "$CONF_DIR/previous-wifi" ]]; then
    local prev; prev="$(cat "$CONF_DIR/previous-wifi")"
    nmcli connection up "$prev" >/dev/null && echo "Reconnected to '$prev'." || echo "Could not reconnect '$prev'; choose it in the Wi-Fi menu."
  fi
}

status() {
  if nmcli -t -f NAME connection show --active | grep -qx "$CON"; then
    config
    echo "Hotspot up: network $SSID, dashboard http://10.42.0.1:$PORT"
  else
    echo "Hotspot not running."
  fi
}

case "${1:-status}" in
  up) up ;;
  down) down ;;
  status) status ;;
  *) echo "usage: $0 up|down|status" >&2; exit 2 ;;
esac
