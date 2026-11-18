"""#177 Warthog lights: tail streaks (option D), front-lamp spots (option A), the flare's look-into-the-lamp gate, the R4 halo strips; since her order 2026-11-15
NO ground pool (the card on the floor is gone), the spots on the world at every OBJECT LIGHTING value, and the WEDGE (the world round the lamps dimmed outside their fan). Source pins in src/level.c, plus host checks of the lamp-row band rule (a copy
of the rule, not the C file) and of the halo strip order (a copy of the index rule against sh4der_bloom_disc_feather_tris' triangles).

Departure (tracker F-WARTHOG-BEAM, F-WARTHOG-WEDGE): the streaks, two spots, the spots at SIMPLE and the wedge are not OpenCE (OpenCE has one spot and flares at the lamps). Lights only with
the headlights / taillights knobs ON (#174 defaults). Look numbers are PORT values; Gouache judges at the boot."""
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
LEVEL = (ROOT / "src" / "level.c").read_text(encoding="utf-8", errors="replace").replace("\r\n", "\n")


def function(name):
    """The DEFINITION of name: the first line that holds name( and ends with an open brace (skips prototypes and calls)."""
    i = -1
    pos = LEVEL.find(name + "(")
    while pos >= 0:
        eol = LEVEL.index("\n", pos)
        if LEVEL[pos:eol].split("/*")[0].rstrip().endswith("{"):
            i = pos
            break
        pos = LEVEL.find(name + "(", pos + 1)
    assert i >= 0, name
    start = LEVEL.rindex("\n", 0, i) + 1
    end = LEVEL.index("\n}\n", i) + 3
    return LEVEL[start:end]


NEW = ("vlamp_world", "vlamp_view_gain", "vlamp_rows", "vlamp_marker_rows", "vlamp_level", "vtail_streaks", "vtrail_of", "vtrails_sweep", "vtrails_forget", "emit_quad4", "wedge_chunk", "head_simple_chunk", "wedge_frame")


class Shared(unittest.TestCase):
    def test_constants_are_port_values_and_labelled(self):
        for name in ("VTRAIL_RAD", "VTRAIL_MIN", "VBEAM_NEAR", "VBEAM_FAR", "VLAMP_BAND", "VLAMP_VIEW_LO", "VLAMP_VIEW_HI"):
            self.assertRegex(LEVEL, r"#define %s [0-9.]+f\s+/\* PORT" % name)

    def test_the_v4_air_beam_is_gone(self):
        for name in ("vbeam_shaft", "vbeam_row", "vbeam_glow", "vbeam_project", "vpool_ground", "VBEAM_HEAD_LEN", "VPOOL_DIM_LIGHTS",
                     "vpool_quad", "vpool_glow", "VPOOL_"):   # her order 2026-11-15: the ground pool too
            self.assertNotIn(name, LEVEL)

    def test_no_per_frame_print_no_hand_trig(self):
        for name in NEW:
            body = function(name)
            self.assertNotIn("printf", body, name)
            self.assertNotIn("sinf(", body, name)
            self.assertNotIn("cosf(", body, name)
            self.assertNotIn("sqrtf(", body.replace("shz_inv_sqrtf(", ""), name)

    def test_lamp_world_is_sh4zam(self):
        self.assertIn("shz_dot6f(vp->r[3 * k], vp->r[3 * k + 1], vp->r[3 * k + 2], p[0], p[1], p[2])", function("vlamp_world"))
        spot = function("vehicle_headlights_frame")
        self.assertIn("vlamp_world(v, &vp, (int)i, w)", spot)   # the spot shares the lamp point, no hand rotation
        self.assertNotIn("vp.r[3 * k] * p[0]", spot)

    def test_one_vertex_loop_for_streak_and_glow(self):
        q = function("emit_quad4")
        self.assertIn("v.argb = k < 2 ? argb01 : argb23;", q)
        self.assertIn("v.u = (k & 1) ? uv[2] - uin : uv[0] + uin;", q)
        self.assertIn("verts_left = verts_left > 4 ? verts_left - 4 : 0;", q)
        self.assertIn("emit_quad4(sheet, add, px, py, vi, argb, argb, 0.0f);", function("emit_streak_quad"))   # same pixels as before
        self.assertIn("emit_quad4(sheet, add, px, py, vi, argb, argb, 0.0f);", function("emit_glow_quad"))
        self.assertEqual(LEVEL.count("pvr_prim(&fx_hdr[sheet][add], sizeof(fx_hdr[0][0]));"), 1)


