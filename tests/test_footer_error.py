"""A load failure on the title shows its whole text (her a30_a boot, 2026-10-25: "Level a30_a failed: Out of RAM: render buffers 11 K..."): tests/footer_error_test.c."""
import os
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SOURCES = ("menu_draw.c", "menu_widgets.c", "menu_sink_frame.c", "menu_cache.c", "font.c", "menu.c", "controls.c", "map.c", "video_costs.c")


class FooterErrorTests(unittest.TestCase):
    def test_error_is_never_cut(self):
        cc = shutil.which(os.environ.get("CC", "gcc"))
        inc = ROOT / "third_party/sh4zam/include"
        if not cc or not (inc / "sh4zam/shz_sh4zam.h").exists():
            self.skipTest("needs a compiler and third_party/sh4zam")
        with tempfile.TemporaryDirectory() as directory:
            exe = Path(directory) / "footer_error_test.exe"
            subprocess.run([cc, "-std=c11", "-O2", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), "-I", str(inc), str(ROOT / "tests/footer_error_test.c"),
                            *[str(ROOT / "src" / s) for s in SOURCES], "-o", str(exe)], check=True)
            result = subprocess.run([str(exe)], capture_output=True, text=True)
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
            self.assertIn("footer_error_test: ok", result.stdout)


if __name__ == "__main__":
    unittest.main()
