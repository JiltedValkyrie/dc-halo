"""F-NM-DEBUG-ROWS (her order 2026-11-22), DEBUG > BUMP since her 2026-11-23 ruling (one regular dot3 bump pass, the C grey-term pass retired): the rows RANGE, AREA, FADE and LOAD on the dev tier.
AZIMUTH, MATERIAL, FLIP MATERIAL and CLEAR FLIPS went with the C pass (they turned its grey terms). The pins keep the rows dev-only (PVR_FX_LIVE), unsaved, with the release's numbers as the defaults
(AREA 75 %, FADE 50 %: her "80 / 50" read, the Lead's call 2026-11-23, one word to change), and the release build the same code as before (every NM_ macro is the plain constant there). Each pin is a function
of the source text, so a mutation (the thing broken) makes it fail: the mutation tests run the same pin over a damaged copy."""
import os
import math
import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def read(name):
    return (ROOT / name).read_text(encoding="utf-8", errors="replace")


LEVEL, MENU, DRAW, MH = read("src/level.c"), read("src/menu.c"), read("src/menu_draw.c"), read("src/menu.h")


def block(text, start, end):
    a = text.index(start)
    return text[a:text.index(end, a)]


def defaults_pin(mh):
    """RANGE 5 m, AREA 75 %, FADE 50 %: the steps the release's constants are."""
    return all(x in mh for x in ("#define MENU_NM_RANGE_DEFAULT 1", "#define MENU_NM_AREA_DEFAULT 0", "#define MENU_NM_FADE_DEFAULT 0",
                                 "{ 3.0f, 5.0f, 8.0f, 12.0f, 20.0f, 0.0f }", "{ 75.0f, 100.0f, 125.0f, 150.0f }", "{ 50.0f, 65.0f, 80.0f }"))


def release_is_old_pin(level):
    """Outside PVR_FX_LIVE the NM_ names are the plain constants (the same code as before)."""
    return all(x in level for x in ("#define NM_RANGE_WU TORCH_BUMP_RANGE_WU", "#define NM_COS2_OUTER TORCH_BUMP_COS2_OUTER", "#define NM_COS2_INNER TORCH_BUMP_COS2_INNER",
                                    "#define NM_CELLS_MAX TORCH_CELLS_MAX", "#define NM_NODES_MAX TORCH_NODES_MAX", "#define NM_UNIT_BUDGET DETAIL_VERTEX_BUDGET"))


def no_raw_constants_pin(level):
    """The users take the NM_ names; the raw constants stay only in the defines and nm_frame's default."""
    body = level.replace("#define TORCH_BUMP_RANGE_WU", "").replace("static float nm_range_wu = TORCH_BUMP_RANGE_WU", "")
    uses = [m.start() for m in re.finditer(r"TORCH_BUMP_RANGE_WU|TORCH_CELLS_MAX|TORCH_NODES_MAX", body)]
    lines = {body.count("\n", 0, u) for u in uses}
    texts = [body.split("\n")[i] for i in sorted(lines)]
    allowed = ("#define NM_", "#define TORCH_", "static float nm_range_wu = ", "static float torch_bump_reach = ", "nm_range_wu = nm_all ?")
    return all(any(a in t for a in allowed) for t in texts), texts


def no_per_frame_print_pin(level):
    frame = block(level, "static void nm_frame(void) {", "static void torch_muzzle_frame(void) {")
    prints = [m.start() for m in re.finditer(r"printf\(", frame)]
    return "!(torch_cells_logged & 64)" in frame and "torch_cells_logged |= 64;" in frame and len(prints) == 1   # the budget row, once a level load


