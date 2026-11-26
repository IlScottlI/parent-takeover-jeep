"""TP-010 R4: servo-center's src/main.cpp, unchanged, built and run on the PC against a stand-in Arduino layer.

Proves the board's own limits without a board: pulses stop by themselves 20 s after the last ENABLE CENTER or MOVE
when the PC bridge dies or the link drops, and a MOVE never restarts pulses that are OFF.
"""

from __future__ import annotations

import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
PROJECT = ROOT / "experiments" / "servo-center"


@unittest.skipUnless(shutil.which("g++"), "g++ not installed")
class ServoCenterOnHost(unittest.TestCase):
    def test_host_tests_pass(self):
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / "test_servo_center"
            build = subprocess.run(
                ["g++", "-std=c++17", "-Wall", "-Wextra", "-Werror", "-I", str(PROJECT / "test" / "host"),
                 str(PROJECT / "src" / "main.cpp"), str(PROJECT / "test" / "host" / "test_servo_center.cpp"),
                 "-o", str(exe)], capture_output=True, text=True)
            self.assertEqual(build.returncode, 0, build.stderr)
            run = subprocess.run([str(exe)], capture_output=True, text=True, timeout=60)
            self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
            self.assertIn(" 0 failures", run.stdout)


if __name__ == "__main__":
    unittest.main()
