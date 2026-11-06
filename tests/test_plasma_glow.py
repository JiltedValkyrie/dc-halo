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

    def test_the_glow_is_one_streak_from_the_light_colour(self):
        b = self.block()
        self.assertIn("if (d->flags & 4u) {", b)
        self.assertEqual(len(re.findall(r"draw_streak\(FX_SHEET_FLASH, 1, head, head, 0\.05f, argb\)", b)), 1)
        self.assertIn("light_rgb565", b)
        self.assertIn("shz_sinf", b)   # the pulse

    def test_the_frag_grenade_is_unchanged(self):
        b = self.block()
        self.assertIn("draw_streak(FX_SHEET_SMOKE, 0, head, head, 0.022f, 0xff606058u);", b)

    def test_a_stuck_grenade_reaches_the_same_branch(self):
        # the loop draws every active projectile; the attached test below the grenade branch is for non-grenades only
        src = LEVEL.read_text(encoding="utf-8")
        self.assertLess(src.index("WPN_RENDER_GRENADE) {"), src.index("} else if (p->flags & GP_PF_ATTACHED) {   /* a stuck projectile that is not a needle"))


if __name__ == "__main__":
    unittest.main()
