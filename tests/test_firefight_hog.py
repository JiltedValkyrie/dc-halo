"""FIREFIGHT / OUTPOST HOGDRV (Halo: DCE DEPARTURE): the bots' Warthog seat choice (src/firefight_hog.h, tests/firefight_hog_test.c) and the allies' frame
leaving a seated bot to its seat (src/firefight_allies_drive.h)."""
import os
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


class HogSeatTests(unittest.TestCase):
    def test_seat_choice(self):
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not cc:
            self.skipTest("host gcc unavailable")
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / "t.exe"
            subprocess.run([cc, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), "-I", str(ROOT / "third_party/sh4zam/include"),
                            str(ROOT / "tests/firefight_hog_test.c"), "-lm", "-o", str(exe)], check=True)
            out = subprocess.run([str(exe)], capture_output=True, text=True).stdout
        self.assertIn("firefight_hog_test: ok", out, out)

    def test_seated_bot_skips_the_foot_plan(self):
        drive = (ROOT / "src/firefight_allies_drive.h").read_text(encoding="utf-8")
        loop = drive[drive.index("for (unsigned i = 0; i < FFA_BOTS; i++) {\n        ffa_bot_t *b = &a->bot[i];\n        if (b->state != FFA_ALIVE || b->actor < 0) continue;"):]
        self.assertLess(loop.index("GP_AI_SEATED"), loop.index("ffa_bot_decide("))


if __name__ == "__main__":
    unittest.main()