class Defaults(unittest.TestCase):
    def test_defaults_are_the_releases(self):
        self.assertTrue(defaults_pin(MH))
        self.assertFalse(defaults_pin(MH.replace("#define MENU_NM_AREA_DEFAULT 0", "#define MENU_NM_AREA_DEFAULT 2")))   # mutation

    def test_default_cone_is_the_releases_constants(self):
        outer, inner = 31.0 * 0.75, 31.0 * 0.75 * 0.50
        co, ci = math.cos(math.radians(outer)) ** 2, math.cos(math.radians(inner)) ** 2
        self.assertAlmostEqual(co, 0.844177, places=5)
        self.assertAlmostEqual(ci, 0.959396, places=5)
        self.assertIn("#define TORCH_BUMP_COS2_OUTER 0.844177f", LEVEL)
        self.assertIn("#define TORCH_BUMP_COS2_INNER 0.959396f", LEVEL)
        frame = block(LEVEL, "static void nm_frame(void) {", "static void torch_muzzle_frame(void) {")
        self.assertIn("if (menu_nm_area == MENU_NM_AREA_DEFAULT && menu_nm_fade == MENU_NM_FADE_DEFAULT) {", frame)   # the constants to the last bit
        self.assertIn("menu_nm_range == MENU_NM_RANGE_DEFAULT ? TORCH_BUMP_RANGE_WU", frame)

    def test_range_steps_in_world_units(self):
        self.assertAlmostEqual(5.0 / 3.0, 1.6666667, places=6)   # TORCH_BUMP_RANGE_WU = 5 m at 3 m a world unit
        self.assertIn("#define TORCH_BUMP_RANGE_WU (5.0f / 3.0f)", LEVEL)
        self.assertIn("#define MENU_NM_RANGE_ALL 5       /* 100 % */", MH)


class ReleaseIsTheOldCode(unittest.TestCase):
    def test_nm_names_are_the_constants_in_a_release(self):
        self.assertTrue(release_is_old_pin(LEVEL))
        self.assertFalse(release_is_old_pin(LEVEL.replace("#define NM_CELLS_MAX TORCH_CELLS_MAX", "#define NM_CELLS_MAX 0")))   # mutation

    def test_users_take_the_nm_names(self):
        ok, texts = no_raw_constants_pin(LEVEL)
        self.assertTrue(ok, texts)
        ok, _ = no_raw_constants_pin(LEVEL.replace("NM_CELLS_MAX || verts_left <= 6) return;", "TORCH_CELLS_MAX || verts_left <= 6) return;"))
        self.assertFalse(ok)   # mutation: a cap left raw

    def test_dev_state_lives_only_in_the_live_tier(self):
        self.assertIn("static void nm_frame(void) {", LEVEL)
        a = LEVEL.index("#if PVR_FX_LIVE\n/* F-NM-DEBUG-ROWS, once a frame")
        self.assertTrue(LEVEL.index("#endif", a) > LEVEL.index("static void nm_frame(void) {"))
        self.assertIn("#if PVR_FX_LIVE\n    nm_frame();\n#endif\n    if (torch_cells_used > torch_cells_peak)", LEVEL)


class Rows(unittest.TestCase):
    def test_rows_tab_and_notes(self):
        for row in ("VROW_NM_RANGE", "VROW_NM_AREA", "VROW_NM_FADE", "VROW_NM_LOAD", "VROW_NM_MULTI"):
            self.assertIn(row, MH)
            self.assertIn(row, MENU)
            self.assertIn("case " + row + ":", DRAW)
        for gone in ("VROW_NM_AZIMUTH", "VROW_NM_MATERIAL", "VROW_NM_FLIP", "VROW_NM_CLEAR"):   # the C pass's rows
            for text in (MH, MENU, DRAW):
                self.assertNotIn(gone, text)
        self.assertIn("VIDEO_TAB_NORMAL", MH)
        self.assertIn('"NORMAL",', DRAW.split("PVR_FX_TAB_NAMES", 2)[1][:80])   # her 2026-11-30: not a bump map, the tab says NORMAL
        self.assertIn("#define PVR_FX_BUMP_COUNTS 11, 7, 5,", MENU)
        self.assertIn('*label = "NORMAL MAPS"; *note = "Blended passes that simulate complex surface details when a dynamic light source hits a surface with a normal map. Some props may use lower texture resolution to fit them."', DRAW)   # the player's row (EFFECTS)

    def test_nothing_is_saved_and_release_resets(self):
        for name in ("settings.c", "settings.h", "save.c", "save.h"):
            if (ROOT / "src" / name).exists():
                self.assertNotIn("menu_nm_", read("src/" + name))
        reset = next(l for l in MENU.split(chr(10)) if "if (!menu_dev_image) { menu_nm_range" in l)
        for x in ("menu_nm_range = MENU_NM_RANGE_DEFAULT;", "menu_nm_area = MENU_NM_AREA_DEFAULT;", "menu_nm_fade = MENU_NM_FADE_DEFAULT;"):
            self.assertIn(x, reset)

    def test_a_release_image_has_no_nm_rows(self):
        """The externs are PVR_FX_LIVE only; the input refuses a release image."""
        self.assertRegex(MH, r"#if PVR_FX_LIVE\s+(?:(?!#endif)[\s\S])*MENU_NM_RANGE_STEPS")
        a = MENU.index("case VROW_NM_RANGE: case VROW_NM_AREA")
        self.assertIn("if (!menu_dev_image) return MENU_SILENT;", MENU[a:a + 900])

    def test_read_only_row_does_not_step(self):
        inp = block(MENU, "case VROW_NM_RANGE: case", "case VROW_FX_VIG_MESH:")
        self.assertIn("case VROW_NM_LOAD:   /* read only */", inp)
        self.assertNotIn("menu_nm_flip_ask", MENU)
        self.assertNotIn("menu_nm_clear_ask", MENU)


