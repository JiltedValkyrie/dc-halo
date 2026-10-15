"""Exercise thin sheets, existing movement, and owned cryo collision geometry."""
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]


class CollisionTests(unittest.TestCase):
    def test_runtime(self):
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not cc:
            self.skipTest("host compiler unavailable")
        with tempfile.TemporaryDirectory() as directory:
            exe = Path(directory) / "collision_test.exe"
            subprocess.run([cc, "-std=gnu17", "-O2", "-Wall", "-Wextra",
                            "-Dmemalign(a,n)=malloc(n)", "-I" + str(ROOT / "src"),
                            "-I" + str(ROOT / "third_party/sh4zam/include"),
                            str(ROOT / "tests/collision_test.c"), str(ROOT / "src/collision.c"),
                            "-lm", "-o", str(exe)], check=True)
            asset = ROOT / "assets_build/a10/bsp/a10a.dcc"
            run = subprocess.run([str(exe), str(asset) if asset.exists() else "--synthetic-only"],
                                 capture_output=True, text=True)
            self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
