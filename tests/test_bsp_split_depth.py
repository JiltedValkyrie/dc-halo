"""PERF_PLAN phase 4: the per-BSP lightmap split depth table of tools/assets/convert_bsp.py."""
from pathlib import Path
import sys
import unittest

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools/assets"))


class SplitDepthTable(unittest.TestCase):
    def test_default_depth_and_table(self):
        import convert_bsp
        self.assertEqual(convert_bsp.DEFAULT_SPLIT_DEPTH, 2, "the global lightmap split depth is Halo-look 2")
        self.assertEqual(convert_bsp.SPLIT_DEPTH, convert_bsp.DEFAULT_SPLIT_DEPTH)
        self.assertEqual(convert_bsp.BSP_SPLIT_DEPTH, {"a10_space": 2, **{f"a10{c}": 1 for c in "abcdefg"}},
                         "PoA exterior split at depth 2 (user ruling 4, 2026-10-21); a10 interiors depth 1 (user go-ahead 2026-10-19)")
        self.assertEqual(convert_bsp.LIGHTMAP_LAYER, {"a10_space"}, "the per-pixel lightmap layer: the PoA hull only")
        self.assertEqual(convert_bsp.DETAIL_LAYER_LIGHTMAP & convert_bsp.DETAIL_LAYER_BUMP, 0)
        self.assertEqual(convert_bsp.BSP_RATIO, {"a10_space": 0.4})
        self.assertEqual(convert_bsp.HALO64_DECIMATE, {"a10_space"})
        self.assertEqual(convert_bsp.HALO64_UNLOCK, set(), "unlocked open edges were the triangle disaster")
        for depth in convert_bsp.BSP_SPLIT_DEPTH.values():
            self.assertIn(depth, (0, 1, 2))


if __name__ == "__main__":
    unittest.main()
