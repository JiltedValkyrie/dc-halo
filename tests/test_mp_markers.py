"""F15.names: the teammate triangles, the allies' names over their heads and the crosshair's target name (src/mp_markers.h, level.c mp_markers_draw / mp_target_step, MP ELF only).
OpenCE interface/hud.c:902-992 (triangles), :1224-1257 (names over heads, allies only here: the enemies' names are a DEPARTURE, not built), game/game_engine.c:2966-3035 and
:8293-8352 (the crosshair's name). The host test runs the crop, the fades, the hold, the cone and the drawing; the pins keep the wiring. Run: python tests/test_mp_markers.py"""
import os
import re
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
CC = shutil.which(os.environ.get("CC", "gcc")) or shutil.which("cc")
SH4ZAM = Path(os.environ.get("SH4ZAM", ROOT / "third_party/sh4zam")) / "include"


def read(path):
    return (ROOT / path).read_text(encoding="utf-8")


@unittest.skipUnless(CC and SH4ZAM.exists(), "needs a compiler and SH4ZAM")
class Host(unittest.TestCase):
    def test_markers(self):
        with tempfile.TemporaryDirectory() as t:
            exe = Path(t) / "t.exe"
            subprocess.run([CC, "-std=c11", "-O2", "-Wall", "-Wextra", "-Werror", "-DDCE_MULTIPLAYER=1", "-I", str(ROOT / "src"), "-I", str(SH4ZAM), str(ROOT / "tests/mp_markers_test.c"),
                            str(ROOT / "src/menu_widgets.c"), str(ROOT / "src/menu_sink_frame.c"), str(ROOT / "src/font.c"), str(ROOT / "src/controls.c"), "-o", str(exe), "-lm"], check=True)
            out = subprocess.run([str(exe)], capture_output=True, text=True)
        self.assertEqual(out.returncode, 0, out.stdout)
        self.assertIn("mp_markers: 0 failures", out.stdout)


class Pins(unittest.TestCase):
    def test_wiring(self):
        level = read("src/level.c")
        mp = level[level.index("#if DCE_MULTIPLAYER\n#include \"mp_level.h\""):]
        self.assertIn('#include "mp_markers.h"', mp[:mp.index("#else")])   # the MP ELF only: the campaign's level.o is the same
        draw = re.search(r"static void mp_markers_draw\(void\) \{\n(.*?)\n\}\n", level, re.S).group(1)
        self.assertIn("var->teams && var->friendly_navpoints", draw)   # game_engine_display_team_indicators (game_engine.c:5245-5252)
        self.assertIn("var->motion_sensor && text", draw)              # game_engine_draw_object_in_motion_sensor (:5299-5318)
        self.assertIn("mpm_draw_target(gallery_mw(), &mp_target, pl, n);", draw)
        step = re.search(r"static void mp_target_step\(const mp_run_t \*r\) \{\n(.*?)\n\}\n", level, re.S).group(1)
        self.assertIn("aim_has && aim_cur.autoaim > 0.0f", step)       # find_closest_player_index: the aim assist's target first (:2971-2976)
        self.assertIn("mpm_cone_pick(cam, fwd_axis, pl, n, 0, mp_markers_seen, pl)", step)
        self.assertIn("    mp_level_bodies(r);\n    mp_target_step(r);", level)   # a game tick at a time
        self.assertIn("if (!mp_pause_open) mp_markers_draw();", level)
        self.assertIn("mpm_target_reset(&mp_target);", level)

    def test_no_enemy_names_and_no_printf(self):
        h = read("src/mp_markers.h")
        self.assertNotIn("printf", h)
        self.assertIn("p[i].team != p[self].team", h)   # allies only: the enemies' names are the DEPARTURE row, not built
        self.assertIn("uint32_t hud_game_text_argb(void)", read("src/level_mp.h"))
        hud = read("src/hud_game.c")
        self.assertGreater(hud.index("uint32_t hud_game_text_argb(void) {"), hud.index("#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER\n#include \"level_mp.h\""))


class FlagBall(unittest.TestCase):
    def test_cloth_and_ball(self):
        level = read("src/level.c")
        body = level.split("static void mp_cloth_draw(void) {")[1].split("\n}\n")[0]
        self.assertIn('model_marker(m, "flag top", 0, &nt, &lt) && model_marker(m, "flag bottom", 0, &nb, &lb)', body)   # flags.c: hung between the markers
        self.assertIn("mp_cloth_team[f] == 0 ? 220.0f / 255.0f : 40.0f / 255.0f", body)   # RED 220 40 32, else BLUE 40 92 232 (flags.c:742)
        self.assertIn("0.95f + 0.05f * w.cos", body)   # Gouache: shade 0.9 to 1.0
        self.assertNotIn("flag_red", body)   # no bitmap
        self.assertIn("mp_cloth_add(mp_art_put(r->art_model[0], c->pos[t]", level)
        self.assertIn("    draw_list(0);\n#if DCE_MULTIPLAYER\n    mp_cloth_draw();", level)
        self.assertIn('named_tag("edom", "weapons\\\\ball\\\\fp\\\\fp")', level)   # the first person ball's detail goes too


class Saira(unittest.TestCase):
    """F-MP-SAIRA (Lead call 11-05, her words; Gouache sizes): the names, the CARNAGE REPORT and the SCOREBOARD on Saira in a match, one copy of the pause's pak; the top-left help keeps the Halo font; the campaign folds it away."""
    def test_wiring(self):
        w = read("src/menu_widgets.h")
        self.assertIn("#else" + "\n" + "#define MW_MP_SAIRA 0", w)   # the campaign ELF: mw_dossier_text unchanged
        self.assertIn("(mw_menu_page || MW_MP_SAIRA) && mw_dossier_loaded", w)
        level = read("src/level.c")
        self.assertIn("static void pause_fonts_sync(int open) {" + "\n" + "    static int refused;" + "\n" + "    if (mp_mode) return;", level)   # the match's pause never frees its copy
        self.assertIn("            if(mp_mode) mp_fonts_open();", level)
        self.assertIn("        mp_vram_min_end();" + "\n" + "        mp_fonts_close();", level)   # freed before the next load's PVR set-up
        self.assertIn("mw_mp_saira = 1;", re.search(r"static void mp_markers_draw[(]void[)] [{](.*?)" + "\n" + "[}]" + "\n", level, re.S).group(1))
        carn = re.search(r"static void mp_carnage_frame_draw[(]int in_pause[)] [{](.*?)" + "\n" + "[}]" + "\n", level, re.S).group(1)
        self.assertLess(carn.index("mw_mp_saira = 1;"), carn.index("mp_carnage_draw("))
        self.assertTrue(carn.rstrip().endswith("mw_mp_saira = 0;"))
        self.assertNotIn("mw_mp_saira", read("src/hud.c"))   # the top-left help: the Halo font (her rule)
        self.assertIn("#define MPM_NAME_SAIRA_PX 14", read("src/mp_markers.h"))   # Gouache: 14 px names
        board = read("src/mp_carnage.h").split("static inline void mp_scoreboard_draw")[1]
        self.assertEqual(board.count("MW_FONT_SMALL"), 1)   # the title line only; the heading and the rows Saira 14 px


if __name__ == "__main__":
    unittest.main()
