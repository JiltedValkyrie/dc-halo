"""Chapter titles inside baked scenes (her ask 2026-10-30: c10's x50 has five cinematic_set_title rows the port dropped). build_cinematics emits TITLE (op 37), cinematic.c
carries it in the frame, level.c starts the campaign's HUD title and draws it in the scene overlay (hud_game_scene_title). OpenCE cinematics.c:395-502."""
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
        self.assertIn('self.emit(TITLE, int(title["string index"]), up | (4096 if title["shadow color"][3] == 0 else 0))', text)

    def test_runtime_accepts_and_applies(self):
        c = SRC["cinematic.c"]
        self.assertIn("OP_TITLE = 37,", c)
        self.assertIn("e->op != OP_TITLE)", c)
        self.assertIn("if (e->op == OP_TITLE && (e->arg >= 65536 || e->aux >= 8192)) return 0;", c)
        self.assertIn("frame.title_string = (int32_t)e->arg; frame.title_value = e->aux; frame.title_serial++;", c)
        self.assertIn("frame.title_string = -1;", c)   # a new scene starts with none

    def test_scene_overlay_draws_the_hud_title(self):
        self.assertIn("hud_game_screen(CAMP_SCREEN_TITLE,(int)frame->title_string,frame->title_value,now);", SRC["level.c"])
        self.assertIn("hud_game_scene_title(now);", SRC["level.c"])
        self.assertIn("if(frame && !frame->title_serial) scene_title_serial=0;", SRC["level.c"])   # review: a new scene's first title is never missed
        self.assertIn("void hud_game_scene_title(int now) {", SRC["hud_game.c"])
        self.assertIn("draw_title(now);", SRC["hud_game.c"])   # gameplay's screen effects use the same drawing
        self.assertEqual(1, SRC["hud_game.c"].count("if (t >= (float)title.up + 30.0f)"))   # one copy of the title timing


if __name__ == "__main__":
    unittest.main()
