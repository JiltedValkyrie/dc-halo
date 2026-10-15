"""The baked OpenCE door collision: a crouched body passes under the half-closed gate, a standing one does not."""
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]


class DoorCollisionTests(unittest.TestCase):
    def test_runtime(self):
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not cc:
            self.skipTest("host compiler unavailable")
        pak = ROOT / "assets_build/a10/campaign/doorcoll.pak"
        if not pak.exists():
            self.skipTest("doorcoll.pak not baked (tools/assets/convert_door_collision.py)")
        with tempfile.TemporaryDirectory() as directory:
            exe = Path(directory) / "door_collision_test.exe"
            subprocess.run([cc, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Dmemalign(a,n)=malloc(n)",
                            "-I" + str(ROOT / "src"), "-I" + str(ROOT / "third_party/sh4zam/include"),
                            str(ROOT / "tests/door_collision_test.c"), str(ROOT / "src/devices.c"),
                            str(ROOT / "src/collision.c"), "-lm", "-o", str(exe)], check=True)
            run = subprocess.run([str(exe), str(pak)], capture_output=True, text=True)
            self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
            self.assertIn("passed", run.stdout)
