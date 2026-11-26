"""Tests of the one-time RoboClaw setup script (Feature 010, S2)."""

from __future__ import annotations

import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools" / "roboclaw"))

from probe import crc16  # noqa: E402
from setup import NVM_KEY, TARGET_CONFIG, packet, run  # noqa: E402


class FakeRoboClaw:
    """Answers packets like the manual says: reads with data + CRC, writes with 0xFF."""

    def __init__(self, config: int, set_works: bool = True) -> None:
        self.config, self.set_works = config, set_works
        self.out = bytearray()
        self.commands: list[int] = []
        self.saved: int | None = None

    def reset_input_buffer(self) -> None:
        self.out.clear()

    def write(self, data: bytes) -> None:
        address, command = data[0], data[1]
        self.commands.append(command)
        if command == 21:
            body = b"USB Roboclaw 2x30A v4.4.8\n\x00"
        elif command == 99:
            body = self.config.to_bytes(2, "big")
        elif command in (98, 94):
            if crc16(data[:-2]) != int.from_bytes(data[-2:], "big"):
                return
            if command == 98 and self.set_works:
                self.config = int.from_bytes(data[2:4], "big")
            if command == 94 and int.from_bytes(data[2:6], "big") == NVM_KEY:
                self.saved = self.config
            self.out += b"\xff"
            return
        else:
            return
        self.out += body + crc16(bytes([address, command]) + body).to_bytes(2, "big")

    def read(self, n: int) -> bytes:
        chunk, self.out[:] = bytes(self.out[:n]), self.out[n:]
        return chunk


def quiet(_: str) -> None:
    pass


class Setup(unittest.TestCase):
    def test_target_is_packet_serial_115200_address_0x80(self) -> None:
        self.assertEqual(TARGET_CONFIG, 0x00A3)

    def test_packet_framing(self) -> None:
        sent = packet(0x80, 98, b"\x00\xa3")
        self.assertEqual(sent[:4], bytes([0x80, 98, 0x00, 0xA3]))
        self.assertEqual(int.from_bytes(sent[4:], "big"), crc16(sent[:4]))

    def test_dry_run_writes_nothing(self) -> None:
        unit = FakeRoboClaw(0x0E00)
        self.assertEqual(run(unit, write=False, say=quiet), 0)
        self.assertNotIn(98, unit.commands)
        self.assertNotIn(94, unit.commands)

    def test_write_sets_reads_back_and_saves(self) -> None:
        unit = FakeRoboClaw(0x0E00)
        self.assertEqual(run(unit, write=True, say=quiet), 0)
        self.assertEqual(unit.saved, 0x00A3)
        self.assertLess(unit.commands.index(98), unit.commands.index(94))

    def test_mismatched_readback_is_not_saved(self) -> None:
        unit = FakeRoboClaw(0x0E00, set_works=False)
        self.assertEqual(run(unit, write=True, say=quiet), 1)
        self.assertIsNone(unit.saved)
        self.assertNotIn(94, unit.commands)

    def test_already_set_writes_nothing(self) -> None:
        unit = FakeRoboClaw(0x00A3)
        self.assertEqual(run(unit, write=True, say=quiet), 0)
        self.assertNotIn(98, unit.commands)


if __name__ == "__main__":
    unittest.main()
