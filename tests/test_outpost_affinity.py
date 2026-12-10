"""OUTPOST affinity (Halo: DCE DEPARTURE, not OpenCE): the rules of src/outpost_affinity.h (docs/archive/outpost/OUTPOST.md 3.2) run on the host by tests/outpost_affinity_test.c, and the
run cap pinned to the header. Run: python tests/test_outpost_affinity.py"""
import os
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
CC = shutil.which(os.environ.get("CC", "gcc")) or shutil.which("cc")


def read(path):
    return (ROOT / path).read_text(encoding="utf-8")


@unittest.skipUnless(CC, "needs a compiler")
class Host(unittest.TestCase):
    def test_rules(self):
        with tempfile.TemporaryDirectory() as t:
            exe = Path(t) / "t.exe"
            subprocess.run([CC, "-std=c11", "-O2", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), str(ROOT / "tests/outpost_affinity_test.c"), "-o", str(exe)], check=True)
            out = subprocess.run([str(exe)], capture_output=True, text=True)
        self.assertEqual(out.returncode, 0, out.stdout)
        self.assertIn("outpost_affinity_test: ok", out.stdout)


class Pins(unittest.TestCase):
    def test_run_cap_in_the_header(self):
        h = read("src/outpost_affinity.h")
        self.assertIn("#define OAF_RUN_CAP_HALF 16u", h)

    def test_portable_and_no_secrets(self):
        h = read("src/outpost_affinity.h")
        for bad in ("kos.h", "<dc/", "float x", "sqrtf", "shz_"):
            self.assertNotIn(bad, h)
        for secret in ("Itagaki", "jiggle", "Halo 2 Chief"):
            self.assertNotIn(secret, h)
        self.assertIn("Halo: DCE DEPARTURE, not OpenCE", h)


if __name__ == "__main__":
    unittest.main()
