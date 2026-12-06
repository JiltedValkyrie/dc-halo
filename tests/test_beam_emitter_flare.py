"""#171 a30 beam emitter, v3' (F-A30-BEAM-FLARE; Lead ruling 2026-11-08): the OpenCE gear cycle with the clip's node scale, the soft end, the posed bounds, no reach,
the flare riding the marker, its V scroll.

Source pins for src/level.c, src/dynlight.c / .h, tools/assets/convert_models.py, texanim.py and export_dynamic_lights.py; the scale and rise constants against the
decoded antr (the Xbox ISO + a baked a30, skipped without them)."""
import os
import re
import sys
import math
import unittest
from pathlib import Path

import numpy as np

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
sys.path.insert(0, os.path.join(ROOT, "tools", "assets"))


def read(rel):
    with open(os.path.join(ROOT, rel), encoding="utf-8") as fh:
        return fh.read()


def body(text, head):
    i = text.index(head)
    depth = 0
    for j in range(text.index("{", i), len(text)):
        c = text[j]
        if c == "{":
            depth += 1
        elif c == "}":
            depth -= 1
            if depth == 0:
                return text[i:j + 1]
    raise AssertionError("no end for " + head)


LEVEL = read(os.path.join("src", "level.c"))
DYNLIGHT_C = read(os.path.join("src", "dynlight.c"))
DYNLIGHT_H = read(os.path.join("src", "dynlight.h"))
EXPORTER = read(os.path.join("tools", "assets", "export_dynamic_lights.py"))
BEAM_MODEL = "levels\\a30\\devices\\beam emitter\\beam emitter"
BEAM_SHADER = "levels\\a30\\devices\\beam emitter\\shaders\\beam"


class FlarePins(unittest.TestCase):
    def test_no_port_strip(self):
        for gone in ("beam_height(", "draw_beam_strips", "BEAM_CYCLE_TICKS", "BEAM_STRIP_WU", "BEAM_RISE_TICKS"):
            self.assertNotIn(gone, LEVEL)

    def test_flare_is_half_size_and_capped(self):
        flares = body(LEVEL, "static void draw_lens_flares(void) {")
        self.assertIn("if (f->beam) radius *= BEAM_FLARE_HALF;", flares)
        self.assertIn("f->beam ? shz_clampf(radius * focal * inv * rscale, LENS_FLARE_MIN_PX, BEAM_FLARE_MAX_PX * rscale)", flares)
        self.assertIn("#define BEAM_FLARE_HALF 0.5f", LEVEL)
        self.assertIn("#define BEAM_FLARE_MAX_PX 160.0f", LEVEL)   # Gouache: a close camera never makes a screen wide star

    def test_arms_stay_inside_twice_the_glow(self):
        """Gouache: the arms no wider than 2 x the glow radius. The flare is ONE emit_glow_quad of half size r (the flash cell holds glow and arms), so the
        arm span is at most the quad: no streak or second quad is drawn for it."""
        flares = body(LEVEL, "static void draw_lens_flares(void) {")
        self.assertEqual(flares.count("emit_glow_quad("), 2)   # the flare, and a turning lamp's white core INSIDE it (#253: LAMP_CORE_SIZE of the half size, under 1)
        self.assertIn("emit_glow_quad(FX_SHEET_FLASH, 1, sx, sy, inv, r * LAMP_CORE_SIZE,", flares)
        self.assertIn("#define LAMP_CORE_SIZE 0.30f", LEVEL)   # Gouache's start value
        self.assertNotIn("draw_streak(", flares)

    def test_beam_code_is_campaign_only(self):
        """Parity: MP sets campaign_mode = 1; no MP map has a beam row, and the beam lines are compiled out of the MP image."""
        flares = body(LEVEL, "static void draw_lens_flares(void) {")
        self.assertIn("#if !DCE_MULTIPLAYER\n        if (f->beam) radius *= BEAM_FLARE_HALF;", flares.replace("\r\n", "\n"))
        self.assertIn("#if !DCE_MULTIPLAYER\n#define BEAM_FLARE_HALF 0.5f\n#define BEAM_FLARE_MAX_PX 160.0f\n", LEVEL.replace("\r\n", "\n"))

    def test_loader_reads_the_beam_byte_at_58_and_rejects_other_values(self):
        self.assertIn("f->beam = p[58];", DYNLIGHT_C)
        self.assertIn("f->beam > 1", DYNLIGHT_C)
        self.assertIn("uint8_t beam;", DYNLIGHT_H)

    def test_exporter_marker_rule_and_record_size(self):
        self.assertIn('BEAM_FLARE_MARKER = "beam flare"', EXPORTER)
        self.assertIn('FLARE = struct.Struct("<HBBB1x10f3fB5x")', EXPORTER)   # still 64 bytes; byte 58 is the beam flag
        self.assertIn("f.get(\"beam\", 0)", EXPORTER)


