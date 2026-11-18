"""Chapter titles inside baked scenes (her ask 2026-10-30: c10's x50 has five cinematic_set_title rows the port dropped). build_cinematics emits TITLE (op 37), cinematic.c
carries it in the frame, level.c starts the campaign's HUD title and draws it in the scene overlay (hud_game_scene_title). OpenCE cinematics.c:395-499."""
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))
SRC = {n: (ROOT / "src" / n).read_text(encoding="utf-8") for n in ("cinematic.c", "cinematic.h", "level.c", "hud_game.c", "hud_game.h")}


class SceneTitles(unittest.TestCase):
    def test_compiler_op(self):
        import build_cinematics as bc
        self.assertEqual(37, bc.TITLE)
        text = (ROOT / "tools" / "assets" / "build_cinematics.py").read_text(encoding="utf-8")
        self.assertIn('elif name == "cinematic_set_title":', text)
        self.assertIn('self.emit(TITLE, int(title["string index"]), up | (4096 if title["shadow color"][3] == 0 else 0), layout)', text)
        self.assertIn("layout = ()", text)   # a standard title (right, 425..597, white, fade 30 / 30) carries no layout: older files read the same

    def test_runtime_accepts_and_applies(self):
        c = SRC["cinematic.c"]
        self.assertIn("OP_TITLE = 37,", c)
        self.assertIn("e->op != OP_TITLE && e->op != OP_SOUND_CLASS &&", c)
        self.assertIn("if (e->op == OP_TITLE && (e->arg >= 65536 || e->aux >= 8192 ||", c)
        self.assertIn("frame.title_string = (int32_t)e->arg; frame.title_value = e->aux; frame.title_serial++;", c)
        self.assertIn("frame.title_string = -1;", c)   # a new scene starts with none

    def test_scene_overlay_draws_the_hud_title(self):
        self.assertIn("hud_game_title((int)frame->title_string,frame->title_value,frame->title_layout[6]!=0.0f ? frame->title_layout : NULL,now);", SRC["level.c"])
        self.assertIn("hud_game_scene_title(now);", SRC["level.c"])
        self.assertIn("if(frame && !frame->title_serial) scene_title_serial=0;", SRC["level.c"])   # review: a new scene's first title is never missed
        self.assertIn("void hud_game_scene_title(int now) {", SRC["hud_game.c"])
        self.assertIn("draw_title(now);", SRC["hud_game.c"])   # gameplay's screen effects use the same drawing
        self.assertEqual(1, SRC["hud_game.c"].count("if (t >= up + fade_out)"))   # one copy of the title timing


class NonStandardTitles(unittest.TestCase):
    """c10 x50's HALT / INCAPACITATION / TERMINATED (cinematics.c:395-499): left justified from the bounds' left, teal or blue, fade in 30 / 0, up 150 / 90, no shadow."""

    def test_layout_values_are_written_for_a_non_standard_title(self):
        text = (ROOT / "tools" / "assets" / "build_cinematics.py").read_text(encoding="utf-8")
        self.assertIn("float(b[1]), float(b[0]), float(title[\"justification\"] == \"right\")", text)
        self.assertIn("float(r << 16 | g << 8 | bl), 1.0)", text)

    def test_the_hud_draws_four_titles_in_their_own_layout(self):
        h = SRC["hud_game.c"]
        self.assertIn("#define TITLE_SLOTS 4", h)
        self.assertIn("titles[slot].right ? 597.0f - hud_text_width(line, MESSAGE_SCALE) : titles[slot].left", h)
        self.assertIn("else if (t > up) amount = 1.0f - (t - up) / fade_out;", h)

    def test_the_runtime_range_checks_the_layout(self):
        self.assertIn("e->value[6] != 1.0f", SRC["cinematic.c"])

    def test_scene_name_shows_three_seconds_then_fades_430(self):   # her order 2026-11-17: the bottom-left scene name overlapped the subtitles
        level = SRC["level.c"]
        self.assertIn("#define CINE_TITLE_HOLD_MS 3000u", level)
        self.assertIn("#define CINE_TITLE_FADE_MS 325u", level)   # gone at 3.325 s
        self.assertIn("if(!cinema_mode) cine_title_for=NULL;", level)   # skipped or ended: cleared at once
        self.assertIn("if(age<CINE_TITLE_HOLD_MS+CINE_TITLE_FADE_MS) {", level)
        self.assertIn("hud_text(30,450,tt,.7f,55,(a<<24)|0x00c0d8f0u);", level)
        self.assertNotIn('hud_text(30,450,frame?frame->title:"",.7f,55,0xffc0d8f0);', level)


if __name__ == "__main__":
    unittest.main()
