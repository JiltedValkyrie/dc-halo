"""PARTICLE FILL BUDGET (her b10 boot 2026-10-29: a50 choppy looking at the pad teleporter beam, the DYNAMIC sliders do nothing there).

The beam is a50's grav_lift_particles device: an effe attachment with 30 additive sprites a second, life 5 s, radius 0.6-0.7 wu, so ~150 live fat sprites. The cost is PVR
translucent fill, not vertices, so only a per frame cap on the summed on-screen area of the data-driven (tagged) sprites bounds it. Text pins of src/level.c draw_fx.
"""
import re
import unittest
from pathlib import Path

LEVEL = (Path(__file__).resolve().parents[1] / "src" / "level.c").read_text(encoding="utf-8", errors="replace")


def body(name):
    i = LEVEL.index("static void %s(void) {" % name)
    return LEVEL[i:LEVEL.index("\n}\n", i)]


class ParticleFillTests(unittest.TestCase):
    def test_budget_constant(self):
        self.assertRegex(LEVEL, r"#define FX_FILL_SCREENS 3\.0f")

    def test_tagged_sprites_are_counted_and_skipped_past_the_budget(self):
        fx = body("draw_fx")
        self.assertIn("float fill_left = cinema_mode ? 3.0e38f : FX_FILL_SCREENS * fill_w * fill_h;", fx)
        counted = fx.index("if (area > fill_left) { fx_fill_skipped++; continue; }")
        self.assertLess(fx.index("if (p->tag) {"), counted)               # only data-driven sprites
        self.assertLess(counted, fx.index("pvr_prim(hdr, sizeof(*hdr));"))  # skipped before anything is sent
        self.assertIn("fill_left -= area;", fx)
        # a huge near sprite counts one screen at most, the OpenCE small-sprite cut stays first
        self.assertIn("(side < fill_w ? side : fill_w) * (side < fill_h ? side : fill_h)", fx)
        self.assertLess(fx.index("side <= cut"), counted)

    def test_verbose_row_counts_drawn_and_skipped(self):
        fx = body("draw_fx")
        self.assertIn("fx_fill_drawn = fx_fill_skipped = 0;", fx)
        self.assertIn("{ fx_fill_skipped++; continue; }", fx)
        self.assertIn("fx_fill_drawn++;", fx)
        self.assertIn("FILL sprites %lu skip %lu", LEVEL)   # the VERBOSE ENERGY row

    def test_emitter_cull_counters(self):
        i = LEVEL.index("static void att_update(float dt) {")
        att = LEVEL[i:LEVEL.index(chr(10) + "}" + chr(10), i)]
        self.assertIn("att_cull_cluster = att_cull_dist = att_ran = 0;", att)
        self.assertIn("{ att_cull_cluster++; continue; }", att)   # emitters in a cluster the portals did not reach are not run
        self.assertIn("{ att_cull_dist++; continue; }", att)      # nor those past the tier's reach
        self.assertIn("EMIT ran %lu cull: cluster %lu dist %lu", LEVEL)

    def test_verbose_row_shows_the_dynamic_controller(self):
        self.assertIn("draw %d%%  DYN %s ema %.1f ms target %.0f ceil %.0f%% s1 %s", LEVEL)   # a50: is DYNAMIC on, its smoothed ms, its target, and S1 saturated or still dropping

    def test_a50_lift_is_halos_not_sprites(self):
        # her decision 2026-10-29: 16 big soft SH4DER halos replace the ~150 additive sprites of a50's gravity lift; its emitter never runs
        self.assertIn("#define LIFT_HALOS 16", LEVEL)
        i = LEVEL.index("static void draw_lift_halos(void) {")
        halos = LEVEL[i:LEVEL.index(chr(10) + "}" + chr(10), i)]
        self.assertIn("vlight_halo(c, radius, rgb, 0.45f * fade)", halos)  # the Warthog light / Cortana disc, additive, depth tested
        self.assertIn("float radius = LIFT_HALO_RADIUS", halos)            # ... of the lift's own radius,
        self.assertIn("LIFT_FILL_SCREENS", halos)                          # ... under a per-frame fill budget
        self.assertIn("LIFT_DISC_MAX_PX", halos)                           # ... and a largest disc on screen
        self.assertIn("verts_left <= 24 + 54 * LIFT_HALOS", halos)         # the shared vertex budget
        self.assertIn("vis_bits[c0 >> 5]", halos)                          # only while its cluster is in view
        self.assertIn("LIFT_REACH", halos)
        j = LEVEL.index("static void att_update(float dt) {")
        att = LEVEL[j:LEVEL.index(chr(10) + "}" + chr(10), j)]
        self.assertIn("lift_model_find()", att)                            # the lift's emitter is skipped
        self.assertIn("FX_TIMED(2, draw_lift_halos())", LEVEL)
        self.assertIn("levels" + chr(92) * 2 + "a50" + chr(92) * 2 + "devices" + chr(92) * 2 + "grav_lift_particles", LEVEL)

    def test_gameplay_particles_are_not_counted(self):
        fx = body("draw_fx")
        untagged = fx[fx.index("} else {\n            hdr = &fx_hdr[p->sheet][add];"):]
        self.assertNotIn("fill_left", untagged)

    def test_placement_halos_follow_opences_particle_size_rule(self):
        # her a50 / c10 report (2026-10-30): glows visible from forever far away. render_particles.c :321, `fade start size` 5 / `fade end size` 4 px: a sprite narrower than 4 px is not built, it fades in over the next pixel
        i = LEVEL.index("static void placement_halo_draw(")
        halo = LEVEL[i:LEVEL.index(chr(10) + "}" + chr(10), i)]
        self.assertIn("#define PL_HALO_FADE_END_PX 4.0f", LEVEL)
        self.assertIn("shz_saturatef(diameter - PL_HALO_FADE_END_PX)", halo)
        self.assertIn("if (!(pixel_fade > 0.0f)) return;", halo)
        self.assertIn("const float pf = pixel_fade * lamp_knob(GH_LP_HALO_LV);", halo)   # the fade, times the LAMPS tuner (1: the game's value)
        self.assertIn("col[0] * brightness * pf", halo)


if __name__ == "__main__":
    unittest.main()
