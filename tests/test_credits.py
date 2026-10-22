"""The credits roll (src/credits.h): timeline, layout and the line table (tests/credits_test.c), the DCM1 writer of its music, the d40 build step.
Run: python -m unittest tests.test_credits
"""
import shutil
import struct
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools/assets"))
CC = shutil.which("gcc") or shutil.which("cc")


class CreditsTest(unittest.TestCase):
    @unittest.skipUnless(CC, "no C compiler")
    def test_timeline_and_table(self):
        with tempfile.TemporaryDirectory() as t:
            exe = Path(t) / "credits_test.exe"
            subprocess.run([CC, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), "-I", str(ROOT / "third_party/sh4zam/include"),
                            str(ROOT / "tests/credits_test.c"), str(ROOT / "src/credits.c"), str(ROOT / "src/credits_text.c"), "-lm", "-o", str(exe)], check=True)
            subprocess.run([str(exe)], check=True)

    def test_dcm1(self):
        import export_credits_audio as eca
        data = eca.dcm1(b"\x01\x00\x02\x00" * 3)
        self.assertEqual(struct.unpack("<4sIII", data[:16]), (b"DCM1", 22050, 0, 12))
        with self.assertRaises(ValueError):
            eca.dcm1(b"\x00\x00")

    def test_d40_build_and_stage(self):
        import build_map
        self.assertIn("credits-audio", build_map.steps("d40"))
        self.assertNotIn("credits-audio", build_map.steps("d20"))
        self.assertTrue(build_map.disc_file("audio/credits.dcm"))


if __name__ == "__main__":
    unittest.main()
