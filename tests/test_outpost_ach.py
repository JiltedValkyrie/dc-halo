"""#51 OUTPOST achievements (Halo: DCE DEPARTURE, DCE original): the host test of src/outpost_ach.h (which saved progress earns which of the 11 rows, the Legendary mask's file round trip) and the pins of the
wiring: the OUTPOST-only allowed flag, the three call sites, the Legendary hook. Run: python tests/test_outpost_ach.py"""
import os
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def read(name):
    return (ROOT / name).read_text(encoding="utf-8", errors="replace").replace("\r\n", "\n")


class OutpostAch(unittest.TestCase):
    def test_host(self):
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not cc:
            self.skipTest("needs a compiler")
        with tempfile.TemporaryDirectory() as directory:
            exe = Path(directory) / "t.exe"
            subprocess.run([cc, "-std=c11", "-O2", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), str(ROOT / "tests/outpost_ach_test.c"), str(ROOT / "src/outpost_vmu.c"), "-lm", "-o", str(exe)], check=True)
            result = subprocess.run([str(exe)], capture_output=True, text=True)
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
            self.assertIn("outpost_ach_test: ok", result.stdout)

    def test_wiring(self):
        header, level, main = read("src/profile.h"), read("src/level.c"), read("src/main.c")
        self.assertIn("const int allowed = in_outpost && profile_may_earn();", header)   # the OUTPOST-only allowed flag
        self.assertIn("prf_unlock2(&profile, allowed, PRF_A2_OUTPOST0 + i)", header)
        self.assertEqual(level.count("profile_outpost_award(oach_mask(&outpost), 1);"), 2)   # a chain contract's end and an old mission's end, both before the HALOPOST write
        self.assertEqual(main.count("profile_outpost_award(oach_mask(&outpost), 1);"), 1)   # the menu's write (base, recruit, trust)
        self.assertEqual(level.count("profile_outpost_award("), 2)
        self.assertIn("ff.contract_level == FF_DIFF_LEGENDARY) ops_chain_legend(&outpost, ff.contract);", level)
        self.assertIn("DEPARTURE, #10)"+chr(92)+"n\", ti)", level)   # #10: the detector row's format string is one line (a raw newline in it broke level.c)
        self.assertEqual(read("src/outpost_save.h").count("#define OPS_USED_BYTES (OPS_LEGEND_OFF + 4)"), 1)
        self.assertEqual(int(read("src/outpost_ach.h").split("#define OACH_ROWS ")[1].split()[0]), 11)


if __name__ == "__main__":
    unittest.main()
