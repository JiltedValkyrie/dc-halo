"""The CHIEF tuning room (docs/archive/graphics/CHIEF_TUNING_ROOM.md, FEATURE_GAPS F71): CHLIT / CHL0 / CHARM / CHFX tabs of knobs (gallery_ui.h GH_CH_*) read for the Chief only through level.c chief_knob.
Release must be unchanged: every default is today's value and chief_knob reads the defaults unless tuners_live() (the viewer, or DEBUG INFO after an ONI DATABASE visit)."""
import re
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))
LEVEL = (ROOT / "src" / "level.c").read_text(encoding="utf-8", errors="replace").replace("\r\n", "\n")
UI = (ROOT / "src" / "gallery_ui.h").read_text(encoding="utf-8", errors="replace").replace("\r\n", "\n")


def body(text, start):
    i = text.index(start)
    return text[i:text.index("\n}\n", i)]


class Defaults(unittest.TestCase):
    def test_obj_light_gain_default_is_the_define(self):
        gain = re.search(r"#define OBJ_LIGHT_GAIN ([0-9.]+)f", LEVEL).group(1)
        self.assertIn('{ "OBJ LIGHT GAIN", %sf,' % gain, UI)

    def test_every_other_default_is_one_and_room_is_off(self):
        rows = UI[UI.index('{ "ROOM", 0.0f'):UI.index("/* CHIP (her ask 2026-10-28)")]
        for label in ("AMBIENT X", "LIGHT 1 X", "LIGHT 0 R", "LIGHT 0 G", "LIGHT 0 B", "TINT R", "TINT G", "TINT B", "VISOR X", "WEAR"):
            self.assertRegex(rows, r'\{ "%s", 1\.0f,' % label)

    def test_reflection_x_default_is_her_approved_1_35(self):
        # her tuning image screenshot 52, 2026-10-31: REFLECTION X 1.350 (WEAR on) is the look; the default of the viewer and of every baked scene / cinematic, gameplay stays 1.0
        self.assertIn('{ "REFLECTION X", 1.35f,', UI)
        scale = LEVEL[LEVEL.index("static float chief_refl_scale("):]
        scale = scale[:scale.index("\n")]
        self.assertIn("m->chief && (tuners_live() || cinema_mode || cinematic_on) ? chief_knob(GH_CH_REFL) : 1.0f", scale)

    def test_the_knob_reads_defaults_unless_tuners_live(self):
        self.assertIn("static float chief_knob(int i) { return tuners_live() ? gallery_halo[i] : gallery_halo_sliders[i].def; }", LEVEL)
        self.assertIn("static int tuners_live(void) { return gallery_on || (show_stats > 0 && gallery_halo_set); }", LEVEL)


