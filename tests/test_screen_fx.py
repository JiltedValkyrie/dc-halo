"""F-X1-SCREEN-FX: the cutscene screen filter (hs cinematic_screen_effect_*) bake op and the engine op agree, a10 stays out. Host test, no bake."""
import re
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tools" / "assets"))
import build_cinematics as bc  # noqa: E402


class ScreenFx(unittest.TestCase):
    def test_op_number_matches_the_engine(self):
        src = (ROOT / "src" / "cinematic.c").read_text(encoding="utf-8")
        self.assertEqual(int(re.search(r"OP_SCREEN_FX = (\d+)", src).group(1)), bc.SCREEN_FX)
        self.assertNotIn(bc.SCREEN_FX, [v for k, v in vars(bc).items() if k in ("FADE", "NEAR", "COUNTDOWN", "FIRE", "MODEL_TINT")])

    def test_a10_ungated_and_convolution_not_compiled(self):   # a10 gets the screen filter too (her order 2026-11-05)
        src = (ROOT / "tools" / "assets" / "build_cinematics.py").read_text(encoding="utf-8")
        self.assertEqual(src.count('# a10 too (her order 2026-11-05)\n            # rasterizer_cinematics.c:193 start'), 1)
        self.assertEqual(src.count('name == "cinematic_screen_effect_set_filter":'), 1)
        self.assertNotIn('name == "cinematic_screen_effect_set_filter" and MAP != "a10"', src)
        self.assertNotIn("cinematic_screen_effect_set_convolution", src.split("SCREEN_FX = 43")[1].split("NEAR = 23")[0] + "")

    def test_engine_ramp_rules(self):
        src = (ROOT / "src" / "cinematic.c").read_text(encoding="utf-8")
        self.assertIn("shz_lerpf(s->light[0], s->light[1], f)", src)   # rasterizer_cinematics.c lerp, game clock
        self.assertIn("black ? 1.0f", src)                                 # black tint = green (:343-350)
        self.assertIn("s->control = 0", src)                              # stop keeps the state

    def test_video_gate_and_first_in_list(self):
        src = (ROOT / "src" / "level.c").read_text(encoding="utf-8")
        for needle in ("#define SCREEN_FX_NOISE_I", "#define SCREEN_FX_GATE_MS", "vfx_level < 3", "boost > 2) boost = 2", "vfx_level < 2 && frame->screen_noise",
                       "screen_fx_video_draw(cinema_mode ? cinematic_frame() : NULL)", "600.0f, u0", "700.0f, 0, 0, 0, 0"):
            self.assertIn(needle, src)
        # the list of render_world (the frame's world list); og_env_render (1d477486, OCEAN_GALLERY) has its own TR list earlier in the file
        world = src.index("static void render_world(void) {")
        begin = src.index("pvr_list_begin(PVR_LIST_TR_POLY);\n", world)
        rest = src[begin + len("pvr_list_begin(PVR_LIST_TR_POLY);\n"):]
        rest = rest.replace("    fb_probe_frame();   /* #199 probe: PARITYTEST only */\n", "", 1)   # #199: the PARITYTEST-only probe may sit first in the list (((void)0) in a release build)
        self.assertTrue(rest.startswith("    screen_fx_video_draw"), "the video look is the first thing in the translucent list")
        self.assertLess(begin, src.index("hud_game_messages_first();   /* MSGFIRST"))
        self.assertNotIn("vfx_calm", src)   # no restore inside a segment

    def test_engine_set_video_wipes_the_filter(self):
        src = (ROOT / "src" / "cinematic.c").read_text(encoding="utf-8")
        self.assertIn("s->video = 1; s->over = (int)aux", src)
        self.assertIn("s->video = 0;   /* set_filter forces the video off", src)


if __name__ == "__main__":
    unittest.main()
