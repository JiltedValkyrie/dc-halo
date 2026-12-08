"""Exercise thin sheets, existing movement, owned cryo collision geometry and the DCCB v4 surface materials."""
import os
from pathlib import Path
import shutil
import struct
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
ASSET = ROOT / "assets_build/a10/bsp/a10a.dcc"


def build(directory):
    cc = shutil.which(os.environ.get("CC", "gcc"))
    if not cc:
        raise unittest.SkipTest("host compiler unavailable")
    exe = Path(directory) / "collision_test.exe"
    subprocess.run([cc, "-std=gnu17", "-O2", "-Wall", "-Wextra",
                    "-Dmemalign(a,n)=malloc(n)", "-I" + str(ROOT / "src"),
                    "-I" + str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"),
                    str(ROOT / "tests/collision_test.c"), str(ROOT / "src/collision.c"),
                    "-lm", "-o", str(exe)], check=True)
    return exe


class CollisionTests(unittest.TestCase):
    def test_runtime(self):
        with tempfile.TemporaryDirectory() as directory:
            exe = build(directory)
            run = subprocess.run([str(exe), str(ASSET) if ASSET.exists() else "--synthetic-only"],
                                 capture_output=True, text=True)
            self.assertEqual(run.returncode, 0, run.stdout + run.stderr)

    @unittest.skipUnless(ASSET.exists(), "a10 collision not built")
    def test_spawn_floor_has_its_material(self):
        """a10a is DCCB v4; the floor under the start position is metal (thick, material type 7)."""
        self.assertEqual(struct.unpack_from("<I", ASSET.read_bytes(), 4)[0], 4, "run tools/assets/convert_collision.py")
        with tempfile.TemporaryDirectory() as directory:
            exe = build(directory)
            run = subprocess.run([str(exe), "--material", str(ASSET), "-55.43", "0.8", "0.5", "-1", "7"], capture_output=True, text=True)
            self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
            run = subprocess.run([str(exe), "--material", str(ASSET), "-55.43", "0.8", "5", "3", "-1"], capture_output=True, text=True)
            self.assertEqual(run.returncode, 0, "a trace in the air must miss: " + run.stdout)
