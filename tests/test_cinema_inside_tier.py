"""F-CINEMA-INSIDE: a baked scene's camera inside a vehicle or prop: its top tier. Cinema only, never characters, a10 frozen."""
import unittest
from pathlib import Path

LEVEL = (Path(__file__).resolve().parent.parent / "src/level.c").read_text(encoding="utf-8", errors="replace")


class Rule(unittest.TestCase):
    def test_gates(self):
        self.assertIn("const int camera_in_hull = cinema_mode && !m->character && m->tier.rows && map_current() != MAP_A10 && camera_in_model_sphere(m, pl, cam);", LEVEL)
        self.assertIn("(m->hi[0] + m->lo[0]) * s", LEVEL)   # about the box centre, not the origin

        self.assertIn("const unsigned tier = camera_in_hull ? MODEL_TIER_XTREME : johnson_high", LEVEL)


if __name__ == "__main__":
    unittest.main()
