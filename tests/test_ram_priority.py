"""RAM PRIORITY (FEATURE_GAPS F68 / F84, src/ram_priority.h): the load steps of level.c load_assets / load_models run in the order of the class table, essentials before the additions that
could starve them, and every step prints its RAM STEP row directly after its own load. A new load that lands out of order has to change the table (and be seen). The pins are textual."""
import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
LEVEL = (ROOT / "src" / "level.c").read_text(encoding="utf-8", errors="replace").replace("\r\n", "\n")
HEADER = (ROOT / "src" / "ram_priority.h").read_text(encoding="utf-8")


def body(text, signature):
    i = text.index(signature)
    return text[i:text.index("\n}\n", i)]


def row_of(text, step):
    """Index of the step's row call (ram_step_row or ram_step_row_note), -1 when absent."""
    m = re.search(r"ram_step_row(?:_note)?\(" + step + r"[,)]", text)
    return m.start() if m else -1


def table():
    enum = HEADER[HEADER.index("typedef enum {"):HEADER.index("} ram_step_t;")]
    names = re.findall(r"^\s+(RAM_STEP_[A-Z_]+),?", enum, re.M)
    names.remove("RAM_STEP_COUNT")
    rows = dict(re.findall(r'\[(RAM_STEP_[A-Z_]+)\] = \{ "[^"]+", ([01]) \}', HEADER))
    return names, {n: rows[n] == "1" for n in names}


class RamPriority(unittest.TestCase):
    def test_the_table_is_complete_and_the_essentials_are_the_gameplay_loads(self):
        names, essential = table()
        self.assertEqual(len(names), 12)
        self.assertEqual(set(names), set(essential))
        self.assertEqual([n for n in names if essential[n]], ["RAM_STEP_BSP", "RAM_STEP_PAK_PVS", "RAM_STEP_MOVER", "RAM_STEP_PLACEMENT_MODELS", "RAM_STEP_FP_RIGS"])

    def test_every_step_prints_one_row_in_the_table_order(self):
        names, _ = table()
        assets = body(LEVEL, "static int load_assets(const char *name) {")
        models = body(LEVEL, "static int load_models(const char *name) {")
        in_assets = [n for n in names if row_of(assets, n) >= 0]
        in_models = [n for n in names if row_of(models, n) >= 0]
        self.assertEqual(sorted(in_assets + in_models), sorted(names))   # each step once, in one of the two functions
        self.assertEqual(in_models, ["RAM_STEP_PLACEMENT_MODELS", "RAM_STEP_FP_RIGS", "RAM_STEP_PLAYER_BODY"])
        positions = [row_of(assets, n) for n in in_assets]
        self.assertEqual(positions, sorted(positions))                  # textual order in load_assets = the table's
        positions = [row_of(models, n) for n in in_models]
        self.assertEqual(positions, sorted(positions))
        for n in names:
            self.assertEqual(len(re.findall(r"ram_step_row(?:_note)?\(" + n + r"[,)]", LEVEL)), 1, n)

    def test_each_row_directly_follows_its_own_load(self):
        follows = {"RAM_STEP_BSP": 'load_phase("bsp dcb");', "RAM_STEP_PAK_PVS": 'load_phase("pak/pvs/cones");', "RAM_STEP_TABLES": 'load_phase("coll/lights/tables");',
                   "RAM_STEP_XFAR_MESHES": "xfar_load_meshes();", "RAM_STEP_LAMP_BAKE": "lamp_bake_apply());", "RAM_STEP_CROSS_QUADS": "xfar_load_cross_quads();",
                   "RAM_STEP_CARDS": 'load_phase("model tex/cards");', "RAM_STEP_SHADOW_PROXIES": "shadow_proxy_attach_all();", "RAM_STEP_PLACEMENT_MODELS": "portal_doors_build();",
                   "RAM_STEP_FP_RIGS": "skull_ball_load();", "RAM_STEP_PLAYER_BODY": "player_body_load(pakf, table, mcount);"}
        for step, load in follows.items():
            self.assertRegex(LEVEL, re.escape(load) + r"[^\n]*\n\s*ram_step_row\(" + step + r"\);", step)
        # #331: the held skull's first person gun and hands (skull maps only) are first person rigs too: the FP_RIGS row counts load_viewmodel AND that pair, nothing else between
        self.assertRegex(LEVEL, re.escape("load_viewmodel(pakf, table, mcount);") + r"[^\n]*\n\s*skull_ball_load\(\);[^\n]*\n\s*ram_step_row\(RAM_STEP_FP_RIGS\);")

    def test_the_mover_row_is_printed_on_every_map_and_names_the_case(self):
        self.assertIn('load_phase("mover");\n    }\n    ram_step_row_note(RAM_STEP_MOVER, !coll_loaded() ? "no collision" : cinema_mode ? "skipped: baked scene" : amove_on() ? "OpenCE mover on" : "old mover");', LEVEL)

    def test_load_models_runs_between_the_tables_and_the_additions(self):
        assets = body(LEVEL, "static int load_assets(const char *name) {")
        call = assets.index("if (load_models(name) < 0)")
        self.assertLess(row_of(assets, "RAM_STEP_TABLES"), call)
        for after in ("RAM_STEP_XFAR_MESHES", "RAM_STEP_LAMP_BAKE", "RAM_STEP_CROSS_QUADS", "RAM_STEP_CARDS", "RAM_STEP_SHADOW_PROXIES"):
            self.assertGreater(row_of(assets, after), call, after)

    def test_no_addition_precedes_the_mover_except_the_small_tables(self):
        names, essential = table()
        first_addition = next(n for n in names if not essential[n])
        self.assertEqual(first_addition, "RAM_STEP_TABLES")
        self.assertLess(names.index("RAM_STEP_MOVER"), names.index("RAM_STEP_TABLES"))
        for heavy in ("RAM_STEP_PLAYER_BODY", "RAM_STEP_XFAR_MESHES", "RAM_STEP_LAMP_BAKE", "RAM_STEP_CROSS_QUADS", "RAM_STEP_CARDS", "RAM_STEP_SHADOW_PROXIES"):
            self.assertGreater(names.index(heavy), names.index("RAM_STEP_MOVER"), heavy)
        self.assertLess(names.index("RAM_STEP_FP_RIGS"), names.index("RAM_STEP_PLAYER_BODY"))   # the arms before the body (F68)

    def test_the_body_hole_goes_back_between_the_models_and_the_arms(self):
        models = body(LEVEL, "static int load_models(const char *name) {")
        placement = row_of(models, "RAM_STEP_PLACEMENT_MODELS")
        free = models.index("campaign_body_placeholder_free();   /* the body's hole goes back BEFORE the first person rigs load")
        rigs = models.index("load_viewmodel(pakf, table, mcount);")
        self.assertLess(placement, free)
        self.assertLess(free, rigs)

    def test_the_row_is_a_verbose_row(self):
        row = body(LEVEL, "static void ram_step_row_note(ram_step_t step, const char *note) {")
        self.assertIn("if (show_stats < 2) return;   /* DEBUG INFO VERBOSE and up */", row)
        self.assertIn('printf("RAM STEP %s (%s)%s%s: free %lu KB, %s, body hole %s\\n"', row)


if __name__ == "__main__":
    unittest.main()
