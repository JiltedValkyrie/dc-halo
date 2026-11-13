"""#318 (her ask 2026-11-12, Lead go for b7): cutscene objects take the live point lights (the walls keep the baked lamps), the editor's per actor Dynamic lights Off
(OP_LIGHTS, op 45), the frame's budget of lit light-vertices (CINE_LIT_BUDGET, nearest first), no turning gel or LAMP SWEEP cone on a cutscene object. Pins src/level.c;
the op's runtime and bake round trips are in tests/test_cinematic.py (lights_fixture, test_lights_off_is_emitted_after_create_only_when_off)."""
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
LEVEL = (ROOT / "src/level.c").read_text(encoding="utf-8").replace("\r\n", "\n")


def body(start):
    i = LEVEL.index(start)
    depth, j = 0, LEVEL.index("{", i)
    while True:
        c = LEVEL[j]
        depth += c == "{"
        depth -= c == "}"
        j += 1
        if not depth:
            return LEVEL[i:j]


class CineLights(unittest.TestCase):
    def test_default_and_budget(self):
        self.assertIn("#define CINE_DYN_LIGHTS 1", LEVEL)
        self.assertIn("#define CINE_LIT_BUDGET 6000u", LEVEL)
        self.assertIn("cine_lv = 0;   /* #318: the cutscene budget, a frame */", body("static void dyn_frame_update(void) {"))
        self.assertIn("if (cinema_mode || cinematic_on) cine_lv += vertex_count * (uint32_t)dyn_obj.count;", body("static __attribute__((noinline)) void dyn_part_vertices("))

    def test_performance_has_no_cutscene_lights(self):
        # #311 (her order 2026-11-12: dynamic lights OFF on Performance): the #318 cutscene lights follow the PLAYER's OBJECT LIGHTING (a baked cutscene runs at
        # SIMPLE, #294, so object_lighting_mode cannot tell); SIMPLE, the Performance value, lights no cutscene object. The editor's per actor Off stays (no_dynlight).
        line = LEVEL[LEVEL.index("static int cine_point_lights(void) {"):]
        self.assertTrue(line[:line.index("\n")].startswith("static int cine_point_lights(void) { return player_lighting_full && "))
        self.assertIn("static int player_lighting_full = 1;", LEVEL)
        setup = LEVEL[LEVEL.index("    object_lighting_mode = cinema_mode ? VIDEO_LIGHTING_LIGHTMAP : video_lighting_kept["):]
        nxt = setup[setup.index("\n") + 1:]
        self.assertTrue(nxt.startswith("    player_lighting_full = video_lighting_kept[video_option(video ? video->object_lighting : -1, VIDEO_LIGHTING_COUNT, "
                                       "VIDEO_LIGHTING_DEFAULT)] >= VIDEO_LIGHTING_LIGHTS;"))   # the player's value, read even while cinema_mode forces SIMPLE
        menu = (ROOT / "src/menu.c").read_text(encoding="utf-8")
        perf = menu[menu.index("const video_preset_t video_presets[VIDEO_PRESETS] = {"):]
        self.assertIn("VIDEO_LIGHTING_LIGHTMAP", perf[:perf.index("},")])   # Performance's OBJECT LIGHTING: SIMPLE
        self.assertIn("!pl->no_dynlight", body("static int cine_lit_now("))   # her per actor Automatic / Off combo is kept

    def test_pick_rule(self):
        now = body("static int cine_lit_now(")
        for text in ("(cinema_mode || cinematic_on)", "!pl->no_dynlight", "cine_lv < CINE_LIT_BUDGET", "cine_light_kind(m)",
                     "object_lighting_mode >= VIDEO_LIGHTING_LIGHTS || cine_point_lights()"):
            self.assertIn(text, now)
        mark = body("static void cine_lit_mark(")
        self.assertIn("if (translucent && L->frame == light_frame) return;", mark)   # the translucent pass keeps the opaque pass's pick
        models = body("static void draw_models(int translucent) {")
        self.assertLess(models.index("cine_lit_mark(placement_order[k].i, m, pl, translucent);"), models.index("placement_lighting(placement_order[k].i, m, pl) : NULL;"))
        self.assertLess(models.index("placement_lighting(placement_order[k].i, m, pl) : NULL;"), models.index("dyn_object_prepare(m, pl, placement_order[k].i);"))

    def test_fold_follows_the_pick(self):
        lit = body("static const objlight_lighting_t *placement_lighting(")
        self.assertIn("const int relit = live != ((L->cine_lit & CINE_LIT_FOLDED) != 0);", lit)
        self.assertIn("|| sword || L->sword || relit) {", lit)

    def test_no_sweep_on_a_cutscene_object(self):
        prep = body("static void dyn_object_prepare(")
        self.assertIn("!DCE_MULTIPLAYER && !cine && (lflags & DYNLIGHT_F_PORT_SPIN)", prep)
        self.assertIn("if (cine && (lflags & DYNLIGHT_F_PORT_SWEPT)) { d->fscale = 0.0f; d->foffset = 1.0f; }", prep)

    def test_the_actor_flag_reaches_the_placement(self):
        self.assertIn("int16_t aim_idle; uint8_t no_dynlight; float aim[3], aim_yaw;", LEVEL)   # in the padding before aim: placement_t keeps its size
        self.assertIn("p->no_dynlight=a->no_dynlight;", LEVEL)
        self.assertIn("uint8_t no_dynlight;", (ROOT / "src/cinematic.h").read_text(encoding="utf-8"))
        self.assertIn('_Static_assert(sizeof(placement_t) == 164,', LEVEL)          # SH-4 only (__sh__): the fields ride in padding, RAM 0
        self.assertIn('_Static_assert(sizeof(placement_light_t) == 280,', LEVEL)
        self.assertIn("the light term ~0.25 us a light-vertex = 1.5 ms", LEVEL)    # Parity's arithmetic: 6,000 x 0.25 us


if __name__ == "__main__":
    unittest.main()
