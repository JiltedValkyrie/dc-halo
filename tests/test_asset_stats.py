"""The ASSETS debug tier (DEBUG INFO: OFF / SIMPLE / VERBOSE / ASSETS; src/asset_stats.h, level.c, docs/archive/build/PROFILING.md "ASSETS").

tests/asset_stats_test.c compiles the real header (codenames, the per model table, sorting, overflow, the fixed width cells). The wiring tests read level.c,
menu.c and main.c: the tier cycles through four values, the table is only filled while the tier is on, draw_part adds a part, draw_models counts the
placements, the frame reset clears the table, and VERBOSE keeps its own rows. Diagnostics only: no gameplay or drawing code reads asset_stats."""
import os
from pathlib import Path
import re
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
CC = shutil.which(os.environ.get("CC", "gcc"))
LEVEL = (ROOT / "src/level.c").read_text(encoding="utf-8", errors="replace")


class HeaderTests(unittest.TestCase):
    @unittest.skipUnless(CC, "host compiler unavailable")
    def test_table_codenames_and_cells(self):
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / "t.exe"
            subprocess.run([CC, "-std=c11", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), str(ROOT / "tests/asset_stats_test.c"), "-o", str(exe)], check=True)
            run = subprocess.run([str(exe)], capture_output=True, text=True)
            self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
            self.assertIn("asset_stats_test: ok", run.stdout)


