"""32 MB RAM mod caps (src/ram32.h): host truth table plus source pins: both caps read KOS's run-time HW_MEMSIZE, no raw
address, no setting or save byte, one serial row. Run from tests/."""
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


class Ram32Test(unittest.TestCase):
    @unittest.skipUnless(CC, "no C compiler")
    def test_truth_table_on_the_host(self):
        with tempfile.TemporaryDirectory() as t:
            exe = Path(t) / "ram32_test.exe"
            subprocess.run([CC, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"),
                            str(ROOT / "tests/ram32_test.c"), "-o", str(exe)], check=True)
            self.assertIn("ram32 ok", subprocess.run([str(exe)], check=True, capture_output=True, text=True).stdout)

    def test_stock_values_unchanged(self):
        h = read("src/ram32.h")
        self.assertRegex(h, r"#define RAM32_MOTION_CARD_RAM_BASE\s+\(256u << 10\)")
        self.assertRegex(h, r"#define RAM32_SFX_BLOCK_READ_BASE\s+\(128u << 10\)")
        self.assertRegex(h, r"#define RAM32_MIN_BYTES \(24u << 20\)")

    def test_callers_use_kos_runtime_size(self):
        level, sfx = read("src/level.c"), read("src/sfx.c")
        self.assertIn("#define MOTION_CARD_RAM_MAX ram32_motion_card_ram_max((uint32_t)HW_MEMSIZE)", level)
        self.assertIn("#define SFX_RAM_BYTES ((uint32_t)HW_MEMSIZE)", sfx)
        self.assertIn("#define SFX_BLOCK_READ_MAX sfx_block_read_max()", sfx)
        self.assertIn("cap = SFX_BLOCK_READ_MAX", sfx)   # the first read cap of sfx_preload_block (it halves when the heap has no hole); block_run takes it as a parameter
        self.assertIn('"RAM MODE: 32 MB console detected: motion card cap %lu KB, sound block %lu KB\\n"', level)
        self.assertRegex(level, r"if \(ram32_active\(\(uint32_t\)HW_MEMSIZE\)\)[^\n]*\n\s+printf\(\"RAM MODE:")

    def test_no_raw_address_or_setting(self):
        h = read("src/ram32.h")
        code = re.sub(r"/\*.*?\*/", "", h, flags=re.S)
        self.assertNotRegex(code, r"0x8[cd]", "ram32.h must not name a RAM address: KOS's HW_MEMSIZE is the only input")
        for rel in ("src/settings.c", "src/settings.h", "src/menu.c", "src/menu_draw.c"):
            p = ROOT / rel
            if p.exists():
                self.assertNotIn("ram32", read(rel).lower(), f"{rel}: no 32 MB setting (her ruling 2026-10-26)")


if __name__ == "__main__":
    unittest.main()
