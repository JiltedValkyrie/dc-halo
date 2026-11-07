"""Nibble admission CRC equals the bitwise CRC (tests/net_manifest_crc_test.c). Set DCE_ADMISSION_ROOT to a staged disc tree for the real-data pass."""
import os
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
CC = shutil.which(os.environ.get("CC", "gcc")) or shutil.which("cc")


@unittest.skipUnless(CC, "no C compiler")
class ManifestCrcTests(unittest.TestCase):
    def run_test(self, *args):
        with tempfile.TemporaryDirectory() as t:
            exe = Path(t) / "t.exe"
            subprocess.run([CC, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), str(ROOT / "tests/net_manifest_crc_test.c"),
                            str(ROOT / "src/net/net_manifest_io.c"), "-o", str(exe)], check=True)
            return subprocess.run([str(exe), *args], capture_output=True, text=True)

    def test_edge_lengths(self):
        out = self.run_test()
        self.assertEqual((out.returncode, out.stdout.strip()), (0, "ok"), out.stderr)

    @unittest.skipUnless(os.environ.get("DCE_ADMISSION_ROOT"), "DCE_ADMISSION_ROOT not set")
    def test_real_admission_tree(self):
        extra = [os.environ["DCE_ADMISSION_BOOT"]] if os.environ.get("DCE_ADMISSION_BOOT") else []
        out = self.run_test(os.environ["DCE_ADMISSION_ROOT"], os.environ.get("DCE_ADMISSION_MAP", "bloodgulch"), *extra)
        self.assertEqual(out.returncode, 0, out.stderr)
        print(out.stdout.strip())


if __name__ == "__main__":
    unittest.main()
