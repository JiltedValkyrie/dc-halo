"""OUTPOST grunt (Halo: DCE DEPARTURE, not OpenCE; docs/archive/outpost/OUTPOST.md "GRUNT"): a byte edited save with a banned or reserved callsign loads unchanged and gets the grunt
body (src/outpost_armour.h oa_body) while the others read LOSR; tests/outpost_grunt_test.c is the host side."""
import os
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


class GruntSave(unittest.TestCase):
    def test_host(self):
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not cc:
            self.skipTest("needs a compiler")
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / "t.exe"
            subprocess.run([cc, "-std=c11", "-O2", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), str(ROOT / "tests/outpost_grunt_test.c"),
                            str(ROOT / "src/outpost_vmu.c"), "-lm", "-o", str(exe)], check=True)
            out = subprocess.run([str(exe)], capture_output=True, text=True)
        self.assertEqual(out.returncode, 0, out.stdout)
        self.assertIn("outpost_grunt_test: ok", out.stdout)


if __name__ == "__main__":
    unittest.main()
