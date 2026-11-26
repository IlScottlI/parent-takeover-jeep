#!/usr/bin/env bash
# Install the bench udev rules so B1, the CrowPanel and the RoboClaw need no setfacl after a replug.
# Run once:  sudo bash tools/udev/install.sh   then unplug and replug each board.
set -euo pipefail
here="$(cd "$(dirname "$0")" && pwd)"
install -m 0644 "$here"/70-powerwheels-*.rules /etc/udev/rules.d/
udevadm control --reload-rules
udevadm trigger --subsystem-match=tty
echo "installed: $(ls /etc/udev/rules.d/70-powerwheels-*.rules | xargs -n1 basename | tr '\n' ' ')"
