"""OUTPOST ledge recovery (src/outpost_recover.h; Halo: DCE DEPARTURE), host tested in C (tests/outpost_recover_test.c) and wired in level.c. Run: python -m unittest tests.test_outpost_recover"""
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


class Recover(unittest.TestCase):
    def test_c_header(self):
        cc = shutil.which("gcc")
        if not cc:
            self.skipTest("no gcc")
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / "outpost_recover_test.exe"
            inc = ["-I" + str(ROOT / "src"), "-I" + str(ROOT / "third_party/sh4zam/include")]
            build = subprocess.run([cc, "-std=gnu17", "-O1", "-Wall", "-Wextra", "-Werror", *inc, str(ROOT / "tests/outpost_recover_test.c"), "-lm", "-o", str(exe)],
                                   capture_output=True, text=True)
            self.assertEqual(build.returncode, 0, build.stderr)
            run = subprocess.run([str(exe)], capture_output=True, text=True)
            self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
            self.assertIn("outpost_recover_test: ok", run.stdout)

    def test_wiring(self):
        level = (ROOT / "src/level.c").read_text(encoding="utf8")
        self.assertIn('#include "outpost_recover.h"', level)
        tick = level[level.index("static void firefight_recover_tick("):]
        tick = tick[:tick.index("\n}\n")]
        self.assertIn("orc_step(&ff_recover, dt, feet, player_grounded, to)", tick)
        self.assertIn('printf("OUTPOST RECOVER:', tick)
        self.assertIn("firefight_killz_player_to(to);", tick)
        self.assertIn("ff.contract || ff.mission >= 0", tick)   # OUTPOST only


if __name__ == "__main__":
    unittest.main()
