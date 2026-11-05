"""F15.vram: the MULTIPLAYER match logs the lowest free VRAM it saw (Parity b6: the lazy-load peak was invisible). Only a verbose serial (PARITYTEST image or
DEBUG SERIAL LOG) samples; a QUIET release image never walks the VRAM free list and prints nothing. Pins on src/level.c."""
import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SRC = (ROOT / "src/level.c").read_text(encoding="utf-8")


class VramMin(unittest.TestCase):
    def block(self):
        a = SRC.index("static uint32_t mp_vram_min_kb")
        return SRC[a:SRC.index("#else", a)]

    def test_five_second_rows_capped_and_reset_per_match(self):
        b = self.block()
        self.assertIn("mp_vram_rows < 40", b)
        self.assertIn("5000u * (mp_vram_rows + 1u)", b)
        self.assertIn("static void mp_vram_min_reset(void) { mp_vram_min_kb = 0xffffffffu; mp_vram_rows = 0; }", b)

    def test_it_reads_the_per_frame_copy_not_a_second_walk(self):
        b = self.block()
        self.assertIn("vram_free_now() / 1024", b)
        self.assertNotIn("pvr_mem_available()", b)

    def test_end_row_names_the_minimum_and_the_seconds(self):
        self.assertIn('"MULTIPLAYER VRAM min free %lu KB over %lu s' + chr(92) + 'n"', self.block())

    def test_only_a_verbose_multiplayer_frame_samples(self):
        self.assertEqual(SRC.count("mp_vram_min_sample();"), 1)
        self.assertIn("if(mp_mode && serial_verbose) mp_vram_min_sample();", SRC)

    def test_reset_before_and_end_after_the_match_view(self):
        a = SRC.index("mp_vram_min_reset();\n        const int status = level_view_match(")
        self.assertIn("mp_vram_min_end();\n        mp_fonts_close();   /* F-MP-SAIRA: before the next load's PVR set-up */\n        if (status == 5 && !online && !native_probe) continue;", SRC[a:a + 340])

    def test_campaign_build_folds_it_away(self):
        tail = SRC[SRC.index("static uint32_t mp_vram_min_kb"):]
        tail = tail[tail.index("#else"):tail.index("#endif")]
        for fn in ("reset", "sample", "end"):
            self.assertIn(f"#define mp_vram_min_{fn}() ((void)0)", tail)

    def test_the_two_statics_are_small(self):
        decl = re.search(r"static uint32_t mp_vram_min_kb[^;]*;\nstatic uint8_t mp_vram_rows;", SRC)
        self.assertTrue(decl)


if __name__ == "__main__":
    unittest.main()