class ScrollLayer(unittest.TestCase):
    def test_named_shader_bakes_an_always_layer(self):
        import texanim as ta
        self.assertEqual(ta.EXTRA_LAYER_SHADERS, (BEAM_SHADER,))
        self.assertEqual(ta.LAYER_ALWAYS, 2)
        self.assertNotEqual(ta.LAYER_ALWAYS, ta.LAYER_MUL)
        cm = read(os.path.join("tools", "assets", "convert_models.py"))
        self.assertIn('elif any(s["shader"] and s["shader"].path in ta.EXTRA_LAYER_SHADERS for s in shaders):', cm)
        self.assertIn('rec["mul"] = LAYER_ALWAYS', read(os.path.join("tools", "assets", "texanim.py")))

    def test_runtime_draws_the_always_layer(self):
        self.assertIn("#define TA_LAYER_ALWAYS(L) ((L)->pad[1] == 2)", LEVEL)
        self.assertIn("(texanim_device_driven(&m->ta_hdr) || draw_holo_screen || TA_LAYER_ALWAYS(&m->ta_layer[0]))", LEVEL)

    def test_194_beam_soft_no_added_layer(self):
        self.assertIn("#define BEAM_SOFT(m) ((m)->beam_emitter)", LEVEL)
        self.assertIn("#define BEAM_SOFT(m) 0", LEVEL)   # the MP ELF: compiled out
        self.assertIn("if (BEAM_SOFT(m)) break;   /* #194", LEVEL)
        self.assertIn("((ta_rec->flags & TEXANIM_FADE_PARALLEL) && (jet_knob(GH_PJ_VOL) > 0.5f || BEAM_SOFT(m)))", LEVEL)   # the soft edge at any VOLUMES
        i = LEVEL.index("#define BEAM_SOFT(m) ((m)->beam_emitter)")
        self.assertLess(LEVEL.rindex("#if !DCE_MULTIPLAYER", 0, i), i)

    def test_a10_command_display_stays_multiplied_only(self):
        import texanim as ta
        self.assertTrue(all(p.lower().startswith("levels\\a10\\devices\\command display\\") for p in ta.MULTIPLIED_ONLY_PATHS))
        self.assertFalse(any(p.startswith("levels\\a10") for p in ta.EXTRA_LAYER_SHADERS))


def const(name):
    m = re.search(r"#define " + name + r" \(?(-?[0-9.]+)f?\)?", LEVEL)
    assert m, name
    return float(m.group(1))


