"""Menu fuzz (Junior, QA): tests/menu_fuzz_test.c mashes seeded buttons through the real menu.c (campaign running or not, all unlocks or none, dev image or not)."""
import os
import re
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
            header = (ROOT / "src/menu.h").read_text(encoding="utf-8")
            flags = []
            if "PAGE_DEFAULTS_CONFIRM" in header:   # the menus branch (F-MENU-REDO 3b): other pages and rows, see the macros in menu_fuzz_test.c
                last = re.search(r"(PAGE_[A-Z_0-9]+)\s*\}\s*menu_page_t", header)
                self.assertTrue(last, "menu_page_t enum not found")
                # EXTRAS (her 11-04 night) is a macro past the enum (PAGE_DEBUG + 6, menu.h): the fuzz's last page; #212 PAGE_FILTER_ASK (PAGE_DEBUG + 14) is the newest
                flags = ["-DMENU_FUZZ_3B", f"-DMENU_LAST_PAGE={"(int)PAGE_FILTER_ASK" if "PAGE_FILTER_ASK" in header else "(int)PAGE_SKULLS" if "PAGE_SKULLS" in header else "(int)PAGE_EXTRAS" if "PAGE_EXTRAS" in header else last.group(1)}"]
            subprocess.run([cc, "-std=c11", "-fasm", *flags, "-include", str(ROOT / "tests/host_no_dialogs.h"), "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"),
                            str(ROOT / "tests/menu_fuzz_test.c"), str(ROOT / "src/menu.c"), str(ROOT / "src/lang.c"), str(ROOT / "src/controls.c"), str(ROOT / "src/map.c"), "-o", str(exe)], check=True)
            result = subprocess.run([str(exe), "200", "600"], capture_output=True, text=True, cwd=ROOT, timeout=300)
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
            self.assertIn("0 failures", result.stdout)


if __name__ == "__main__":
    unittest.main()
