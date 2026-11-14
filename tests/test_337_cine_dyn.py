"""#337 (her b6: "the cutscene was not honouring automatic LOD", 15 fps and no tier dropped): CUTSCENE DYNAMIC steps only at a camera cut. In-level cinematic: the far
clip (DRAW DISTANCE DYNAMIC), never closer than its scripted actors; baked scene: the extras' far-mesh switch (OBJECT DETAIL DYNAMIC). The numbers are host tested in
tests/dyndist_test.c (tests/test_dyndist.py runs it); these are the level wiring pins."""
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
LEVEL = (ROOT / "src" / "level.c").read_text(encoding="utf-8").replace("\r\n", "\n")


def body(head):
    i = LEVEL.index(head)
    return LEVEL[i:LEVEL.index("\n}\n", i) + 3]


class CineDyn(unittest.TestCase):
    def test_steps_only_at_a_cut(self):
        f = body("static void dd_cine_frame(void) {")
        self.assertIn("if (!cam_cut_since(dd_cine_cam, dd_cine_fwd)) return;", f)
        self.assertLess(f.index("if (!cam_cut_since(dd_cine_cam, dd_cine_fwd)) return;"), f.index("dyncine_cut(&dd_cine)"))
        self.assertIn("cam_cut_since(dd_cine_cam, dd_cine_fwd);   /* the scene's first camera is no cut */", f)
        self.assertIn('const int kind = cinema_mode ? (frame_far_on ? 1 : 0) : (dd_on ? 2 : 0);', f)
        self.assertIn('if (dd_cine_live != kind || t < dd_cine_t) {', f)   # each scene from the top
        self.assertIn("kind == 2 ? DYN_CINE_FLOOR_PCT : DYN_CINE_BAKED_FLOOR_PCT", f)   # Gouache 11-14: baked 80 %, in-level far clip 70 %
        self.assertIn('printf("CINE DYN: cut %u, pct %.0f -> %.0f, ms %.1f, %s, %u extras\\n"', f)
        self.assertIn("if (dd_cine_rows++ < DD_CINE_ROW_CAP)", f)
        self.assertIn("#define DD_CINE_ROW_CAP 40u", LEVEL)

    def test_sun_shares_the_cut(self):
        self.assertIn("static __attribute__((noinline)) int sun_cam_cut(void) {\n    static float last_cam[3], last_fwd[3];\n    return cam_cut_since(last_cam, last_fwd);\n}", LEVEL)

    def test_dd_frame_hands_scenes_over(self):
        d = body("static void dd_frame(void) {")
        self.assertIn("if (cinema_mode || cinematic_on) { if (!gallery_on && !pause_active) dd_cine_frame(); return; }", d)
        self.assertIn("if (dd_cine_live) dd_cine_end();", d)
        self.assertLess(d.index("dd_cine_frame();"), d.index("dyndist_update(&dd_ctl"))
        e = body("static void dd_cine_end(void) {")
        for need in ("cine_dyn_scale = 1.0f;", "cine_dyn_focus = UINT32_MAX;", "if (dd_cine_live == 2) far_gameplay = map_far * draw_scale;"):
            self.assertIn(need, e)

    def test_only_the_extras(self):
        x = body("static int cine_dyn_extra(const model_t *m, const placement_t *pl, uint32_t k) {")
        self.assertIn("dyncine_extra(cinema_mode && k >= static_placement_count, pl->movie_star, pl->non_speaking, m->hero || m->chief || m->cortana || cinematic_johnson_high(m, pl), k == cine_dyn_focus)", x)
        self.assertIn("const float tier_focal = cine_dyn_scale < 1.0f && cine_dyn_extra(m, pl, placement_order[k].i) ? focal * cine_dyn_scale : focal;", LEVEL)
        self.assertEqual(LEVEL.count("model_tier_far_hold(&m->tier, tier_focal,"), 1)
        self.assertEqual(LEVEL.count("model_tier_far(&m->tier, tier_focal,"), 1)
        self.assertIn("if (kind == 1) cine_dyn_focus = dd_cine_focus(fr);", body("static void dd_cine_frame(void) {"))

    def test_in_level_keeps_its_actors(self):
        f = body("static void dd_cine_frame(void) {")
        self.assertIn("if (kind == 2) far_gameplay = map_far * dd_cine.pct * 0.01f;", f)   # far clip only: model_far / card_far untouched, no actor changes mesh
        self.assertNotIn("model_far", f)
        self.assertIn("dyncine_floor(&dd_cine, dd_cine_actor_pct())", f)
        a = body("static float dd_cine_actor_pct(void) {")
        self.assertIn("if (!pl->cinema_anim || pl->hidden) continue;", a)
        self.assertIn("(shz_sqrtf(far2) + 2.0f) * 100.0f * shz_invf(map_far)", a)

    def test_numbers(self):
        h = (ROOT / "src" / "dyndist.h").read_text(encoding="utf-8")
        for need in ("#define DYN_CINE_STEP_PCT 10.0f", "#define DYN_CINE_FLOOR_PCT 70.0f", "#define DYN_CINE_BAKED_FLOOR_PCT 80.0f", "#define DYN_CINE_UP_MS 27.0f"):
            self.assertIn(need, h)
        self.assertNotIn("dd_cine", (ROOT / "src" / "settings.c").read_text(encoding="utf-8"))   # never saved


if __name__ == "__main__":
    unittest.main()
