"""Menu fuzz (Junior, QA): tests/menu_fuzz_test.c mashes seeded buttons through the real menu.c (campaign running or not, all unlocks or none, dev image or not)."""
import os
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


class MenuFuzz(unittest.TestCase):
    def test_no_crash_cursors_in_range_and_b_leaves(self):
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not cc:
            self.skipTest("host gcc unavailable")
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / "fuzz.exe"
            subprocess.run([cc, "-std=c11", "-include", str(ROOT / "tests/host_no_dialogs.h"), "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"),
                            str(ROOT / "tests/menu_fuzz_test.c"), str(ROOT / "src/menu.c"), str(ROOT / "src/controls.c"), str(ROOT / "src/map.c"), "-o", str(exe)], check=True)
            result = subprocess.run([str(exe), "200", "600"], capture_output=True, text=True, cwd=ROOT, timeout=300)
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
            self.assertIn("0 failures", result.stdout)


if __name__ == "__main__":
    unittest.main()
