"""#371 WDIAG (her a30 magenta weapons; Lead GO 2026-11-15): a once-a-load serial row for every part of every weapons model, PARITYTEST / SERIAL LOG FULL images only.
Pins: compiled only with SERIAL_VERBOSE and never in a match, a release image gets no-op macros (so no text, no data), capped at WDIAG_MAX parts a load, weapons only,
one row a part (dedupe), reset with the level, hooked at the two places (draw_regions' part loop, draw_part after the dynamic lights)."""
import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def read(rel):
    return (ROOT / rel).read_text(encoding="utf-8").replace(chr(13) + chr(10), chr(10))


class WeaponDiag(unittest.TestCase):
    def setUp(self):
        self.level = read("src/level.c")
        at = self.level.index("#if SERIAL_VERBOSE && !DCE_MULTIPLAYER\n/* #371 WDIAG")
        self.block = self.level[at:self.level.index("#endif\n", self.level.index("#else\n#define wdiag_note", at)) + 7]

    def test_only_in_verbose_campaign_images(self):
        self.assertTrue(self.block.startswith("#if SERIAL_VERBOSE && !DCE_MULTIPLAYER\n"))
        self.assertIn("#else\n#define wdiag_note(m, part, shader, lod, translucent) ((void)0)\n#define wdiag_colour(m, part, mode, vertex_count) ((void)0)\n#define neglit_fill(fl, c, weight, L) ((void)0)\n#endif", self.block)   # #340 NEGLIT shares the block: its release macro is a no-op too
        self.assertIn("#if SERIAL_VERBOSE && !DCE_MULTIPLAYER\nstatic void wdiag_reset(void);", self.level)
        self.assertIn("#else\n#define wdiag_reset() ((void)0)\n#define neglit_note(m, L) ((void)0)\n#endif", self.level)

    def test_no_printf_outside_the_block(self):
        self.assertEqual(self.level.count("WDIAG"), self.level[self.level.index("#if SERIAL_VERBOSE && !DCE_MULTIPLAYER\n/* #371 WDIAG"):].count("WDIAG") - self.level[self.level.index("#if SERIAL_VERBOSE && !DCE_MULTIPLAYER\n/* #371 WDIAG") + len(self.block):].count("WDIAG"))

    def test_capped_weapons_only_one_row_a_part(self):
        self.assertIn("#define WDIAG_MAX 28", self.block)
        self.assertIn("if (!serial_verbose || wdiag_n >= WDIAG_MAX || shader < 0 || shader >= (int)m->shaders) return;", self.block)
        self.assertIn('if (!name || strncmp(name, "weapons\\\\", 8)) return;', self.block)
        self.assertIn("if (wdiag_seen[k].m == m && wdiag_seen[k].part == part) return;", self.block)

    def test_the_row_names_what_decides_the_colour(self):
        for key in ("kind %u", "tex %d res %d tried %d", "glass %d veil %d", "env %d/%d", "cc %u/%d/%d", "sh4 %d", "lod %d"):
            self.assertIn(key, self.block)
        self.assertIn("WDIAGC mode %d v0 rgb %.2f %.2f %.2f", self.block)
        self.assertEqual(len(re.findall(r'printf\("WDIAG', self.block)), 2)
        self.assertEqual(len(re.findall(r"printf\(", self.block)), 4)   # the other two are the #340 NEGLIT rows (tests/test_340_negative_light.py pins their once-guards)

    def test_hooks(self):
        reg = self.level[self.level.index("static void draw_regions(const model_t *m, int lod, int translucent, int variant) {"):]
        self.assertLess(reg.index("wdiag_note(m, part, shader, lod, translucent);"), reg.index("interior_hide_mask */"))
        self.assertIn("wdiag_colour(m, part, mode, vertex_count);   /* #371 */", self.level)
        dp = self.level.index("if (dyn_obj.count && mode != PV_FLAT) dyn_part_vertices(m, src, vertex_count);")
        self.assertLess(dp, self.level.index("wdiag_colour(m, part, mode, vertex_count);   /* #371 */"))
        self.assertIn("    muzzle_lights_forget();   /* #154: last level's shots */\n    wdiag_reset();   /* #371 */", self.level)

    def test_state_is_small(self):
        self.assertIn("static struct { const model_t *m; const uint8_t *part; } wdiag_seen[WDIAG_MAX];", self.block)


if __name__ == "__main__":
    unittest.main()
