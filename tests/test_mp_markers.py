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
            subprocess.run([CC, "-std=c11", "-O2", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), "-I", str(SH4ZAM), str(ROOT / "tests/mp_markers_test.c"),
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


if __name__ == "__main__":
    unittest.main()
