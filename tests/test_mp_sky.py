"""A match's half-size sky: source pins. The look and the VRAM are measured on images, not here."""
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


class MatchSky(unittest.TestCase):
    def test_match_only_and_after_the_fit_pass(self):
        level = (ROOT / "src/level.c").read_text(encoding="utf-8")
        self.assertIn("mp_mode ? texture_for_scope(entry, TEXCAP_SCOPE_MATCH_SKY) : texture_for(entry)", level)
        self.assertEqual(level.count("TEXCAP_SCOPE_MATCH_SKY"), 4)   # defined, halved (texture_for_scope), asked for by gsky_load alone: the match ask and, since 071293d7 (F-ZANZIBAR-EXTRAS), its OCEAN_GALLERY branch (Zanzibar keeps the baked size, so the ternary reads the Zanzibar case first)
        gsky = level[level.index("static void gsky_load(int sky) {"):]
        gsky = gsky[:gsky.index("\n}\n")]
        self.assertEqual(gsky.count("TEXCAP_SCOPE_MATCH_SKY"), 2)   # both asks sit in gsky_load (one per #if branch)
        fit = level.index("fit_short = !cinema_mode && !fit_room(lazy_reserve);")
        load = level.index("if (mp_mode && map_current() != MAP_A10 && map_data()->sky_count) gsky_load(0);")
        self.assertLess(fit, load)   # the fit pass first: it cannot shrink a world map for the sky


if __name__ == "__main__":
    unittest.main()
