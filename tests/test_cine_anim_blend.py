"""F-CINE-ANIM-BLEND: custom_animation's interpolate flag. OpenCE units.c:4146 (unit_custom_animation: object_start_interpolation(unit, 6) before the clip), objects.c:1452
(the current node orientations become the from pose), objects.c:3843 / 2623-2640 (weight (index + 1) / count per tick). build_cinematics.py emits ANIMATION value[3] = 1, cinematic.c
records the replaced clip, level.c blends it in over 6 ticks. The runtime record is also run by tests/cinematic_test.c "animblend" (tests/test_cinematic.py). Host test, no bake."""
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def read(name):
    return (ROOT / name).read_text(encoding="utf-8", errors="replace").replace("\r\n", "\n")


class AnimBlend(unittest.TestCase):
    def test_compiler_emits_the_flag(self):
        src = read("tools/assets/build_cinematics.py")
        self.assertIn("interpolate = 1.0 if len(args) > 3 and val(3) else 0.0", src)
        self.assertIn("(float(frames), float(start), 0.0, interpolate) if interpolate", src)

    def test_engine_records_the_replaced_clip(self):
        c = read("src/cinematic.c")
        self.assertIn("e->aux != UINT32_MAX && e->value[3] == 1.0f && e->tick <= 65535u", c)
        self.assertIn("e->tick - actor->blend_tick < 5u", c)          # a retrigger inside a running blend (ticks 0 .. 4, level.c k < 5) keeps the older pose
        self.assertIn("(e->value[3] != 0.0f && e->value[3] != 1.0f)", c)   # the validator
        self.assertIn("actor->blend_on = 0;", c)

    def test_level_blends_over_six_ticks(self):
        lv = read("src/level.c")
        self.assertIn("(frame->elapsed * 30.0f - (float)a->blend_tick) + 0.001f", lv)
        self.assertIn("if (k < 0 || k >= 5) return NULL;", lv)           # k = 0 .. 4 -> weights 1/6 .. 5/6, the 6th tick is the clip itself
        self.assertIn("anim_orient_blend(from, o, set->node_count, (float)bl->w6 / 6.0f)", lv)
        self.assertGreaterEqual(lv.count("cine_blend_of("), 4)           # the draw loop and the mount / attachment poses all see the same blend


if __name__ == "__main__":
    unittest.main()
