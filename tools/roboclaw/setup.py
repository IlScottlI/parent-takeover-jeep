"""One-time RoboClaw setup over its USB port (Feature 010, S2 and E2).

Sets packet serial mode, address 0x80 and 115200 baud (config word 0x00A3, manual
Rev 6.0 p. 86), reads it back, and only if the read-back matches saves it to the
RoboClaw's flash (command 94, which resets the unit). Motors must be
disconnected. Without --write it only prints what it would do.

    ~/.venvs/powerwheels/bin/python tools/roboclaw/setup.py /dev/ttyACM0 --write

After the save the RoboClaw resets and its USB port re-enumerates; re-grant
access with setfacl and run probe.py to confirm the saved settings.
"""

from __future__ import annotations

import sys
import time

from probe import GET_CONFIG, crc16, decode_config, read_fixed, read_version

ADDRESS = 0x80
SET_CONFIG = 98
WRITE_NVM = 94
NVM_KEY = 0xE22EAB7A
ACK = b"\xff"

# Packet serial (0x0003) + 115200 baud (0x00A0) + address 0x80 (0x0000).
TARGET_CONFIG = 0x0003 | 0x00A0 | 0x0000


def packet(address: int, command: int, data: bytes) -> bytes:
    body = bytes([address, command]) + data
    return body + crc16(body).to_bytes(2, "big")


def write_command(port, address: int, command: int, data: bytes) -> bool:
    """Send a write-only command; the RoboClaw answers 0xFF only for a valid packet."""
    port.reset_input_buffer()
    port.write(packet(address, command, data))
    return port.read(1) == ACK


def read_config(port, address: int) -> int | None:
    reply = read_fixed(port, address, GET_CONFIG, 2)
    return None if reply is None else int.from_bytes(reply, "big")


def run(port, write: bool, say=print) -> int:
    version = read_version(port, ADDRESS)
    if version is None:
        say(f"no reply at 0x{ADDRESS:02X}; nothing written")
        return 1
    before = read_config(port, ADDRESS)
    say(f"version  {version}")
    say(f"before   0x{before:04X}" if before is not None else "before   no valid reply")
    say(f"target   0x{TARGET_CONFIG:04X}  {decode_config(TARGET_CONFIG)}")
    if not write:
        say("dry run: nothing written (pass --write)")
        return 0
    if before == TARGET_CONFIG:
        say("already set; nothing written")
        return 0
    if not write_command(port, ADDRESS, SET_CONFIG, TARGET_CONFIG.to_bytes(2, "big")):
        say("set config: no acknowledgement; nothing saved")
        return 1
    after = read_config(port, ADDRESS)
    say(f"readback 0x{after:04X}" if after is not None else "readback no valid reply")
    if after != TARGET_CONFIG:
        say("readback does not match; NOT saved to flash (power-cycle to discard)")
        return 1
    if not write_command(port, ADDRESS, WRITE_NVM, NVM_KEY.to_bytes(4, "big")):
        say("save to flash: no acknowledgement; check with probe.py after a power cycle")
        return 1
    say("saved to flash; the RoboClaw resets now and its USB port re-enumerates")
    return 0


def main(argv: list[str]) -> int:
    import serial  # pyserial, from ~/.venvs/powerwheels

    args = [a for a in argv[1:] if not a.startswith("--")]
    device = args[0] if args else "/dev/ttyACM0"
    with serial.Serial(device, 115200, timeout=0.5) as port:
        time.sleep(0.2)
        return run(port, write="--write" in argv)


if __name__ == "__main__":
    sys.exit(main(sys.argv))
