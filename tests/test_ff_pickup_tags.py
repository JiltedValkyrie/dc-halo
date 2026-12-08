"""FIREFIGHT's readable pickups (Halo: DCE DEPARTURE; src/ff_pickup_tags.h, level.c firefight_pickup_tags_draw, the pause overlay's ITEMS tab, fx.c fx_set_spark_scale; docs/archive/firefight/FIREFIGHT.md "Readable pickups").
The icons, names, choice and legend are host tested in C (tests/ff_pickup_tags_test.c); level.c cannot be built on the host, so its glue is pinned as source text.
Run: python -m unittest tests.test_ff_pickup_tags"""
import re
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def source(rel):
    return (ROOT / rel).read_text(encoding="utf8").replace("\r\n", "\n")


class Numbers(unittest.TestCase):
    def test_c_header(self):
        cc = shutil.which("gcc")
        if not cc:
            self.skipTest("no gcc")
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / "ff_pickup_tags_test.exe"
            build = subprocess.run([cc, "-std=gnu17", "-O2", "-ffast-math", "-ffp-contract=fast", "-fno-math-errno", "-Wall", "-Wextra", "-Werror", "-I" + str(ROOT / "src"), "-I" + str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"),   # the game's MATHFLAGS (the sh4-only -mfsrra / -mfsca left out): a NaN test that folds away under -ffast-math must fail here
                                    str(ROOT / "tests/ff_pickup_tags_test.c"), "-lm", "-o", str(exe)], capture_output=True, text=True)
            self.assertEqual(build.returncode, 0, build.stderr)
            run = subprocess.run([str(exe)], capture_output=True, text=True)
            self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
            self.assertIn("ff_pickup_tags_test: ok", run.stdout)


