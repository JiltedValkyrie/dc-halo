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
        # her spec 2026-11-12: the strengths are her fixed values; a release image (or a value past its row) takes them, the dev-only effects stay 0 outside a dev image
        self.assertIn("if (!menu_dev_image || v->fx_eye >= SH4DER_FX_EYE_STEPS || v->fx_bloom >= SH4DER_FX_BLOOM_STEPS", menu)
        self.assertIn("video_fx_values(v);   /* a release image, or a value past its row: her defaults */", menu)
        self.assertIn("m->video.fx_taa = menu_dev_image && m->video.fx_taa < SH4DER_FX_TAA_STEPS ? m->video.fx_taa : 0;", menu)
        level = read("src/level.c")
        self.assertIn("sh4der_fx_set(video ? video->fx_eye : 0, bloom_on ? video->fx_bloom : 0, rays_on ? video->fx_rays : 0,", level)   # EYE ADAPT, BLOOM, GODRAYS On run the value, else nothing
        self.assertIn("if (video && menu_dev_image) { ca = video->fx_ca;", level)   # CA / TAA / FOCUS / CAVITY / THERMAL: dev images only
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
        self.assertIn("PVR_FX ?= $(if $(filter 1,$(SERIAL_VERBOSE)),1,2)", mk)   # two tiers (her 2026-11-12 spec): 1 dev (PARITYTEST), 2 the release subset
        self.assertIn("MATHFLAGS += -DDCE_PVR_FX=$(PVR_FX)", mk)
        self.assertIn("ifeq ($(PVR_FX),2)", mk)
        self.assertIn("build/sh4der_frame.o build/sh4der_glow.o build/sh4der_shafts.o build/sh4der_lens.o", mk)   # the subset objects; ca / focus / visor only in the dev list below
        self.assertIn("ifeq ($(PVR_FX),1)", mk)
        self.assertIn("build/sh4der_frame.o build/sh4der_glow.o build/sh4der_shafts.o build/sh4der_ca.o build/sh4der_lens.o build/sh4der_focus.o build/sh4der_visor.o", mk)
        self.assertIn("filter-out build/mp/sh4der_frame.o build/mp/sh4der_glow.o build/mp/sh4der_shafts.o build/mp/sh4der_ca.o build/mp/sh4der_lens.o build/mp/sh4der_focus.o build/mp/sh4der_visor.o build/mp/pvr_fx.o", read("mk/mp.mk"))
        h = read("src/pvr_fx.h")
        self.assertIn("#if DCE_PVR_FX >= 1 && !DCE_MULTIPLAYER", h)
        self.assertIn("#define PVR_FX_SUBSET 1", h)
        self.assertIn("#if DCE_PVR_FX == 1 && !DCE_MULTIPLAYER", h)
        self.assertIn("#define PVR_FX_LIVE 1", h)
        self.assertIn("#define SH4DER_FX_VRAM_MARGIN_KB 48", h)   # #336: size + 32 KB + the lazy bytes still to come (tests/test_336_fx_gate.py), not a fixed 448 KB
        for f in ("src/level.c", "src/main.c", "src/menu.c", "src/menu_draw.c", "src/menu.h", "src/pvr_fx.c"):
            self.assertIn("PVR_FX_LIVE", read(f), f)
        lv = read("src/level.c")
        self.assertNotIn("#if !DCE_MULTIPLAYER"+chr(10)+"    sh4der_fx", lv)       # every hook is behind PVR_FX_LIVE
        self.assertIn("PVR_FX_ROW_ENUM", read("src/menu.h"))              # no row ids in a release switch (no -Wswitch)

    def test_release_subset_and_vram_gate(self):   # release tier: BLOOM, RAYS, EYE, VIGNETTE, GRAIN, SH4FTS only; the dev parts and the objects stay out; every texture is gated by the reserve
        c = read("src/pvr_fx.c")
        self.assertTrue(c.index("#if PVR_FX_SUBSET") < c.index("#include <kos.h>"))
        self.assertIn("#endif /* PVR_FX_SUBSET */", c)
        for need in ("static int vram_fits(unsigned kb) {", "vram_fits(17)", "vram_fits(16)", "vram_fits(8)"):
            self.assertIn(need, c)
        live = c.index("#if PVR_FX_LIVE   /* the dev tier only: FOCUS, AO, VISOR")
        for dev in ("static sh4der_ca_gpu_t ca_gpu;", "static sh4der_focus_gpu_t focus_gpu;", "static sh4der_visor_gpu_t visor_gpu;", "static void ca_setup(", "int sh4der_fx_composite(void) {"):
            self.assertGreater(c.index(dev), live, dev)   # CA, TAA, FOCUS, AO, VISOR sit in the dev tier's blocks
        head = c[:c.index("#define FX_LOOK_Z")]
        self.assertEqual(head.count("#if PVR_FX_LIVE"), 2)   # sh4der_ca / focus / visor / ao includes, and sh4der_taa.h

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
        self.assertIn("SH4DER FX: BLOOM / RAYS need 17 + %u KB over the lazy %lu KB, %lu KB free: idle, asks again", c)   # refused: one row, idle
        self.assertIn("if (fx->bloom_ok || !fx_retry(&bloom_at)) return;", c)    # #336: asks again every SH4DER_FX_RETRY_MS
        self.assertIn("const int eye_on = row_eye && !s->dead && !torch_lit;", c)   # the torch lit: the eye holds

    def test_sh4fts(self):
        c = read("src/pvr_fx.c")
        self.assertIn("sh4der_shafts_map(shade_buf, SH4DER_GLOW_TEX_W, s->raw, sun_u, sun_v, sh4der_shafts_depth(sh4der_fx_shafts_value(row_shafts), toward * fade));", c)   # 1f552a6c (#451): the cast fades in with the look
        self.assertIn("sh4der_shafts_clear(shade_buf, SH4DER_GLOW_TEX_W, SH4DER_GLOW_TEX_H);   /* no light in view", c)   # cleared once
        self.assertIn("memalign(32, SH4DER_GLOW_TEX_W * SH4DER_GLOW_TEX_H * 2u)", c)    # the upload's 32 byte alignment
        self.assertIn("SH4FTS needs 16 + %u KB over the lazy %lu KB and 16 KB of RAM", c)                  # the fail row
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

    def test_box_and_passes(self):   # #132: the BOX clip, RAY COPIES and GLOW PASSES (stored inverted: 0 = the old 6 copies / 3 passes)
        h = read("src/pvr_fx.h")
        for need in ("#define SH4DER_FX_BOX_STEPS 16", "#define SH4DER_FX_BOX_DEFAULT_ON 8", "0.25f + 0.05f * (float)s",
                     "SH4DER_FX_COPIES_STEPS - s", "SH4DER_FX_HALO_STEPS - s"):
            self.assertIn(need, h)
        self.assertAlmostEqual(0.25 + 0.05 * 1, 0.30)
        self.assertAlmostEqual(0.25 + 0.05 * 8, 0.65)    # her box
        self.assertAlmostEqual(0.25 + 0.05 * 15, 1.00)
        c = read("src/pvr_fx.c")
        self.assertIn("drawn = shz_fminf(left, (float)sh4der_fx_halo_passes(row_halo));", c)   # the unfeed subtracts what the passes drew, not more
        self.assertIn("clip.cmd = PVR_CMD_USERCLIP;", c)
        self.assertIn("(mode << 16)", c)
        self.assertIn("sh4der_fx_copies(row_copies)", c)
        self.assertIn("{ VROW_FX_EYE, VROW_FX_BLOOM, VROW_FX_RAYS, VROW_FX_CURVE, VROW_FX_SHAFTS, VROW_FX_CA, VROW_FX_TAA, VROW_FX_BOX, VROW_FX_EDGE, VROW_FX_COPIES, VROW_FX_HALO },", read("src/menu.c"))
        self.assertIn("#define PVR_FX_BUMP_COUNTS 11, 7,", read("src/menu.c"))   # #333 LENS + VIGNETTE MESH
        self.assertIn("#define SH4DER_FX_EDGE_STEPS 7", h)   # BOX EDGE: HARD, then 0.05 .. 0.30 of the box
        self.assertIn("static void feather_layer(", c)       # the glow and the rays as a grid that fades to 0 over the edge inside the box
        self.assertIn("box_clip(sh, 1, w, h, 1);", c)         # SH4FTS: the hard tile edge only

    def test_lens_page(self):
        c = read("src/pvr_fx.c")
        self.assertIn("want_lens(row_vig, row_grain, row_focus && full_mode, row_ao, row_visor && full_mode);", c)   # focus and visor: the library's 640 x 480 pixels only
        self.assertIn("sh4der_shafts_draw(&ao_gpu, 0.5f, 0.5f, 1.0f, w, h, FX_AO_Z);", c)                           # the cavity map = the shafts mesh at scale 1
        self.assertIn("sh4der_focus_mask_default(&mask,", c)
        self.assertIn("sh4der_visor_thermal_grid(visor_lut, s->raw, visor_buf);", c)
        for need in ("GRAIN needs 8 + %u KB over the lazy", "FOCUS needs 16 KB of VRAM and 16 KB of RAM", "AO needs 16 KB of VRAM and 40 KB of RAM", "VISOR needs about 20 KB of VRAM"):
            self.assertIn(need, c)   # each part: one row, idle
        menu = read("src/menu.c")
        self.assertIn("{ VROW_FX_FOCUS, VROW_FX_AO, VROW_FX_VISOR, VROW_FX_READ, VROW_FX_FOG_COLOUR, VROW_FX_FOG_DIST, VROW_FX_VIG_MESH },", menu)   # #333
        self.assertIn("m->video.fx_focus = menu_dev_image && m->video.fx_focus < SH4DER_FX_FOCUS_STEPS ? m->video.fx_focus : 0;", menu)
        self.assertIn("sh4der_fx_set_lens(", read("src/level.c"))

    def test_fill_merge(self):   # Senior #303: the halo packed and the rays merged into layers of at most 1.0 (same light, fewer full-screen layers), the glow's second read only for the glow
        c = read("src/pvr_fx.c")
        self.assertIn("if (drawn > 0.001f) halo_packed(&s->bloom, w, h, drawn, feathered);", c)
        self.assertIn("rays_merged(&s->bloom, w, h, sun_u, sun_v, shz_fminf(left, 4.0f), sh4der_fx_copies(row_copies), feathered);", c)
        self.assertNotIn("sh4der_glow_draw_rays(", c)   # the library's per-pass rays (24 layers at rays 4) are gone
        self.assertIn("sh4der_frame_read(s->raw, glow_read ? s->dark : NULL, fb_w, fb_h)", c)
        self.assertIn("vp->argb = sh4der_glow_argb(wi * base[gy + k][gx] - (float)layer);", c)
        # the layers clamp(v - k, 0, 1) sum to v at every vertex (the PVR's colour is linear across a strip, so the strip sums too)
        def layers(v): return [min(max(v - k, 0.0), 1.0) for k in range(4) if v - k > 1.0 / 255.0]
        for v in (0.0, 0.2, 0.35 * 4, 0.21 * 4, 1.0, 2.5, 3.99):
            self.assertAlmostEqual(sum(layers(v)), v if v > 1.0 / 255.0 else 0.0, places=6)
        old = sum(1 for p in range(4)) * 6                   # rays 4, 6 copies: one layer a copy a pass
        new = sum(len(layers(0.35 * 0.6 ** (i - 1) * 4.0)) for i in range(1, 7))
        self.assertEqual((old, new), (24, 7))
        def halo_layers(s): return sum(len(layers(s * 0.5)) for _ in range(2))   # the map and the shrink, RADIUS 0.5
        self.assertEqual([halo_layers(s) for s in (1.0, 2.0, 3.0)], [2, 2, 4])     # was 2, 4, 6

    def test_frame_read_row(self):   # FRAME READ (LENS tab): 2 READS (the library) or 1 READ (one 32-bit word a cell)
        c = read("src/pvr_fx.c")
        self.assertIn("glow_read && row_read ? frame_read_pairs(s->raw, s->dark, fb_w, fb_h)", c)
        self.assertIn("const uint32_t two = *(const volatile uint32_t *)(row + (px & ~1u));", c)
        self.assertIn("sh4der_fx_set_read(video ? video->fx_read : 0);", read("src/level.c"))
        self.assertIn("v->fx_read > 1)", read("src/menu.c"))   # a value past its row takes her default (1 READ)
        self.assertIn("SH4DER_FX_READ_DEFAULT", read("src/pvr_fx.h"))
        for note in ("Thin lines may glow. Uses the least CPU. Not saved.", "Two reads a cell. Uses more CPU. Not saved."):   # the plain cost words (F-NOTES-NEUTRAL), one note a value
            self.assertIn(note, read("src/menu_draw.c"))
            self.assertLess(len(note), 60)

    def test_notes_are_short(self):
        draw = read("src/menu_draw.c")
        for note in ("The picture adapts to bright and dark. Not saved.", "Glow round bright spots. Uses 17 KB. Not saved.", "Sun streaks. Needs the glow's 17 KB. Not saved.", "How the glow starts: straight or squared. Not saved.", "Dark shapes cast shade from the sun. Uses 16 KB. Not saved.", "Colour split at the edges. Needs 160-640 KB. Not saved.", "Smooths edges over frames. 320x240 only, 320 KB.", "Darker corners of the picture.", "Fine film grain over the picture.", "Glow round bright spots.", "Streaks of light from the sun.", "Darker creases where light turns. Uses 16 KB. Not saved.", "Heat-camera colours. 640x480 only. Not saved.", "Blur round a sharp area. 640x480 only. Not saved."):
            self.assertIn(note, draw)
            self.assertLess(len(note), 60)


if __name__ == "__main__":
    unittest.main()
