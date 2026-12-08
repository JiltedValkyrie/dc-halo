"""FIREFIGHT / OUTPOST props: a body slides along a prop and never sticks (her report 2026-10-27; firefight.h ff_oct_sweep, OpenCE collisions.c collision_move_point slide rule)."""
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]


class FirefightPropsSlide(unittest.TestCase):
    def test_slide_never_sticks(self):
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not cc:
            self.skipTest("host compiler unavailable")
        with tempfile.TemporaryDirectory() as directory:
            exe = Path(directory) / "firefight_props_slide_test.exe"
            subprocess.run([cc, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror", "-Dmemalign(a,n)=malloc(n)",
                            "-I" + str(ROOT / "src"), "-I" + str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"),
                            str(ROOT / "tests/firefight_props_slide_test.c"), str(ROOT / "src/collision.c"), "-lm", "-o", str(exe)], check=True)
            run = subprocess.run([str(exe)], capture_output=True, text=True)
            self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
            self.assertIn(" ok", run.stdout)


if __name__ == "__main__":
    unittest.main()
