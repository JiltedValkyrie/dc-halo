"""Warthog glass on the low LODs (issue #176, convert_models.PANE_SWAPS). The Warthog's low geometry (G10: the near slot and the super low far
slot) carries its windshield as 6 vertices / 4 triangles, so the glass column u 1.678..1.745 is missing there. The Balanced geometry's pane
(G7 P3: 18 vertices / 22 triangles, same shader 4, same node 0) is stored in its place. The real a10 Warthog is converted in memory (the
map is read from HALO_XISO in config/config.local; the test skips when the image is not there). The cost: +396 B of vertex and index data,
+416 B in the blob (the 32 B section alignment rounds the 20 B tail up), +12 vertices and +18 triangles on the drawn lod0 + lod1 count,
tiers unchanged. Assets are not touched: the converter is called on the map, nothing is written."""
import os
import sys
import unittest
from pathlib import Path
from unittest import mock

import numpy as np

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))
import convert_models as cm  # noqa: E402

WARTHOG = "vehicles\\warthog\\warthog"
LOW_GEOMETRY, LOW_PANE = 10, 3   # Performance: the near slot and the super low slot
BALANCED_GEOMETRY, BALANCED_PANE = 7, 3   # the medium slot
SHADER_WINDSHIELD = 4   # 'warthog windshield' (sgla)
BLOB_DELTA = 416   # measured 2026-11-08 on a10: 302,432 -> 302,848 B (396 B data + 20 B to the 32 B section boundary)


def _real_map():
    """The a10 map through halotags, or None when the image is not configured here."""
    try:
        import halotags as ht
        image = ht.config().get("HALO_XISO")
    except Exception:   # noqa: BLE001  (no config, no halotags: the host test skips)
        return None
    if not image or not os.path.exists(image):
        return None
    return ht.load_map("a10")


def _warthog(m):
    return next(t for t in m.find("mode") if t.path == WARTHOG)


def _convert(m, tag, swaps):
    """(blob, stats, data) of the Warthog with PANE_SWAPS replaced by `swaps` (cb.BUILD_MAP set as build_map does for a10)."""
    import convert_bsp as cb
    previous = cb.BUILD_MAP
    cb.BUILD_MAP = "a10"
    try:
        with mock.patch.dict(cm.PANE_SWAPS, swaps, clear=True):
            return cm.convert(m, tag)
    finally:
        cb.BUILD_MAP = previous


def _windshield_parts(data):
    _, _, parts = data
    return [p for p in parts if p[0] == SHADER_WINDSHIELD]


class WarthogGlassTableTests(unittest.TestCase):
    def test_the_low_pane_takes_the_balanced_pane(self):
        self.assertEqual(cm.PANE_SWAPS, {WARTHOG: {(LOW_GEOMETRY, LOW_PANE): (BALANCED_GEOMETRY, BALANCED_PANE)}})

    def test_the_slots_the_swap_serves(self):
        # vehicle_slots: the Warthog's near slot is its low geometry, its far slot the same one (test_models pins the same rule)
        perm = {"super high": 1, "high": 4, "medium": 7, "low": 10, "super low": 10}
        self.assertEqual(cm.vehicle_slots(perm, list(range(12)))[1], LOW_GEOMETRY)
        self.assertEqual(cm.vehicle_slots(perm, list(range(12)))[3], LOW_GEOMETRY)


class WarthogGlassRealDataTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        m = _real_map()
        if m is None:
            raise unittest.SkipTest("HALO_XISO not configured or missing: the a10 Warthog is read from the Halo CE image")
        cls.m = m
        cls.tag = _warthog(m)
        cls.base = _convert(m, cls.tag, {})
        cls.new = _convert(m, cls.tag, cm.PANE_SWAPS)

    def test_the_low_pane_is_the_balanced_pane(self):
        base, new = _windshield_parts(self.base[2]), _windshield_parts(self.new[2])
        self.assertEqual(len(base), 1)
        self.assertEqual(len(new), 1)
        (_, _, _, bv, _, bt, _), (sh, _, _, nv, _, nt, _) = base[0], new[0]
        self.assertEqual((bv, bt), (6, 12))   # Performance as Halo ships it: 6 vertices, 4 triangles (12 indices)
        self.assertEqual((sh, nv, nt), (SHADER_WINDSHIELD, 18, 66))   # the Balanced pane, same shader: 18 vertices, 22 triangles
        # the source part as Halo ships it (the same numbers the converter read)
        src = self.tag.node["geometries"][BALANCED_GEOMETRY]["parts"][BALANCED_PANE]
        self.assertEqual((src["shader index"], src["vertex count"]), (SHADER_WINDSHIELD, 18))

    def test_the_pane_is_wound_front_out_and_uv_reaches_the_clear_column(self):
        Va, Ia, parts = self.new[2]
        sh, _, fv, nv, fi, ni, _ = _windshield_parts(self.new[2])[0]
        v = Va[fv:fv + nv]
        tri = Ia[fi:fi + ni].astype(np.int64).reshape(-1, 3)
        a, b, c = (v["p"][tri[:, k]].astype(float) for k in range(3))
        face = np.cross(b - a, c - a)
        vn = v["n"][tri[:, 0]].astype(float)
        self.assertTrue(np.all(np.sum(face * vn, 1) > 0), "a triangle of the pane faces back")
        base_v = Va[_windshield_parts(self.base[2])[0][2]:][:6]
        self.assertLess(float(v["uv"][:, 0].min()), float(base_v["uv"][:, 0].min()))   # the column the Performance pane lacked
        self.assertEqual(float(v["uv"][:, 0].max()), float(base_v["uv"][:, 0].max()))

    def test_the_cost_in_bytes_triangles_and_vertices(self):
        self.assertEqual(len(self.new[0]) - len(self.base[0]), BLOB_DELTA)
        self.assertEqual(self.new[1]["triangles"] - self.base[1]["triangles"], 18)   # lod0 + lod1: the far slot draws the same pane once
        self.assertEqual(self.new[1]["vertices"] - self.base[1]["vertices"], 12)

    def test_the_tiers_keep_halos_geometry(self):
        self.assertEqual(self.new[1]["tiers"], self.base[1]["tiers"])
        self.assertEqual([(t["tier"], t["triangles"]) for t in self.new[1]["tiers"]],
                         [("balanced", 924), ("fidelity", 1772), ("xtreme", 2798)])

    def test_a_pane_of_another_shader_stops_the_build(self):
        with self.assertRaises(ValueError):
            _convert(self.m, self.tag, {WARTHOG: {(LOW_GEOMETRY, LOW_PANE): (BALANCED_GEOMETRY, 2)}})   # G7 P2 is shader 3 (lights), not the windshield


if __name__ == "__main__":
    unittest.main()
