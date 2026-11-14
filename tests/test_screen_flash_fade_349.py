"""#349 (F31 b): a script damage effect's screen flash follows the jpt's fade_function (OpenCE effects/player_effects.c:792-794: intensity = transition_function_evaluate(fade_function,
maximum * time left / duration)), not a straight line. The converter packs the function's index in bits 24-31 of the CAMP_SCREEN_FLASH arg (tests/test_campaign_conversion.py
test_screen_flash_carries_the_fade_function); hud_game.c evaluates it through objfunc_transition (host tested in tests/objfunc_test.c). Only d40's oven heat (late, 3 s) is not linear
among the script effects that flash (c40 pulse generator, d40 oven / explosion, a10 zapper, a30 shock, b30 explosion: linear), so a d40 rebake changes the package and the rest stay byte for byte."""
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def read(rel):
    return (ROOT / rel).read_text(encoding="utf-8").replace("\r\n", "\n")


class ScreenFlashFade(unittest.TestCase):
    def test_hud_game_evaluates_the_fade(self):
        h = read("src/hud_game.c")
        self.assertIn('#include "objfunc.h"', h)
        self.assertIn("flash.fade = (int)((unsigned)arg >> 24);", h)
        self.assertIn("flash.intensity = (float)(arg >> 16 & 0xff) * (1.0f / 255.0f);", h)   # the fade byte is not part of the maximum
        self.assertIn("objfunc_transition(flash.fade, flash.intensity * left)", h)            # the curve of maximum x time left, as :792-794 (not maximum x curve)
        self.assertNotIn("flash.intensity * left * 255.0f", h)

    def test_the_enum_order_is_objfunc_s(self):
        o = read("src/objfunc.h")
        self.assertIn("enum { OBJFUNC_TRANSITION_LINEAR, OBJFUNC_TRANSITION_EARLY, OBJFUNC_TRANSITION_VERY_EARLY, OBJFUNC_TRANSITION_LATE, OBJFUNC_TRANSITION_VERY_LATE,", o)
        self.assertIn('FADE_FUNCTIONS = ("linear", "early", "very early", "late", "very late", "cosine")', read("tools/assets/convert_campaign.py"))

    def test_tracker(self):
        self.assertIn("F31b (#349)", read("docs/plans/FEATURE_GAPS.md"))


if __name__ == "__main__":
    unittest.main()