class Draw(unittest.TestCase):
    def test_gates(self):
        body = function("draw_vehicle_lights")
        self.assertIn("tail > 0.0f && lamp_knob(GH_VT_ON) > 0.5f", body)
        self.assertNotIn("vpool", body)   # her order 2026-11-15: no card on the ground
        self.assertIn("vtail_streaks(v, &vp, t->marker_taillight, tail, lamp_knob(GH_VT_LV), col, slot);", body)
        self.assertIn("t->marker_headlight, 1.0f, VLIGHT_HEAD_NEAR, VLIGHT_HEAD_FAR, head, head_rgb, 1);", body)   # flare view gate on
        self.assertIn("t->marker_taillight, -1.0f, VLIGHT_TAIL_NEAR, VLIGHT_TAIL_FAR, tail, tail_rgb, 0);", body)


class Flare(unittest.TestCase):
    def test_flare_bright_only_looking_into_the_lamp(self):
        body = function("vlamp_view_gain")
        self.assertNotIn("if (k <= VLAMP_VIEW_LO) return 0.0f;", body)       # b5: turned away / behind never goes to 0 ...
        self.assertIn("VLAMP_REAR_FLOOR", body)                              # ... the floor
        self.assertIn("#define VLAMP_REAR_FLOOR 0.40f", LEVEL)
        self.assertIn("coll_trace_vision(w, view_eye, &t)", body)            # blocked = the flare dims
        self.assertIn("shz_inv_sqrtf(dd)", body)
        glow = function("vlight_glow")
        self.assertIn("view_gate ? vlamp_view_gain(v, vp, (int)i, way) : 1.0f", glow)
        self.assertIn("power * gain", glow)

    def test_the_light_itself_never_goes_off(self):
        # her rule 2026-11-08: turning away / blocked / from behind dims the FLARE only; the spot (and its wedge) has no view gate
        for name in ("vehicle_headlights_frame", "wedge_chunk", "head_simple_chunk"):
            body = function(name)
            self.assertNotIn("vlamp_view_gain", body, name)
            self.assertNotIn("coll_trace_vision", body, name)
            self.assertNotIn("view_eye", body, name)


