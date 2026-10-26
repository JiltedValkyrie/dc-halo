"""A load failure on the title shows its whole text (her a30_a boot, 2026-10-25: "Level a30_a failed: Out of RAM: render buffers 11 K..."): tests/footer_error_test.c."""
import os
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
PACK = ROOT / "assets_build" / "menu" / "fonts.pak"
MSYS_GCC = Path("C:/msys64/mingw64/bin/gcc.exe")
SOURCES = ("menu_draw.c", "menu_widgets.c", "font.c", "menu.c", "controls.c", "map.c", "video_costs.c")

def self_env(cc):
    """the compiler's own folder first on PATH: msys gcc finds its cc1 and DLLs (a bare gcc.exe path run from a shell without msys on PATH exits 1 with no message)"""
    env = dict(os.environ)
    env["PATH"] = str(Path(cc).parent) + os.pathsep + env.get("PATH", "")
    return env


class FooterErrorTests(unittest.TestCase):
    def test_error_is_never_cut(self):
        cc = shutil.which(os.environ.get("CC", "gcc")) or (str(MSYS_GCC) if MSYS_GCC.exists() else None)   # gcc not on PATH but msys is installed: use it, never skip silently
        inc = ROOT / "third_party/sh4zam/include"
        if not cc:
            self.skipTest("no gcc on PATH and no C:/msys64/mingw64/bin/gcc.exe")
        self.assertTrue((inc / "sh4zam/shz_sh4zam.h").exists(), "third_party/sh4zam is missing: the host tests need it")
        if not PACK.exists():
            self.skipTest("needs the font pack (python tools/assets/convert_fonts.py)")
        with tempfile.TemporaryDirectory() as directory:
            exe = Path(directory) / "footer_error_test.exe"
            subprocess.run([cc, "-std=c11", "-O2", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), "-I", str(inc), str(ROOT / "tests/footer_error_test.c"),
                            *[str(ROOT / "src" / s) for s in SOURCES], "-o", str(exe)], check=True, env=self_env(cc))
            result = subprocess.run([str(exe), str(PACK)], capture_output=True, text=True, env=self_env(cc))
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
            self.assertIn("footer_error_test: ok", result.stdout)


if __name__ == "__main__":
    unittest.main()
