"""a30_b OCEAN default (her real-hardware tuning line, Lead 2026-11-20): the a30_b seed carries her values with WATER TRIANGLES at the panel's lowest step (200 asked, 11 x 9 = 198),
mesh width 250 %, sea level -77.90 wu as the offset +9.46 over the model's plane -87.36; a30_a keeps its own set. Source pins, no suite."""
import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def read(rel):
    return (ROOT / rel).read_text(encoding="utf-8").replace(chr(13) + chr(10), chr(10))


class OceanA30b(unittest.TestCase):
    def setUp(self):
        self.level = read("src/level.c")
        at = self.level.index("} else {        /* a30_b: her real-hardware tuning line")
        self.seed = self.level[at:self.level.index("\n            }\n", at)]

    def test_values(self):
        for part in ("og_p.tris = OCEAN_TRIS_MIN;", "og_p.source = OCEAN_SRC_SKY;", "og_p.reflect = 1.9f;", "og_p.fresnel_power = 3.5f;", "og_p.env_mix = 1.0f;", "og_p.horizon_lift = 7.0f;",
                     "og_p.body_gain = 4.0f;", "og_p.glint_width = 120.0f;", "og_p.glint_strength = 0.5f;", "og_p.transmission = 3.0f;", "og_p.wave_scale = 8.0f;", "og_p.swell = 2.1f;",
                     "og_p.ripple = 3.0f;", "og_p.ripple_speed = 4.0f;", "og_p.wave_dir = 280.0f;", "og_p.ripple_dir = 90.0f;", "og_p.calm_width = 18.0f;", "og_p.calm_strength = 0.1f;",
                     "og_p.near_wave = 1.0f;", "og_p.offshore_wave = 1.5f;", "og_p.mesh_width = 2.5f;", "og_sun_az = 222; og_sun_el = 5;", "og_lift_cm = 0;", "og_fog = 1;", "og_env_mode = 1;",
                     "og_flare_str = 1.0f; og_flare_wash = 0.4f;", "og_sea_off = 9.46f;"):
            self.assertIn(part, self.seed)

    def test_lowest_triangle_step_is_the_panels_minimum(self):
        self.assertIn("#define OCEAN_TRIS_MIN 200", read("src/ocean_water.h"))
        self.assertNotIn("og_p.tris = 198", self.seed)   # the minimum by name: a changed minimum follows

    def test_sea_level_is_the_model_plane_plus_the_offset(self):
        self.assertIn("if (kind == 2) og_sky.sea_z = a30_b ? -87.36f : -64.95f;", self.level)   # the plane stays the model's
        self.assertAlmostEqual(-87.36 + 9.46, -77.90, places=6)

    def test_a30_a_is_untouched(self):
        at = self.level.index("if (!a30_b) {   /* shot 46 */")
        a = self.level[at:self.level.index("} else {        /* a30_b", at)]
        for part in ("og_p.tris = 600;", "og_p.reflect = 2.0f;", "og_p.horizon_lift = 3.0f;", "og_p.body_gain = 3.5f;"):
            self.assertIn(part, a)
        self.assertNotIn("og_sea_off", a)


if __name__ == "__main__":
    unittest.main()
