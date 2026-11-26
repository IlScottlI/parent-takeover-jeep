"""Read-only RoboClaw probe over its USB port (Feature 010, E2 first half).

Sends only read commands: firmware version (21), main battery voltage (24) and
the configuration word (99). It never writes a setting, never saves to the
RoboClaw's memory and never commands a motor. Run it with the motors
disconnected:

    ~/.venvs/powerwheels/bin/python tools/roboclaw/probe.py [/dev/ttyACM0]

The RoboClaw's USB port is a virtual serial port, so the baud rate set here does
not matter; the packet address does, so addresses 0x80 to 0x87 are tried in turn.
"""

from __future__ import annotations

import sys
import time

GET_VERSION = 21
GET_MAIN_BATTERY = 24
GET_CONFIG = 99

# Configuration word fields (manual Rev 6.0, command 98/99). Printed as a guess
# next to the raw hex; the raw value is the evidence.
MODES = {0: "RC", 1: "analog", 2: "simple serial", 3: "packet serial"}
BAUDS = {0: 2400, 1: 9600, 2: 19200, 3: 38400, 4: 57600, 5: 115200, 6: 230400, 7: 460800}


def crc16(data: bytes, crc: int = 0) -> int:
    """CRC-16/XMODEM (poly 0x1021, init 0), as the RoboClaw packet protocol uses."""
    for byte in data:
        crc ^= byte << 8
        for _ in range(8):
            crc = ((crc << 1) ^ 0x1021) if crc & 0x8000 else (crc << 1)
            crc &= 0xFFFF
    return crc


def check_reply(sent: bytes, payload: bytes, crc_bytes: bytes) -> bool:
    """A reply is good when the CRC over the sent bytes and the payload matches."""
    return len(crc_bytes) == 2 and crc16(sent + payload) == int.from_bytes(crc_bytes, "big")


def decode_config(word: int) -> str:
    mode = MODES.get(word & 0x0003, "?")
    baud = BAUDS.get((word >> 5) & 0x07, "?")
    address = 0x80 + ((word >> 8) & 0x07)
    return f"mode {mode}, baud {baud}, address 0x{address:02X} (decoded guess; raw 0x{word:04X})"


def read_fixed(port, address: int, command: int, length: int) -> bytes | None:
    sent = bytes([address, command])
    port.reset_input_buffer()
    port.write(sent)
    payload = port.read(length)
    crc_bytes = port.read(2)
    if len(payload) != length or not check_reply(sent, payload, crc_bytes):
        return None
    return payload


def read_version(port, address: int) -> str | None:
    sent = bytes([address, GET_VERSION])
    port.reset_input_buffer()
    port.write(sent)
    payload = bytearray()
    while len(payload) < 48:
        byte = port.read(1)
        if not byte:
            return None
        payload += byte
        if byte == b"\x00":
            break
    if not check_reply(sent, bytes(payload), port.read(2)):
        return None
    return payload.rstrip(b"\x00").decode("ascii", "replace").strip()


def main(argv: list[str]) -> int:
    import serial  # pyserial, from ~/.venvs/powerwheels

    device = argv[1] if len(argv) > 1 else "/dev/ttyACM0"
    with serial.Serial(device, 115200, timeout=0.3) as port:
        time.sleep(0.2)
        for address in range(0x80, 0x88):
            version = read_version(port, address)
            if version is None:
                continue
            print(f"address  0x{address:02X}")
            print(f"version  {version}")
            battery = read_fixed(port, address, GET_MAIN_BATTERY, 2)
            print(f"battery  {int.from_bytes(battery, 'big') / 10:.1f} V" if battery else "battery  no valid reply")
            config = read_fixed(port, address, GET_CONFIG, 2)
            print(f"config   {decode_config(int.from_bytes(config, 'big'))}" if config else "config   no valid reply")
            return 0
    print(f"no RoboClaw answered on {device} at 0x80..0x87", file=sys.stderr)
    return 1


if __name__ == "__main__":
    sys.exit(main(sys.argv))
