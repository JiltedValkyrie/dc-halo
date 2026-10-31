"""OUTPOST earned armour (Halo: DCE DEPARTURE, not OpenCE): src/outpost_armour.h, docs/archive/outpost/OUTPOST.md 3.7: the story unlocks (C05 MARK V, C15 MARK VI, the save's tier byte a floor), shown tier, the ARMOUR UP trigger, bodies by tier
and gender, the campaign MASTER CHIEF setting ignored in OUTPOST."""
import os
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


class Armour(unittest.TestCase):
    def test_host(self):
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not cc:
            self.skipTest("needs a compiler")
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / "t.exe"
            subprocess.run([cc, "-std=c11", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), str(ROOT / "tests/outpost_armour_test.c"), "-o", str(exe)], check=True)
            out = subprocess.run([str(exe)], capture_output=True, text=True)
        self.assertEqual(out.returncode, 0, out.stdout)
        self.assertIn("outpost_armour_test: ok", out.stdout)


if __name__ == "__main__":
    unittest.main()