class RuntimeBeam(unittest.TestCase):
    def test_no_bake_scale(self):
        cm = read(os.path.join("tools", "assets", "convert_models.py"))
        self.assertNotIn("DEVICE_REST_SCALE", cm)   # the clip's scale is the runtime's (pose_device), never baked
        self.assertNotIn("rest_scale_nodes", cm)

    def test_named_model_and_constants(self):
        self.assertIn('#define BEAM_EMITTER_MODEL "' + BEAM_MODEL.replace("\\", "\\\\") + '"', LEVEL)
        self.assertEqual(const("BEAM_NODE"), 1)
        self.assertLess(const("BEAM_FADE_FULL"), const("BEAM_FADE_ZERO"))
        self.assertLess(const("BEAM_Z_LO"), const("BEAM_Z_HI"))

    def test_pose_device_scales_the_beam_node(self):
        pose = body(LEVEL, "static void pose_device(const model_t *m, const device_t *dev, anim_mat_t skin[]) {")
        self.assertIn("const float sc = shz_lerpf(BEAM_SCALE_0, BEAM_SCALE_1, beam_t(dev));", pose)
        self.assertIn("world[BEAM_NODE].col[c] = shz_vec3_scale(world[BEAM_NODE].col[c], sc);", pose)
        self.assertLess(pose.index("anim_world(set, o, &root, world);"), pose.index("BEAM_SCALE_0"))
        self.assertLess(pose.index("BEAM_SCALE_0"), pose.index("rig_skin(m->rig, world, skin);"))

    def test_fade_numbers(self):
        full, zero = const("BEAM_FADE_FULL"), const("BEAM_FADE_ZERO")
        fade = lambda t: min(1.0, max(0.0, (zero - t) / (zero - full)))   # beam_fade
        self.assertEqual(fade(0.0), 1.0)
        self.assertEqual(fade(full), 1.0)
        self.assertEqual(fade(zero), 0.0)
        # the far plane (#85, 400 wu): the column's TOP at fade 0 is still under it (seen from the emitter's base), so the far plane never cuts a lit beam
        sc = const("BEAM_SCALE_0") + (const("BEAM_SCALE_1") - const("BEAM_SCALE_0")) * zero
        self.assertLess(const("BEAM_RISE_WU") * zero + const("BEAM_Z_HI") * sc, 400.0)
        # and at fade start the column has left the ground (the rise is seen)
        sf = const("BEAM_SCALE_0") + (const("BEAM_SCALE_1") - const("BEAM_SCALE_0")) * full
        self.assertGreater(const("BEAM_RISE_WU") * full + const("BEAM_Z_LO") * sf, 0.0)
        self.assertIn("return shz_clampf(shz_divf(BEAM_FADE_ZERO - beam_t(dev), BEAM_FADE_ZERO - BEAM_FADE_FULL), 0.0f, 1.0f);", LEVEL)
        self.assertIn("if (kind == 2 && m->beam_emitter) draw_tint = beam_rgb;", LEVEL)
        self.assertIn("beam_fade(&devices.dev[pl->device]) <= 0.0f) continue;", LEVEL)

    def test_bounds_reach_and_flare(self):
        self.assertIn("(m)->beam_emitter ? (beam_bounds((pl), &devices.dev[(pl)->device], (c), (r)), 1) : 0)", LEVEL)
        self.assertIn("(BEAM_POSED_BOUNDS(m, pl, posed_centre, &posed_radius) || device_posed_bounds(pl, posed_centre, &posed_radius))", LEVEL)
        self.assertIn("moved_away |= m->beam_emitter;", LEVEL)
        rule = body(LEVEL, "static float object_reach_rule(const model_t *m, const placement_t *pl, int *fades) {")
        self.assertIn("m->beam_emitter && pl->kind == 5) return shz_fmaxf(map_far, far_gameplay);", rule)
        flares = body(LEVEL, "static void draw_lens_flares(void) {")
        self.assertIn("if (f->beam) continue;", flares)   # #194c: the beam's flare is beam_core_draw's, at the hotspot
        self.assertIn("beam_lights_follow();", flares)
        self.assertIn("* fr.alpha * beam_flare_fade(f);", flares)
        self.assertIn("beam_lights_follow();\n    dynlight_frame(", LEVEL.replace("\r\n", "\n"))

    def test_runtime_is_campaign_only(self):
        t = LEVEL.replace("\r\n", "\n")
        for line in ("#define BEAM_POSED_BOUNDS(m, pl, c, r) ((m)->beam_emitter", "            moved_away |= m->beam_emitter;", "            if (kind == 2 && m->beam_emitter) draw_tint = beam_rgb;"):
            i = t.index(line)
            self.assertTrue(t[:i].rstrip("\n").endswith("#if !DCE_MULTIPLAYER"), line)
        self.assertIn("#else\n#define beam_lights_follow() ((void)0)\n#define beam_sound_origin(device, origin) 0\n#endif", t)

    def test_the_loop_sound_rides_the_flare(self):   # #194: OpenCE game_sound.c:1215-1222, the looping sound is placed on its node's matrix every update
        t = LEVEL.replace("\r\n", "\n")
        self.assertIn('#define BEAM_FLARE_MARKER "beam flare"', t)
        helper = t[t.index("static __attribute__((noinline)) int beam_marker_world_at(const placement_t *pl, const device_t *dev, const char *marker, float out[3]) {"):]
        helper = helper[:helper.index("\n}\n")]
        self.assertIn("return pl->device >= 0 && beam_marker_world_at(pl, &devices.dev[pl->device], marker, out);", t)
        for line in ("pose_device(m, dev, skin);", "anim_mat_mul(&place, &skin[node], &a);", "anim_mat_mul(&a, &bind, &b);", "anim_mat_mul(&b, &local, &world);"):
            self.assertIn(line, helper)
        self.assertIn("if (!beam_marker_world(&placements[j], L->marker, p)) continue;", t)   # the light: the same transform
        self.assertIn("beam_marker_world(&placements[j], BEAM_FLARE_MARKER, beam_sound[beam_sound_n].pos)", t)
        loop = t[t.index("if (!device_fx_row(i, &object, &tag) || devices.dev[object].absent) continue;"):]
        frame = loop.index("devices_frame(&devices, object, s->origin, s->r)")
        ride = loop.index("(void)beam_sound_origin(object, s->origin);")
        reach = loop.index("vehsound_machine_reach((unsigned)type, view.cam, s->origin)")
        self.assertLess(frame, ride)
        self.assertLess(ride, reach)   # the reach is judged from the riding point: the loop leaves the 100 wu reach as the column climbs

    def test_scale_and_rise_match_the_antr(self):
        root = Path(ROOT) / "assets_build" / "a30"
        if not (root / "tags.pak").exists() or not os.environ.get("HALO_XISO"):
            self.skipTest("a30 not built or no HALO_XISO")
        import halotags as ht
        import anim_lib as al
        from convert_collision import read_pak
        m = ht.load_map("a30")
        antr = next(t for t in m.tags if t.cls == "antr" and t.path == BEAM_MODEL)
        mode = next(t for t in m.tags if t.cls in ("mode", "mod2") and t.path == BEAM_MODEL)
        nodes, anims = al.load_antr(read_pak(root)[antr.index][1], model_nodes=mode.node["nodes"])
        position, _ = al.device_animations(antr.node)
        a = anims[position]
        beam = [n for n, _ in nodes].index("frame beam")
        self.assertEqual(beam, const("BEAM_NODE"))
        self.assertAlmostEqual(float(a.scale[0, beam]), const("BEAM_SCALE_0"), places=6)
        self.assertAlmostEqual(float(a.scale[-1, beam]), const("BEAM_SCALE_1"), places=6)
        self.assertAlmostEqual(float(a.pos[-1, beam][2] - a.pos[0, beam][2]), const("BEAM_RISE_WU"), places=2)



