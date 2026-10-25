"""No two texts of a menu page overlap (her playtest: overlapping text on the FIREFIGHT start menu): tests/menu_overlap_test.c draws every page in every row / side / arena / profile state at 640x480 and WIDE
through a recording sink with the real fonts, and fails on two intersecting text boxes, a text across a card chip, or a text off the screen."""
import os
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
PACK = ROOT / "assets_build" / "menu" / "fonts.pak"


class MenuOverlap(unittest.TestCase):
    def test_no_overlap(self):
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not cc or not PACK.exists():
            self.skipTest("needs compiler and pack (run python tools/assets/convert_fonts.py first)")
        inc = ROOT / "third_party/sh4zam/include"
        with tempfile.TemporaryDirectory() as directory:
            exe = Path(directory) / "menu_overlap_test.exe"
            subprocess.run([cc, "-std=c11", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), "-I", str(inc), str(ROOT / "tests/menu_overlap_test.c"),
                            *[str(ROOT / "src" / s) for s in ("menu_draw.c", "menu_widgets.c", "font.c", "menu.c", "controls.c", "map.c", "video_costs.c")], "-o", str(exe), "-lm"], check=True)
            result = subprocess.run([str(exe), str(PACK)], capture_output=True, text=True)
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
            self.assertIn("menu_overlap_test: ok", result.stdout)


if __name__ == "__main__":
    unittest.main()
