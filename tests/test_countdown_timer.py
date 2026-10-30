"""hs numeric_countdown_timer_set / stop / restart in a baked scene and the d40 countdown display (OpenCE shaders/shaders.c:735-840, game.c:972,
rasterizer_xbox_transparent_geometry.c:2467-2469). The compiler emits OP_COUNTDOWN (42, d40 only; a10 stays frozen); src/cinematic.c keeps the timer;
level.c numeric_entry draws the digit on the shaders convert_models.numeric_flags now marks (numeric limit 255 = the countdown display)."""
import os
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
CC = shutil.which(os.environ.get("CC", "gcc"))


def read(name):
    return (ROOT / name).read_text(encoding="utf-8", errors="replace").replace("\r\n", "\n")


class Countdown(unittest.TestCase):
    @unittest.skipUnless(CC, "no host compiler")
    def test_digits(self):
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / "t.exe"
            subprocess.run([CC, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), str(ROOT / "tests/countdown_digit_test.c"), "-o", str(exe)], check=True)
            r = subprocess.run([str(exe)], capture_output=True, text=True)
            self.assertEqual(0, r.returncode, r.stdout)
            self.assertIn("countdown_digit ok", r.stdout)

    def test_compiler_and_models(self):
        bc = read("tools/assets/build_cinematics.py")
        self.assertIn("COUNTDOWN = 42", bc)
        self.assertIn('"numeric_countdown_timer_restart") and MAP == "d40"', bc)
        cm = read("tools/assets/convert_models.py")
        self.assertIn("COUNTDOWN_LIMIT = 255", cm)
        self.assertIn('n["extra flags"] & 2', cm)

    def test_runtime(self):
        c = read("src/cinematic.c")
        self.assertIn("OP_COUNTDOWN = 42", c)
        self.assertIn("frame.countdown_ms = left < 0 ? 0 : left;", c)
        lv = read("src/level.c")
        self.assertIn("countdown_digit(", lv)
        self.assertIn("NUM_LIMIT_COUNTDOWN", lv)

    def test_census(self):
        for f in sorted((ROOT / "docs/cutscenes").glob("d40_*.md")):
            for line in f.read_text(encoding="utf-8").splitlines():
                if "`(numeric_countdown_timer_" in line:
                    self.assertNotIn("| MISSING |", line, (f.name, line))


if __name__ == "__main__":
    unittest.main()
