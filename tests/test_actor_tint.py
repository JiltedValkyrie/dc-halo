"""The Jackal shield's colour (src/actor_tint.h, weapons.bin v8 tint rows; docs/archive/feature/ENEMY_BEHAVIOUR.md "Jackal shield colour, P2").

The C harness (tests/actor_tint_test.c) evaluates the b30 Jackal tint row: change colour C at rest (minor blue, major gold), color1 red right
after a shield hit, the very early / clip and normalize curve of the unit's A out, and the function's other modes."""
import os
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


class ActorTint(unittest.TestCase):
    def test_harness(self):
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not cc:
            self.skipTest("host gcc unavailable")
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / "tint.exe"
            subprocess.run([cc, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"),
                            str(ROOT / "tests/actor_tint_test.c"), "-lm", "-o", str(exe)], check=True)
            out = subprocess.run([str(exe)], capture_output=True, text=True).stdout
        self.assertIn("actor_tint ok", out, out)


if __name__ == "__main__":
    unittest.main()
