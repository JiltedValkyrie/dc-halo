"""Production compact-codec regression: unchanged delta must advance its receive chain."""
from pathlib import Path
import os
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
CC = shutil.which(os.environ.get("CC", "gcc"))

class CompactUnchangedDelta(unittest.TestCase):
    def test_unchanged_delta_then_movement_and_truncation(self):
        if not CC:
            self.skipTest("needs host C compiler")
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / "compact_unchanged"
            subprocess.run([CC, "-std=c99", "-O2", "-Wall", "-Wextra", "-Werror",
                            "-I", str(ROOT / "src/net"),
                            str(ROOT / "src/net/dce_compact.c"),
                            str(ROOT / "tests/dce_compact_unchanged_test.c"),
                            "-lm", "-o", str(exe)], check=True, timeout=60)
            result = subprocess.run([str(exe)], capture_output=True, text=True, timeout=30)
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
            self.assertIn("0 failures / 19 checks", result.stdout)

if __name__ == "__main__":
    unittest.main()
