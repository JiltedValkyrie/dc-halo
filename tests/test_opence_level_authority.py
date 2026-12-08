"""Actual level-authority include, fixture asset/game/HUD boundaries."""
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]


class LevelAuthority(unittest.TestCase):
    def test_callback_wiring(self):
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not cc:
            self.skipTest("needs host C compiler")
        sh4zam = Path(os.environ.get("SH4ZAM", ROOT / "third_party/SH4DER-PVR/third_party/sh4zam"))
        with tempfile.TemporaryDirectory() as tmp:
            for fast in (False, True):
                exe = Path(tmp) / f"callbacks-{int(fast)}"
                subprocess.run([cc, "-std=c11", "-fasm", "-O2", "-Wall", "-Wextra", "-Werror",
                                *(["-ffast-math"] if fast else []), "-DDCE_MULTIPLAYER=1", "-DDCE_OPENCE=1", "-DDCE_CHUPATHINGY_POC=1",
                                "-I", str(ROOT / "src"), "-I", str(sh4zam / "include"),
                                str(ROOT / "tests/opence_level_authority_test.c"), "-lm", "-o", str(exe)],
                               check=True, timeout=90)
                run = subprocess.run([str(exe)], capture_output=True, text=True, timeout=30)
                self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
                self.assertIn("opence_level_authority: 0 failures", run.stdout)
                print(run.stdout.strip())


if __name__ == "__main__":
    unittest.main()
