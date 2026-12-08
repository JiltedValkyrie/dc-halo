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
MSYS_GCC = Path("C:/msys64/mingw64/bin/gcc.exe")

def self_env(cc):
    """the compiler's own folder first on PATH: msys gcc finds its cc1 and DLLs (a bare gcc.exe path run from a shell without msys on PATH exits 1 with no message)"""
    env = dict(os.environ)
    env["PATH"] = str(Path(cc).parent) + os.pathsep + env.get("PATH", "")
    return env


class MenuOverlap(unittest.TestCase):
    def test_no_overlap(self):
        self.run_overlap([])

    def test_no_overlap_multiplayer(self):   # the MP ELF's menu (F15 S7): the MULTIPLAYER page and the live main row
        self.run_overlap(["-DDCE_MULTIPLAYER=1"])

    def test_no_overlap_multiplayer_native(self):
        self.run_overlap(["-DDCE_MULTIPLAYER=1", "-DDCE_OPENCE=1"])

    def run_overlap(self, flags):
        cc = shutil.which(os.environ.get("CC", "gcc")) or (str(MSYS_GCC) if MSYS_GCC.exists() else None)   # gcc not on PATH but msys is installed: use it, never skip silently
        if not cc:
            self.skipTest("no gcc on PATH and no C:/msys64/mingw64/bin/gcc.exe")
        if not PACK.exists():
            self.skipTest("needs the font pack (run python tools/assets/convert_fonts.py first)")
        inc = ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"
        with tempfile.TemporaryDirectory() as directory:
            exe = Path(directory) / "menu_overlap_test.exe"
            subprocess.run([cc, "-std=c11", "-fasm", *flags, "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), "-I", str(inc), str(ROOT / "tests/menu_overlap_test.c"),
                            *[str(ROOT / "src" / s) for s in ("menu_draw.c", "menu_widgets.c", "font.c", "menu.c", "lang.c", "controls.c", "map.c", "video_costs.c")], "-o", str(exe), "-lm"], check=True, env=self_env(cc))
            result = subprocess.run([str(exe), str(PACK)], capture_output=True, text=True, env=self_env(cc))
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
            self.assertIn("menu_overlap_test: ok", result.stdout)


if __name__ == "__main__":
    unittest.main()
