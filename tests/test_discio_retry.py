"""F-MP-DISC-RETRY: a stream request refused because the last one is still marked in progress never reaches the caller as a short read.

tests/discio_retry_test.c runs src/discio.c as the MP ELF builds it against a model of KOS iso_read. Control: the raw path fails without the fixes. Needs host gcc."""
import os
import re
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SRC = ROOT / "src"
CC = shutil.which(os.environ.get("CC", "gcc"))


@unittest.skipIf(not CC, "host gcc unavailable")
class StreamRequestRefused(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tmp = tempfile.TemporaryDirectory()
        cls.exe = str(Path(cls.tmp.name) / "t")
        subprocess.run([CC, "-std=gnu17", "-O1", "-Wall", "-Wextra", "-Werror", "-D_arch_dreamcast", "-DDCE_MULTIPLAYER=1",
                        "-Isrc", "-Itests/fixtures/mp_data_kos", "-Ithird_party/SH4DER-PVR/tools/netload",
                        "tests/discio_retry_test.c", "-o", cls.exe], check=True, cwd=ROOT)

    @classmethod
    def tearDownClass(cls):
        cls.tmp.cleanup()

    def run_mode(self, mode):
        run = subprocess.run([self.exe, mode], capture_output=True, text=True)
        row = next(line for line in run.stdout.splitlines() if line.startswith(mode + " "))
        return run.returncode, {k: int(v) for k, v in re.findall(r"(\w+)=(\d+)", row)}, run.stdout

    def test_control_raw_read_fails_without_either_layer(self):
        code, r, out = self.run_mode("raw")
        self.assertEqual(code, 1, out)
        self.assertEqual(r["short"], 1, out)
        self.assertGreater(r["failed_requests"], 0, out)

    def test_routed_read_retries_and_returns_the_right_bytes(self):
        code, r, out = self.run_mode("routed")
        self.assertEqual(code, 0, out)
        self.assertEqual((r["short"], r["wrong"]), (0, 0), out)
        self.assertGreater(r["failed_requests"], 0, out)
        self.assertGreater(r["sleeps"], 0, out)
        self.assertIn("DISC RETRY read at", out)

    def test_wrap_covers_a_raw_fread(self):
        """sfx.c reads sfx_index.bin with a plain fread: only the wrap reaches it. The wrap
        waits for a short request's transfer, so the next request is never refused."""
        code, r, out = self.run_mode("wrapped-raw")
        self.assertEqual(code, 0, out)
        self.assertEqual((r["short"], r["wrong"]), (0, 0), out)
        self.assertEqual(r["failed_requests"], 0, out)

    def test_true_error_still_fails_after_the_tries(self):
        code, r, out = self.run_mode("dead")
        self.assertEqual(code, 1, out)
        self.assertEqual(r["at"], 0, out)
        self.assertEqual(r["sleeps"], 8, out)
        self.assertEqual(r["failed_requests"], 9, out)

    def test_tail_read_past_end_of_file_never_streams_the_tail(self):
        """F-MP-DISC-TAIL, review 2026-11-09 S1: a read past end of file streams only to the last whole sector of the real end, the rest by KOS's cache.
        Model run: file end 28 B short of a sector (models.pak shape), aligned and misaligned destinations."""
        run = subprocess.run([self.exe, "tail"], capture_output=True, text=True)
        cases = {}
        for line in run.stdout.splitlines():
            m = re.match(r"case (\w+) dst=(\d+) got=(\d+) expect=(\d+) wrong=(\d+) tail_hangs=(\d+)", line)
            if m:
                cases[(m[1], int(m[2]))] = tuple(int(v) for v in m.groups()[2:])
        names = ("inside", "at_eof", "past_100", "past_2030", "past_5000", "larger_than_left", "plain_end")
        self.assertEqual(set(cases), {(n, d) for n in names for d in (0, 4)}, run.stdout)
        for key, (got, expect, wrong, hangs) in cases.items():
            self.assertEqual((got, wrong, hangs), (expect, 0, 0), (key, run.stdout))
        self.assertEqual(cases[("larger_than_left", 0)][1], 5000)
        self.assertEqual(run.returncode, 0, run.stdout)

    def test_stream_tail_guard(self):
        """F-MP-DISC-TAIL: source pin only; a read ending in the last 31 B of a sector stays off the stream, both ELFs since #435 (the retry layers stay MP only)."""
        body = (SRC / "discio.c").read_text(encoding="utf-8")
        at = body.index("F-MP-DISC-TAIL: a read ending")
        self.assertIn("#if defined(_arch_dreamcast)   /* #435", body[at - 200:at])
        self.assertIn("% DISC_SECTOR > DISC_SECTOR - 32u", body)
        self.assertIn("fread(bounce + 1, 1, want, f)", body)

    def test_stream_wrap_in_both_elfs(self):
        mp_mk = (ROOT / "mk/mp.mk").read_text(encoding="utf-8")
        self.assertIn("-Wl,--wrap=cdrom_stream_request", mp_mk)
        self.assertIn("CAMP_DISC_WRAPS = -Wl$(comma)--wrap=cdrom_stream_request",
                      (ROOT / "Makefile").read_text(encoding="utf-8"))
        body = (SRC / "discio.c").read_text(encoding="utf-8")
        self.assertLess(body.index("#if defined(_arch_dreamcast)\n/* F-MP-DISC-RETRY"),
                        body.index("__wrap_cdrom_stream_request"))


if __name__ == "__main__":
    unittest.main()
