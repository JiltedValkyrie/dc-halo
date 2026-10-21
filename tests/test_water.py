"""tools/assets/convert_bsp.py water (swat): the ripple detail layer and the world_env water row (docs/MAPS.md "Water")."""
import math
from pathlib import Path
import sys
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
