"""F82 (her a10 bridge shots 56 / 57): the BSP self-illumination pass multiplies the frame (OpenCE: the glow joins the LIGHT, the texture multiplies it) instead of adding the mask
colour over a dark screen texture. Source pins on level.c plus the numbers of the real a10 `monitors` bitmaps (skipped without the extracted pak)."""
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
LEVEL = (ROOT / "src" / "level.c").read_text(encoding="utf-8")


def body(name):
    i = LEVEL.index(f"static void {name}(")
    return LEVEL[i:LEVEL.index("\n}\n", i)]


class SelfIllumMultiply(unittest.TestCase):
    def test_the_pass_is_the_2ab_blend_with_a_constant_half_offset(self):
        self.assertIn("#define SI_NEUTRAL 0.5f", LEVEL)
        self.assertIn("#define SI_OFFSET_ARGB 0x00808080u", LEVEL)
        self.assertNotIn("SI_MULTIPLY", LEVEL)                             # one form only: the additive pass is gone
        b = body("draw_self_illum")
        self.assertIn("si_oargb = SI_OFFSET_ARGB;", b)
        self.assertIn("prim_world(&t->detail_mul2);", b)
        self.assertNotIn("&t->add", b)
        self.assertIn("si_rgb[0] *= SI_NEUTRAL; si_rgb[1] *= SI_NEUTRAL; si_rgb[2] *= SI_NEUTRAL;", b)
        self.assertIn("si_oargb = 0;", b)                                   # reset after the pass: no other layer inherits the offset

    def test_both_vertex_writers_honour_the_constant_offset(self):
        self.assertIn("bump_parameters ? bump_parameters : si_oargb ? si_oargb : detail_offset_n > 0.0f", LEVEL)   # emit
        self.assertIn("    if (si_oargb) return si_oargb;\n    return detail_offset_n > 0.0f ? detail_fade_offset(v[5], detail_offset_n) : 0;", LEVEL)   # chunk_oargb
        self.assertEqual(LEVEL.count("si_oargb"), 8)   # 7 + the reset after draw_space_glow (#103 3cd0c34f)

    def test_the_arithmetic_leaves_dark_screens_dark(self):
        """2 x src x frame with src = 0.5 + 0.5 x mask x colour is frame x (1 + mask x colour); the old additive pass gave frame + mask x colour."""
        frame = (19 / 255, 30 / 255, 57 / 255)        # the a10 `monitors` base: navy
        mask, colour = 1.0, (1.0, 1.0, 1.0)           # `monitors glow` RED over a screen, primary on colour white
        new = [min(1.0, 2 * (0.5 + 0.5 * mask * c) * f) for f, c in zip(frame, colour)]
        old = [min(1.0, f + mask * c) for f, c in zip(frame, colour)]
        for n, f in zip(new, frame):
            self.assertAlmostEqual(n, 2 * f, places=6)              # about twice the navy: still navy
            self.assertLess(n, 0.5)
        self.assertTrue(all(o >= 0.99 for o in old))                # the sheen: white
        neutral = [2 * 0.5 * f for f in frame]                       # mask 0: the frame is untouched
        self.assertEqual(neutral, list(frame))

    def test_real_monitors_glow_is_a_full_red_fill_over_the_screens(self):
        pak = ROOT / "assets_build" / "a10" / "bitmaps.pak"
        if not pak.exists():
            self.skipTest("extracted a10 bitmaps unavailable")
        sys.path.insert(0, str(ROOT / "tools" / "assets"))
        import texture_audit as ta
        data = pak.read_bytes()
        ents = ta.pak_entries(data)
        e = ents.get((3277, 0xA0))
        if e is None:
            self.skipTest("no self-illumination mask for tag 3277 in this pak")
        img = ta.decode_blob(data[e["off"]:e["off"] + e["size"]], e["side"], e["height"], e["fmt"], e["flags"], e["mips"])
        self.assertGreater(float(img[..., 0].mean()), 60.0)       # the mask is lit over the screens: the additive pass was a visible wash


if __name__ == "__main__":
    unittest.main()
