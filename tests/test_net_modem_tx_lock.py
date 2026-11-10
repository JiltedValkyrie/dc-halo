"""Networking review C10 (2026-11-09): the close thread reads the KOS modem send ring under KOS's own txBufferLockFlag.

The real net_modem_tx_pending() of src/net/net_kos.c is compiled against stubs of the KOS ring and its lock (mdata.c: a try-lock). Lock free: the
count is read once and the lock is released. Lock held elsewhere: the ring counts as pending (1) and is not read. No ring: 0, no lock."""
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
CC = shutil.which(os.environ.get("CC", "gcc"))

HARNESS = r'''
#include <stdio.h>
#include <string.h>
void *txBuffer;
unsigned char txBufferLockFlag;
static int chain_len, lock_calls, unlock_calls, length_calls;
int getChainBufferLength(void *buffer) { (void)buffer; length_calls++; return chain_len; }
int modemDataLockFlag(unsigned char *flag) { lock_calls++; if (*flag) return 0; *flag = 1; return 1; }
void modemDataUnlockFlag(unsigned char *flag) { unlock_calls++; *flag = 0; }
BLOCK
#define CHECK(x) do { if (!(x)) { printf("failed line %d: %s\n", __LINE__, #x); return 1; } } while (0)
int main(void) {
    CHECK(net_modem_tx_pending() == 0 && lock_calls == 0 && length_calls == 0);   /* no ring: 0, no lock */
    txBuffer = &chain_len;
    chain_len = 300;
    CHECK(net_modem_tx_pending() == 300 && lock_calls == 1 && unlock_calls == 1 && length_calls == 1 && txBufferLockFlag == 0);
    lock_calls = unlock_calls = length_calls = 0;
    txBufferLockFlag = 1;   /* the write or the drain holds it */
    CHECK(net_modem_tx_pending() == 1 && lock_calls == 1 && unlock_calls == 0 && length_calls == 0 && txBufferLockFlag == 1);
    txBufferLockFlag = 0;
    CHECK(net_modem_tx_pending() == 300);
    puts("net modem tx lock: PASS");
    return 0;
}
'''


class NetModemTxLock(unittest.TestCase):
    def test_source_reads_the_ring_only_under_its_lock(self):
        source = (ROOT / "src/net/net_kos.c").read_text(encoding="utf-8")
        self.assertEqual(source.count("getChainBufferLength(txBuffer)"), 1, "only the locked helper reads the ring")
        self.assertIn("txBuffer ? net_modem_tx_pending() : -1", source)
        self.assertIn("extern unsigned char txBufferLockFlag;", source)

    def test_helper_behaviour(self):
        if not CC:
            self.skipTest("requires host C compiler")
        source = (ROOT / "src/net/net_kos.c").read_text(encoding="utf-8")
        begin = source.index("extern void *txBuffer;")
        end = source.index("#if NET_MODEM_DIAG\n/* The bytes both ways", begin)
        block = source[begin:end]
        harness = HARNESS.replace("BLOCK", block)
        with tempfile.TemporaryDirectory(prefix="net-modem-tx-lock-") as tmp:
            c = Path(tmp) / "test.c"
            c.write_text(harness, encoding="utf-8")
            exe = Path(tmp) / "test.exe"
            build = subprocess.run([CC, "-std=c11", "-O1", "-Wall", "-Wextra", "-Werror", str(c), "-o", str(exe)],
                                   text=True, capture_output=True, timeout=60)
            self.assertEqual(build.returncode, 0, build.stderr)
            run = subprocess.run([str(exe)], text=True, capture_output=True, timeout=30)
            self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
            self.assertIn("net modem tx lock: PASS", run.stdout)


if __name__ == "__main__":
    unittest.main()
