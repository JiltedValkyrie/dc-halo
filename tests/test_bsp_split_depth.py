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

class RegistryKept(unittest.TestCase):
    """#200 F-POA-REGISTRY: the collapse of a10_space took the PILLAR OF AUTUMN lettering (two isolated 4 triangle plates, shader poa-registry, 4 -> 0
    triangles) so the BSP had no surface drawing it. DECIMATE_KEEP keeps a shader's source triangles through the collapse."""

    def test_keep_table_and_use(self):
        import convert_bsp
        self.assertEqual(convert_bsp.DECIMATE_KEEP, {"scenery\\vehicles\\poa\\shaders\\poa-registry"})
        src = (ROOT / "tools/assets/convert_bsp.py").read_text(encoding="utf-8")
        self.assertIn('mats[joint[mi]]["shader_path"] in DECIMATE_KEEP', src, "the collapse result of a kept shader must be skipped")
        self.assertLess(src.index("decimate_cluster_halo64([prepared"), src.index('in DECIMATE_KEEP'), "the collapse still runs over the kept triangles: the other chunks stay byte for byte")

    def test_kept_plates_lifted_off_the_hull(self):
        """Her b22 boot: the kept plates are coplanar with the hull and z-fought. They are lifted along their own normal, by more than the depth steps."""
        import convert_bsp
        self.assertGreaterEqual(convert_bsp.DECIMATE_KEEP_LIFT, 0.005, "a lift under 1.5 cm is inside the depth steps at range")
        self.assertLessEqual(convert_bsp.DECIMATE_KEEP_LIFT, 0.02, "a lift over 6 cm floats the letters off the hull at a grazing angle")
        src = (ROOT / "tools/assets/convert_bsp.py").read_text(encoding="utf-8")
        i = src.index("in DECIMATE_KEEP:")
        self.assertIn("DECIMATE_KEEP_LIFT * vn_in[:, :3]", src[i:i + 600], "the lift is inside the kept branch only (every other chunk byte for byte)")

    def test_baked_a10_space_draws_the_registry(self):
        """Fails until a10 is rebaked (by design, as test_no_opaque_4444): the baked BSP holds a chunk of the poa-registry material."""
        import json
        import struct
        bsp = ROOT / "assets_build/a10/bsp/a10_space.dcb"
        bits = ROOT / "assets_build/a10/bitmaps.json"
        if not bsp.exists() or not bits.exists():
            self.skipTest("a10 not baked here")
        tag = next(e["tag"] for e in json.loads(bits.read_text()) if e["name"].endswith("poa-registry"))
        b = bsp.read_bytes()
        n_mat, _, n_chunk = struct.unpack_from("<3I", b, 8)
        mats = struct.unpack_from("<I", b, 64)[0], struct.unpack_from("<I", b, 72)[0]
        ids = [i for i in range(n_mat) if struct.unpack_from("<I", b, mats[0] + 16 * i + 8)[0] == tag]
        self.assertTrue(ids, "a10_space has no poa-registry material")
        used = {struct.unpack_from("<H", b, mats[1] + 48 * c + 2)[0] for c in range(n_chunk)}
        self.assertTrue(used & set(ids), "no chunk of a10_space draws poa-registry (the collapse took it away)")


if __name__ == "__main__":
    unittest.main()
