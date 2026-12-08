"""Host C test of src/deadcam.c (the OpenCE player dead camera): RNG order and ranges, 0.5 snap, quintic ease, ray clamp, dt/NaN safety."""
import os
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


class HostTests(unittest.TestCase):
    def test_dead_camera(self):
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not cc:
            self.skipTest("host gcc unavailable")
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / "deadcam_test.exe"
            subprocess.run([cc, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"),
                            "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"), str(ROOT / "tests/deadcam_test.c"),
                            str(ROOT / "src/deadcam.c"), "-lm", "-o", str(exe)], check=True)
            run = subprocess.run([str(exe)], capture_output=True, text=True, cwd=ROOT)
        self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
        self.assertNotIn("FAIL", run.stderr)
        self.assertTrue(run.stdout.rstrip().endswith("ok"), run.stdout)

    def test_makefile_picks_up_deadcam(self):
        # SRCS is a wildcard over src/*.c, so the DC build needs no list edit
        makefile = (ROOT / "Makefile").read_text(encoding="utf-8")
        self.assertIn("$(wildcard src/*.c)", makefile)
        self.assertTrue((ROOT / "src/deadcam.c").exists())


if __name__ == "__main__":
    unittest.main()
