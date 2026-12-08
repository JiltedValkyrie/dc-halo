"""Host C test of src/corpse.c (the M4 dead-body pool): eviction order, visibility, player slot, hold-last-frame, root motion."""
import os
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


class HostTests(unittest.TestCase):
    def test_corpse_pool(self):
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not cc:
            self.skipTest("host gcc unavailable")
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / "corpse_test.exe"
            subprocess.run([cc, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"),
                            "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"), str(ROOT / "tests/corpse_test.c"),
                            str(ROOT / "src/corpse.c"), "-lm", "-o", str(exe)], check=True)
            run = subprocess.run([str(exe)], capture_output=True, text=True, cwd=ROOT)
        self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
        self.assertNotIn("FAIL", run.stderr)
        self.assertTrue(run.stdout.rstrip().endswith("ok"), run.stdout)

    def test_placed_bodies_never_evict_a_kill(self):
        """MAP_STARTS P5a: c10's 24 resident placed-dead bodies against the 15 actor slots, the real corpse.c, 224 syncs per tick."""
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not cc:
            self.skipTest("host gcc unavailable")
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / "corpse_placed_test.exe"
            subprocess.run([cc, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"),
                            "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"), str(ROOT / "tests/corpse_placed_test.c"),
                            str(ROOT / "src/corpse.c"), "-lm", "-o", str(exe)], check=True)
            run = subprocess.run([str(exe)], capture_output=True, text=True, cwd=ROOT)
        self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
        self.assertTrue(run.stdout.rstrip().endswith("ok"), run.stdout)

    def test_makefile_picks_up_corpse(self):
        # SRCS is a wildcard over src/*.c, so the DC build needs no list edit
        makefile = (ROOT / "Makefile").read_text(encoding="utf-8")
        self.assertIn("$(wildcard src/*.c)", makefile)
        self.assertTrue((ROOT / "src/corpse.c").exists())


if __name__ == "__main__":
    unittest.main()
