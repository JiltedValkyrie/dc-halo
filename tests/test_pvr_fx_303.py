"""#303 step 2: the DEBUG > SH4DER rows (EYE, BLOOM, RAYS, BLOOM CURVE) and src/pvr_fx.c: wiring pins. The maths is the library's own tests (third_party/sh4der-core/test)."""
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def read(p):
    return (ROOT / p).read_text(encoding="utf-8").replace("\r\n", "\n")


class PvrFx(unittest.TestCase):
    def test_rows_are_off_and_release_forces_them_off(self):
        menu = read("src/menu.c")
        self.assertIn("m->video.fx_eye = menu_dev_image && m->video.fx_eye < SH4DER_FX_EYE_STEPS ? m->video.fx_eye : 0;", menu)
        self.assertIn("m->video.fx_curve = menu_dev_image && m->video.fx_curve < SH4DER_FX_CURVE_STEPS ? m->video.fx_curve : 0;", menu)
        level = read("src/level.c")
        self.assertIn("video && menu_dev_image ? video->fx_eye : 0", level)   # a release image: 0 = nothing drawn, nothing read
        self.assertNotIn("fx_eye", read("src/settings.c"))   # never saved

    def test_her_demo_presets(self):
        h = read("src/pvr_fx.h")
        self.assertIn("SH4DER_FX_EYE_LEVEL[SH4DER_FX_EYE_STEPS] = { 0.0f, 0.25f, 0.50f, 1.00f }", h)      # EYE 0.25
        self.assertIn("SH4DER_FX_BLOOM_LEVEL[SH4DER_FX_BLOOM_STEPS] = { 0.0f, 0.50f, 1.00f, 1.50f }", h)   # BLOOM 1.00
        self.assertIn("SH4DER_FX_RAYS_LEVEL[SH4DER_FX_RAYS_STEPS] = { 0.0f, 0.50f, 1.00f, 2.00f }", h)     # RAYS 1.00
        c = read("src/pvr_fx.c")
        self.assertIn("sh4der_glow_curve(fx->bloom.lut, 0.80f, row_curve);", c)                             # CURVE straight 0.80
        self.assertIn("fx->bloom.keep = 128;", c)
        self.assertIn("SH4DER_FX_SHAFTS_LEVEL[SH4DER_FX_SHAFTS_STEPS] = { 0.0f, 0.50f, 1.00f, 2.00f }", h)   # SH4FTS 0.50

    def test_frame_order_and_stamp_last(self):
        level = read("src/level.c")
        frame = level[level.index("    expo_draw();   /* #218 EYE ADAPT: after the world's translucent list"):]
        self.assertLess(frame.index("sh4der_fx_hook();"), frame.index("firefight_draw(1);"))            # under the HUD
        self.assertGreater(level.index("sh4der_fx_stamp();"), level.index("crt_filter_draw(0.0f, 640.0f * hud_scale_x"))   # the stamp last, over everything
        self.assertEqual(level.count("sh4der_fx_forget();"), 2)                                          # both PVR restarts

    def test_campaign_elf_only(self):
        self.assertIn("filter-out build/mp/sh4der_frame.o build/mp/sh4der_glow.o build/mp/sh4der_shafts.o build/mp/pvr_fx.o", read("mk/mp.mk"))
        self.assertIn("build/sh4der_frame.o build/sh4der_glow.o build/sh4der_shafts.o build/pvr_fx.o", read("Makefile"))
        menu = read("src/menu.c")
        self.assertIn("case VROW_FX_EYE: case VROW_FX_BLOOM: case VROW_FX_RAYS: case VROW_FX_CURVE: case VROW_FX_SHAFTS:   /* #303: the campaign ELF's effects, never in a match */", menu)

    def test_black_read_and_vram_fail_paths(self):
        c = read("src/pvr_fx.c")
        self.assertIn("the frame read is black (an emulator?)", c)           # #277: idle, one row
        self.assertIn("BLOOM / RAYS need 17 KB of VRAM", c)                 # glow_init refused: one row, idle
        self.assertIn("if (fx->bloom_ok || fx->bloom_tried) return;", c)    # not tried again until the rows change
        self.assertIn("const int eye_on = row_eye && !s->dead && !torch_lit;", c)   # the torch lit: the eye holds

    def test_sh4fts(self):
        c = read("src/pvr_fx.c")
        self.assertIn("sh4der_shafts_map(shade_buf, SH4DER_GLOW_TEX_W, s->raw, sun_u, sun_v, sh4der_shafts_depth(shafts_level[row_shafts], toward));", c)
        self.assertIn("sh4der_shafts_clear(shade_buf, SH4DER_GLOW_TEX_W, SH4DER_GLOW_TEX_H);   /* no light in view", c)   # cleared once
        self.assertIn("memalign(32, SH4DER_GLOW_TEX_W * SH4DER_GLOW_TEX_H * 2u)", c)    # the upload's 32 byte alignment
        self.assertIn("SH4FTS needs 16 KB of VRAM and 16 KB of RAM", c)                  # the fail row
        self.assertIn("const float toward = sun_share > 0.0f && !s->dead ?", c)         # no light in view / a black read: no cast
        level = read("src/level.c")
        self.assertIn("facing = z;", level)

    def test_notes_are_short(self):
        draw = read("src/menu_draw.c")
        for note in ("The picture adapts to bright and dark. Not saved.", "Glow round bright spots. Uses 17 KB. Not saved.", "Sun streaks. Needs the glow's 17 KB. Not saved.", "How the glow starts: straight or squared. Not saved.", "Dark shapes cast shade from the sun. Uses 16 KB. Not saved."):
            self.assertIn(note, draw)
            self.assertLess(len(note), 60)


if __name__ == "__main__":
    unittest.main()