class Wedge(unittest.TestCase):
    """Her order 2026-11-15: the SH4DER-PVR demo's wedge, local (W1): the chunks a headlight spot reaches are dimmed outside its cone, before the spot is added."""

    def test_the_lamps_are_marked(self):
        self.assertIn("l->flags = DYNLIGHT_F_DYNAMIC | DYNLIGHT_F_NO_SPECULAR | DYNLIGHT_F_PORT_HELD | DYNLIGHT_F_PORT_HEADLAMP;", function("vehicle_headlights_frame"))
        self.assertIn("#define DYNLIGHT_F_PORT_HEADLAMP 0x100000u", (ROOT / "src" / "dynlight.h").read_text(encoding="utf-8"))

    def test_the_dim(self):
        body = function("wedge_chunk")
        self.assertIn("if (!(fl[k].flags & DYNLIGHT_F_PORT_HEADLAMP)) continue;", body)          # no other light makes a wedge
        self.assertIn("const float inside = shz_saturatef(cs * l->fscale + l->foffset), a = 1.0f - d2 * l->inv_r2;", body)   # the spot's own cone; 0 at the radius
        self.assertIn("const float away = shz_saturatef((d2 - WEDGE_NEAR * WEDGE_NEAR) * near_k);", body)                  # Gouache: off the car
        self.assertIn("t = shz_fminf(t, (1.0f - inside) * (1.0f - cs * cs) * away * a * a);", body)                        # none in a fan, none straight behind
        self.assertIn("if (d2 >= l->radius * l->radius) { t = 0.0f; break; }", body)
        self.assertIn("const float dim = 1.0f - k * t;", body)
        self.assertIn("if (dim >= 1.0f) continue;", body)
        self.assertIn("#define WEDGE_LEVEL 0.5f", LEVEL)                                         # Gouache: 0.35 in all, never 0.7
        self.assertIn("#define WEDGE_NEAR 1.5f", LEVEL)
        self.assertIn("#define WEDGE_FULL 3.5f", LEVEL)
        self.assertIn("#define WEDGE_DIM 0.7f", LEVEL)                                           # the demo's share

    def test_the_copy_of_the_rule(self):
        def share(cs, d, inside=None, r=12.0, near=1.5, full=3.5):
            inside = min(max(cs * 2.0, 0.0), 1.0) if inside is None else inside
            a = max(1.0 - d * d / (r * r), 0.0)
            n = min(max((d * d - near * near) / (full * full - near * near), 0.0), 1.0)
            return (1.0 - inside) * (1.0 - cs * cs) * n * a * a
        dim = lambda t, gate=1.0: 1.0 - gate * 0.5 * 0.7 * t
        self.assertEqual(share(1.0, 5.0), 0.0)                    # in the fan: untouched
        self.assertEqual(share(-1.0, 5.0), 0.0)                   # straight behind the car (the camera's side): untouched
        self.assertEqual(share(0.0, 1.0), 0.0)                    # on the car: untouched
        self.assertEqual(share(0.0, 12.0), 0.0)                   # at the radius: untouched (no border)
        self.assertGreater(share(0.0, 4.0), share(0.0, 8.0))      # beside the pool: the most, fading long
        self.assertGreaterEqual(dim(1.0), 0.65 - 1e-6)            # never darker than 0.35 off
        self.assertEqual(dim(share(0.0, 4.0), 0.0), 1.0)          # daylight (gate 0): nothing

    def test_before_the_light_is_added(self):
        for name, call in (("dyn_chunk", "if (dyn_lights_on && wedge_k > 0.0f) wedge_chunk(c, src, dyn_frame.l, dyn_frame.count);"),
                           ("head_simple_chunk", "if (wedge_k > 0.0f) wedge_chunk(c, src, head_simple.l, head_simple.count);")):
            body = function(name)
            self.assertLess(body.index(call), body.index("dyn_shade_chunk(c, src);"), name)
            self.assertLess(body.index("if (!d->count) return;"), body.index(call), name)   # only a chunk a light reaches

    def test_dark_gate_and_reset(self):
        self.assertIn("wedge_k = lamps > 0 ? WEDGE_LEVEL * sh4der_torch_dark_range(flash.lum_avg, SH4DER_TORCH_DARK_LO, SH4DER_TORCH_DARK_HI) : 0.0f;", function("wedge_frame"))
        update = function("dyn_frame_update")
        self.assertIn("head_simple.count = 0; head_simple_on = 0; wedge_k = 0.0f;   /* #177 */", update)   # every frame starts with none
        self.assertLess(update.index("wedge_k = 0.0f;"), update.index("if (CPERF_OFF(CP_DYNLIGHT)) return;"))
        self.assertIn("        wedge_frame(nvh);   /* #177 */", function("dyn_frame_finish"))


class SimpleSpots(unittest.TestCase):
    """Her order 2026-11-15: the spots on at PERFORMANCE too (OBJECT LIGHTING SIMPLE): the world's chunks alone, dyn_lights_on stays 0."""

    def test_the_frame(self):
        update = function("dyn_frame_update")
        block = ("    if (object_lighting_mode < VIDEO_LIGHTING_LIGHTS && !cine_point_lights()) {   /* #177")
        self.assertIn(block, update)
        self.assertIn("        head_simple.count = vehicle_headlights_frame(head_simple.l, WEDGE_LAMPS);\n        head_simple_on = head_simple.count > 0;\n        wedge_frame(head_simple.count);", update)
        self.assertLess(update.index(block), update.index("if (object_lighting_mode < VIDEO_LIGHTING_LIGHTS && !cine_point_lights()) return;"))   # SIMPLE still returns: no other live light
        self.assertIn("#define WEDGE_LAMPS 4", LEVEL)
        self.assertIn("#define VHEAD_LIGHTS_MAX 4", LEVEL)

    def test_the_world_takes_them(self):
        self.assertIn("            if (head_simple_on) head_simple_chunk(c, src);   /* #177", LEVEL)
        self.assertIn("mode == XF_LIT && !sample && !dyn_lights_on && !weapon_world_on && !CHEST_NEEDED && !head_simple_on)", LEVEL)   # the colour floats are written for it
        body = function("head_simple_chunk")
        self.assertIn("dynlight_draw_world(&dyn_set, fl, OBJ_LIGHT_GAIN * brightness, &d->l[d->count++]);", body)   # FULL's own term
        self.assertNotIn("dyn_lights_on = ", body)