class Level(unittest.TestCase):
    def test_hundred_percent_lifts_the_budgets_threefold_and_only_there(self):
        self.assertIn("#define NM_ALL_BUDGET_X 3", LEVEL)
        self.assertIn("#define NM_CELLS_MAX (nm_all ? TORCH_CELLS_MAX * NM_ALL_BUDGET_X : TORCH_CELLS_MAX)", LEVEL)
        self.assertIn("#define NM_NODES_MAX (nm_all ? TORCH_NODES_MAX * NM_ALL_BUDGET_X : TORCH_NODES_MAX)", LEVEL)
        self.assertIn("#define NM_UNIT_BUDGET (nm_all ? DETAIL_VERTEX_BUDGET * NM_ALL_BUDGET_X : DETAIL_VERTEX_BUDGET)", LEVEL)
        self.assertIn("avail > NM_UNIT_BUDGET + 6", LEVEL)   # verts_left still bounds the list: a pass that does not fit is not sent
        self.assertIn("nm_range_wu = nm_all ? NM_ALL_RANGE_WU", LEVEL)

    def test_one_serial_row_per_load_no_per_frame_print(self):
        self.assertTrue(no_per_frame_print_pin(LEVEL))
        self.assertFalse(no_per_frame_print_pin(LEVEL.replace("!(torch_cells_logged & 64) && ", "")))   # mutation: the once-guard gone
        self.assertIn("torch_cells_logged = 0;", LEVEL)   # the level load resets the bits (64 with them)

    def test_the_c_pass_is_debug_only(self):   # F-TORCH-C-DEBUG: the ROW is debug only (TORCH_C_DEBUG = TORCH_BUMP && PVR_FX_LIVE); since b27 the ENGINE (TORCH_C = TORCH_BUMP && PVR_FX_SUBSET) is in the release tier, the NORMAL MAPS row ON = BEST 4
        self.assertIn("#define TORCH_C_DEBUG (TORCH_BUMP && PVR_FX_LIVE)", open(os.path.join(os.path.dirname(__file__), "..", "src", "pvr_fx.h"), encoding="utf-8").read())
        for name in ("static void __attribute__((noinline)) torch_c_cell(", "static const torch_c_list_t torch_c_list[]", "static int torch_c_bake("):
            a = LEVEL.index(name)
            self.assertTrue(LEVEL.rfind("#if TORCH_C\n", 0, a) > LEVEL.rfind("#endif", 0, a), name)   # inside an open #if TORCH_C
        self.assertIn("const int nm_mode = menu_nm_multi;", LEVEL)
        self.assertIn("torch_c_on = nm_mode != 0;", LEVEL)
        self.assertIn("if (!menu_dev_image) menu_nm_multi = MENU_NM_MULTI_DEFAULT;", MENU)   # a debug image without DEBUG MODE runs the release value (BEST 2); a release image has no row at all (TORCH_C_DEBUG)
        self.assertIn("#if TORCH_C_DEBUG", MENU[MENU.index("#define PVR_FX_BUMP_ROWS") - 200:MENU.index("#define PVR_FX_BUMP_ROWS")])
        self.assertIn("VROW_NM_LOAD, VROW_NM_MULTI },", MENU)
        self.assertNotIn("3276, -1", LEVEL[LEVEL.index("torch_c_list[] = {"):LEVEL.index("torch_c_list[] = {") + 400])   # F82's monitors bump is not on the list
        for gone in ("NM_AZIMUTH_DOWN", "NM_SLOT_FLIP", "dbg_flip", "nm_probe_tri", "menu_nm_probe", "menu_nm_azimuth"):
            self.assertNotIn(gone, LEVEL, gone)

    def test_alignment_and_maths_lines(self):
        self.assertIn("shz_cosf(", LEVEL)   # SH4ZAM, the AREA / FADE cone (dev rows only)


if __name__ == "__main__":
    unittest.main()
