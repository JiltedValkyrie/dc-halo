"""Piñata glow colour (src/pinata_glow.h) on the host: tests/pinata_glow_test.c."""
import os
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
MSYS_GCC = Path("C:/msys64/mingw64/bin/gcc.exe")


def host_cc():
    return str(MSYS_GCC) if MSYS_GCC.exists() else shutil.which("gcc")


@unittest.skipUnless(host_cc(), "needs a host C compiler")
class PinataGlow(unittest.TestCase):
    def test_colours(self):
        cc = host_cc()
        env = dict(os.environ)
        env["PATH"] = str(Path(cc).parent) + os.pathsep + env.get("PATH", "")
        with tempfile.TemporaryDirectory() as directory:
            exe = Path(directory) / "pinata_glow_test.exe"
            subprocess.run([cc, "-std=c11", "-O2", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), str(ROOT / "tests/pinata_glow_test.c"), "-o", str(exe)], check=True, env=env)
            run = subprocess.run([str(exe)], capture_output=True, text=True, env=env)
            self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
            self.assertIn("pinata_glow: ok", run.stdout)


if __name__ == "__main__":
    unittest.main()
