"""Flashlight: host test of src/flashlight.c (power ramp, auto switch, beam term, ambient floor); no assets needed."""
import os
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


class FlashlightTests(unittest.TestCase):
    def test_flashlight(self):
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not cc:
            self.skipTest("host gcc unavailable")
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / "t.exe"
            subprocess.run([cc, "-std=gnu17", "-O2", "-ffast-math", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"),
                            "-I", str(ROOT / "third_party/sh4zam/include"), str(ROOT / "tests/flashlight_test.c"),
                            str(ROOT / "src/flashlight.c"), "-lm", "-o", str(exe)], check=True)
            out = subprocess.run([str(exe)], capture_output=True, text=True, check=True, cwd=ROOT).stdout
        self.assertIn("flashlight_test: ok", out)
        self.assertNotIn("FAIL", out)

    def test_level_uses_flashlight_module(self):
        text = (ROOT / "src/level.c").read_text(encoding="utf8")
        self.assertIn('#include "flashlight.h"', text)
        self.assertNotIn("static inline float flash_term", text)

    def test_crosshair_splash_uses_camera_forward_and_authored_range(self):
        text = (ROOT / "src/level.c").read_text(encoding="utf8")
        self.assertIn("static void flashlight_aim_update(void)", text)
        self.assertIn("cam[k] + fwd_axis[k] * FLASHLIGHT_RADIUS", text)
        self.assertIn("flashlight_aim_update();", text)
        self.assertNotIn("FX_TIMED(1, draw_flashlight_aim())", text)   # the yellow impact card is not drawn (user ruling 2026-10-20)


if __name__ == "__main__":
    unittest.main()
