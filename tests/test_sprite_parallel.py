"""#179 (her report: impact sparks lie sideways): a material effect part with `parallel to direction` (OpenCE render_sprite.c :903-908, corners :468-505,
+u along the velocity) drew as a plain screen card at rotation 0, so `effects\\particles\\flash\\sparks trail` lay along the screen's x whatever its flight.
matfx.c sets FX_PARALLEL from the part row's orientation byte (already in matfx.bin: no rebake); level.c draw_fx turns the card's u axis onto the
velocity's screen direction (the derivative of x / z, y / z), the particle's own rotation on top."""
import math
import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
LEVEL = (ROOT / "src/level.c").read_text(encoding="utf-8", errors="replace")
MATFX = (ROOT / "src/matfx.c").read_text(encoding="utf-8", errors="replace")
FXH = (ROOT / "src/fx.h").read_text(encoding="utf-8", errors="replace")


def screen_dir(pos, vel):
    """the draw_fx formula: view space x right, y up, z forward"""
    vx, vy, vz = pos
    wx, wy, wz = vel
    sx, sy = wx * vz - vx * wz, wy * vz - vy * wz
    m = math.hypot(sx, sy)
    return (sx / m, sy / m) if m * m > 1e-12 else None


def project(p):
    return (p[0] / p[2], p[1] / p[2])


class Source(unittest.TestCase):
    def test_flag_is_free_and_fits_the_byte(self):
        m = re.search(r"FX_PARALLEL = (\d+)", FXH)
        self.assertIsNotNone(m)
        bit = int(m.group(1))
        self.assertEqual(bit, 32)
        for other in (1, 2, 4, 8, 16):   # FX_ADDITIVE FX_FP FX_FADE_TIMES FX_MIRROR_U FX_MIRROR_V
            self.assertFalse(bit & other)
        self.assertLess(bit, 256)   # fx_particle_t.flags is uint8_t

    def test_matfx_sets_it_from_the_part_row(self):
        self.assertIn("(part.orientation == 1 ? FX_PARALLEL : 0u)", MATFX)

    def test_draw_fx_turns_the_card(self):
        a = LEVEL.index("if (p->flags & FX_PARALLEL) {")
        body = LEVEL[a:LEVEL.index("pvr_prim(hdr, sizeof(*hdr));", a)]
        self.assertIn("wx * vz - vx * wz, wy * vz - vy * wz", body)
        self.assertIn("shz_inv_sqrtf(m2)", body)   # SH4ZAM, no libm
        self.assertIn("co = c2 * s; si = s2 * s;", body)
        self.assertNotIn("sqrtf(", body.replace("shz_inv_sqrtf(", ""))


class Math(unittest.TestCase):
    def test_matches_the_projected_motion(self):
        cases = [((0.0, 0.0, 5.0), (0.0, 3.0, 0.0)), ((1.0, -0.5, 4.0), (2.0, 1.0, -1.0)), ((-2.0, 1.0, 8.0), (0.5, -0.2, 3.0))]
        for pos, vel in cases:
            d = screen_dir(pos, vel)
            dt = 1e-4
            a, b = project(pos), project(tuple(p + v * dt for p, v in zip(pos, vel)))
            ex, ey = b[0] - a[0], b[1] - a[1]
            m = math.hypot(ex, ey)
            self.assertAlmostEqual(d[0], ex / m, places=3)
            self.assertAlmostEqual(d[1], ey / m, places=3)

    def test_rising_spark_stands_up(self):
        d = screen_dir((0.0, 0.0, 5.0), (0.0, 2.0, 0.0))   # a spark flying up off the floor: u axis vertical, not the old sideways card
        self.assertAlmostEqual(d[0], 0.0)
        self.assertAlmostEqual(d[1], 1.0)

    def test_end_on_falls_back_to_the_card(self):
        self.assertIsNone(screen_dir((0.0, 0.0, 5.0), (0.0, 0.0, -3.0)))
        self.assertIsNone(screen_dir((1.0, 2.0, 5.0), (0.0, 0.0, 0.0)))


if __name__ == "__main__":
    unittest.main()
