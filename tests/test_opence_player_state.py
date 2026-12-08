"""Native OpenCE unit-inbox semantics; host fixtures, not live gameplay evidence."""
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
CC = shutil.which(os.environ.get("CC", "gcc"))


class NativePlayerState(unittest.TestCase):
    def run_inbox(self, flags=()):
        if not CC:
            self.skipTest("needs a host C compiler")
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / "opence_player_state.exe"
            subprocess.run([CC, "-std=gnu11", "-O2", "-Wall", "-Wextra", "-Werror", *flags,
                            "-isystem", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"), "-I", str(ROOT / "src"),
                            str(ROOT / "src/net/opence_distributed.c"), str(ROOT / "src/net/dce_compact.c"),
                            str(ROOT / "src/net/opence_player_state.c"),
                            str(ROOT / "tests/opence_player_state_test.c"), "-lm", "-o", str(exe)],
                           check=True, timeout=60)
            run = subprocess.run([str(exe)], capture_output=True, text=True, timeout=30)
        self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
        self.assertIn("opence_player_state: 0 failures", run.stdout)
        print(run.stdout.strip())

    def test_native_life_ordering_and_atomic_rejection(self):
        self.run_inbox()

    def test_fast_math_keeps_wire_rejections(self):
        self.run_inbox(["-ffast-math", "-ffp-contract=fast", "-fno-math-errno"])

    def test_xp_vehicles_takes_the_riding_part(self):
        # XP_VEHICLES=1: a seated unit's state is taken (vehicle and seat), the pose stays the last placed one
        self.run_inbox(["-DDCE_XP_VEHICLES=1"])


if __name__ == "__main__":
    unittest.main()
