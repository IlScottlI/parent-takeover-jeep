"""Feature 010 Step 2: builds and runs the host tests of B1's RoboClaw link (C++, no board needed)."""

from __future__ import annotations

import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
PROJECT = ROOT / "experiments" / "steer-loop"
LIB = PROJECT / "lib" / "roboclaw"


@unittest.skipUnless(shutil.which("g++"), "g++ not installed")
class RoboClawLink(unittest.TestCase):
    def test_host_tests_pass(self):
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / "test_roboclaw"
            build = subprocess.run(
                ["g++", "-std=c++17", "-Wall", "-Wextra", "-Werror", "-I", str(LIB), str(LIB / "roboclaw.cpp"),
                 str(PROJECT / "test" / "host" / "test_roboclaw.cpp"), "-o", str(exe)], capture_output=True, text=True)
            self.assertEqual(build.returncode, 0, build.stderr)
            run = subprocess.run([str(exe)], capture_output=True, text=True, timeout=60)
            self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
            self.assertIn(" 0 failures", run.stdout)

    def test_link_has_no_framework_includes(self):
        for path in LIB.iterdir():
            text = path.read_text(encoding="utf-8")
            for banned in ("Arduino.h", "esp_", "freertos", "driver/"):
                self.assertNotIn(banned, text, f"{path.name} includes {banned}")


if __name__ == "__main__":
    unittest.main()
