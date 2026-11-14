"""#340 VRAM MAP (PARITYTEST only): the link wraps pvr_mem_malloc / pvr_mem_free when SERIAL_VERBOSE=1 and alloc_tag.c prints capped VRAMMAP rows (address, bytes, caller;
contiguous allocations merged into runs). A release link, level.o and crt_filter.o are unchanged: every hook is under SERIAL_VERBOSE."""
import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


class VramMapTests(unittest.TestCase):
    def setUp(self):
        self.make = (ROOT / "Makefile").read_text(encoding="utf-8")
        self.mp = (ROOT / "mk" / "mp.mk").read_text(encoding="utf-8")
        self.tag = (ROOT / "src" / "alloc_tag.c").read_text(encoding="utf-8")
        self.level = (ROOT / "src" / "level.c").read_text(encoding="utf-8").replace("\r\n", "\n")
        self.crt = (ROOT / "src" / "crt_filter.c").read_text(encoding="utf-8")

    def test_wrap_only_on_a_serial_verbose_link(self):
        self.assertIn("$(if $(filter 1,$(SERIAL_VERBOSE)),-Wl$(comma)--wrap=pvr_mem_malloc$(comma)--wrap=pvr_mem_free)", self.make)
        self.assertEqual(self.make.count("--wrap=pvr_mem_malloc"), 1)
        self.assertIn("$(if $(filter 1,$(MP_SERIAL_VERBOSE)),-Wl$(comma)--wrap=pvr_mem_malloc$(comma)--wrap=pvr_mem_free)", self.mp)   # the MP ELF links alloc_tag.o and level.o too

    def test_wrappers_are_verbose_only_and_capped(self):
        block = self.tag[self.tag.index("#340 VRAM MAP"):]
        self.assertIn("#if SERIAL_VERBOSE && defined(_arch_dreamcast)", self.tag[:self.tag.index("#340 VRAM MAP")].rsplit("\n", 2)[-2])   # the host test builds alloc_tag.c without KOS
        for name in ("pvr_ptr_t __wrap_pvr_mem_malloc(size_t n) {", "void __wrap_pvr_mem_free(pvr_ptr_t p) {", "void alloc_vram_flush(void) {", "void alloc_vram_new_pvr(void) {"):
            self.assertIn(name, block)
        self.assertIn("#define VRAM_MAP_ROWS 400u", block)
        self.assertEqual(len(re.findall(r"vram_row\(\)\)", block)), 3)   # the run, refusal and free rows go through the cap (only the PVR start row and the cap note do not)
        self.assertIn("if (run_n && a >= run_end && a - run_end < VRAM_MAP_GAP) { run_end = a + n; run_bytes += (uint32_t)n; run_n++; return p; }", block)   # a load's run: no row a texture

    def test_level_hooks_fold_away_in_a_release(self):
        self.assertIn("#if SERIAL_VERBOSE\nvoid alloc_vram_new_pvr(void);", self.level)
        self.assertIn("#else\n#define VRAM_MAP_NEW_PVR() ((void)0)\n#endif", self.level)
        self.assertEqual(self.level.count("    VRAM_MAP_NEW_PVR();   /* #340 */"), 2)   # level_pvr_start, menu_pvr_start
        after = self.level[self.level.index('alloc_owner_rows("after load");'):]
        self.assertTrue(after.split("\n", 2)[1].strip().startswith("alloc_vram_flush();"))
        self.assertLess(self.level.rindex("#if SERIAL_VERBOSE", 0, self.level.index("alloc_vram_flush();   /* #340")), self.level.index("alloc_vram_flush();   /* #340"))

    def test_filter_row_verbose_only(self):
        i = self.crt.index('printf("CRT: %s texture %u B at %08lx')
        self.assertEqual(self.crt[:i].rstrip().rsplit("\n", 1)[1].strip(), "#if SERIAL_VERBOSE")


if __name__ == "__main__":
    unittest.main()
