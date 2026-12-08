"""mw_wrap / mw_wrap_lines never write past their buffers or lose a byte (tests/menu_wrap_test.c, built with -fstack-protector-all): two 150 byte words, a 1000 byte message, one word with no space, empty, NULL, spaces, Latin-1."""
import os
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
MSYS_GCC = Path("C:/msys64/mingw64/bin/gcc.exe")


class MenuWrap(unittest.TestCase):
    def test_wrap_is_bounded(self):
        cc = shutil.which(os.environ.get("CC", "gcc")) or (str(MSYS_GCC) if MSYS_GCC.exists() else None)   # gcc not on PATH but msys is installed: use it, never skip silently
        if not cc:
            self.skipTest("no gcc on PATH and no C:/msys64/mingw64/bin/gcc.exe")
        inc = ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"
        self.assertTrue((inc / "sh4zam/shz_sh4zam.h").exists(), "third_party/SH4DER-PVR/third_party/sh4zam is missing: the host tests need it")
        env = dict(os.environ)
        env["PATH"] = str(Path(cc).parent) + os.pathsep + env.get("PATH", "")
        with tempfile.TemporaryDirectory() as directory:
            exe = Path(directory) / "menu_wrap_test.exe"
            subprocess.run([cc, "-std=c11", "-fasm", "-Wall", "-Wextra", "-Werror", "-fstack-protector-all", "-I", str(ROOT / "src"), "-I", str(inc), str(ROOT / "tests/menu_wrap_test.c"),
                            str(ROOT / "src/menu_widgets.c"), str(ROOT / "src/lang.c"), "-o", str(exe), "-lm"], check=True, env=env)
            result = subprocess.run([str(exe)], capture_output=True, text=True, env=env)
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
            self.assertIn("menu_wrap_test: ok", result.stdout)


if __name__ == "__main__":
    unittest.main()
