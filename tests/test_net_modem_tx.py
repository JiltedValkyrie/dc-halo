"""Modem send: loops like KOS on a healthy line, ends only on a stopped one, never for good. Host only, never modem proof."""
import os
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
C = r'''
#include <string.h>
#include "net/net_modem_tx.h"
static int refuse, cts = 1, connected = 1, trickle; static uint32_t now; static uint8_t out[64]; static int out_n, waits, writes;
static int rd(void *c) { (void)c; return cts; }
static int w(void *c, const uint8_t *d, int n) { (void)c; writes++; if (refuse) { refuse--; return 0; } if (n > 2) n = 2; memcpy(out + out_n, d, (size_t)n); out_n += n; return n; }
static int con(void *c) { (void)c; return connected; }
static uint32_t tm(void *c) { (void)c; return now; }
static void wt(void *c) { (void)c; now += 10; waits++; if (trickle && now % 4000 == 0) { refuse = 0; } }
static const net_modem_io_t io = { rd, w, con, tm, wt, NULL };
int main(void) {
    net_modem_frame_t f; memset(&f, 0, sizeof f);
    const uint8_t a[] = { 1, 2, 3, 4, 5 };
    refuse = 300;
    if (net_modem_tx_piece(&f, &io, a, 5, 0, 5000)) return 1;       /* CHECK: 3 s full ring, partial takes: whole piece, no cut */
    if (out_n != 5 || memcmp(out, a, 5)) return 2;
    if (net_modem_tx_piece(&f, &io, a, 1, 1, 5000)) return 3;
    out_n = 0; now = 0; trickle = 1; refuse = 100000;
    if (net_modem_tx_piece(&f, &io, a, 2, 1, 5000)) return 4;       /* CHECK: slower than the limit in total is fine while bytes move */
    trickle = 0; out_n = 0; waits = 0; connected = 0; refuse = 100000;
    if (!net_modem_tx_piece(&f, &io, a, 1, 0, 5000) || waits) return 5;   /* CHECK: no carrier: no wait */
    connected = 1; refuse = 0;
    if (!net_modem_tx_piece(&f, &io, a, 1, 0, 5000)) return 6;      /* CHECK: rest of that frame dropped */
    if (!net_modem_tx_piece(&f, &io, a, 1, 1, 5000) || out_n) return 7;
    if (net_modem_tx_piece(&f, &io, a, 2, 1, 5000) || out_n != 2) return 8;   /* CHECK: carrier back, next frame whole: not sticky */
    now = 0; waits = 0; writes = 0; cts = 0;
    if (!net_modem_tx_piece(&f, &io, a, 1, 0, 2000)) return 9;      /* CHECK: CTS stuck low: bounded, and the driver is never called */
    if (writes || waits != 200 || f.stalls != 1) return 10;
    cts = 1; waits = 0; writes = 0;
    if (!net_modem_tx_piece(&f, &io, a, 1, 1, 2000) || writes) return 11;   /* CHECK: the rest of that frame drops */
    refuse = 100000; writes = 0;
    if (!net_modem_tx_piece(&f, &io, a, 1, 1, 2000) || waits || writes != 1) return 12;   /* CHECK: stalled: a later frame gets one try, no wait */
    if (!net_modem_tx_piece(&f, &io, a, 1, 1, 2000) || waits || f.stalls != 1) return 13;   /* CHECK: one stall counts once */
    refuse = 0; out_n = 0;
    if (net_modem_tx_piece(&f, &io, a, 2, 1, 2000) || out_n != 2 || f.stalled) return 14;   /* CHECK: the line comes back without a dial: frames whole */
    now = 0; refuse = 100000; waits = 0;
    if (!net_modem_tx_piece(&f, &io, a, 1, 1, 2000) || waits != 200 || f.stalls != 2) return 15;   /* CHECK: recovered, so the next stall waits and counts again */
    memset(&f, 0, sizeof f); refuse = 0; out_n = 0;
    if (net_modem_tx_piece(&f, &io, a, 2, 1, 2000) || out_n != 2 || f.stalls) return 16;   /* CHECK: a new dial clears it */
    memset(&f, 0, sizeof f); now = 0; waits = 0; writes = 0; out_n = 0; refuse = 100000;
    if (!net_modem_tx_piece_capped(&f, &io, a, 2, 1, 2000, 16) || waits != 2 || f.stalls || f.stalled || f.capped != 1 || out_n) return 17;   /* CHECK: game thread: full ring holds it 16 ms, frame drops whole, no stall */
    waits = 0;
    if (!net_modem_tx_piece_capped(&f, &io, a, 2, 1, 2000, 16) || waits) return 18;   /* CHECK: a second packet in the same game frame does not wait again */
    for (int i = 0; i < 300 && !f.stalled; i++) { now += 10; net_modem_tx_piece_capped(&f, &io, a, 2, 1, 2000, 16); }
    if (!f.stalled || f.stalls != 1) return 19;   /* CHECK: the stall clock runs across frames: a stopped line is still found at 2 s, no 2 s hold */
    refuse = 0; out_n = 0;
    if (net_modem_tx_piece_capped(&f, &io, a, 2, 1, 2000, 16) || out_n != 2 || f.stalled) return 20;   /* CHECK: the first byte ends the stall */
    return 0;
}
'''


class ModemTx(unittest.TestCase):
    def test_bound(self):
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not cc:
            self.skipTest("no host C compiler")
        with tempfile.TemporaryDirectory() as d:
            src, exe = Path(d) / "t.c", Path(d) / "t"
            src.write_text(C, encoding="utf-8")
            subprocess.run([cc, "-std=c11", "-O2", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), str(src), "-o", str(exe)], check=True, timeout=60)
            self.assertEqual(subprocess.run([str(exe)], timeout=30).returncode, 0)

    def test_shipping_shape(self):
        kos = (ROOT / "src/net/net_kos.c").read_text(encoding="utf-8")
        mk = (ROOT / "mk/mp.mk").read_text(encoding="utf-8")
        self.assertIn("net_modem_tx_piece_capped(", kos)
        self.assertNotIn("thd_set_prio(net.ppp_thd", kos)
        self.assertNotIn("wrap=thd_pass", mk)
        self.assertNotIn("NET_MODEM_CONTROL", kos + mk)


if __name__ == "__main__":
    unittest.main()
