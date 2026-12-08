"""Compile src/font.c on the host and run tests/font_test.c against the converted Halo font pack."""
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
PACK = ROOT / "assets_build" / "menu" / "fonts.pak"


class FontTests(unittest.TestCase):
    def test_font_pack_loads_and_draws(self):
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not cc:
            self.skipTest("host C compiler unavailable")
        if not PACK.exists():
            self.skipTest("run python tools/assets/convert_fonts.py first")
        with tempfile.TemporaryDirectory() as directory:
            exe = Path(directory) / "font_test.exe"
            subprocess.run([cc, "-std=c11", "-fasm", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"),
                            str(ROOT / "tests/font_test.c"), str(ROOT / "src/font.c"), "-o", str(exe)], check=True)
            result = subprocess.run([str(exe), str(PACK)], capture_output=True, text=True)
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
            self.assertIn("font ok", result.stdout)

    def test_menu_pages_stay_in_bounds(self):
        """Every list + card page, with the longest strings the menus show, stays inside the surface, its column and the safe area."""
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not cc or not PACK.exists():
            self.skipTest("needs compiler and pack")
        with tempfile.TemporaryDirectory() as directory:
            exe = Path(directory) / "menu_draw_test.exe"
            subprocess.run([cc, "-std=c11", "-fasm", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"), str(ROOT / "tests/menu_draw_test.c"),
                            *[str(ROOT / "src" / s) for s in ("menu_draw.c", "menu_widgets.c", "font.c", "menu.c", "lang.c", "controls.c", "map.c", "video_costs.c")], "-o", str(exe), "-lm"], check=True)
            result = subprocess.run([str(exe), str(PACK)], capture_output=True, text=True)
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
            self.assertIn("menu_draw_test: ok", result.stdout)

    def test_rejects_corrupt_pack(self):
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not cc or not PACK.exists():
            self.skipTest("needs compiler and pack")
        with tempfile.TemporaryDirectory() as directory:
            bad = Path(directory) / "bad.pak"
            data = bytearray(PACK.read_bytes())
            data[20:24] = (0x7fffffff).to_bytes(4, "little")   # first font offset far outside the file
            bad.write_bytes(data)
            exe = Path(directory) / "font_test.exe"
            subprocess.run([cc, "-std=c11", "-fasm", "-I", str(ROOT / "src"), str(ROOT / "tests/font_test.c"),
                            str(ROOT / "src/font.c"), "-o", str(exe)], check=True)
            result = subprocess.run([str(exe), str(bad)], capture_output=True, text=True)
            self.assertNotEqual(result.returncode, 0)   # font_load must refuse it (test's assert fires)


if __name__ == "__main__":
    unittest.main()
