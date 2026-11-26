"""The servo console sends only the servo-center firmware's own commands, exactly."""

import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools" / "bench"))

from servo_console import allowed_command  # noqa: E402


class AllowedCommands(unittest.TestCase):
    def test_exact_commands_pass(self) -> None:
        for c in ("ENABLE CENTER", "OFF", "STATUS", "MOVE 500", "MOVE 1400", "MOVE 1550", "MOVE 1600", "MOVE 1900",
                  "MOVE 2500", "MOVE 1510", "MOVE 1490"):
            self.assertEqual(allowed_command(c + "\n"), c)

    def test_anything_else_is_refused(self) -> None:
        for c in ("", "enable center", "ENABLE", "ENABLE CENTER 1900", "P 1900", "OFF; ENABLE CENTER", "START",
                  "MOVE 450", "MOVE 2550", "MOVE 1525", "MOVE 1505", "MOVE 0550", "MOVE  1550", "move 1550", "MOVE 1550 1600",
                  "MOVE 3000", "MOVE -50"):
            self.assertIsNone(allowed_command(c))


if __name__ == "__main__":
    unittest.main()
