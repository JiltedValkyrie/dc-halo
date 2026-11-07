"""Modem ceiling test rate steps: rates and pins. Says nothing about a real line."""
import os
import shutil
import subprocess
import sys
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


AB = r"""
#define NET_CEILING_AB 1
#define NET_CEILING_STEP_TICKS 3600u
#include "net_ceiling.h"
int main(void) {
    net_ceiling_t c = { 0, 0 };
    for (unsigned s = 0; s < 6; s++) {
        unsigned n = 0, key = 0;
        for (uint32_t t = s * 3600; t < (s + 1) * 3600; t++) if (net_ceiling_due(&c, t)) { n++; if (!(t % 60)) key++; }
        const unsigned want = s & 1 ? 900 : 1200;
        if (n + 1 < want || n > want + 1) return 1 + (int)s;
        if (key != 60) return 10 + (int)s;
    }
    if (net_ceiling_step(1000000) != 5 || net_ceiling_hz2[5] != 15) return 20;   /* 7.5, today's rate, holds */
    return 0;
}
"""

ROWS = """CEIL STEP 0 HZ 10.0 ms=1000 ping=0 rx=0 lost=0 gaps=0
NET A ms=1000 rtt=200 q=1 txB/s 1000 rxB/s 900 pkts 100 lost 10 late 0 dup 0 drop 0 off 0 txp 0 refused 0 kt 4:1/14 8:10/1000 kr 5:1/14 7:15/1050
NET A ms=2000 rtt=210 q=1 txB/s 1200 rxB/s 900 pkts 115 lost 11 late 0 dup 0 drop 0 off 0 txp 0 refused 0 kt 4:1/14 8:10/1000 kr 7:15/1050
CEIL STEP 1 HZ 7.5 ms=3000 ping=210 rx=115 lost=11 gaps=0
NET A ms=3000 rtt=220 q=1 txB/s 800 rxB/s 900 pkts 130 lost 13 late 0 dup 0 drop 0 off 0 txp 0 refused 0 kt 4:1/14 8:7/700 kr 5:1/14 7:15/1050
NET A ms=4000 rtt=230 q=1 txB/s 800 rxB/s 900 pkts 145 lost 13 late 0 dup 0 drop 0 off 0 txp 0 refused 0 kt 4:1/14 8:7/700 kr 5:1/14 7:15/1050
"""
HOPS = """HOP ms=1793000000000 ppp0 rx 100 err 0 tx 50 wlan0 rx 60 tx 110 drop 0 retries 5 failed 1
HOP ms=1793000005000 ppp0 rx 175 err 2 tx 90 wlan0 rx 100 tx 180 drop 0 retries 9 failed 1
"""


class Report(unittest.TestCase):
    def test_report(self):
        with tempfile.TemporaryDirectory() as d:
            log, hop = Path(d) / "host.log", Path(d) / "hop.log"
            log.write_text(ROWS, encoding="utf-8")
            hop.write_text(HOPS, encoding="utf-8")
            out = subprocess.run([sys.executable, str(ROOT / "tools/net/ceiling_report.py"), str(log), "--hops", str(hop)], capture_output=True, text=True, check=True, timeout=30).stdout
        self.assertRegex(out, r"10\.0 Hz .*up lost 1 of 16 ")     # the row at each step's first second belongs to that step's delta
        self.assertRegex(out, r"7\.5 Hz .*up lost 2 of 32 ")
        self.assertIn("ppp0 rx 75 err 2 wlan0 tx 70 retries 4 failed 0", out)


class Ceiling(unittest.TestCase):
    def test_ab_rates(self):
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not cc:
            self.skipTest("no host C compiler")
        with tempfile.TemporaryDirectory() as d:
            src, exe = Path(d) / "t.c", Path(d) / "t"
            src.write_text(AB, encoding="utf-8")
            subprocess.run([cc, "-std=c11", "-O2", "-Wall", "-Wextra", "-Werror", "-Wno-unused-const-variable", "-I", str(ROOT / "src"), str(src), "-o", str(exe)], check=True, timeout=60)
            self.assertEqual(subprocess.run([str(exe)], timeout=30).returncode, 0)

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
