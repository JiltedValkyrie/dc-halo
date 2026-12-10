"""Public crossplay list reader: synthetic rows only; no network, no real host."""
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest
from tests import host_cc

ROOT = Path(__file__).resolve().parents[1]
CC = shutil.which(os.environ.get("CC", "gcc"))


class CrossplayCatalog(unittest.TestCase):
    def test_reader_plain_and_sanitized(self):
        if not CC:
            self.skipTest("requires host C compiler")
        with tempfile.TemporaryDirectory(prefix="crossplay-catalog-") as tmp:
            for mode, flags in (("strict", ["-O2"]),
                                ("sanitize", ["-O1", "-g", "-fsanitize=address,undefined"])):
                with self.subTest(mode=mode):
                    host_cc.skip_unless_sanitizer(self, flags, CC)
                    exe = Path(tmp) / (mode + ".exe")
                    subprocess.run([host_cc.cc_for(flags, CC), "-std=c11", "-Wall", "-Wextra", "-Werror", *flags,
                                    "-I", str(ROOT / "src"), "-I", str(ROOT / "src/net"), str(ROOT / "tests/crossplay_catalog_test.c"),
                                    str(ROOT / "src/net/crossplay_catalog.c"), str(ROOT / "src/net/crossplay_limits.c"), str(ROOT / "src/net/opence_content.c"), "-o", str(exe)],
                                   capture_output=True, text=True, check=True, timeout=90)
                    run = subprocess.run([str(exe)], capture_output=True, text=True, timeout=30)
                    self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
                    self.assertIn("crossplay_catalog: 0 failures", run.stdout)


if __name__ == "__main__":
    unittest.main()
