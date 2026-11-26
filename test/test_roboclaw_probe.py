"""Tests of the read-only RoboClaw probe (Feature 010, E2)."""

from __future__ import annotations

import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools" / "roboclaw"))

from probe import GET_MAIN_BATTERY, check_reply, crc16, read_fixed, read_version  # noqa: E402


class FakePort:
    """Answers with canned bytes and records what was written."""

    def __init__(self, reply: bytes) -> None:
        self.reply = bytearray(reply)
        self.written = bytearray()

    def reset_input_buffer(self) -> None:
        pass

    def write(self, data: bytes) -> None:
        self.written += data

    def read(self, n: int) -> bytes:
        out, self.reply = bytes(self.reply[:n]), self.reply[n:]
        return out


def framed(sent: bytes, payload: bytes) -> bytes:
    return payload + crc16(sent + payload).to_bytes(2, "big")


class Crc(unittest.TestCase):
    def test_xmodem_check_value(self) -> None:
        self.assertEqual(crc16(b"123456789"), 0x31C3)

    def test_reply_check(self) -> None:
        sent, payload = bytes([0x80, 24]), bytes([0x00, 0x80])
        good = crc16(sent + payload).to_bytes(2, "big")
        self.assertTrue(check_reply(sent, payload, good))
        self.assertFalse(check_reply(sent, payload, bytes([good[0] ^ 1, good[1]])))
        self.assertFalse(check_reply(sent, payload, good[:1]))


class Reads(unittest.TestCase):
    def test_battery(self) -> None:
        sent = bytes([0x80, GET_MAIN_BATTERY])
        port = FakePort(framed(sent, (128).to_bytes(2, "big")))
        self.assertEqual(read_fixed(port, 0x80, GET_MAIN_BATTERY, 2), b"\x00\x80")
        self.assertEqual(bytes(port.written), sent)

    def test_bad_crc_is_rejected(self) -> None:
        self.assertIsNone(read_fixed(FakePort(b"\x00\x80\x00\x00"), 0x80, GET_MAIN_BATTERY, 2))

    def test_silence_is_rejected(self) -> None:
        self.assertIsNone(read_fixed(FakePort(b""), 0x80, GET_MAIN_BATTERY, 2))

    def test_version(self) -> None:
        sent = bytes([0x80, 21])
        port = FakePort(framed(sent, b"USB Roboclaw 2x30a v4.2.8\n\x00"))
        self.assertEqual(read_version(port, 0x80), "USB Roboclaw 2x30a v4.2.8")

    def test_only_read_commands_are_sent(self) -> None:
        port = FakePort(b"")
        read_version(port, 0x80)
        read_fixed(port, 0x80, GET_MAIN_BATTERY, 2)
        self.assertEqual({port.written[i + 1] for i in range(0, len(port.written), 2)}, {21, 24})


if __name__ == "__main__":
    unittest.main()
