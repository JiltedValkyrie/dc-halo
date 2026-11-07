"""A match's half-size sky: source pins. The look and the VRAM are measured on images, not here."""
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


class MatchSky(unittest.TestCase):
    def test_match_only_and_after_the_fit_pass(self):
        level = (ROOT / "src/level.c").read_text(encoding="utf-8")
        self.assertIn("mp_mode ? texture_for_scope(entry, TEXCAP_SCOPE_MATCH_SKY) : texture_for(entry)", level)
        self.assertEqual(level.count("TEXCAP_SCOPE_MATCH_SKY"), 3)   # defined, halved, asked for by gsky_load alone
        fit = level.index("fit_short = !cinema_mode && !fit_room(lazy_reserve);")
        load = level.index("if (mp_mode && map_current() != MAP_A10 && map_data()->sky_count) gsky_load(0);")
        self.assertLess(fit, load)   # the fit pass first: it cannot shrink a world map for the sky


if __name__ == "__main__":
    unittest.main()
