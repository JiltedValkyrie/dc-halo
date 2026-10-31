"""OUTPOST stat bonuses (Halo: DCE DEPARTURE, not OpenCE): src/outpost_caps.h, docs/archive/outpost/OUTPOST.md 3.7. The host test sums every source at its maximum and fails when a stat
is over its cap, pins REVIVE TIME as the one 40 % exception, armour tiers replacing each other, and OUTPOST off changing nothing."""
import os
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


class Caps(unittest.TestCase):
    def test_host(self):
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not cc:
            self.skipTest("needs a compiler")
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / "t.exe"
            subprocess.run([cc, "-std=c11", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), str(ROOT / "tests/outpost_caps_test.c"), "-o", str(exe)], check=True)
            out = subprocess.run([str(exe)], capture_output=True, text=True)
        self.assertEqual(out.returncode, 0, out.stdout)
        self.assertIn("outpost_caps_test: ok", out.stdout)
        self.assertIn("armour 2 shield 100 move 30 melee 50", out.stdout)   # the plan's table, tier 2 (these replace tier 1's)

    def test_header_has_no_platform_includes(self):
        text = (ROOT / "src/outpost_caps.h").read_text(encoding="utf-8")
        self.assertNotIn("kos.h", text)
        self.assertNotIn("<math.h>", text)


if __name__ == "__main__":
    unittest.main()
