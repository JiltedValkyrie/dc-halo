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
                        "-Isrc", "-Itests/fixtures/mp_data_kos", "tests/discio_retry_test.c", "-o", cls.exe], check=True, cwd=ROOT)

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
        """sfx.c reads sfx_index.bin with a plain fread: only the wrap reaches it."""
        code, r, out = self.run_mode("wrapped-raw")
        self.assertEqual(code, 0, out)
        self.assertEqual((r["short"], r["wrong"]), (0, 0), out)
        self.assertGreater(r["failed_requests"], 0, out)
        self.assertIn("DISC RETRY stream request", out)

    def test_true_error_still_fails_after_the_tries(self):
        code, r, out = self.run_mode("dead")
        self.assertEqual(code, 1, out)
        self.assertEqual(r["at"], 0, out)
        self.assertEqual(r["sleeps"], 8, out)
        self.assertEqual(r["failed_requests"], 9, out)

    def test_stream_tail_guard(self):
        """F-MP-DISC-TAIL: source pin only; a read ending in the last 31 B of a sector stays off the stream, MP ELF only."""
        body = (SRC / "discio.c").read_text(encoding="utf-8")
        at = body.index("F-MP-DISC-TAIL")
        self.assertLess(body.rindex("defined(DCE_MULTIPLAYER)", 0, at), at)
        self.assertIn("% DISC_SECTOR > DISC_SECTOR - 32u", body)
        self.assertIn("fread(bounce + 1, 1, want, f)", body)

    def test_wired_in_the_mp_elf_only(self):
        self.assertIn("-Wl,--wrap=cdrom_stream_request", (ROOT / "mk/mp.mk").read_text(encoding="utf-8"))
        self.assertNotIn("--wrap=cdrom_stream_request", (ROOT / "Makefile").read_text(encoding="utf-8"))
        body = (SRC / "discio.c").read_text(encoding="utf-8")
        self.assertLess(body.index("defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER && defined(_arch_dreamcast)\n/* F-MP-DISC-RETRY"), body.index("__wrap_cdrom_stream_request"))


if __name__ == "__main__":
    unittest.main()
