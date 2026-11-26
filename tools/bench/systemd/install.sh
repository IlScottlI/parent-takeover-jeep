#!/usr/bin/env bash
# Installs the on-board bench service and the udev rules (Feature 010 D20). Run on the Jeep's host:
#   sudo bash tools/bench/systemd/install.sh
set -euo pipefail
here="$(cd "$(dirname "$0")" && pwd)"
repo="$(cd "$here/../../.." && pwd)"
user="${SUDO_USER:-$(stat -c %U "$repo")}"  # the service runs as the account that owns the checkout, never root
[[ "$user" != root ]] || { echo "run with sudo from the account that owns the checkout" >&2; exit 1; }
sed -e "s|@USER@|$user|" -e "s|@REPO@|$repo|" "$here/powerwheels-bench.service" >/etc/systemd/system/powerwheels-bench.service
chmod 0644 /etc/systemd/system/powerwheels-bench.service
bash "$repo/tools/udev/install.sh"
systemctl daemon-reload
systemctl enable --now powerwheels-bench.service
systemctl --no-pager --lines=3 status powerwheels-bench.service || true
