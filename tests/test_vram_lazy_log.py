"""F-VRAM-LAZY-LOG (Lead 2026-11-07): the MULTIPLAYER VRAM min free steps of a match are the lazy uploads (effects, weapons, skins) eating the lazy reserve. One row per lazy
upload in play, 'VRAM lazy: +<tag name> (tag <n>) <KB> KB, <KB> KB free', FULL serial only (a release image is QUIET), 64 a load (#279), never per frame. Source pins: level.c cannot be built on the host."""
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


class LazyLog(unittest.TestCase):
    def test_row_is_capped_gated_and_reset_per_load(self):
        level = (ROOT / "src/level.c").read_text(encoding="utf-8", errors="replace").replace("\r\n", "\n")
        self.assertIn("if (serial_verbose && !loading_textures && lazy_vram_rows < 64) {", level)   # FULL serial, in play only, 64 rows (#279: 32 ran out before a30's cave)
        self.assertIn('printf("VRAM lazy: +%s (tag %lu) %lu KB, %lu KB free' + chr(92) + 'n", lname', level)   # the escape, never a raw line break in the literal (Parity 2026-11-07)
        self.assertIn("lazy_vram_rows = 0;", level[level.index("static uint32_t lazy_reserve_decide(void) {"):][:200])   # per load
        self.assertLess(level.index("static uint8_t lazy_vram_rows;"), level.index("static uint32_t lazy_reserve_decide(void) {"))
        row = level.index('printf("VRAM lazy:')
        self.assertLess(level.rindex("make_headers(t, &entries[entry]);", 0, row), row)   # only after a successful upload


if __name__ == "__main__":
    unittest.main()
