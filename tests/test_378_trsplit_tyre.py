"""#378 (S1, her d40 overlay: models 11.2 ms, tr 7.0 ms): (1) TRSPLIT, a PARITYTEST / SERIAL LOG FULL row beside FRAMESUM that splits the translucent model pass by what it draws;
(2) the ridden vehicle's matcap pass leaves the tyre shader out (the Warthog's 136 vertices of black rubber, about 0.4 ms at her 3.2 us a tr vertex, ESTIMATE)."""
import json
import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
BS = chr(92)


def read(rel):
    return (ROOT / rel).read_text(encoding="utf-8").replace(chr(13) + chr(10), chr(10))


def body(text, head):
    at = text[text.index(head):]
    return at[:at.index("\n}\n")]


class TrSplit(unittest.TestCase):
    def setUp(self):
        self.level = read("src/level.c")
        self.regions = body(self.level, "static void draw_regions(const model_t *m, int lod, int translucent, int variant) {")
        self.part = body(self.level, "static __attribute__((noinline)) void draw_part(const model_t *m, const uint8_t *part, int use_nrm, int cull, const pvr_poly_hdr_t *receiver_header) {")

    def test_counters_and_macros_only_in_verbose_images(self):
        at = self.level.index("#if SERIAL_VERBOSE\n/* #378 TRSPLIT")
        block = self.level[at:self.level.index("#endif\n", at) + 7]
        self.assertIn("enum { TRP_TINT, TRP_VEIL, TRP_GREFL, TRP_ENV, TRP_MATCAP, TRP_ADD, TRP_ALPHA, TRP_OTHER, TRP_N };", block)
        self.assertIn("serial_verbose && (draw_kind != 0 || env_mode != 0)", block)
        self.assertIn("#else\n#define TRP_BEGIN() (void)0\n#define TRP_END(n) (void)0\n#endif", block)

    def test_the_split_is_read_inside_draw_part_from_the_pass_state(self):
        end = self.level[self.level.index("#define TRP_END(n)"):self.level.index("#else", self.level.index("#define TRP_END(n)"))]
        for piece in ("env_mode == 1 ? TRP_ENV", "env_mode == 3 ? TRP_MATCAP", "env_mode >= 4 && env_mode != 6 ? TRP_GREFL", "draw_alpha == VEH_GLASS_VEIL_ALPHA ? TRP_VEIL : TRP_TINT",
                      "draw_kind == 2 ? TRP_ADD", "draw_kind == 1 ? TRP_ALPHA"):
            self.assertIn(piece, end)
        self.assertIn("    TRP_BEGIN();   /* #378 */\n    memcpy(&first_index, part + 12, 4);", self.part)
        self.assertTrue(self.part.rstrip().endswith("TRP_END(vertex_count);   /* #378 */"))

    def test_draw_regions_calls_are_the_plain_statements(self):
        """no call site is wrapped: the older pins (glass_env, holo_display, depth_cues, chief_cine_tier, chief_tuning_room, env_reflect, detail_fade) read these exact lines."""
        self.assertNotIn("TRP_TIMED", self.level)
        for call in ("draw_ring_part(m, part, (unsigned)shader, 0.0f);", "draw_ring_part(m, part, (unsigned)shader, ARMOUR_BAKED_REFLECTION);", "draw_env_part(m, part, (unsigned)shader, draw_env_level);",
                     "draw_matcap_part(m, part, (unsigned)shader);", "draw_glass_part(m, part, glass, m->cull[shader]);", "draw_part(m, part, use_lighting, m->cull[shader], !translucent ? header : NULL);"):
            self.assertIn(call, self.regions)

    def test_the_hot_tag_sits_on_draw_part(self):
        """level_opt's tagged() reads LEVEL_HOT on the line before the function: no helper block between them."""
        self.assertIn("LEVEL_HOT\nstatic __attribute__((noinline)) void draw_part(const model_t *m, const uint8_t *part, int use_nrm", self.level)

    def test_the_row_is_one_a_window_and_resets(self):
        row = body(self.level, "static void ft_window_row(void) {")
        self.assertIn('"TRSPLIT map %d frames %u | a frame vtx/us:"', row)
        self.assertIn("memset(trp_us, 0, sizeof(trp_us));", row)
        self.assertIn("memset(trp_vtx, 0, sizeof(trp_vtx));", row)
        self.assertEqual(self.level.count('"TRSPLIT map'), 1)
        self.assertLess(self.level.index("static void ft_window_row(void) {"), self.level.index("static void ft_frame_diag(const uint32_t f_us) {"))
        verbose = self.level.index("#if SERIAL_VERBOSE", self.level.index("static void catchup_apply(void) {"))
        self.assertLess(verbose, self.level.index("static void ft_window_row(void) {"))


class TyreMatcap(unittest.TestCase):
    def setUp(self):
        self.level = read("src/level.c")

    def test_the_name_rule_is_a_vehicle_tyre_shader(self):
        fn = body(self.level, "static int shader_tyre_name(const model_t *m, unsigned i) {")
        self.assertIn('strstr(name, "vehicles' + BS + BS + '") == name && strstr(name, " tires")', fn)

    def test_only_the_env_branch_marks_it_and_only_the_matcap_reads_it(self):
        self.assertEqual(self.level.count("matcap_skip |= 1u << i;"), 1)
        mark = self.level.index("matcap_skip |= 1u << i;")
        self.assertLess(self.level.index("m->has_sheen = 1;"), mark)   # in the else branch with has_env, never the sheen branch
        self.assertGreater(mark, self.level.rindex("m->has_env = 1;", 0, mark) - 1)
        self.assertEqual(self.level.count("m->matcap_skip >> shader & 1u"), 2)   # the matcap branch and the matcap cache's store condition (the same parts)
        self.assertIn("!(shader < 32 && (m->matcap_skip >> shader & 1u)) &&   /* the enemy's or the ridden vehicle's matcap (draw_models); #378: not the tyres */", self.level)

    def test_the_real_reflection_pass_has_no_skip(self):
        reg = body(self.level, "static void draw_regions(const model_t *m, int lod, int translucent, int variant) {")
        self.assertIn("env_texture(&m->env[shader], draw_env_level) >= 0 && m->kind[shader] == 0 &&", reg)

    def test_baked_warthog_tyre_shader_matches(self):
        for map_name in ("d40", "a10", "a30"):
            p = ROOT / "assets_build" / map_name / "models.json"
            if not p.is_file():
                continue
            names = set()
            for r in json.loads(p.read_text(encoding="utf-8")):
                names.update(s for s in r.get("shaders", []) if isinstance(s, str) and s.startswith("vehicles" + BS) and " tires" in s)
            if names:
                self.assertIn("vehicles" + BS + "warthog" + BS + "shaders" + BS + "warthog tires", names)
                return
        self.skipTest("no baked models.json with a vehicle tyre shader")


if __name__ == "__main__":
    unittest.main()