class Wiring(unittest.TestCase):
    level = source("src/level.c")
    overlay = source("src/firefight_overlay.h")
    readme = source("docs/GAME_GUIDE.md")
    header = source("src/ff_pickup_tags.h")

    def test_drawn_with_the_allies_tags_from_the_loot_list(self):
        self.assertIn('#include "ff_pickup_tags.h"', self.level)
        hud = self.level[self.level.index("static void firefight_hud(void) {"):]
        self.assertLess(hud.index("firefight_tags_draw();"), hud.index("firefight_pickup_tags_draw();"))
        self.assertLess(hud.index("firefight_pickup_tags_draw();"), hud.index("ffc_draw("))
        fn = self.level[self.level.index("static void firefight_pickup_tags_draw(void) {"):self.level.index("static void firefight_hud(void) {")]
        self.assertIn("ff_loot[i].pos", fn)       # the list the sprites and the beams read: no second source of truth
        self.assertIn("ffp_collect(&v,", fn)
        self.assertIn("ffp_draw(gallery_mw(), tags, count);", fn)
        self.assertIn("if (!FFP_FLOATING_TAGS || !ff_loot_count) return;", fn)   # her ruling 2026-10-25: the floating icon and name are back, the code stays behind this switch
        self.assertIn("#define FFP_FLOATING_TAGS 1\n", self.header)
        self.assertNotIn("FFP_FLOATING_TAGS 0", self.header)   # no settings row: the switch is a source constant
        self.assertIn("ffp_collect(&v, feet, (const float (*)[3])pos, top, kinds, (int)ff_loot_count, tags);", fn)
        self.assertIn("ff_tp_prev_eye[0] : cam[0]", fn)   # the third person view measures from the player, not the camera   # anchored on the real item's top, not on a stand-in
        self.assertIn("top[i] = ffp_item_top(mi >= 0 && (uint32_t)mi < model_count ? models[mi].hi[2] : FFP_TOP_UNKNOWN);", fn)
        self.assertIn("p.y -= (float)FFP_CLEAR_PX;", self.header)   # the name ends above the model
        self.assertIn("if (p.y > (float)FFP_BOTTOM_PX) p.y = (float)FFP_BOTTOM_PX;", self.header)   # an item below the screen keeps its tag on the bottom edge

    def test_overlay_items_tab(self):
        self.assertIn("enum { FFO_TAB_CONTROLS, FFO_TAB_CHAT, FFO_TAB_WAVE, FFO_TAB_ITEMS, FFO_TAB_CARNAGE, FFO_TABS };", self.overlay)
        self.assertIn('{ "CONTROLS", "CHAT LOG", "WAVE", "ITEMS", "CARNAGE" }', self.overlay)
        self.assertIn("if (ff_overlay.tab == FFO_TAB_ITEMS) ffp_items_tab_draw(s, 40, 90, MW_MUTE);", self.level)
        # the ITEMS tab has five colour rows and no SUPPLY one (ffp_legend[5]): the guide says "the other five colours", never that it lists SUPPLY
        self.assertIn("static const ffp_legend_t ffp_legend[5] = {", source("src/ff_pickup_tags.h"))
        self.assertIn("ITEMS tab lists the other five colours and their icons", source("docs/GAME_GUIDE.md"))
        self.assertNotIn("ITEMS tab lists the colours and the icons", source("docs/GAME_GUIDE.md"))
        # the review fixes in level.c: the range drops as before, the low far mesh only in FIREFIGHT, the third person bolt never past a wall
        self.assertIn("unsigned loot=firefight_mode && !ff_range.on && id<FF_SPAWN_ROWS ?", self.level)
        self.assertIn("if (mode == IMPOSTOR_DRAW_NEAR && firefight_mode && m->ff_low_far && !cinema_mode)", self.level)
        self.assertIn("if(coll_trace(cam,origin,0.0f,&mt)) {", self.level)
        self.assertIn("    if (ff_overlay.tab != FFO_TAB_CARNAGE) mw_card(s, 40, 90, 560, 316);\n", self.level)   # the ITEMS tab sits in the same card

    def test_sparks_smaller_only_inside_a_run(self):
        self.assertIn("fx_set_spark_scale(FFP_SPARK_SCALE);", self.level)
        self.assertIn("    fx_set_spark_scale(1.0f);\n", self.level)   # the run's end: the campaign's sparks are OpenCE's
        fx = source("src/fx.c")
        self.assertIn("static float spark_scale = 1.0f;", fx)
        self.assertIn("0.010f * spark_scale, 0.004f * spark_scale", fx)
        self.assertIn("else tint(p, 1.0f, 0.78f, 0.38f);", fx)   # OpenCE's colour at scale 1
        self.assertIn("void fx_set_spark_scale(float scale);", source("src/fx.h"))
        self.assertEqual(float(re.search(r"#define FFP_SPARK_SCALE ([0-9.]+)f", self.header).group(1)), 0.6)

    def test_readme_names_the_colours_and_the_names(self):
        i = self.readme.index("- **Pickups, what they are**")
        text = self.readme[i:self.readme.index("\n- **", i + 10)]
        for word in ("**green** health", "**blue** shield", "**orange** grenades", "**white** weapons", "**yellow** ammo", "ITEMS", "impact sparks", "as in the campaign", "tall coloured **beam**", "until you take it",
                     "within **9 m**", "small **icon** floats just above it", "AR AMMO", "ROCKETS", "fade in as"):
            self.assertIn(word, text)
        for gone in (" wu", "triangle", "3 seconds", "no names"):   # README text rule: what only, metres, no engine units, no triangle counts; no 3 second timer any more
            self.assertNotIn(gone, text)
        self.assertIn("**ITEMS** (every pickup icon, its light colour and the one line legend)", self.readme)

    def test_legend_words_match_the_beam_colours(self):
        legend = re.findall(r'\{ "([A-Z]+)", "([A-Z]+)", (GP_PICKUP_[A-Z]+) \}', self.header)
        self.assertEqual([(w, m) for w, m, _ in legend], [("GREEN", "HEALTH"), ("BLUE", "SHIELD"), ("ORANGE", "GRENADES"), ("WHITE", "WEAPONS"), ("YELLOW", "AMMO")])
        beacon = source("src/ff_beacon.h")
        for rgb in ("0xff40ff60u", "0xff50a0ffu", "0xffffa040u", "0xffd0f0ffu", "0xffffe060u"):
            self.assertIn(rgb, beacon)   # the beams keep the colours the legend names


if __name__ == "__main__":
    unittest.main()
