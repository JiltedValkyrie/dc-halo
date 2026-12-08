"""Swept-box prefix descent in collision.c trace_tree: identical traces to the old root-start descent (differential, real BSPs)."""
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
MAPS = [ROOT / "assets_build/a10/bsp/a10a.dcc", ROOT / "assets_build/b30/bsp/b30a.dcc", ROOT / "assets_build/a30/bsp/a30_a.dcc"]
DOORS = ROOT / "assets_build/a10/campaign/doorcoll.pak"


class CollisionPrefixTests(unittest.TestCase):
    def test_old_and_new_trace_tree_are_identical(self):
        maps = [m for m in MAPS if m.exists()]
        if not maps:
            self.skipTest("no collision BSP built")
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not cc:
            self.skipTest("host compiler unavailable")
        with tempfile.TemporaryDirectory() as directory:
            exe = Path(directory) / "collision_prefix_test.exe"
            subprocess.run([cc, "-std=gnu17", "-O2", "-Wall", "-Wextra",
                            "-Dmemalign(a,n)=malloc(n)", "-I" + str(ROOT / "src"),
                            "-I" + str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"),
                            str(ROOT / "tests/collision_prefix_test.c"), "-lm", "-o", str(exe)], check=True)
            args = [str(exe)] + [str(m) for m in maps] + (["--pak", str(DOORS)] if DOORS.exists() else [])
            run = subprocess.run(args, capture_output=True, text=True)
            self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
            self.assertIn(" 0 mismatches", run.stdout)
            self.assertNotIn("MISMATCH", run.stdout)


if __name__ == "__main__":
    unittest.main()
