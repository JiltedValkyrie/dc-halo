"""Plasma grenade glow (her ask 2026-11-06, Halo: DCE DEPARTURE): OpenCE's plasma grenade glows through tag attachments + self-illumination (not ported), so
level.c draws the pulsing blue streak OVER the grenade's card, in flight and while stuck (GP_PF_ATTACHED). Text pins on src/level.c (the draw loop is a
render path with no host build): the card no longer ends the plasma grenade's draw, the frag grenade still does, the glow is one 4-vertex streak."""
import os
import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
LEVEL = Path(os.environ.get("DCE_LEVEL_C") or ROOT / "src" / "level.c")


class PlasmaGlow(unittest.TestCase):
    def block(self):
        src = LEVEL.read_text(encoding="utf-8")
        at = src.index("} else if (d->render_class == WPN_RENDER_GRENADE) {")
        return src[at:src.index("} else if (d->render_class == WPN_RENDER_TRACER) {", at)]

    def test_the_card_does_not_end_the_plasma_draw(self):
        b = self.block()
        self.assertIn("if (draw_grenade_card(p, i, head) && !(d->flags & 4u)) continue;", b)
        self.assertNotIn("if (draw_grenade_card(p, i, head)) continue;", b)

    def test_the_glow_is_the_shared_energy_shot_core_and_bloom(self):
        b = self.block()
        self.assertIn("if (d->flags & 4u) {", b)
        self.assertEqual(len(re.findall(r"draw_energy_shot\(head, head, 0\.045f, skull_on\(SKULL_PINATA\) \? pinata_rgb\(gameplay\.tick, \(uint32_t\)i\) : energy_shot_rgb\(0, ", b)), 1)
        self.assertIn("light_rgb565", b)
        self.assertIn("0.925f + 0.075f * shz_sinf", b)   # the pulse 0.85 .. 1.0
        self.assertIn("energy_shot_k = pulse;", b)
        self.assertIn("energy_shot_k = 1.0f;", b)   # reset: the next shot is not dimmed
        self.assertIn("energy_verts_used += before - verts_left;", b)
        self.assertNotIn("draw_streak(FX_SHEET_FLASH", b)   # the old small streak is gone
        self.assertNotIn("energy_shot_core_min", b)   # no override: the shared floors (core white stays at 60 %)

    def test_the_frag_grenade_is_unchanged(self):
        b = self.block()
        self.assertIn("draw_streak(FX_SHEET_SMOKE, 0, head, head, 0.022f, 0xff606058u);", b)

    def test_a_stuck_grenade_reaches_the_same_branch(self):
        # the loop draws every active projectile; the attached test below the grenade branch is for non-grenades only
        src = LEVEL.read_text(encoding="utf-8")
        self.assertLess(src.index("WPN_RENDER_GRENADE) {"), src.index("} else if (p->flags & GP_PF_ATTACHED) {   /* a stuck projectile that is not a needle"))


if __name__ == "__main__":
    unittest.main()
