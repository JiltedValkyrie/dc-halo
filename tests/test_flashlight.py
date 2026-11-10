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

    def test_beam_colour_in_one_place(self):
        """F-FLASH-LOOK (her order 2026-11-10): half the strength, a little amber. Every place that adds the beam goes through flashlight_add."""
        head = (ROOT / "src/flashlight.h").read_text(encoding="utf8")
        self.assertIn("#define FLASHLIGHT_STRENGTH 0.425f", head)
        self.assertIn("#define FLASHLIGHT_TINT_G 0.96f", head)
        self.assertIn("#define FLASHLIGHT_TINT_B 0.88f", head)
        text = (ROOT / "src/level.c").read_text(encoding="utf8")
        self.assertEqual(text.count("flashlight_add(f, &r, &g, &b);"), 4)
        self.assertEqual(text.count("flashlight_term(&flash, p.x, p.y, p.z)"), 4)
        self.assertNotIn("r += f; g += f; b += f;", text)

    def test_ambient_floor_off_by_default(self):
        """F-AMBIENT-FLOOR: OpenCE has no ambient floor; the world vertices take it only in a compare build (-DAMBIENT_FLOOR_ON=1). CHIEF LIGHT rows in verbose images only."""
        text = (ROOT / "src/level.c").read_text(encoding="utf8")
        self.assertIn("#ifndef AMBIENT_FLOOR_ON\n#define AMBIENT_FLOOR_ON 0\n#endif", text)
        self.assertIn("const int floor_on = ambient_floor_active();", text)
        self.assertNotIn("const int floor_on = flash_active();", text)
        row = text.index("static void cine_chief_light_row(")
        self.assertGreater(text.index("#endif", row), row)   # inside the SERIAL_VERBOSE block of cine_chief_row
        self.assertGreater(row, text.rindex("#if SERIAL_VERBOSE", 0, row))

    def test_crosshair_splash_uses_camera_forward_and_authored_range(self):
        text = (ROOT / "src/level.c").read_text(encoding="utf8")
        self.assertIn("static void flashlight_aim_update(void)", text)
        self.assertIn("cam[k] + aim_fwd[k] * FLASHLIGHT_RADIUS", text)
        self.assertIn("flashlight_aim_update();", text)
        self.assertNotIn("FX_TIMED(1, draw_flashlight_aim())", text)   # the yellow impact card is not drawn (user ruling 2026-10-20)


if __name__ == "__main__":
    unittest.main()
