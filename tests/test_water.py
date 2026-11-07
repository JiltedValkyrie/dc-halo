"""tools/assets/convert_bsp.py water (swat): the ripple detail layer and the world_env water row (docs/archive/campaign/MAPS.md "Water")."""
import math
from pathlib import Path
import sys
import re
import unittest
from types import SimpleNamespace
from unittest import mock

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))

import convert_bsp as cb


def dep(index):
    return SimpleNamespace(tag=SimpleNamespace(index=index))


def swat(ripple=3279, scale=50.0, angle=4.71238899, velocity=0.03):
    node = {"ripple maps": dep(ripple) if ripple is not None else None, "ripple scale": scale, "reflection map": dep(19),
            "view perpendicular tint color": (0.3, 0.51, 0.49), "view parallel tint color": (1.0, 1.0, 1.0),
            "view perpendicular brightness": 0.1, "view parallel brightness": 1.0,
            "ripple animation angle": angle, "ripple animation velocity": velocity}
    return SimpleNamespace(path="levels\\b30\\shaders\\water", cls="swat", tag=SimpleNamespace(node=node, index=3277))


def river(path="levels\\a30\\shaders\\river_a", period=-6.0, v_scale=4.0, same=False, cls="schi", blend="alpha blend"):
    def tag(i):
        return SimpleNamespace(tag=SimpleNamespace(index=i))
    still = {"u animation function": "one", "u animation source": "none", "v animation function": "one", "v animation source": "none",
             "rotation animation function": "one", "map rotation": 0.0}
    slide = dict(still, **{"v animation function": "slide", "v animation period": period, "v animation scale": 1.0})
    maps = [dict(still, map=tag(3211)), dict(slide, map=tag(3211 if same else 3151), **{"map u scale": 1.0, "map v scale": v_scale})]
    node = {"maps": maps, "first map type": "2d map", "framebuffer blend function": blend}
    return SimpleNamespace(path=path, cls=cls, tag=SimpleNamespace(node=node, index=3200))


class RiverFlowTests(unittest.TestCase):
    def test_a_sliding_second_map_is_the_texture_of_one_pass_with_the_slide_in_the_row(self):
        layer, field = cb.river_flow(river())
        self.assertEqual(layer, (3151, 1.0, 4.0, cb.DETAIL_FAR_UNLIMITED, cb.DETAIL_FUNC_DOUBLE_BIASED_MULTIPLY))
        self.assertEqual(field & 0xFFFF, 1667)   # 1 / 6 repeat a second
        self.assertAlmostEqual((field >> 16) / 65535 * 360.0, 270.0, delta=0.01)   # a negative period runs down v
        # one pass (flow_vertices): the picture is the material's texture, no detail layer, the shape is per vertex
        self.assertEqual(cb.base_map(river())[0], 3151)
        self.assertEqual(cb.detail_layers(river(), 1, 1.0), [cb.DETAIL_NONE, cb.DETAIL_NONE])
        row = cb.world_env(river(), 1)
        self.assertEqual(row[9], cb.SURF_ROW | cb.FLOW_ROW)   # a surf row (level.c surf_slide), one layer
        self.assertAlmostEqual(row[1], 0.0)
        self.assertAlmostEqual(row[2], -1.0 / 6.0, places=4)   # perpendicular (u, v) = layer A's slide, repeats a second
        self.assertEqual(len(cb.WORLD_ENV.pack(*row)), 40)

    def test_a_positive_period_runs_the_other_way(self):
        _, field = cb.river_flow(river(period=8.0))
        self.assertEqual(field & 0xFFFF, 1250)
        self.assertAlmostEqual((field >> 16) / 65535 * 360.0, 90.0, delta=0.01)

    def test_a_shader_that_does_not_slide_a_second_picture_is_left_alone(self):
        for shader in (river(same=True), river(path="effects\\x"), river(cls="sotr")):
            self.assertIsNone(cb.river_flow(shader))
        self.assertEqual(cb.world_env(river(same=True), 1)[9] & cb.FLOW_ROW, 0)

    def test_an_additive_sliding_shader_keeps_its_first_map_and_add_blend(self):
        # a30 torpedo bridge energy field (a device model): blend add, map 0 the field, map 1 the sliding pulse; OpenCE draws ONE / ONE
        bridge = river(path="levels\\a30\\devices\\torpedo_bridge\\shaders\\torpedo bridge", blend="add")
        self.assertIsNone(cb.river_flow(bridge))
        self.assertEqual(cb.world_env(bridge, 1)[9] & cb.FLOW_ROW, 0)


