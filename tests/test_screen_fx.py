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

    def test_a10_frozen_and_convolution_not_compiled(self):
        src = (ROOT / "tools" / "assets" / "build_cinematics.py").read_text(encoding="utf-8")
        self.assertEqual(src.count('and MAP != "a10":   # a10 frozen\n            # rasterizer_cinematics.c:193 start'), 1)
        self.assertEqual(src.count('name == "cinematic_screen_effect_set_filter" and MAP != "a10"'), 1)
        self.assertNotIn("cinematic_screen_effect_set_convolution", src.split("SCREEN_FX = 43")[1].split("NEAR = 23")[0] + "")

    def test_engine_ramp_rules(self):
        src = (ROOT / "src" / "cinematic.c").read_text(encoding="utf-8")
        self.assertIn("(1.0f - f) * sfx.light[0] + f * sfx.light[1]", src)   # rasterizer_cinematics.c lerp, game clock
        self.assertIn("black ? 1.0f", src)                                 # black tint = green (:343-350)
        self.assertIn("sfx.control = 0", src)                              # stop keeps the state


if __name__ == "__main__":
    unittest.main()
