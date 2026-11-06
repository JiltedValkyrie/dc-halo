"""detail_store retry guard (docs/archive/campaign/RAM_DEGRADE_LADDER.md): host test of src/alloc_guard.h and source pins on its use in level.c. Run from tests/."""
import re
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
CC = shutil.which("gcc") or shutil.which("cc")


def read(rel):
    return (ROOT / rel).read_text(encoding="utf-8").replace("\r\n", "\n")


class AllocGuardTest(unittest.TestCase):
    @unittest.skipUnless(CC, "no C compiler")
    def test_guard_on_the_host(self):
        with tempfile.TemporaryDirectory() as t:
            exe = Path(t) / "alloc_guard_test.exe"
            subprocess.run([CC, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), str(ROOT / "tests/alloc_guard_test.c"), "-o", str(exe)], check=True)
            self.assertIn("alloc guard ok", subprocess.run([str(exe)], check=True, capture_output=True, text=True).stdout)

    def test_level_uses_it(self):
        level = read("src/level.c")
        self.assertIn("alloc_guard_blocked(&detail_guard, sys_free_ram())", level)
        self.assertIn("alloc_guard_fail(&detail_guard, request, sys_free_ram());", level)
        self.assertRegex(level, r"static void unload_bsp\(void\) \{\n    CHEST_RESET\(\);[^\n]*\n(?:#if SHADERS_TEST\n    ng_lists_free\(\);[^\n]*\n#endif\n)?    alloc_guard_reset\(&detail_guard\);")
        self.assertIn('"DETAIL store failed %u', level)
        self.assertIn('"HEAP after load: free', level)


if __name__ == "__main__":
    unittest.main()