class WiringTests(unittest.TestCase):
    def test_five_tiers_in_the_menus_and_the_level(self):
        menu = (ROOT / "src/menu.c").read_text(encoding="utf-8", errors="replace")
        draw = (ROOT / "src/menu_draw.c").read_text(encoding="utf-8", errors="replace")
        self.assertEqual(menu.count("DEBUG_INFO_TIERS-1:1))%DEBUG_INFO_TIERS"), 0)   # one row only: DEBUG > INFO, none on the pause list
        self.assertEqual(menu.count("DEBUG_INFO_TIERS - 1 : 1)) % DEBUG_INFO_TIERS"), 1)
        self.assertIn("menu_dev_image ? clamp(m->debug_info, 0, DEBUG_INFO_TIERS - 1) : 0", menu)
        self.assertEqual(draw.count('"ASSETS"'), 2)                                      # the name the pause menu and the settings page share (debug_name) and its choice chip
        self.assertEqual(draw.count('"FOGGY"'), 2)
        self.assertIn("level>=DEBUG_INFO_TIERS?DEBUG_INFO_TIERS-1:level", LEVEL)
        self.assertIn("show_stats = (show_stats + 1) % DEBUG_INFO_TIERS", LEVEL)

    def test_the_table_is_filled_only_while_the_tier_is_on(self):
        self.assertIn("if (show_stats == STATS_ASSETS) asset_mark_part(m->tag, vertex_count, index_count / 3, receiver_header != NULL);", LEVEL)
        self.assertIn("static __attribute__((noinline, cold)) void asset_mark_part(", LEVEL)   # the bookkeeping stays out of draw_part's hot body
        self.assertIn("asset_stat_t *ar = asset_stats_part(&asset_stats, tag, verts, tris);", LEVEL)
        self.assertIn("if (ar) ar->passes |= (uint16_t)(asset_pass_bits() | (receiver ? ASSET_PASS_SHADOW : 0u));", LEVEL)
        self.assertIn("#if DEV_OVERLAYS\n        if (!translucent && show_stats == STATS_ASSETS && prof_parts != parts_before) asset_stats_instance(&asset_stats, m->tag, mode == IMPOSTOR_DRAW_FAR);\n#endif", LEVEL)
        self.assertIn("#if DEV_OVERLAYS\n    if (show_stats == STATS_ASSETS) asset_stats_clear(&asset_stats);\n    if (show_stats == STATS_ASSETS) bsp_view_chunks = bsp_view_tris = bsp_view_verts = bsp_all_tris = bsp_all_verts = 0;\n#endif", LEVEL)

    def test_the_whole_tier_is_dev_overlays_only(self):   # a release image (DEV_OVERLAYS 0): no table, no hooks, no page (Lead 2026-12-07: release -1 KB)
        self.assertIn("#if DEV_OVERLAYS\nstatic asset_stats_t asset_stats;", LEVEL)
        self.assertIn("#if DEV_OVERLAYS\n#define ASSET_LIST_ROWS 20", LEVEL)
        self.assertIn("#if DEV_OVERLAYS\n    else if(show_stats==STATS_ASSETS) draw_assets(", LEVEL)
        self.assertIn("#if DEV_OVERLAYS\n    if (show_stats == STATS_ASSETS) asset_mark_part(", LEVEL)
        build = LEVEL[LEVEL.index("static void assets_build("):LEVEL.index("static void draw_assets(")]
        self.assertIn('"MODELS loaded %u %lu v  placed %lu %lu v  sent %lu v (all passes)"', build)   # loaded, placed and sent vertex totals
        self.assertIn('"passes B base A alpha I additive G glass D detail R refl S sheen M matcap F flare H shadow"', build)
        reset = re.search(r"static void frame_counters_reset\(void\) \{\n(.*?)\n    frame_triangles = 0;", LEVEL, re.S).group(1)
        self.assertIn("asset_stats_clear", reset)

    def test_the_bsp_row_counts_only_in_a_dev_image(self):   # a release image (DEV_OVERLAYS 0) compiles the counting out: 0 B
        self.assertIn("#if DEV_OVERLAYS\nstatic uint32_t bsp_view_chunks,", LEVEL)   # the counters exist only in a dev image
        self.assertIn("#if DEV_OVERLAYS\n    if (show_stats == STATS_ASSETS) {   /* the ASSETS tier's BSP row", LEVEL)
        ranked = LEVEL[LEVEL.index("static void draw_chunk_ranked("):]
        ranked = ranked[:ranked.index("\n}\n")]
        self.assertIn("const int base = !detail_mode && !world_env_mode && surf_xf_chunk != c;", ranked)
        self.assertIn("bsp_all_tris += frame_triangles - t0;", ranked)
        build = LEVEL[LEVEL.index("static void assets_build("):LEVEL.index("static void draw_assets(")]
        self.assertIn('"BSP in view %lu chunks', build)

    def test_nothing_but_the_overlay_reads_the_table(self):
        uses = [m.start() for m in re.finditer(r"\basset_stats\b(?![_.])", LEVEL)]   # the table itself, not asset_stats_part() or the header's name
        reads = [LEVEL[:u].count("\n") + 1 for u in uses]
        build = LEVEL.index("static void assets_build(")
        build_end = LEVEL.index("static void draw_assets(")
        outside = [line for u, line in zip(uses, reads) if not (build <= u < build_end)]
        for line in outside:
            text = LEVEL.splitlines()[line - 1]
            self.assertTrue("asset_stats_part(" in text or "asset_stats_instance(" in text or "asset_stats_clear(" in text or "static asset_stats_t asset_stats" in text,
                            f"level.c:{line}: {text.strip()}")

    def test_verbose_and_assets_share_the_rows_without_mixing(self):
        self.assertIn("if(show_stats==2) draw_verbose(", LEVEL)
        self.assertIn("else if(show_stats==STATS_ASSETS) draw_assets(", LEVEL)
        self.assertIn("vb_owner!=2", LEVEL)
        self.assertIn("vb_owner!=STATS_ASSETS", LEVEL)

    def test_the_list_fits_the_row_table(self):
        rows = int(re.search(r"#define ASSET_LIST_ROWS (\d+)", LEVEL).group(1))
        vb_rows = int(re.search(r"#define VB_ROWS (\d+)", LEVEL).group(1))
        self.assertLessEqual(rows + 2, vb_rows)                                          # header and the tail


class DocsTests(unittest.TestCase):
    def test_profiling_doc_describes_the_tier(self):
        if not (ROOT / "docs/archive/build/PROFILING.md").exists():
            self.skipTest("docs/archive is git-ignored")
        text = (ROOT / "docs/archive/build/PROFILING.md").read_text(encoding="utf-8", errors="replace")
        self.assertIn("ASSETS", text)
        self.assertIn("asset_stats.h", text)


if __name__ == "__main__":
    unittest.main()
