"""tools/assets/convert_bsp.py sky_stage / sky_composite / base_map: a multi-map sky shader draws its LAST stage (docs/MAPS.md departure 5);
a cover mask x picture cloud shader draws the baked composite (tools/assets/sky_clouds.py)."""
from pathlib import Path
import sys
import unittest
from types import SimpleNamespace

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))

import convert_bsp as cb


def stage(index, scale=1.0, color="current", alpha="current"):
    return {"map": SimpleNamespace(tag=SimpleNamespace(index=index), index=index), "map u scale": scale, "map v scale": scale,
            "color function": color, "alpha function": alpha}


def shader(path, cls, maps, first="2d map"):
    node = {"maps": maps, "first map type": first, "framebuffer blend function": "alpha blend",
            "shader transparent chicago flags": 0, "shader transparent generic flags": 0}
    return SimpleNamespace(path=path, cls=cls, tag=SimpleNamespace(node=node, index=1))


class SkyStageTests(unittest.TestCase):
    def test_clouds_are_a_baked_composite_of_mask_and_picture(self):   # b30 sky\clear afternoon\shaders\clouds puffy light
        s = shader("sky\\clear afternoon\\shaders\\clouds puffy light", "schi", [stage(16, 1.0, "multiply", "multiply"), stage(17, 6.0)])
        self.assertEqual(cb.sky_stage(s), (1, 6.0, 6.0))
        picture, mask, scale, data_index = cb.sky_composite(s)
        self.assertEqual((picture.index, mask.index, scale, data_index), (17, 16, 6, cb.SKY_COMPOSITE_BASE + 6))
        self.assertEqual(cb.base_map(s), (17 | data_index << 16, 1))   # the data index rides in bits 16..23 of the base tag
        self.assertEqual(cb.sky_uv_scale(s), (1.0, 1.0))               # the composite is already tiled

    def test_blue_sky_is_the_third_stage(self):
        s = shader("sky\\clear afternoon\\shaders\\sky clear blue", "schi", [stage(10, 12.0, "multiply"), stage(11, 8.0, "add"), stage(12)])
        self.assertEqual(cb.base_map(s)[0], 12)
        self.assertEqual(cb.sky_stage(s), (2, 1.0, 1.0))
        self.assertIsNone(cb.sky_composite(s))

    def test_a_two_map_shader_without_the_multiply_mask_is_not_a_composite(self):   # a30 horizon land blend
        s = shader("sky\\sky_a30\\skydusk0\\shaders\\horizon land blend", "schi", [stage(1, 30.0, "double multiply", "next map"), stage(2)])
        self.assertIsNone(cb.sky_composite(s))
        self.assertEqual(cb.base_map(s)[0], 2)
        self.assertEqual(cb.sky_uv_scale(s), (1.0, 1.0))

    def test_a_sotr_keeps_its_first_map(self):   # a50 desert_night + detail ground: the second map is a detail, not a stage
        s = shader("sky\\sky_a50\\skynight0\\shaders\\desert_night", "sotr", [stage(5), stage(6, 12.0)])
        self.assertIsNone(cb.sky_stage(s))
        self.assertEqual(cb.base_map(s)[0], 5)

    def test_a_single_map_sky_shader_is_untouched(self):
        s = shader("sky\\clear afternoon\\shaders\\fog band", "sotr", [stage(14)])
        self.assertIsNone(cb.sky_stage(s))
        self.assertEqual(cb.base_map(s)[0], 14)

    def test_a10_space_and_other_shaders_are_untouched(self):
        for path in ("sky\\sky_x10\\shaders\\space", "sky\\space\\shaders\\space", "scenery\\x\\shaders\\y"):
            s = shader(path, "schi", [stage(1), stage(2)])
            self.assertIsNone(cb.sky_stage(s), path)
            self.assertEqual(cb.base_map(s)[0], 1, path)

    def test_a_reflection_keeps_its_own_rule(self):
        s = shader("sky\\clear afternoon\\shaders\\water simple", "sotr", [stage(1), stage(2, 50.0)], first="cube map")
        self.assertIsNone(cb.sky_stage(s))
        self.assertEqual(cb.base_map(s)[0], 2)   # index 1, the reflection rule


if __name__ == "__main__":
    unittest.main()
