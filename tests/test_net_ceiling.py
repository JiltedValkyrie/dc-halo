"""Modem ceiling test rate steps: rates and pins. Says nothing about a real line."""
import os
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
C = r"""
#define NET_CEILING_STEP_TICKS 300u
#include "net_ceiling.h"
int main(void) {
    static const unsigned want[4] = { 100, 125, 150, 200 };
    net_ceiling_t c = { 0, 0 };
    for (unsigned s = 0; s < 4; s++) {
        unsigned n = 0, key = 0;
        for (uint32_t t = s * 300; t < (s + 1) * 300; t++) if (net_ceiling_due(&c, t)) { n++; if (!(t % 30)) key++; }
        if (n + 1 < want[s] || n > want[s] + 1) return 1 + (int)s;
        if (key != (s == 1 ? 5u : 10u)) return 5 + (int)s;   /* 12.5 Hz meets the multiples of 60, the others of 30 */
    }
    if (net_ceiling_step(100000) != 3) return 9;   /* the last rate holds */
    if (net_ceiling_due(&c, 1199)) return 10;      /* the same tick twice: one send */
    if (!net_ceiling_due(&c, 0)) return 11;        /* a new match starts over */
    return 0;
}
"""


class Ceiling(unittest.TestCase):
    def test_rates(self):
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not cc:
            self.skipTest("no host C compiler")
        with tempfile.TemporaryDirectory() as d:
            src, exe = Path(d) / "t.c", Path(d) / "t"
            src.write_text(C, encoding="utf-8")
            subprocess.run([cc, "-std=c11", "-O2", "-Wall", "-Wextra", "-Werror", "-Wno-unused-const-variable", "-I", str(ROOT / "src"), str(src), "-o", str(exe)], check=True, timeout=60)
            self.assertEqual(subprocess.run([str(exe)], timeout=30).returncode, 0)

    def test_off_by_default(self):
        mk = (ROOT / "mk/mp.mk").read_text(encoding="utf-8")
        self.assertIn("NET_CEILING_TEST ?= 0", mk)
        self.assertIn("MP_UPLOAD_LOG ?= 0", mk)
        level = (ROOT / "src/level.c").read_text(encoding="utf-8")
        self.assertEqual(level.count('#include "net_ceiling.h"'), 1)
        before = level[:level.index('#include "net_ceiling.h"')]
        self.assertTrue(before.rstrip().endswith("#if defined(NET_CEILING_TEST) && NET_CEILING_TEST"))


if __name__ == "__main__":
    unittest.main()
