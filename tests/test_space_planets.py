"""Optional checks against locally extracted opening sky assets; no game data fixtures."""
import json
from pathlib import Path
import struct
import sys
import unittest

import numpy as np

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))

import convert_bitmaps as bitmaps
import convert_models as models
import halotags as ht


class SpacePlanetTests(unittest.TestCase):
    def test_pack_keeps_both_planets_and_smooth_alpha(self):
        root = ROOT / "assets_build/a10"
        if not (root / "bitmaps.pak").exists():
            self.skipTest("extracted a10 bitmaps unavailable")
        raw = (root / "bitmaps.pak").read_bytes()
        self.assertEqual(raw[:4], b"DCBM")
        count = struct.unpack_from("<I", raw, 4)[0]
        self.assertGreaterEqual(len(raw), 8 + count * 32)
        entries = {}
        for i in range(count):
            row = struct.unpack_from("<IIIHHHBBBB10x", raw, 8 + i * 32)
            entries[row[0], row[9]] = row
        names = {r["tag"]: r["name"] for r in json.loads((root / "bitmaps.json").read_text())}
        for tag, planet in ((7, "threshold"), (9, "basis")):
            with self.subTest(planet=planet):
                self.assertEqual(names[tag], f"sky\\planets\\{planet} space")
                row = entries[tag, 0]
                _, offset, size, _, _, side, fmt, flags, _, _ = row
                self.assertGreaterEqual(offset, 8 + count * 32)
                self.assertGreater(size, 0)
                self.assertLessEqual(offset + size, len(raw))
                self.assertEqual(offset % 32, 0)
                self.assertEqual(fmt, bitmaps.FMT_4444, "atmosphere edge needs smooth alpha")
                self.assertGreaterEqual(side, 128)
                self.assertTrue(flags & bitmaps.F_TWIDDLE)

    def test_original_sky_planets_have_camera_relative_quads(self):
        source = ht.config().get("HALO_XISO")
        if not source or not Path(source).exists() or not ht.DEFS.exists():
            self.skipTest("owned Xbox map or tag definitions unavailable")
        image = ht.XIso(source)
        try:
            game = ht.HaloMap(image.read_file("maps/a10.map"))
        finally:
            image.f.close()
        sky = game.tags[15]
        self.assertEqual(sky.path, "sky\\sky_x10\\sky_x10")
        node = sky.node
        scenario = game.by_id[game.scenario_id].node
        interior = scenario["skies"][0]["sky"].tag.node["model"].tag
        self.assertEqual(interior.path, "sky\\space\\space")
        directions = []
        for geometry, shader, bitmap in ((2, 18, 7), (3, 19, 9)):
            with self.subTest(bitmap=bitmap):
                part = node["geometries"][geometry]["parts"][0]
                verts, triangles = models.read_part(game, part)
                material = node["shaders"][part["shader index"]]["shader"].tag
                self.assertEqual(material.index, shader)
                self.assertEqual(material.node["framebuffer blend function"], "alpha blend")
                self.assertEqual(material.node["maps"][0]["map"].tag.index, bitmap)
                self.assertEqual(len(verts), 4)
                self.assertEqual(triangles, [0, 1, 2, 2, 1, 3])
                uv = verts["uv"] / 32767 * [node["base map u scale"], node["base map v scale"]]
                self.assertTrue(np.all((uv >= 0) & (uv <= 1)))
                self.assertTrue(np.all(np.ptp(uv, axis=0) > .98))
                alpha = np.asarray(bitmaps.decode(game, game.tags[bitmap].node["bitmap data"][0]))[..., 3]
                self.assertEqual(int(alpha.min()), 0)
                self.assertEqual(int(alpha.max()), 255)
                self.assertGreater(len(np.unique(alpha)), 2)
                directions.append(verts["p"].astype(np.float64))
                # Interior sky cards use the same shapes/UVs, rotated +90 Z.
                interior_parts = [p for g in interior.node["geometries"]
                                  for p in g["parts"] if p["shader index"] == part["shader index"]]
                self.assertEqual(len(interior_parts), 1)
                iv, it = models.read_part(game, interior_parts[0])
                rotated = verts["p"][:, [1, 0, 2]].copy()
                rotated[:, 0] *= -1
                np.testing.assert_allclose(iv["p"], rotated, atol=.002)
                np.testing.assert_array_equal(iv["uv"], verts["uv"])
                self.assertEqual(it, triangles)

        # First x10 shot faces -Y. Threshold crosses the eye plane, requiring
        # clipping before projection; Basis lies behind the opening camera.
        yaw, pitch = -1.667335987, .021838227
        forward = np.array([np.cos(pitch) * np.cos(yaw),
                            np.cos(pitch) * np.sin(yaw), np.sin(pitch)])
        threshold_depth = directions[0] @ forward
        self.assertLess(float(threshold_depth.min()), 0)
        self.assertGreater(float(threshold_depth.max()), 0)
        self.assertTrue(np.all(directions[1] @ forward < 0))


if __name__ == "__main__":
    unittest.main()
