"""tools/assets/convert_bsp.py flowing materials (river / waterfall / coolant, docs/archive/campaign/MAPS.md "Water"): one pass per sheet. The material's
texture is the picture; flow_vertices carries the shape's alpha (vertex alpha byte) and 2 x the shape's RGB (or its alpha, alpha replicate) per vertex (vertex rgb) and scales
the picture uv; nudge_coincident_sheets lifts the upper of two coincident water / flow sheets. Also the strip decoder they rely on."""
from pathlib import Path
import sys
import unittest
from types import SimpleNamespace
from unittest import mock

import numpy as np

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))
sys.path.insert(0, str(Path(__file__).resolve().parent))

import convert_bsp as cb  # noqa: E402
from test_water import river  # noqa: E402


def bitmap(alpha_left=255, alpha_right=0, grey=255, w=4, h=4):
    """RGBA 0..255: rgb = grey, alpha = alpha_left on the left half and alpha_right on the right."""
    img = np.zeros((h, w, 4), np.uint8)
    img[..., :3] = grey
    img[:, : w // 2, 3] = alpha_left
    img[:, w // 2:, 3] = alpha_right
    return img


def base_tag(index=3211):
    return SimpleNamespace(index=index, node={"bitmap data": [object()]})


def env(flags):
    return (0,) * 9 + (flags,)


class FlowVerticesTests(unittest.TestCase):
    def setUp(self):
        self.m = object()
        self.img = bitmap()
        self.patch = mock.patch.object(cb.cbm, "decode", side_effect=lambda m, bd: self.img)
        self.patch.start()

    def tearDown(self):
        self.patch.stop()

    def run_flow(self, uvs, flow=None):
        n = len(uvs)
        V = np.zeros((n, 10), np.float32)
        V[:, 3:5] = uvs
        mats = [{"flow": flow if flow is not None else (base_tag(), 1.0, 1.0)}]
        chunks = [{"material": 0, "first_vertex": 0, "vertex_count": n}]
        alpha = np.full(n, 255, np.uint8)
        cb.flow_vertices(self.m, V, chunks, mats, alpha)
        return alpha, V

    def test_the_shape_alpha_is_sampled_at_each_vertex(self):
        # texel centres (4 texels: u 0.125 = column 0, 0.875 = column 3)
        alpha, _ = self.run_flow([[0.125, 0.5], [0.875, 0.5], [0.25, 0.25]])
        self.assertEqual(alpha[0], 255)   # opaque texels
        self.assertEqual(alpha[1], 0)     # clear texels
        self.assertEqual(alpha[2], 255)

    def test_the_uv_tiles_like_the_base_pass(self):
        alpha, _ = self.run_flow([[1.125, -0.875], [-0.125, 3.5]])   # wrap: 0.125, 0.125, 0.875, 0.5
        self.assertEqual(alpha[0], 255)
        self.assertEqual(alpha[1], 0)

    def test_an_edge_between_texels_is_blended_like_the_base_filter(self):
        alpha, _ = self.run_flow([[0.375, 0.5]])   # x = 1.0: column 1 exactly
        self.assertEqual(alpha[0], 255)
        alpha, _ = self.run_flow([[0.5, 0.5]])     # x = 1.5: half of column 1 and column 2
        self.assertAlmostEqual(float(alpha[0]), 128, delta=2)

    def test_a_rivers_colour_is_twice_the_shape_rgb_at_each_vertex_and_clamped(self):
        """B: the shape's RGB is sampled per vertex like its alpha (no one colour a material)."""
        img = np.zeros((4, 4, 4), np.uint8)
        img[:, :2] = (40, 80, 120, 255)
        img[:, 2:] = (200, 10, 0, 255)
        self.img = img
        _, V = self.run_flow([[0.125, 0.5], [0.875, 0.5]])
        np.testing.assert_allclose(V[0, 7:10], [2 * 40 / 255, 2 * 80 / 255, 2 * 120 / 255], atol=1e-6)
        np.testing.assert_allclose(V[1, 7:10], [1.0, 2 * 10 / 255, 0.0], atol=1e-6)   # 2 x 200 / 255 > 1: clamped

    def test_alpha_replicate_uses_the_mask_alpha_as_the_colour(self):
        """A: a waterfall mask (chicago map flag 2) has its ALPHA in every channel; rgb = 2 x alpha, white where solid, whatever the mask's own rgb."""
        img = bitmap(alpha_left=255, alpha_right=64, grey=10)
        self.img = img
        _, V = self.run_flow([[0.125, 0.5], [0.875, 0.5]], flow=(base_tag(), 1.0, 1.0, True))
        np.testing.assert_allclose(V[0, 7:10], [1.0] * 3)
        np.testing.assert_allclose(V[1, 7:10], [2 * 64 / 255] * 3, atol=1e-6)
        _, V = self.run_flow([[0.125, 0.5]], flow=(base_tag(), 1.0, 1.0, False))   # no flag: the rgb itself
        np.testing.assert_allclose(V[0, 7:10], [2 * 10 / 255] * 3, atol=1e-6)

    def test_the_picture_uv_takes_the_map_scale_after_the_mask_is_sampled(self):
        alpha, V = self.run_flow([[0.125, 0.5]], flow=(base_tag(), 2.0, 4.0))
        self.assertEqual(alpha[0], 255)   # sampled at the unscaled uv
        np.testing.assert_allclose(V[0, 3:5], [0.25, 2.0])

    def test_only_the_flowing_chunk_is_written(self):
        V = np.zeros((2, 10), np.float32)
        V[:, 3:5] = [[0.875, 0.5], [0.875, 0.5]]
        V[:, 7:10] = 0.5
        mats = [{"flow": None}, {"flow": (base_tag(), 1.0, 1.0)}]
        chunks = [{"material": 0, "first_vertex": 0, "vertex_count": 1}, {"material": 1, "first_vertex": 1, "vertex_count": 1}]
        alpha = cb.flow_vertices(self.m, V, chunks, mats, np.full(2, 255, np.uint8))
        self.assertEqual(alpha.tolist(), [255, 0])
        np.testing.assert_allclose(V[0, 7:10], [0.5] * 3)   # untouched
        np.testing.assert_allclose(V[0, 3:5], [0.875, 0.5])

    def test_a_missing_bitmap_leaves_the_vertices_alone(self):
        with mock.patch.object(cb.cbm, "decode", return_value=None):
            alpha, V = self.run_flow([[0.875, 0.5]])
        self.assertEqual(alpha[0], 255)
        np.testing.assert_allclose(V[0, 3:5], [0.875, 0.5])

    def test_the_flow_entry_is_the_shape_and_the_picture_scale(self):
        flow = cb.flow_base(river())
        self.assertIsNotNone(flow)
        base, su, sv, replicate = flow
        self.assertEqual(base.index, 3211)
        self.assertEqual((su, sv), (1.0, 4.0))
        self.assertFalse(replicate)
        self.assertTrue(cb.is_flow({"flow": flow}))
        self.assertFalse(cb.is_flow({"flow": None}))
        self.assertIsNone(cb.flow_base(river(same=True)))
        self.assertIsNone(cb.flow_base(None))


class StripTests(unittest.TestCase):
    def test_a_strip_is_decoded_with_every_other_triangle_turned(self):
        idx = np.array([4, 0, 1, 2, 3, 7], np.uint16)   # strip of 4 (0 1 2 3), then the next strip's length
        self.assertEqual(cb.chunk_strip_triangles(idx, 0, 5), [(0, 1, 2), (2, 1, 3)])

    def test_a_chunk_offset_is_read_from_its_first_index(self):
        idx = np.array([0, 0, 0, 3, 5, 5, 5, 5, 4, 0, 1, 2, 3], np.uint16)
        self.assertEqual(cb.chunk_strip_triangles(idx, 8, 5), [(0, 1, 2), (2, 1, 3)])

    def test_a_degenerate_triangle_is_dropped(self):
        idx = np.array([4, 0, 0, 1, 2], np.uint16)   # (0 0 1) is degenerate, (1 0 2) is not
        self.assertEqual(cb.chunk_strip_triangles(idx, 0, 5), [(1, 0, 2)])


def quad(z=0.0, x0=0.0):
    """Four vertices of a unit square at height z, and the strip that draws it (two triangles)."""
    return [[x0, 0, z], [x0 + 1, 0, z], [x0, 1, z], [x0 + 1, 1, z]], [4, 0, 1, 2, 3]


class NudgeTests(unittest.TestCase):
    def build(self, sheets):
        """sheets: [(points, strip, material index, cluster)] -> V, idx, chunks, mats."""
        V, idx, chunks = [], [], []
        mats = [{"env": env(2), "flow": None}, {"env": env(32), "flow": (base_tag(), 1.0, 1.0)}, {"env": env(32), "flow": (base_tag(), 1.0, 1.0)},
                {"env": env(0), "flow": None}]
        for points, strip, mi, cl in sheets:
            c = dict(cluster=cl, material=mi, first_index=len(idx), index_count=len(strip), first_vertex=len(V), vertex_count=len(points),
                     lo=np.min(points, 0).astype(np.float32), hi=np.max(points, 0).astype(np.float32))
            V.extend([[p[0], p[1], p[2], 0, 0, 0, 0, 0, 0, 0] for p in points])
            idx.extend(strip)
            chunks.append(c)
        return np.array(V, np.float32), np.array(idx, np.uint16), chunks, mats

    def test_a_flow_over_identical_water_is_lifted_along_its_normal(self):
        water, strip = quad(0.0)
        flow, strip2 = quad(0.0188)   # a30_a: the river sheet 0.0188 wu above the lake
        V, idx, chunks, mats = self.build([(water, strip, 0, 0), (flow, strip2, 1, 0)])
        self.assertEqual(cb.nudge_coincident_sheets(V, idx, chunks, mats), 1)
        self.assertAlmostEqual(float(V[0, 2]), 0.0)
        self.assertAlmostEqual(float(V[4, 2]), 0.0188 + cb.COINCIDENT_NUDGE, places=5)
        self.assertLess(float(chunks[1]["lo"][2]), 0.0188)   # bounds grow by the nudge

    def test_between_two_flows_the_higher_material_is_lifted(self):
        a, sa = quad(-5.0)
        b, sb = quad(-5.0)
        V, idx, chunks, mats = self.build([(a, sa, 1, 0), (b, sb, 2, 0)])
        self.assertEqual(cb.nudge_coincident_sheets(V, idx, chunks, mats), 1)
        self.assertAlmostEqual(float(V[0, 2]), -5.0)
        self.assertAlmostEqual(float(V[4, 2]), -5.0 + cb.COINCIDENT_NUDGE, places=5)

    def test_sheets_that_only_share_an_edge_are_left_alone(self):
        a, sa = quad(0.0)
        b, sb = quad(0.0, x0=1.0)   # shares the x = 1 edge; no common triangle
        V, idx, chunks, mats = self.build([(a, sa, 0, 0), (b, sb, 1, 0)])
        before = V.copy()
        self.assertEqual(cb.nudge_coincident_sheets(V, idx, chunks, mats), 0)
        np.testing.assert_allclose(V, before)

    def test_another_cluster_is_not_a_partner(self):
        a, sa = quad(0.0)
        b, sb = quad(0.0188)
        V, idx, chunks, mats = self.build([(a, sa, 0, 0), (b, sb, 1, 1)])
        self.assertEqual(cb.nudge_coincident_sheets(V, idx, chunks, mats), 0)

    def test_the_normal_points_up_for_a_level_sheet(self):
        pts, strip = quad(3.0)
        V, idx, chunks, mats = self.build([(pts, strip, 1, 0)])
        n = cb.sheet_normal(V, 0, cb.chunk_strip_triangles(idx, 0, 5))
        np.testing.assert_allclose(n, [0.0, 0.0, 1.0], atol=1e-9)
        pts = [[0, 0, 0], [1, 0, 0], [0, 0, 1], [1, 0, 1]]   # a vertical sheet, wound the other way round
        V, idx, chunks, mats = self.build([(pts, [4, 0, 2, 1, 3], 1, 0)])
        n = cb.sheet_normal(V, 0, cb.chunk_strip_triangles(idx, 0, 5))
        self.assertAlmostEqual(abs(float(n[1])), 1.0)


class RuntimePinTests(unittest.TestCase):
    def test_the_runtime_draws_a_flow_as_one_surf_layer_with_its_own_header(self):
        src = (ROOT / "src" / "level.c").read_text(encoding="utf-8", errors="replace")
        flow = src[src.index("if (flowing && t)"):src.index("const pvr_poly_hdr_t *header = baseless ? &flat_model_header : !t ? &glass_header :")]
        self.assertIn("flow_hdr = *GPU_TEXTURE_HDR(t, tr);", flow)                      # F131: the picture keeps its alpha (MODULATEALPHA) x the vertex alpha (the shape)
        self.assertNotIn("PVR_TA_PM2_TXRALPHA", flow)
        self.assertIn("if (srow && surf_layers > 1 && !(srow->flags & FLOW_ROW) && verts_left > 6)", src)   # one layer per flow
        self.assertIn("detail_nudge = wrow != NULL && !(wrow->flags & FLOW_ROW);", src)
        self.assertIn("if (detail_nudge) p.z -= DETAIL_NUDGE_WU;", src)


if __name__ == "__main__":
    unittest.main()