class BeamCore194c(unittest.TestCase):   # #194c (her b5 order 2026-11-09; Gouache PASS sheet_core B; Lead: no distance gate at any setting)
    def setUp(self):
        self.t = LEVEL.replace("\r\n", "\n")
        self.core = body(self.t, "static __attribute__((noinline)) void beam_core_draw(void) {")

    def test_no_distance_or_quality_gate(self):
        for gate in ("FAR_Z)", "reach", "matfx_tier", "object_reach", "far_gameplay", "draw_scale", "dyn_cluster_visible", "lod", "tier"):
            self.assertNotIn(gate, self.core.replace("FAR_Z * 0.98f", ""), gate)   # only the depth clamp names FAR_Z
        self.assertIn("if (!campaign_mode || !walk_mode || cinema_mode) return;", self.core)
        self.assertIn('level_printf("BEAM: core skipped (vertices %lu, flash sheet %d)\\n"', self.core)   # the one gate left: one row a boot
        dm = body(self.t, "static void draw_models(int translucent) {")
        self.assertIn("if (beam_any) reach = 1.0e9f;", dm)   # DRAW / OBJECT DISTANCE never cut the mesh
        self.assertIn("moved_away |= m->beam_emitter;", dm)   # no cluster / rectangle test (leaked)
        self.assertIn("&& !beam_any && m->card", dm)   # no size cutoff
        self.assertIn("if (BEAM_ANY(m)) frame_far_z = shz_fmaxf(frame_far_z, BEAM_FAR_WU);", dm)   # nor the far clip
        self.assertIn("if (BEAM_ANY(m)) frame_far_z = far_keep;", dm)
        self.assertIn("PROFILE_JOB(FP_FX, FX_TIMED(2, beam_core_draw()));", self.t)

    def test_hotspot_core_halo_flare(self):
        self.assertIn("d0.position = d0.dflags & DEVICE_F_REVERSED ? 1.0f : 0.0f;", self.core)   # the hotspot: the cycle's start pose
        self.assertIn("top[c] = hot[c] + pl->r[c * 3 + 2] * BEAM_CORE_UP_WU;", self.core)
        for line in ("#define BEAM_CORE_UP_WU 4000.0f", "#define BEAM_CORE_HALF_WU 0.51f", "#define BEAM_HALO_HALF_WU 1.83f", "#define BEAM_HALO_RGB 0x2d5880u", "#define BEAM_TIP_RGB 0x59b0ffu",
                     "#define BEAM_FLARE_PX 60.0f"):
            self.assertIn(line, self.t)   # Gouache's picks
        self.assertEqual(self.core.count("emit_glow_quad("), 4)   # A30 CUT 2: the tip glow (cyan, white core a third; always on, canon; the faint ring gone) + #194d the head (glow + ring); no arms
        self.assertIn("#define BEAM_TIP_CORE (1.0f / 3.0f)", self.t)
        self.assertNotIn("beam_quad(&c, ", self.core)   # no streak
        self.assertIn("BEAM_FLARE_MAX_PX * rscale);", self.core)   # R7 cap

    def test_194d_fires_every_cycle(self):   # her b6 verdict: "It should fire every 15 seconds"; her pick B (no column between shots); Gouache: flare x1.5, head -20 %
        for line in ("#define BEAM_CYCLE_S 15.0f", "#define BEAM_FIRE_S 1.0f", "#define BEAM_TAIL_S 1.5f", "#define BEAM_DIM 0.0f", "#define BEAM_FIRE_FLARE_K 1.5f",
                     "#define BEAM_HEAD_WU 2.9f", "#define BEAM_HEAD_MIN_PX 14.0f", "#define BEAM_TOP_PX 28.0f"):
            self.assertIn(line, self.t)
        self.assertNotIn("BEAM_SURGE", self.t)   # the b6 x1.2 surge is gone
        self.assertIn("const float tau = beam_t(&d0) * BEAM_CYCLE_S;", self.core)   # OpenCE's device clock: before d0 is moved to the start pose
        self.assertLess(self.core.index("const float tau = beam_t(&d0)"), self.core.index("d0.position = d0.dflags"))
        self.assertIn("const int running = tau < BEAM_FIRE_S;", self.core)
        self.assertIn("if (running) beam_seg(hc, mc, beam_lit(tau), 1.0f - 0.5f * x, vmin);", self.core)   # lit below the head
        self.assertNotIn("beam_seg(mc, tc", self.core)   # nothing above the head (B)
        self.assertIn("else if (beam_lit(tau) >= BEAM_LIT_MIN) beam_seg(", self.core)   # no column between shots
        self.assertIn("shz_fminf(BEAM_FLARE_PX, BEAM_FLARE_MAX_PX) * rscale", self.core)   # the tip glow, always on (OpenCE attachment, no function)
        self.assertLess(self.core.index("BEAM_FLARE_PX, BEAM_FLARE_MAX_PX"), self.core.index("if (k <= 0.0f ||"))   # drawn before the shot's early out
        self.assertIn("#define BEAM_HOLD_S 0.2f", self.t)   # full 0.2 s, then the 1.5 s fade
        self.assertNotIn("coll_trace_vision(", self.core)   # bb5caa1b (B): the #218 expo drive (one ray, hotspot to eye) is gone with SH4DER EYE; the tip glow is drawn with no ray
        self.assertIn("#define BEAM_HALO_MAX_PX 46.0f", self.t)   # Gouache: no white-out cone near the camera
        self.assertIn("shz_clampf(BEAM_HALO_HALF_WU * px_wu * h.inv, BEAM_HALO_MIN_PX * rscale, hmax)", self.t)
        self.assertIn("if (verts_left <= 52 ||", self.core)   # column 8 + head 8 at most
        self.assertAlmostEqual(math.exp(6.0), 403.428793, places=4)
        self.assertIn("#define BEAM_FIRE_E 403.428793f", self.t)


class A30Cut2(unittest.TestCase):   # #509 her yes 2026-12-05: the shot's ring at most 192 px across, the tip's faint ring gone
    def test_ring_cap(self):
        level = open(os.path.join(ROOT, "src", "level.c"), encoding="utf-8", errors="replace").read()
        self.assertIn("#define BEAM_RING_MAX_PX 96.0f", level)
        self.assertIn("shz_fminf(1.6f * r, BEAM_RING_MAX_PX * rscale)", level)
        self.assertNotIn("BEAM_TIP_RING_K)", level)


if __name__ == "__main__":
    unittest.main()
