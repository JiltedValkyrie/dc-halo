"""#177 Warthog lights v5: ground pools (her ask: the beams lie ON the floor like CALIBUR's shadow, but light), tail streaks (option D), front-lamp spots
(option A), the flare's look-into-the-lamp gate, and the R4 halo strips. Source pins in src/level.c, plus host checks of the lamp-row band rule (a copy
of the rule, not the C file) and of the halo strip order (a copy of the index rule against sh4der_bloom_disc_feather_tris' triangles).

Departure (tracker F-WARTHOG-BEAM): the pools, the streaks and two spots are not OpenCE (OpenCE has one spot and flares at the lamps). Lights only with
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


NEW = ("vlamp_world", "vlamp_view_gain", "vlamp_rows", "vlamp_marker_rows", "vlamp_level", "vtail_streaks", "vtrail_of", "vtrails_sweep", "vtrails_forget", "vpool_quad", "vpool_glow", "emit_quad4")


class Shared(unittest.TestCase):
    def test_constants_are_port_values_and_labelled(self):
        for name in ("VTRAIL_RAD", "VTRAIL_MIN", "VBEAM_NEAR", "VBEAM_FAR", "VLAMP_BAND", "VLAMP_VIEW_LO", "VLAMP_VIEW_HI",
                     "VPOOL_NEAR", "VPOOL_LEN", "VPOOL_RAD_NEAR", "VPOOL_RAD", "VPOOL_LIFT", "VPOOL_RAY_UP", "VPOOL_RAY", "VPOOL_LEVEL", "VPOOL_FAR_RGB", "VPOOL_FEATHER"):
            self.assertRegex(LEVEL, r"#define %s [0-9.]+f\s+/\* PORT" % name)

    def test_the_v4_air_beam_is_gone(self):
        for name in ("vbeam_shaft", "vbeam_row", "vbeam_glow", "vbeam_project", "vpool_ground", "VBEAM_HEAD_LEN", "VPOOL_DIM_LIGHTS"):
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

    def test_one_vertex_loop_for_streak_glow_and_pool(self):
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
        self.assertIn("if (head > 0.0f && lamp_knob(GH_VH_ON) > 0.5f) {", body)   # #282: both lighting values (FIXED SUN gone)
        self.assertIn("tail > 0.0f && lamp_knob(GH_VT_ON) > 0.5f", body)
        self.assertIn("vpool_glow(v, &vp, t->marker_headlight, head, lamp_knob(GH_VH_LV), col);", body)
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
        # her rule 2026-11-08: turning away / blocked / from behind dims the FLARE only; the pools and the spot have no view gate
        for name in ("vpool_glow", "vpool_quad", "vehicle_headlights_frame"):
            body = function(name)
            self.assertNotIn("vlamp_view_gain", body, name)
            self.assertNotIn("coll_trace_vision", body, name)
            self.assertNotIn("view_eye", body, name)


class Pools(unittest.TestCase):
    def test_ground_is_one_down_ray_from_the_lamp(self):
        body = function("vpool_quad")
        self.assertIn("w[2] + VPOOL_RAY_UP", body)
        self.assertIn("w[2] - VPOOL_RAY", body)
        self.assertIn("!coll_trace(a, b, 0.0f, &t) || t.fraction >= 1.0f || t.normal[2] < 0.5f", body)   # no floor / a wall = no pool

    def test_quad_lies_on_the_plane_sh4zam(self):
        body = function("vpool_quad")
        self.assertIn("shz_vec3_normalize(shz_vec3_init(t.normal[0], t.normal[1], t.normal[2]))", body)
        self.assertIn("shz_vec3_sub(f, shz_vec3_scale(n, shz_vec3_dot(f, n)))", body)   # forward on the floor
        self.assertIn("shz_vec3_cross(n, fw)", body)
        self.assertIn("shz_vec3_scale(n, VPOOL_LIFT)", body)
        self.assertIn("streak_screen(c[0], c[1], &e[0], &e[1]) || !streak_screen(c[2], c[3], &e[2], &e[3])", body)   # the shared projection

    def test_gouache_v6_look(self):
        """Gouache 2026-11-08 / v6 2026-11-09: level 0.6, 30 % feather, far edge warm at 0.25 (a fan, not a comet), near half width 0.25, length 0.8 of 6,
        tail streak half length and narrower, starting on the body; ONE pool at the front pair's middle."""
        for d in ("VPOOL_LEVEL 0.6f", "VPOOL_FEATHER 0.42f", "VPOOL_FAR_RGB 0.0f", "VPOOL_RAD_NEAR 0.12f", "VPOOL_LEN 6.0f", "VPOOL_NEAR 0.05f", "VPOOL_RAD 6.0f",
                  "VTRAIL_POINTS 9", "VTRAIL_SLOTS 3", "VTRAIL_RAD 0.06f"):   # #198 Gouache A: a fan from the bumper, the far end fades; the brake trail
            self.assertIn("#define " + d, LEVEL)
        self.assertNotIn("VPOOL_MEET", LEVEL)
        q = function("vpool_quad")
        self.assertIn("VPOOL_FEATHER * 0.5f * (uv[2] - uv[0])", q)
        self.assertIn("const float far = level * VPOOL_FAR_RGB;", q)
        self.assertIn("pack_rgb(0xff000000u, rgb[0] * far, rgb[1] * far, rgb[2] * far)", q)
        g = function("vpool_glow")
        self.assertIn("fx_sheet_ready(FX_SHEET_FLASH)", g)
        self.assertIn("vlamp_level(m, power, lv) * VPOOL_LEVEL", g)
        self.assertIn("vlamp_marker_rows(v, marker, 1.0f)", g)
        self.assertEqual(g.count("vpool_quad("), 1)   # one pool a Warthog, at the middle
        self.assertIn("shz_vec3_scale(mid, shz_invf(k))", g)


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