class Tail(unittest.TestCase):
    def test_198_trail_follows_the_lamp(self):
        body = function("vtail_streaks")
        self.assertIn("vlamp_marker_rows(v, marker, -1.0f)", body)
        self.assertIn("if (tr->tick != gameplay.tick) {", body)   # one point a gameplay tick: a paused game freezes it
        self.assertIn("draw_streak(FX_SHEET_FLASH, 1, a, b,", body)
        self.assertIn("shz_vec3_magnitude_sqr(d) >= VTRAIL_MIN * VTRAIL_MIN", body)   # standing: no quad, the dots stay
        self.assertNotIn("VBEAM_TAIL_LEN", LEVEL)
        draw = function("draw_vehicle_lights")
        self.assertTrue(draw.split("{", 1)[1].lstrip().startswith("vtrails_sweep();"))   # Parity v1: before any return or continue
        sweep = function("vtrails_sweep")
        self.assertIn("if (!v->created || !(v->flags & VEH_F_BRAKE)) vtrails[k].own = 0;", sweep)
        self.assertIn("vtrails_forget();   /* #198", function("unload_models_resident"))   # no trail into the next level
        self.assertIn("shz_vec3_sub(shz_vec3_init(b[0], b[1], b[2]), shz_vec3_init(a[0], a[1], a[2]))", body)
        self.assertIn("vtail_streaks(v, &vp, t->marker_taillight, tail, lamp_knob(GH_VT_LV), col, slot);", draw)


