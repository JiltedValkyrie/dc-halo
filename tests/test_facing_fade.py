"""FADE WHEN PARALLEL (F57, her Pelican jets report 2026-10-30): OpenCE's chicago `framebuffer fade mode` (rasterizer_xbox_transparent_geometry.c:2769-2782) fades an additive surface
by |N.V|. level.c facing_fade_vertices does it at runtime on the additive parts that carry a fade source (no models rebake), never in a10's baked scenes (x10 stays as b10)."""
import unittest
from pathlib import Path

LEVEL = (Path(__file__).resolve().parents[1] / "src" / "level.c").read_text(encoding="utf-8", errors="replace")


class FacingFade(unittest.TestCase):
    def test_runtime_rule_and_the_a10_cinema_gate(self):
        self.assertIn("if (ta_rec && (ta_rec->fade_src || ((ta_rec->flags & TEXANIM_FADE_PARALLEL) && (jet_knob(GH_PJ_VOL) > 0.5f || BEAM_SOFT(m)))) && draw_kind == 2 && !m->energy_deck) facing_fade_vertices(m, src, vertex_count, !ta_rec->fade_src);", LEVEL)   # F122 / #59: the a30 and c10 energy decks are the one exception (its shader's fade mode is none)

    def test_cosine_of_normal_and_view_ray(self):
        i = LEVEL.index("static __attribute__((noinline)) void facing_fade_vertices(")
        self.assertIn("if (volume) chk_vol++; else chk_jets++;", LEVEL)   # the viewer self-check counters (CHK line)
        body = LEVEL[i:LEVEL.index("\n}\n", i)]
        self.assertIn("shz_fabsf(dp) * shz_invf_fsrra(l2)", body)           # |cos|: fsrra(l2) = 1 / (|n| |p|)
        self.assertIn("o[5] *= f; o[6] *= f; o[7] *= f;", body)
        self.assertIn("jet_knob(GH_PJ_SOFT)", body)   # JETS tab: SOFT 1 = the cosine, 0 off; ALPHA scales
        self.assertIn("xf_argb[i] = pack_rgb(alpha, o[5], o[6], o[7]);", body)   # the packed colour a strip sends follows


class CountdownPanel(unittest.TestCase):
    """d40's self destruct countdown panel (her perf3 report 2026-10-30: "the big panel was mostly empty"): drawn at the texture's own level, not SCREEN_GLOW."""

    def test_panel_at_full_level(self):
        self.assertIn('return name && strstr(name, "levels\\\\d40\\\\shaders\\\\sd ") != NULL;', LEVEL)
        self.assertIn("else if (draw_sd_screen) fr = fg = fb = brightness * HOLO_SCREEN_GLOW;", LEVEL)
        self.assertIn("draw_sd_screen = kind != 0 && kind != 4 && kind != KIND_MULTIPLY && shader_is_sd(m, shader);", LEVEL)


class ViewerSelfCheck(unittest.TestCase):
    """her gallery-17 report 2026-10-30 ("nothing works, not even the torpedo bridge"): the jets' ENGINES ON gain override must never touch the bridge deck (its gain carries ENERGY / PULSE),
    and the readout's CHK line counts the parts each tuner reached."""

    def test_engines_on_skips_the_device_driven_deck(self):
        self.assertIn("if (gallery_on && r->fade_src && !texanim_device_driven(&m->ta_hdr)) t->gain = 1.0f;", LEVEL)

    def test_chk_line(self):
        self.assertIn('"CHK bridge %u | holo %u | jets %u | vol %u | lights %u | glow %u"', LEVEL)
        for c in ("chk_bridge++;", "chk_holo++;", "chk_lights++;"):
            self.assertIn(c, LEVEL)


class JetGlowCallSite(unittest.TestCase):
    """dc-halo-extrawork's jet_glow.[ch] drawn from level.c (docs/archive/graphics/JET_GLOW.md): the call site and its gates."""

    def test_the_jet_glow_switch_gates_both_paths(self):
        """P0 (2026-11-01) turned it off; the plume fix (F57, 2026-11-08) turns it back on. JET_GLOW_ENABLED gates both the glow and the plume replacement."""
        src = LEVEL
        self.assertIn("#define JET_GLOW_ENABLED 1", src)
        self.assertIn("return JET_GLOW_ENABLED && jet_glow_new_look &&", src)
        self.assertIn("jet_glow_new_look = JET_GLOW_ENABLED && jet_knob(GH_JG_ON) > 0.5f;", src)

    def test_call_site_and_gates(self):
        self.assertIn("if (translucent && m->ta) jet_glow_draw_placement(m, pl);", LEVEL)
        i = LEVEL.index("static void jet_glow_draw_placement(")
        body = LEVEL[i:LEVEL.index(chr(10) + "}" + chr(10), i)]
        self.assertIn("|| !(walk_mode || cinema_mode) || CPERF_OFF(CP_LIGHTS)) return;", body)   # a10 cinema too (her 2026-11-10 lift, docs/EXECUTIVEACTIONS.md 2026-11-10 corrected entry)
        self.assertIn("jet_glow_radius_cap(n->radius * s, px_per_wu, JET_GLOW_MAX_PX)", body)       # the PVR fill cap
        self.assertIn("frame_vertices += JET_GLOW_SUBMIT_VERTS;", body)
        self.assertIn("chk_glow++;", body)
        self.assertIn("if (kind == 2 && jet_plume_replaced(m, shader)) continue;", LEVEL)   # the textured plume gives way to the glow


if __name__ == "__main__":
    unittest.main()
