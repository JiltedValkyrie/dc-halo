"""Sun corona: sky-light direction, 20 degree cutoff, one additive card (src/sun_glow.c, level.c draw_sun)."""
import os
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


class SunGlowTests(unittest.TestCase):
    def test_host(self):
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not cc:
            self.skipTest("host gcc unavailable")
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / "sun_glow_test.exe"
            subprocess.run([cc, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror",
                            "-I", str(ROOT / "src"), "-I", str(ROOT / "third_party/sh4zam/include"),
                            str(ROOT / "tests/sun_glow_test.c"), str(ROOT / "src/sun_glow.c"),
                            "-lm", "-o", str(exe)], check=True)
            out = subprocess.run([str(exe)], capture_output=True, text=True, check=True).stdout
        self.assertIn("sun_glow_test: ok", out)

    def test_draw_sits_on_the_translucent_list(self):
        level = (ROOT / "src/level.c").read_text(encoding="utf-8")
        detail = level.index("draw_space_detail();")
        sun = level.index("draw_sun();", detail)
        world = level.index("draw_list(1);", detail)
        self.assertLess(sun, world)


if __name__ == "__main__":
    unittest.main()
