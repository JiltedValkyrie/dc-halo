"""Parser fuzz under ASAN + UBSAN: peer wire parsers (net_parse_fuzz_test.c) and the signed list response (test_directory_dce covers the signed path)."""
import os
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

from tests import host_cc

ROOT = Path(__file__).resolve().parents[1]
CC = shutil.which(os.environ.get("CC", "gcc"))


@unittest.skipUnless(CC, "needs host gcc")
class NetParseFuzz(unittest.TestCase):
    def test_wire_parsers_survive_bad_lengths_counts_truncation(self):
        host_cc.skip_unless_sanitizer(self, ["-fsanitize=address,undefined"], CC)
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / "fuzz"
            subprocess.run([host_cc.cc_for(['-fsanitize'], CC), "-std=gnu11", "-O1", "-g", "-fsanitize=address,undefined", "-fno-sanitize-recover=all", "-isystem", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"), "-I", str(ROOT / "src"), "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"),
                            str(ROOT / "src/net/opence_distributed.c"), str(ROOT / "src/net/dce_compact.c"), str(ROOT / "tests/net_parse_fuzz_test.c"), "-lm", "-o", str(exe)], check=True)
            out = subprocess.run([str(exe)], capture_output=True, text=True, timeout=240)
            self.assertEqual(out.returncode, 0, out.stderr[-1500:])
            self.assertIn("fuzz ok", out.stdout)


if __name__ == "__main__":
    unittest.main()
