"""#303 step 2: the DEBUG > SH4DER rows (EYE, BLOOM, RAYS, BLOOM CURVE) and src/pvr_fx.c: wiring pins. The maths is the library's own tests (third_party/sh4der-core/test)."""
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def read(p):
    return (ROOT / p).read_text(encoding="utf-8").replace("\r\n", "\n")


class Ladder(unittest.TestCase):
    def test_ladder_values(self):
        # step / 20 in float: the old stops 0.25 0.50 1.00 1.50 2.00 are exact, the ends are the old maximums, a step past the row is OFF
        import struct
        f32 = lambda x: struct.unpack("f", struct.pack("f", x))[0]
        value = lambda s, steps: f32(f32(s) / f32(20.0)) if 0 < s < steps else 0.0
        for steps, top, stops in ((21, 1.00, (5, 10, 20)), (31, 1.50, (10, 20, 30)), (41, 2.00, (10, 20, 40))):
            self.assertEqual(value(steps - 1, steps), top)
            self.assertEqual(value(steps, steps), 0.0)
            self.assertEqual([value(k, steps) for k in stops], [k * 0.05 if k % 2 == 0 and False else k / 20 for k in stops])
        self.assertEqual(value(5, 21), 0.25)
        self.assertEqual(value(1, 41), f32(0.05))

    def test_no_old_tables(self):
        h, c = read("src/pvr_fx.h"), read("src/pvr_fx.c")
        for name in ("EYE", "BLOOM", "RAYS", "SHAFTS"):
            self.assertNotIn("SH4DER_FX_%s_LEVEL" % name, h + c)
        for name in ("eye", "bloom", "rays", "shafts"):
            self.assertIn("sh4der_fx_%s_value(row_%s)" % (name, name), c)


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
        for name, steps, preset in (("EYE", 21, 5), ("BLOOM", 31, 20), ("RAYS", 41, 20), ("SHAFTS", 41, 10)):   # 0.05 per step (her 11-12 ask): the old maximums, every old stop reachable
            self.assertIn("#define SH4DER_FX_%s_STEPS %d " % (name, steps), h)
        self.assertIn("#define SH4DER_FX_EYE_DEFAULT_ON 5 ", h)        # EYE 0.25
        self.assertIn("#define SH4DER_FX_BLOOM_DEFAULT_ON 20", h)      # BLOOM 1.00
        self.assertIn("#define SH4DER_FX_RAYS_DEFAULT_ON 20", h)       # RAYS 1.00
        self.assertIn("(float)s / SH4DER_FX_STEP_DIV", h)
        self.assertEqual(h.count("SH4DER_FX_STEP_DIV 20.0f"), 1)
        c = read("src/pvr_fx.c")
        self.assertIn("sh4der_glow_curve(fx->bloom.lut, 0.80f, row_curve);", c)                             # CURVE straight 0.80
        self.assertIn("fx->bloom.keep = 128;", c)

    def test_frame_order_and_stamp_last(self):
        level = read("src/level.c")
        frame = level[level.index("    expo_draw();   /* #218 EYE ADAPT: after the world's translucent list"):]
        self.assertLess(frame.index("sh4der_fx_hook();"), frame.index("firefight_draw(1);"))            # under the HUD
        self.assertGreater(level.index("sh4der_fx_stamp();"), level.index("crt_filter_draw(0.0f, 640.0f * hud_scale_x"))   # the stamp last, over everything
        self.assertEqual(level.count("sh4der_fx_forget();"), 2)                                          # both PVR restarts

    def test_dev_image_only(self):
        # Lead's ruling 2026-11-11: the objects, hooks, rows and fields are compiled ONLY into a PARITYTEST / dev campaign image; release / TESTER / match ELF = 0 B
        mk = read("Makefile")
        self.assertIn("PVR_FX ?= $(SERIAL_VERBOSE)", mk)
        self.assertIn("MATHFLAGS += -DDCE_PVR_FX=$(PVR_FX)", mk)
        self.assertIn("ifeq ($(PVR_FX),1)", mk)
        self.assertIn("build/sh4der_frame.o build/sh4der_glow.o build/sh4der_shafts.o build/sh4der_ca.o build/sh4der_lens.o build/sh4der_focus.o build/sh4der_visor.o", mk)
        self.assertIn("filter-out build/mp/sh4der_frame.o build/mp/sh4der_glow.o build/mp/sh4der_shafts.o build/mp/sh4der_ca.o build/mp/sh4der_lens.o build/mp/sh4der_focus.o build/mp/sh4der_visor.o build/mp/pvr_fx.o", read("mk/mp.mk"))
        h = read("src/pvr_fx.h")
        self.assertIn("#if DCE_PVR_FX && !DCE_MULTIPLAYER", h)
        self.assertIn("#define PVR_FX_LIVE 1", h)
        for f in ("src/level.c", "src/main.c", "src/menu.c", "src/menu_draw.c", "src/menu.h", "src/pvr_fx.c"):
            self.assertIn("PVR_FX_LIVE", read(f), f)
        lv = read("src/level.c")
        self.assertNotIn("#if !DCE_MULTIPLAYER"+chr(10)+"    sh4der_fx", lv)       # every hook is behind PVR_FX_LIVE
        self.assertIn("PVR_FX_ROW_ENUM", read("src/menu.h"))              # no row ids in a release switch (no -Wswitch)

    def test_every_object_depends_on_the_pvr_fx_stamp(self):
        # PVR_FX changes the video_t / menu_t layout (menu.h fx_ fields): a PARITYTEST then TESTER build in ONE build/ dir (the image build does not clean per image)
        # must rebuild EVERY object (settings.o, controls_dc.o, disc_prompt.o, menu_mp_opt.o ... too), not only the stamp list of level / menu / menu_draw / main
        mk = read("Makefile")
        self.assertIn("PVR_FX_STAMP = build/pvr_fx_stamp.txt", mk)
        self.assertIn("$(PVR_FX_STAMP): FORCE", mk)
        self.assertIn('@echo "$(PVR_FX)" > $@.tmp', mk)
        self.assertIn("$(OBJS): $(PVR_FX_STAMP)", mk)
        # OBJS is complete when the rule is read: after the last OBJS / COLD_OBJS appends, before the mk/mp.mk include
        rule = mk.index("$(OBJS): $(PVR_FX_STAMP)")
        self.assertGreater(rule, mk.rindex("OBJS    += build/sh4der_frame.o"))
        self.assertGreater(rule, mk.index("COLD_OBJS += build/menu_draw.o"))
        self.assertLess(rule, mk.index("-include mk/mp.mk"))
        # every .c that includes menu.h is an object of OBJS (the pattern rule builds them all from SRCS)
        self.assertIn("OBJS    = $(patsubst src/%.c,build/%.o,$(SRCS))", mk)

    def test_black_read_and_vram_fail_paths(self):
        c = read("src/pvr_fx.c")
        self.assertIn("the frame read is black (an emulator?)", c)           # #277: idle, one row
        self.assertIn("BLOOM / RAYS need 17 KB of VRAM", c)                 # glow_init refused: one row, idle
        self.assertIn("if (fx->bloom_ok || fx->bloom_tried) return;", c)    # not tried again until the rows change
        self.assertIn("const int eye_on = row_eye && !s->dead && !torch_lit;", c)   # the torch lit: the eye holds

    def test_sh4fts(self):
        c = read("src/pvr_fx.c")
        self.assertIn("sh4der_shafts_map(shade_buf, SH4DER_GLOW_TEX_W, s->raw, sun_u, sun_v, sh4der_shafts_depth(sh4der_fx_shafts_value(row_shafts), toward));", c)
        self.assertIn("sh4der_shafts_clear(shade_buf, SH4DER_GLOW_TEX_W, SH4DER_GLOW_TEX_H);   /* no light in view", c)   # cleared once
        self.assertIn("memalign(32, SH4DER_GLOW_TEX_W * SH4DER_GLOW_TEX_H * 2u)", c)    # the upload's 32 byte alignment
        self.assertIn("SH4FTS needs 16 KB of VRAM and 16 KB of RAM", c)                  # the fail row
        self.assertIn("const float toward = sun_share > 0.0f && !s->dead ?", c)         # no light in view / a black read: no cast
        level = read("src/level.c")
        self.assertIn("facing = z;", level)

    def test_ca_and_taa(self):
        h = read("src/pvr_fx.h")
        self.assertIn("SH4DER_FX_CA_LEVEL[SH4DER_FX_CA_STEPS] = { 0.0f, 1.00f, 2.00f, 4.00f }", h)      # CA 1.00
        self.assertIn("SH4DER_FX_TAA_LEVEL[SH4DER_FX_TAA_STEPS] = { 0.0f, 0.90f, 0.60f, 0.30f }", h)    # TAA 0.90
        c = read("src/pvr_fx.c")
        self.assertIn("const int taa_ok = row_taa && half && allowed;", c)                              # TAA locked off unless 320 x 240
        self.assertIn("CA: needs %u KB more VRAM (%u frame texture(s) at %s)", c)           # her fail path: silent, one row
        self.assertIn("if (half == ca_bad_half && n == ca_bad_n) return;", c)                           # not tried again until the request changes
        self.assertIn("#define FX_TAA_MOVING 0.30f", c)                                                  # still 68 %, moving 30 %
        level = read("src/level.c")
        self.assertIn("!screen_wide && !screen_fsaa && crt_filter_mode() != 3 && fx_gallery_off()", level)    # no wide, no AA 2X, no REC ROOM (the one stride register)
        self.assertIn("static int fx_gallery_off(void) { return !gallery_on; }", level)   # the gallery flag is read in this helper, not in render_world (test_gallery)
        self.assertIn("PROFILE_JOB(FP_PRESENT, sh4der_fx_scene_begin());", level)
        self.assertEqual(level.count("sh4der_fx_composite()"), 2)                                       # the split before the effects, and the never-left-in-the-texture guard
        self.assertIn("-yaw, pitch, focal * rscale", level)                                             # this game's yaw grows turning left

    def test_lens_page(self):
        c = read("src/pvr_fx.c")
        self.assertIn("want_lens(row_vig, row_grain, row_focus && full_mode, row_ao, row_visor && full_mode);", c)   # focus and visor: the library's 640 x 480 pixels only
        self.assertIn("sh4der_shafts_draw(&ao_gpu, 0.5f, 0.5f, 1.0f, w, h, FX_AO_Z);", c)                           # the cavity map = the shafts mesh at scale 1
        self.assertIn("sh4der_focus_mask_default(&mask,", c)
        self.assertIn("sh4der_visor_thermal_grid(visor_lut, s->raw, visor_buf);", c)
        for need in ("GRAIN needs 8 KB of VRAM", "FOCUS needs 16 KB of VRAM and 16 KB of RAM", "AO needs 16 KB of VRAM and 40 KB of RAM", "VISOR needs about 20 KB of VRAM"):
            self.assertIn(need, c)   # each part: one row, idle
        menu = read("src/menu.c")
        self.assertIn("{ VROW_FX_VIG, VROW_FX_GRAIN, VROW_FX_FOCUS, VROW_FX_AO, VROW_FX_VISOR },", menu)
        self.assertIn("m->video.fx_focus = menu_dev_image && m->video.fx_focus < SH4DER_FX_FOCUS_STEPS ? m->video.fx_focus : 0;", menu)
        self.assertIn("sh4der_fx_set_lens(", read("src/level.c"))

    def test_notes_are_short(self):
        draw = read("src/menu_draw.c")
        for note in ("The picture adapts to bright and dark. Not saved.", "Glow round bright spots. Uses 17 KB. Not saved.", "Sun streaks. Needs the glow's 17 KB. Not saved.", "How the glow starts: straight or squared. Not saved.", "Dark shapes cast shade from the sun. Uses 16 KB. Not saved.", "Colour split at the edges. Needs 160-640 KB. Not saved.", "Smooths edges over frames. 320x240 only, 320 KB.", "Darker corners. Not saved.", "Film grain over the picture. Uses 8 KB. Not saved.", "Darker creases where light turns. Uses 16 KB. Not saved.", "Heat-camera colours. 640x480 only. Not saved.", "Blur round a sharp area. 640x480 only. Not saved."):
            self.assertIn(note, draw)
            self.assertLess(len(note), 60)


if __name__ == "__main__":
    unittest.main()