class Reads(unittest.TestCase):
    def test_light_knobs_are_the_chiefs_only(self):
        ctx = body(LEVEL, "static void build_ctx(const model_t *m")
        self.assertIn("const int tuned = m->chief && tuners_live();", ctx)
        for k in ("GH_CH_GAIN", "GH_CH_AMB", "GH_CH_L1", "GH_CH_L0R", "GH_CH_L0G", "GH_CH_L0B"):
            self.assertIn("chief_knob(%s)" % k, ctx)
        self.assertIn("draw_ctx.amb[i] = L->ambient[i] * k * ax;", ctx)
        self.assertIn("draw_ctx.c0[i] = L->light0_color[i] * k * l0x[i];", ctx)
        self.assertIn("draw_ctx.c1[i] = L->light1_color[i] * k * l1x;", ctx)

    def test_the_point_lights_take_the_chiefs_gain_too(self):
        prep = body(LEVEL, "static void dyn_object_prepare(")
        self.assertIn("(m->chief && tuners_live() ? chief_knob(GH_CH_GAIN) : OBJ_LIGHT_GAIN) * brightness", prep)

    def test_room_is_the_viewers_only(self):
        room = body(LEVEL, "static const objlight_lighting_t *chief_room_lighting(const model_t *m) {")
        self.assertIn("if (!gallery_on || !m->chief) return NULL;", room)
        lit = body(LEVEL, "static const objlight_lighting_t *placement_lighting(uint32_t index")
        self.assertLess(lit.index("chief_room_lighting(m)"), lit.index("light_grid.layer_count"))

    def test_part_gain_is_per_part_and_restored(self):
        regions = body(LEVEL, "static void draw_regions(const model_t *m, int lod, int translucent, int variant) {")
        self.assertIn("chief_part_set(m, (unsigned)shader, translucent);", regions)
        call = "draw_part(m, part, use_lighting, m->cull[shader], !translucent ? header : NULL);"
        self.assertLess(regions.index("chief_part_set("), regions.index(call))
        self.assertLess(regions.index(call), regions.index("chief_part_on = 0;"))
        part = body(LEVEL, "static __attribute__((noinline)) void draw_part(")
        self.assertIn("if (chief_part_on) {", part)
        self.assertIn("draw_ctx.amb[i] = keep_amb[i]; draw_ctx.c0[i] = keep_c0[i]; draw_ctx.c1[i] = keep_c1[i];", part)   # the shared context is put back before the next part
        setter = body(LEVEL, "static void chief_part_set(")
        self.assertIn("if (lv == ENV_LEVEL_FULL)", setter)     # the armour parts
        self.assertIn("else if (lv == ENV_LEVEL_VISOR)", setter)   # the visor part
        self.assertIn("if (!m->chief || translucent || !m->env || !tuners_live()) return;", setter)

    def test_reflection_scale_covers_gameplay_and_the_scene_tint(self):
        own = body(LEVEL, "static void env_light_update_own(")
        self.assertEqual(own.count("draw_env_light[0] *= chief_refl_scale(m);"), 2)   # the placement's sample, the grid's reflection tint
        update = body(LEVEL, "static void env_light_update(const model_t *m")
        self.assertIn("memcpy(draw_env_light, t, sizeof(draw_env_light)); env_light_from_tint = 1; draw_env_light[0] *= chief_refl_scale(m);", update)

    def test_wear_toggle_gates_only_the_chiefs_layer(self):
        self.assertIn("(m->chief ? armour_detail && chief_knob(GH_CH_WEAR) > 0.5f : detail_far > 0.0f)", LEVEL)


class RoomTable(unittest.TestCase):
    def test_four_rooms_with_labels(self):
        self.assertIn("#define CHIEF_ROOMS 4", LEVEL)
        rows = LEVEL[LEVEL.index("static const objlight_lighting_t chief_rooms[CHIEF_ROOMS] = {"):LEVEL.index("static const char *const chief_room_labels")]
        self.assertEqual(rows.count("\n    { {"), 4)
        self.assertIn('"< x20 BRIDGE >", "< a30 BRIDGE >", "< a10 CRYO >", "< x30 LIFEPOD >"', LEVEL)

    def test_table_matches_the_tool_when_a_build_exists(self):
        build = ROOT / "assets_build"
        if not (build / "a10" / "bsp" / "a10b.dcl").exists() or not (build / "a30" / "bsp" / "a30_a.dcl").exists():
            self.skipTest("no assets_build")
        import chief_room_lights as crl
        want = []
        for name, mp, bsp, flag, why in crl.ROOMS:
            pos, light = crl.room_light(build, mp, bsp, flag)
            want.append(crl.c_row(name, why, pos, light))
        table = LEVEL[LEVEL.index("static const objlight_lighting_t chief_rooms[CHIEF_ROOMS] = {\n") + len("static const objlight_lighting_t chief_rooms[CHIEF_ROOMS] = {\n"):LEVEL.index("\n};\nstatic const char *const chief_room_labels")]
        self.assertEqual(table, "\n".join(want))


class Log(unittest.TestCase):
    def test_chief_light_row_lists_the_point_lights_and_runs_only_with_debug_info(self):
        self.assertIn('printf("CHIEF LIGHT: point %d view', LEVEL)
        self.assertIn("if (m->chief && show_stats > 0 && !translucent && !pl->seated) chief_light_log(m, pl, lightmap_lit ? light : NULL);", LEVEL)
        self.assertIn("point lights OFF: lamps folded into the ambient", LEVEL)


class Viewer(unittest.TestCase):
    def test_tabs_only_while_the_chief_is_on_show(self):
        self.assertIn("int has_chief;", UI)
        self.assertIn("if (t >= GUI_TAB_CH_LIGHT && t <= GUI_TAB_CH_FX && !u->has_chief) continue;", UI)
        self.assertIn("gallery_ui.has_chief = m->chief;", LEVEL)

    def test_the_four_tabs_hold_the_thirteen_knobs(self):
        first = re.search(r"GH_JG_KEYG, (GH_CH_ROOM), (GH_CH_L0R), (GH_CH_TR), (GH_CH_REFL), (GH_CHIP),", UI)
        self.assertIsNotNone(first)


if __name__ == "__main__":
    unittest.main()
