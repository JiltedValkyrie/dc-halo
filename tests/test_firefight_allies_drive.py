"""FIREFIGHT allies over the real gameplay.c (src/firefight_allies_drive.h): the host C test."""
import os
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


class AlliesDriveTests(unittest.TestCase):
    def test_bots_over_gameplay_c(self):
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not cc:
            self.skipTest("host gcc unavailable")
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / "t.exe"
            subprocess.run([cc, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror", "-ffast-math", "-Dmemalign(a,n)=malloc(n)", "-I", str(ROOT / "src"), "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"),
                            str(ROOT / "tests/firefight_allies_drive_test.c"), *[str(ROOT / "src" / s) for s in ("gameplay.c", "weapon.c", "collision.c")], "-lm", "-o", str(exe)], check=True)
            out = subprocess.run([str(exe)], capture_output=True, text=True, check=True).stdout
        self.assertIn("firefight_allies_drive_test: ok", out)

    def test_held_crouch_survives_the_defensive_crouch_update(self):
        text = (ROOT / "src/gameplay.c").read_text(encoding="utf-8")
        self.assertIn("GP_DCROUCH_HELD", text)


if __name__ == "__main__":
    unittest.main()
