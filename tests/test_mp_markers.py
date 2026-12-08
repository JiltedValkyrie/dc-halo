"""F15.names: the teammate triangles, the allies' names over their heads and the crosshair's target name (src/mp_markers.h, level.c mp_markers_draw / mp_target_step, MP ELF only).
OpenCE interface/hud.c:904-994 (triangles), :1224-1257 (names over heads as OpenCE: allies, and enemies in range, uncamouflaged, in sight), game/game_engine.c:3023-3092 and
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
SH4ZAM = Path(os.environ.get("SH4ZAM", ROOT / "third_party/SH4DER-PVR/third_party/sh4zam")) / "include"


def read(path):
    return (ROOT / path).read_text(encoding="utf-8")


@unittest.skipUnless(CC and SH4ZAM.exists(), "needs a compiler and SH4ZAM")
class Host(unittest.TestCase):
    def test_markers(self):
        with tempfile.TemporaryDirectory() as t:
            exe = Path(t) / "t.exe"
            subprocess.run([CC, "-std=c11", "-fasm", "-O2", "-Wall", "-Wextra", "-Werror", "-DDCE_MULTIPLAYER=1", "-I", str(ROOT / "src"), "-I", str(SH4ZAM), str(ROOT / "tests/mp_markers_test.c"),
                            str(ROOT / "src/menu_widgets.c"), str(ROOT / "src/lang.c"), str(ROOT / "src/menu_sink_frame.c"), str(ROOT / "src/font.c"), str(ROOT / "src/controls.c"), "-o", str(exe), "-lm"], check=True)
            out = subprocess.run([str(exe)], capture_output=True, text=True)
        self.assertEqual(out.returncode, 0, out.stdout)
        self.assertIn("mp_markers: 0 failures", out.stdout)


class Pins(unittest.TestCase):
    def test_wiring(self):
        level = read("src/level.c")
        mp = level[level.index("#if DCE_MULTIPLAYER\n#include \"mp_level.h\""):]
        self.assertIn('#include "mp_markers.h"', mp[:mp.index("static mpm_target_t mp_target;")])   # the MP ELF only: the campaign's level.o is the same
        draw = re.search(r"static void mp_markers_draw\(void\) \{\n(.*?)\n\}\n", level, re.S).group(1)
        self.assertIn("var->teams && var->friendly_navpoints", draw)   # game_engine_display_team_indicators (game_engine.c:5376-5383)
        self.assertIn("!var->motion_sensor || !text ? MPM_NAMES_NONE : var->teams && var->radar_players == 1 ? MPM_NAMES_FRIENDS : MPM_NAMES_ALL", draw)   # game_engine_draw_object_in_motion_sensor (:5299-5318): off, friends only, all
        self.assertIn("hud_game_motion_sensor(&range, &speed)", draw)   # hud_player_name_enemy_range (hud.c:1105-1108): the motion sensor's range
        self.assertIn("range, mp_names_seen, pl);", draw)               # hud_player_name_in_sight (hud.c:1074-1102)
        players = re.search(r"static int mp_markers_players\(const mp_run_t \*r, mpm_player_t out\[MP_MAX_PLAYERS\]\) \{\n(.*?)\n\}\n", level, re.S).group(1)
        self.assertIn("out[i].team = (int8_t)(g->v.teams ? g->p[i].team : i);", players)   # free for all: each player his own team (game_engine.c:7636-7648)
        self.assertIn("mpm_draw_target(gallery_mw(), &mp_target, pl, n);", draw)
        step = re.search(r"static void mp_target_step\(const mp_run_t \*r\) \{\n(.*?)\n\}\n", level, re.S).group(1)
        self.assertIn("aim_has && aim_cur.autoaim > 0.0f", step)       # find_closest_player_index: the aim assist's target first (:2971-2976)
        self.assertIn("mpm_cone_pick(cam, aim_fwd, pl, n, 0, mp_markers_seen, pl)", step)
        self.assertIn("    mp_level_bodies(r);\n    mp_target_step(r);", level)   # a game tick at a time
        self.assertIn("if (!mp_pause_open && !mp_report_up()) mp_markers_draw();", level)   # not under the report that went in first (F15.e.first)
        self.assertIn("mpm_target_reset(&mp_target);", level)

    def test_names_as_opence_and_no_printf(self):   # her order 11-05: the names as OpenCE (hud.c:1227-1260), enemies too, by range, camo and sight
        h = read("src/mp_markers.h")
        self.assertNotIn("printf", h)
        self.assertIn("const int ally = p[i].team == p[self].team;   /* :1247 */", h)
        self.assertIn("if (dist >= enemy_range || p[i].camo > 0.5f || (seen && !seen(seen_user, i))) continue;", h)   # :1153, :1155, :1156 in that order
        self.assertNotIn("HYPOTHESIS: players.c:1264", h)
        self.assertIn("float camo;       /* the unit's active_camouflage 0..1;", h)   # the value, not a flag (hud.c:1158)

    def test_sight_as_opence_cached(self):   # F15.names fixes 11-05: hud.c:1074-1102 line of sight with the objects, a 4 tick cache, the real camo
        level = read("src/level.c")
        los = re.search(r"static int mp_los\(const float to\[3\], int slot\) \{\n(.*?)\n\}\n", level, re.S).group(1)
        self.assertIn("coll_trace_vision(cam, to, &t)", los)                          # the structure, two sided sheets ignored; glass is not passed (flags 0xC2AD, breakable bit clear)
        self.assertNotIn("material", los)
        self.assertIn("objcoll_trace(cam, to, 0.0f, &o)", los)                        # scenery
        self.assertIn("devices_trace(&devices, cam, to, 0.0f, n)", los)               # machines and doors
        self.assertIn("vehcoll_trace(&vehicle_coll, &vehicles, &vehicle_defs, cam, to, 0.0f, -1, skip, &o)", los)   # vehicle hulls
        self.assertIn("skip |= (uint64_t)1 << player_vehicle;", los)                   # the viewer's own vehicle: the ignore index
        self.assertIn("skip |= (uint64_t)1 << (actor_vehicle[slot] - 1);", los)         # the target's vehicle: the first hit being its parent is in sight
        self.assertNotIn("sight_ray_clear", level[level.index("static int mp_los("):level.index("static void mp_target_step")])
        self.assertIn("#define MP_SIGHT_TICKS 4", level)
        seen = re.search(r"static int mp_names_seen\(void \*user, int p\) \{.*?\n\}\n", level, re.S).group(0)
        self.assertIn("gameplay.tick - mp_sight[p].at >= MP_SIGHT_TICKS", seen)
        self.assertIn("gameplay.tick - (uint32_t)(p % MP_SIGHT_TICKS)", seen)          # the first ask staggered by the player
        self.assertIn("mp_sight_reset();", level[level.index("mp_leave = 0; mp_pause_open = 0;"):][:300])
        camo = re.search(r"static float mp_player_camo\(const mp_run_t \*r, int i\) \{[^\n]*\n(.*?)\n\}\n", level, re.S).group(1)
        self.assertIn("return gameplay.player.camo;", camo)
        self.assertIn("g->v.always_invisible", camo)
        self.assertIn("mp_oddball_trait(&r->mode_st.oddball, i) == MP_TRAIT_INVISIBLE", camo)
        self.assertIn("out[i].camo = mp_player_camo(r, i);", level)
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
        self.assertIn("mp_cloth_add(mp_art_put(r->art_model[0], mp_art_carried_at(who, c->pos[t])", level)
        self.assertIn("    draw_list(0);\n#if DCE_MULTIPLAYER\n    mp_cloth_draw();", level)
        self.assertIn('named_tag("edom", "weapons\\\\ball\\\\fp\\\\fp")', level)   # the first person ball's detail goes too


class Saira(unittest.TestCase):
    """F-MP-SAIRA (Lead call 11-05, her words; Gouache sizes): the names, the CARNAGE REPORT and the SCOREBOARD on Saira in a match, one copy of the pause's pak; the top-left help keeps the Halo font; the campaign folds it away."""
    def test_wiring(self):
        w = read("src/menu_widgets.h")
        self.assertIn("#else" + "\n" + "#define MW_MP_SAIRA 0", w)   # the campaign ELF: mw_dossier_text unchanged
        self.assertIn("(mw_menu_page || MW_MP_SAIRA) && mw_dossier_loaded", w)
        level = read("src/level.c")
        self.assertIn("static void pause_fonts_sync(int open) {" + "\n" + "    static int refused;" + "\n" + "    if (mp_mode) { pause_lang_sync(open); return; }", level)   # the match's pause never frees its copy (H3: only the language table goes with the pause)
        self.assertIn("            if(mp_mode) mp_fonts_open();", level)
        self.assertIn("        mp_vram_min_end();" + "\n" + "        mp_fonts_close();", level)   # freed before the next load's PVR set-up
        self.assertIn("mw_mp_saira = 1;", re.search(r"static void mp_markers_draw[(]void[)] [{](.*?)" + "\n" + "[}]" + "\n", level, re.S).group(1))
        carn = re.search(r"static void mp_carnage_frame_draw[(]int in_pause[)] [{](.*?)" + "\n" + "[}]" + "\n", level, re.S).group(1)
        self.assertLess(carn.index("mw_mp_saira = !rec_room;"), carn.index("mp_carnage_draw("))   # #231: REC ROOM draws the report on the Halo face
        self.assertIn("const int rec_room = crt_filter_mode() == VIDEO_CRT_GRAMPA;", carn)
        self.assertLess(carn.index("mw_mp_saira = !rec_room; mp_scoreboard_draw("), carn.index("mw_mp_saira = 0;"))   # the scoreboard keeps Saira (REC ROOM: the Halo face too, her yes 11-10)
        self.assertTrue(carn.rstrip().endswith("mw_mp_saira = 0;"))
        self.assertNotIn("mw_mp_saira", read("src/hud.c"))   # the top-left help: the Halo font (her rule)
        self.assertIn("#define MPM_NAME_SAIRA_PX 14", read("src/mp_markers.h"))   # Gouache: 14 px names
        board = read("src/mp_carnage.h").split("static inline void mp_scoreboard_draw")[1]
        self.assertEqual(board.count("MW_FONT_SMALL"), 7)   # the title line (REC ROOM and the rest: 2), the heading (3, ff9ab7e7 Cortana lobby16 spec) and the DC mark (2)
        self.assertIn("mw_text_fit(s, f, nx, b, mp_hud_name(g, who), MW_WHITE", board)   # the names stay on the match face (Saira 14 px; the Halo face in REC ROOM)


if __name__ == "__main__":
    unittest.main()
