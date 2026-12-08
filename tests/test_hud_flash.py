"""Exact HUD flash boundaries using the production implementation, no assets."""
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
CC = shutil.which(os.environ.get("CC", "gcc"))


class FlashBoundary(unittest.TestCase):
    def run_flash(self, flags):
        if not CC:
            self.skipTest("host C compiler unavailable")
        include = Path(os.environ.get("SH4ZAM", ROOT / "third_party/SH4DER-PVR/third_party/sh4zam")) / "include"
        with tempfile.TemporaryDirectory(prefix="hud-flash-") as tmp:
            exe = Path(tmp) / "flash.exe"
            subprocess.run([CC, "-std=c11", "-fasm", "-O2", "-Wall", "-Wextra", "-Werror",
                            "-ffunction-sections", "-fdata-sections", *flags,
                            "-I", str(ROOT / "src"), "-isystem", str(include),
                            str(ROOT / "tests/hud_flash_test.c"), str(ROOT / "src/hud_layout.c"),
                            "-Wl,--gc-sections", "-lm", "-o", str(exe)], check=True, timeout=90)
            run = subprocess.run([str(exe)], capture_output=True, text=True, timeout=20)
            self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
            self.assertIn("0 failures, 18 exact boundary checks", run.stdout)

    def test_strict_boundaries(self):
        self.run_flash([])

    def test_game_math_boundaries(self):
        self.run_flash(["-ffast-math", "-ffp-contract=fast"])

    @unittest.skipIf(os.name == "nt", "sanitizer harness uses the POSIX compiler")
    def test_sanitized_boundaries(self):
        self.run_flash(["-O1", "-g", "-fsanitize=address,undefined,float-cast-overflow",
                        "-fno-sanitize-recover=all", "-fno-omit-frame-pointer"])


if __name__ == "__main__":
    unittest.main()
