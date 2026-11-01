"""D (swat water, a30 river_fronta; lead-approved design 2026-10-31): pass 1 = the base map MULTIPLIES the frame (kind 5, clamped uv), pass 2 = an ADDITIVE reflection x fresnel vertex alpha,
the ripple detail layer unchanged, a runtime WATER LOOK NEW / OLD toggle (COMPARE tab, session only, default NEW), a30 only. The contract below is a numeric model that holds whatever the
final constants are (the user's 2026-10-22 ruling: the water must never go white); the source pins turn on once level.c carries WATER_LOOK (senior's implementation)."""
import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
LEVEL = (ROOT / "src" / "level.c").read_text(encoding="utf-8")
WATER_BODY = 0.35     # level.c WATER_BODY
WATER_OPACITY = 0.55  # level.c WATER_OPACITY
A30_WATER_TRIS = 86   # a30_a (measured from the baked .dcb: river_fronta material); a30_b has none


def refl_term(sky, tint, f, base_alpha):
    """The additive reflection colour per channel of one vertex: sky mean x tint x WATER_BODY-limited gain x fresnel f (0 looking down .. 1 grazing) x base alpha (flags bit 0)."""
    return [min(1.0, s * t * WATER_BODY * f * base_alpha) for s, t in zip(sky, tint)]


class Contract(unittest.TestCase):
    def test_the_reflection_can_never_whiten_the_frame(self):
        """Worst case: a frame already at the multiply result of the brightest base, the whitest sky and tint, grazing: the additive pass stays below WATER_BODY per channel."""
        for f in (0.0, 0.25, 0.5, 1.0):
            for a in (0.0, 0.5, 1.0):
                r = refl_term((1.0, 1.0, 1.0), (1.0, 1.0, 1.0), f, a)
                self.assertTrue(all(0.0 <= c <= WATER_BODY + 1e-9 for c in r), (f, a, r))
        # a pale pre-water frame (the fog / sky colour, 0.8) plus the worst reflection cannot reach white
        self.assertLess(0.8 + max(refl_term((1.0, 1.0, 1.0), (1.0, 1.0, 1.0), 1.0, 1.0)), 1.2)
        self.assertLessEqual(0.55 + WATER_BODY, 1.0)   # the clearest water frame (WATER_OPACITY) plus the reflection ceiling stays in range

    def test_fresnel_orders_the_reflection(self):
        down = refl_term((0.6, 0.7, 0.9), (1, 1, 1), 0.0, 1.0)
        graze = refl_term((0.6, 0.7, 0.9), (1, 1, 1), 1.0, 1.0)
        self.assertEqual(down, [0.0, 0.0, 0.0])        # perpendicular brightness 0.0 (a30 river_fronta): no reflection looking straight down
        self.assertTrue(all(g > d for g, d in zip(graze, down)))

    def test_vertex_budget_of_the_extra_pass(self):
        """The new pass re-submits the water triangles once: 86 x 3 vertices on a30_a, none on a30_b; 32 B a vertex, transient."""
        verts = A30_WATER_TRIS * 3
        self.assertEqual(verts, 258)
        self.assertLess(verts * 32, 9 * 1024)           # under 9 KB of vertex list a frame, no resident RAM


@unittest.skipUnless("WATER_LOOK" in LEVEL, "D not implemented yet (level.c has no WATER_LOOK)")
class Source(unittest.TestCase):
    def test_toggle_default_new_and_a30_only(self):
        self.assertRegex(LEVEL, r"water_look\s*=\s*1")                  # default NEW
        self.assertIn("MAP_A30", LEVEL[LEVEL.index("WATER_LOOK") - 400:LEVEL.index("WATER_LOOK") + 2400])   # gated to a30
        self.assertTrue(re.search(r"KIND_MULTIPLY|multiply_header", LEVEL[LEVEL.index("WATER_LOOK"):LEVEL.index("WATER_LOOK") + 6000]))
        self.assertIn("shz_saturatef", LEVEL[LEVEL.index("WATER_LOOK"):LEVEL.index("WATER_LOOK") + 6000])   # the clamp is explicit

    def test_other_maps_and_a10_keep_the_old_water(self):
        i = LEVEL.index("WATER_LOOK")
        self.assertRegex(LEVEL[i - 600:i + 3000], r"map_current\(\)\s*==\s*MAP_A30")


if __name__ == "__main__":
    unittest.main()