class HaloStrips(unittest.TestCase):
    """Cortana R4: the halo disc as two strips (the core and the band), 3 rim + 2 vertices instead of 9 rim, the same triangles."""

    def test_source(self):
        halo = function("vlight_halo")
        self.assertIn("#define VLIGHT_HALO_VERTS(rim) (3u * (rim) + 2u)", LEVEL)
        self.assertIn("frame_triangles += 3u * rim - 2u;", halo)
        self.assertIn("v.flags = (k == rim - 1u || k == n - 1u) ? PVR_CMD_VERTEX_EOL : PVR_CMD_VERTEX;", halo)

    def index(self, k, rim):
        """A copy of vlight_halo's vertex index rule."""
        j = k if k < rim else k - rim
        if k < rim:
            return 1 + (((j + 1) // 2) if (j & 1) else (rim - j // 2) % rim)
        return 1 + (j // 2) % rim + (rim if (j & 1) else 0)

    def test_strips_cover_the_feather_triangles(self):
        for rim in (6, 7, 8):
            want = set()
            for k in range(1, rim + 1):   # sh4der_bloom_disc_feather: the band (a, rim+a, b), (b, rim+a, rim+b), a = 1..rim
                a, b = k, k % rim + 1
                want.add(frozenset((a, rim + a, b)))
                want.add(frozenset((b, rim + a, rim + b)))
            core = [self.index(k, rim) for k in range(rim)]
            band = [self.index(k, rim) for k in range(rim, 3 * rim + 2)]
            got_core = {frozenset(core[i:i + 3]) for i in range(rim - 2)}
            got_band = {frozenset(band[i:i + 3]) for i in range(len(band) - 2)}
            self.assertEqual(got_band, want, rim)
            self.assertEqual(len(got_core), rim - 2)                      # the inner ring as a strip fan: rim - 2 triangles
            self.assertEqual(set(core), set(range(1, rim + 1)))          # every inner ring vertex, the centre (all at the peak) left out
            self.assertEqual(len(core) + len(band), 3 * rim + 2)


class FrontLamps(unittest.TestCase):
    """Option A: the spots sit at the front lamp pair, not the centre row."""

    def test_spot_uses_the_lamp_rows(self):
        body = function("vehicle_headlights_frame")
        self.assertIn('const uint32_t rows = vlamp_rows(v->type, m, "headlights", 1.0f);', body)
        self.assertIn("if (!(rows >> i & 1u) || !vlamp_world(v, &vp, (int)i, w)) continue;", body)
        self.assertNotIn('"headlights_light"', body)
        self.assertIn("l->radius = 12.0f;", body)
        self.assertIn("seat * vlamp_power[slot]", body)   # b5: the headlights ramp their own power (the player's switch), not the luminance switch

    def test_band_rule_picks_the_front_pair_only(self):
        # Warthog export (attachments.json): headlights x 0.927, 0.927, 0.266, 0.266; taillights x -0.932, -0.932.
        def rows(xs, way, band=0.25):
            v = [way * x for x in xs]
            best = max(v)
            return [i for i, x in enumerate(v) if x >= best - band]
        self.assertEqual(rows([0.927, 0.927, 0.266, 0.266], 1.0), [0, 1])
        self.assertEqual(rows([-0.932, -0.932], -1.0), [0, 1])
        self.assertEqual(rows([0.602], 1.0), [0])

    def test_marker_scan_keeps_the_eight_row_cap(self):
        body = function("vlamp_rows")
        self.assertIn("n < VLIGHT_INSTANCES", body)
        self.assertIn("idx[k] < 32u", body)


class PlayerSwitch(unittest.TestCase):
    """b5 (her order 2026-11-12): no AUTO flood lamps; the player switches them with the Chief's light press, driver or gunner; the halos keep 40 % from behind."""
    def test_the_lamps_are_the_players_switch(self):
        body = function("vlamps_tick")
        self.assertIn("if (toggle && slot == player_vehicle) { vlamp_on[slot] ^= 1u; clicked = 1; }", body)   # the vehicle the player sits in, any seat
        self.assertIn("vlamp_power[slot] += 1.0f / 6.0f;", body)    # the Chief's light's own ramp (flashlight.h)
        self.assertIn("vlamp_power[slot] -= 1.0f / 24.0f;", body)
        self.assertIn("if (!vehicles.v[slot].created) { vlamp_on[slot] = 0; vlamp_power[slot] = 0.0f; continue; }", body)
        self.assertIn("static uint8_t vlamp_on[VEHICLE_MAX];", LEVEL)   # local render state: nothing in vehicles_t, no save or checkpoint byte
        for name in ("draw_vehicle_lights", "vehicle_headlights_frame"):
            self.assertNotIn("head_power", function(name), name)   # the luminance rule is gone from the Warthog

    def test_ramp_matches_the_chief_light(self):
        p, ups = 0.0, 0
        while p != 1.0:
            p = min(p + 1.0 / 6.0, 1.0); ups += 1
        self.assertIn(ups, (6, 7))   # 1/6 summed in float may land a hair under 1 on the sixth tick
        downs = 0
        while p != 0.0:
            p = max(p - 1.0 / 24.0, 0.0); downs += 1
        self.assertLessEqual(downs, 25)

    def test_rear_floor(self):
        body = function("vlamp_view_gain")
        self.assertLess(body.index("coll_trace_vision(w, view_eye, &t)"), body.index("VLAMP_REAR_FLOOR"))   # a wall still hides the lamp; behind or turned away gets the floor
        floor, lo, hi = 0.40, 0.2, 0.7
        gain = lambda k: max(min((k - lo) / (hi - lo), 1.0), floor)
        self.assertEqual([gain(k) for k in (-1.0, 0.0, 0.2)], [floor] * 3)   # behind the car
        self.assertAlmostEqual(gain(0.7), 1.0)


if __name__ == "__main__":
    unittest.main()
