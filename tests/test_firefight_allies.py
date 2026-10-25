"""FIREFIGHT allies (src/firefight_revive.h, src/firefight_allies.h): the host C tests."""
import os
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def build_and_run(test):
    cc = shutil.which(os.environ.get("CC", "gcc"))
    if not cc:
        raise unittest.SkipTest("host gcc unavailable")
    with tempfile.TemporaryDirectory() as tmp:
        exe = Path(tmp) / "t.exe"
        subprocess.run([cc, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror", "-ffast-math", "-I", str(ROOT / "src"), "-I", str(ROOT / "third_party/sh4zam/include"),
                        str(ROOT / "tests" / test), "-lm", "-o", str(exe)], check=True)
        return subprocess.run([str(exe)], capture_output=True, text=True, check=True).stdout


class AlliesTests(unittest.TestCase):
    def test_revive(self):
        self.assertIn("firefight_revive_test: ok", build_and_run("firefight_revive_test.c"))

    def test_allies(self):
        self.assertIn("firefight_allies_test: ok", build_and_run("firefight_allies_test.c"))

    def test_headers_do_not_bring_the_bots_data_in_unasked(self):
        """firefight_allies.h takes 83's orders from firefight_chat_data.h when that header exists and carries the same layout otherwise: the two must not both define them."""
        text = (ROOT / "src/firefight_allies.h").read_text(encoding="utf-8")
        self.assertIn("#ifndef FFB_ORDERS_DEFINED", text)
        self.assertIn('__has_include("firefight_chat_data.h")', text)


if __name__ == "__main__":
    unittest.main()
