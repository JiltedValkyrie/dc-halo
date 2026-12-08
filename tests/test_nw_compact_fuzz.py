"""Compact codec fuzz (issue #240 A8): dce_compact.c decoders and the opence_distributed.c compact wrappers (kinds 96, 98, 99, 100) on
valid and mutated streams, plain and under ASan + UBSan (tests/nw_compact_fuzz_test.c). Fixed seed; the run must reach the OK paths."""
import os
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

from tests import host_cc

ROOT = Path(__file__).resolve().parents[1]
CC = shutil.which(os.environ.get("CC", "gcc")) or shutil.which("cc")
VARIANTS = (
    ("strict", ["-O2"]),
    ("sanitize", ["-O1", "-g", "-fsanitize=address,undefined", "-fno-sanitize-recover=all"]),
)


@unittest.skipUnless(CC, "needs host C compiler")
class CompactFuzz(unittest.TestCase):
    def test_compact_decoders_survive_mutation(self):
        with tempfile.TemporaryDirectory(prefix="nw-compact-fuzz-") as tmp:
            for mode, flags in VARIANTS:
                with self.subTest(mode=mode):
                    host_cc.skip_unless_sanitizer(self, flags, CC)
                    exe = Path(tmp) / (mode + ".exe")
                    subprocess.run([host_cc.cc_for(flags, CC), "-std=gnu11", "-Wall", "-Wextra", "-Werror", *flags,
                                    "-isystem", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"), "-I", str(ROOT / "src"), "-I", str(ROOT / "src/net"),
                                    str(ROOT / "tests/nw_compact_fuzz_test.c"), str(ROOT / "src/net/opence_distributed.c"),
                                    str(ROOT / "src/net/dce_compact.c"), "-lm", "-o", str(exe)],
                                   capture_output=True, text=True, check=True, timeout=240)
                    run = subprocess.run([str(exe)], capture_output=True, text=True, timeout=600)
                    self.assertEqual(run.returncode, 0, (run.stdout + run.stderr)[-3000:])
                    self.assertIn("compact fuzz ok", run.stdout)
                    for path in ("object=", "unit=", "object_state=", "state="):
                        self.assertNotIn(path + "0 ", run.stdout + " ", f"fuzz never reached the OK path {path}")


if __name__ == "__main__":
    unittest.main()