class LevelContractTests(unittest.TestCase):
    LEVEL = (Path(__file__).resolve().parents[1] / "src" / "level.c").read_text(encoding="utf-8", errors="replace")

    def test_flowing_materials_draw_their_picture_out_to_flow_reach_whatever_detail_distance_says(self):
        self.assertIn("#define FLOW_ROW 32u", self.LEVEL)
        self.assertEqual(cb.FLOW_ROW, 32)
        self.assertIn("flow_row(c->material)", self.LEVEL)
        self.assertIn("wrow && l == 0 ? flow_far : detail_far", self.LEVEL)
        self.assertIn("|| flow_materials;", self.LEVEL)

    def test_water_is_alpha_blended_never_clearer_than_the_floor(self):
        self.assertIn("kind == 2 ? GPU_TEXTURE_HDR(t, add) : kind == KIND_MULTIPLY ? &mul : GPU_TEXTURE_HDR(t, tr);   /* water: alpha blended", self.LEVEL)
        self.assertRegex(self.LEVEL, r"#define WATER_OPACITY 0\.\d+f")


class WaterTests(unittest.TestCase):
    def test_the_ripple_is_a_detail_layer_on_the_derived_entry(self):
        layers = cb.detail_layers(swat(), 1, 1.0)
        tag, su, sv, far_sq, func = layers[0]
        self.assertEqual((tag & 0xFFFF, tag >> 16, su, sv, func), (3279, cb.RIPPLE_DATA_INDEX, 50.0, 50.0, cb.DETAIL_FUNC_DOUBLE_BIASED_MULTIPLY))
        self.assertEqual(far_sq, cb.DETAIL_FAR_UNLIMITED)
        self.assertEqual(layers[1], cb.DETAIL_NONE)

    def test_no_ripple_map_no_layer(self):
        self.assertEqual(cb.detail_layers(swat(ripple=None), 1, 1.0), [cb.DETAIL_NONE, cb.DETAIL_NONE])

    def test_the_water_row_carries_tints_alphas_sky_and_scroll(self):
        with mock.patch.object(cb, "water_sky_average", return_value=(94, 101, 165)):
            row = cb.world_env(swat(), 1)
        scroll, *floats, flags = row
        self.assertAlmostEqual(floats[0], 0.3)
        self.assertAlmostEqual(floats[6], 0.1)
        self.assertEqual(flags & cb.WATER_FLAG, cb.WATER_FLAG)
        self.assertEqual(flags & 1, 0)   # never a reflection cube pass
        self.assertEqual([(flags >> s) & 255 for s in (8, 16, 24)], [94, 101, 165])
        self.assertEqual(scroll & 0xFFFF, 300)   # 0.03 repeats a second in 1/10000
        self.assertAlmostEqual((scroll >> 16) / 65535 * 2 * math.pi, 4.71238899, places=3)
        self.assertEqual(len(cb.WORLD_ENV.pack(*row)), 40)

    def test_an_unreadable_sky_is_white(self):
        with mock.patch.object(cb.er, "sphere_for_tag", side_effect=ValueError("no cube")):
            self.assertEqual(cb.water_sky_average(SimpleNamespace(m=None)), (255, 255, 255))


if __name__ == "__main__":
    unittest.main()
