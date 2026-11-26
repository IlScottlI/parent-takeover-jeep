#!/usr/bin/env bash
# Flash B1 or the CrowPanel while they are plugged into the on-board host (Feature 010 D20), not this computer.
# Builds here with PlatformIO, copies the images to the host, and there: stops the bench service, writes the flash
# with the same esptool arguments PlatformIO uses (plus --no-stub: Debian's esptool has no stub flasher), and starts
# the service again.
#   bash tools/bench/flash_via_host.sh b1|crowpanel [host]
# host: the argument, else $PW_HOST, else jeep-bench.local. The login on the host is $PW_HOST_USER, else your own
# user name, or give user@host.
set -euo pipefail
cd "$(dirname "$0")/../.."
target="${1:?usage: flash_via_host.sh b1|crowpanel [host]}"
host="${2:-${PW_HOST:-jeep-bench.local}}"
[[ "$host" == *@* ]] || host="${PW_HOST_USER:-$USER}@$host"
case "$target" in
  b1) env=steer-loop; vidpid=1a86:7522 ;;
  crowpanel) env=bench-display; vidpid=1a86:7523 ;;
  *) echo "target must be b1 or crowpanel" >&2; exit 2 ;;
esac
pio="$HOME/.venvs/powerwheels/bin/pio"
"$pio" run -d "experiments/$env" -e "$env" | tail -1
build="experiments/$env/.pio/build/$env"
app0="$HOME/.platformio/packages/framework-arduinoespressif32/tools/partitions/boot_app0.bin"
rev="$(git log -1 --format=%h -- "experiments/$env")$(git diff --quiet HEAD -- "experiments/$env" || echo -dirty)"
ssh_opts=(-o BatchMode=yes -o ConnectTimeout=10 -o StrictHostKeyChecking=no -o UserKnownHostsFile=/dev/null)
tar -C "$build" -cf - bootloader.bin partitions.bin firmware.bin -C "$(dirname "$app0")" boot_app0.bin |
  ssh "${ssh_opts[@]}" "$host" "rm -rf /tmp/fw && mkdir /tmp/fw && tar -xf - -C /tmp/fw"
ssh "${ssh_opts[@]}" "$host" bash -s -- "$vidpid" "$rev" <<'REMOTE'
set -euo pipefail
vidpid="$1"; rev="$2"
port=""
for dev in /dev/ttyUSB*; do
  props="$(udevadm info -q property -n "$dev")"
  if grep -q "ID_VENDOR_ID=${vidpid%%:*}" <<<"$props" && grep -q "ID_MODEL_ID=${vidpid##*:}" <<<"$props"; then port="$dev"; fi
done
[[ -n "$port" ]] || { echo "board $vidpid not found on the host" >&2; exit 1; }
sudo systemctl stop powerwheels-bench
trap 'sudo systemctl start powerwheels-bench' EXIT
echo "flashing $rev to $port"
esptool --chip esp32s3 --port "$port" --no-stub --baud 460800 --before default_reset --after hard_reset write_flash -z \
  --flash_mode dio --flash_freq 80m --flash_size 16MB 0x0000 /tmp/fw/bootloader.bin 0x8000 /tmp/fw/partitions.bin \
  0xe000 /tmp/fw/boot_app0.bin 0x10000 /tmp/fw/firmware.bin 2>&1 | grep -E "Hash of data verified|Hard resetting|rror" || true
REMOTE
echo "done; the bench service on $host is running again"
