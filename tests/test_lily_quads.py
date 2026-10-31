"""Lily quads (tools/assets/lily_quads.py, her approval 2026-10-30; Halo: DCE DEPARTURE on looks only, docs/archive/graphics/PROP_REDUCTIONS.md "Lily pad quads"):
the c10 lily pad clusters drawn as one quad over a texture baked top-down from their own mesh.  Synthetic meshes for the bake; the built
c10 files when they exist (skips otherwise)."""
import json
import struct
import sys
import tempfile
import unittest
from pathlib import Path
from unittest import mock

import numpy as np
from PIL import Image

ROOT = Path(__file__).resolve().parents[1]
BUILD = ROOT / "assets_build"
sys.path.insert(0, str(ROOT / "tools" / "assets"))
import import_3d as i3  # noqa: E402
import lily_quads as lq  # noqa: E402

CLUSTER = "levels\\c10\\scenery\\c10_lilypadcluster\\c10_lilypadcluster"
CLUSTERB = "levels\\c10\\scenery\\c10_lilypadclusterb\\c10_lilypadclusterb"


def mesh(points, tris, uv):
    return dict(p=np.asarray(points, np.float64), tris=np.asarray(tris, np.int64), uv=np.asarray(uv, np.float64))


class Table(unittest.TestCase):
    def test_the_allow_list_is_explicit(self):
        self.assertEqual(lq.LILY_MODELS, {CLUSTER, CLUSTERB})
        # the baked bitmap's key is the lily model's own tag (a tag the tagindex names, so ff_terminal_model's row pruning keeps it)
        self.assertEqual(lq.bitmap_tag(mock.Mock(index=1742)), 1742)

    def test_size_rule(self):
        self.assertEqual(lq.side_for(np.array([0, 0, 0]), np.array([1.2, 0.9, 0])), 256)
        self.assertEqual(lq.side_for(np.array([0, 0, 0]), np.array([0.7, 0.3, 0])), 128)


class Bake(unittest.TestCase):
    def test_footprint_is_the_box_and_area_weighted_z(self):
        src = mesh([[0, 0, 0], [2, 0, 0], [0, 2, 0], [0, 0, 1], [0.1, 0, 1], [0, 0.1, 1]], [[0, 1, 2], [3, 4, 5]], np.zeros((6, 2)))
        lo, hi, zq = lq.footprint(src)
        np.testing.assert_allclose(lo, [0, 0, 0])
        np.testing.assert_allclose(hi, [2, 2, 1])
        self.assertAlmostEqual(zq, 0.005 / 2.005, places=6)   # the big face (area 2) at z 0, the small one (0.005) at z 1

    def test_render_orientation_and_the_upper_pad_wins(self):
        """Image right = +X, row 0 = max Y; the upper of two overlapping faces wins; outside the faces is transparent."""
        tex = Image.new("RGBA", (4, 4), (255, 0, 0, 255))
        tex.paste((0, 0, 255, 255), (0, 2, 4, 4))   # bottom half of the bitmap blue (v 0.5..1)
        # a low red square over the whole box (uv in the red half), a high blue triangle in the max-X max-Y corner
        src = mesh([[0, 0, 0], [1, 0, 0], [1, 1, 0], [0, 1, 0], [0.5, 1, 0.1], [1, 1, 0.1], [1, 0.5, 0.1]],
                   [[0, 1, 2], [0, 2, 3], [4, 5, 6]], [[0.5, 0.25]] * 4 + [[0.5, 0.75]] * 3)
        img = lq.render(src, tex, np.array([0, 0, 0]), np.array([1, 1, 0.1]), 16)
        self.assertEqual(img.shape, (16, 16, 4))
        self.assertTrue((img[..., 3] == 255).all())
        self.assertEqual(tuple(img[1, 14, :3]), (0, 0, 255))     # top right: the high blue face
        self.assertEqual(tuple(img[14, 1, :3]), (255, 0, 0))     # bottom left: the red square

    def test_render_leaves_holes_transparent(self):
        tex = Image.new("RGBA", (2, 2), (0, 255, 0, 255))
        src = mesh([[0, 0, 0], [1, 0, 0], [0, 1, 0]], [[0, 1, 2]], np.full((3, 2), 0.5))
        img = lq.render(src, tex, np.array([0, 0, 0]), np.array([1, 1, 0]), 16)
        self.assertEqual(img[3, 1, 3], 255)     # near max Y, min X: inside
        self.assertEqual(img[1, 14, 3], 0)      # max Y, max X corner: outside the triangle
        self.assertTrue(set(np.unique(img[..., 3])) <= {0, 255})   # 1-bit alpha (alpha test)

    def test_the_quad(self):
        v, tris = lq.quad_vertices(np.array([-1.0, -2.0, 0]), np.array([1.0, 2.0, 0]), 0.25, 256)
        np.testing.assert_allclose(v["p"], [[-1, -2, 0.25], [1, -2, 0.25], [1, 2, 0.25], [-1, 2, 0.25]])
        self.assertEqual(tris, [0, 1, 2, 0, 2, 3])
        e = round(0.5 / 256 * 32767)
        self.assertEqual(v["uv"].tolist(), [[e, 32767 - e], [32767 - e, 32767 - e], [32767 - e, e], [e, e]])   # stored v 0 = row 0 = max Y
        self.assertEqual(v["n"].tolist(), [[0, 0, 127]] * 4)
        p = v["p"].astype(np.float64)
        self.assertGreater(np.cross(p[1] - p[0], p[2] - p[0])[2], 0)   # wound facing +Z (the shader is two sided anyway)


class Wiring(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        p = mock.patch.object(i3, "IMPORT", Path(tmp.name) / "import" / "3d")
        p.start()
        self.addCleanup(p.stop)

    def test_the_obj_is_the_switch(self):
        tag = mock.Mock(index=5, path=CLUSTER)
        names = {5: "scenery/c10_lilypadcluster"}
        self.assertFalse(lq.wanted("c10", tag, names))
        f = i3.model_file("c10", names[5])
        f.parent.mkdir(parents=True)
        f.write_text("o G0_P0\n")
        self.assertTrue(lq.wanted("c10", tag, names))
        i3.set_override("c10", "model", names[5], False)
        self.assertFalse(lq.wanted("c10", tag, names))
        other = mock.Mock(index=6, path="levels\\c10\\scenery\\c10_lilypadbunch\\c10_lilypadbunch")
        self.assertFalse(lq.wanted("c10", other, {6: "scenery/c10_lilypadbunch"}))

    def test_the_converters_use_it(self):
        models = (ROOT / "tools/assets/convert_models.py").read_text(encoding="utf-8")
        self.assertIn("if lq.wanted(name, t, names):", models)
        self.assertIn("cut_base[i] if i in cut_base else", models)
        bitmaps = (ROOT / "tools/assets/convert_bitmaps.py").read_text(encoding="utf-8")
        self.assertIn("lq.bitmap_entries(m, name)", bitmaps)


def pak_entries(data):
    count = struct.unpack_from("<I", data, 4)[0]
    return [struct.unpack_from("<IIIHHHBBBBH8x", data, 8 + 32 * i) for i in range(count)]


@unittest.skipUnless((BUILD / "c10" / "models.json").exists() and (BUILD / "c10" / "bitmaps.pak").exists(), "c10 not built")
class BuiltC10(unittest.TestCase):
    def test_each_cluster_is_one_quad_over_its_own_bitmap(self):
        models = {m["name"]: m for m in json.loads((BUILD / "c10" / "models.json").read_text())}
        if "baked_base" not in models.get(CLUSTER, {}):
            self.skipTest("c10 models.json older than the lily quads (build_map.py --map c10 --only bitmaps,models)")
        entries = {(e[0], e[9]): e for e in pak_entries((BUILD / "c10" / "bitmaps.pak").read_bytes())}
        bitmaps = {b["tag"]: b for b in json.loads((BUILD / "c10" / "bitmaps.json").read_text())}
        for path in sorted(lq.LILY_MODELS):
            m = models[path]
            self.assertEqual((m["triangles"], m["vertices"]), (2, 4))
            self.assertEqual(list(m["baked_base"].values()), [m["tag"]])
            e = entries[(m["tag"], 0)]   # survives every later step that rewrites bitmaps.pak (preferred-models, ff-terminal)
            self.assertEqual((e[3], e[4], e[5]), (256, 256, 256))
            self.assertEqual(e[7], 1 | 2 | 4)   # twiddled, VQ, mips
            self.assertEqual(bitmaps[m["tag"]]["lily_quad"]["tag"], m["tag"])
        bunch = models.get("levels\\c10\\scenery\\c10_lilypadbunch\\c10_lilypadbunch")
        if bunch:
            self.assertNotIn("baked_base", bunch)   # the bunches and the single pad keep the shared bitmap


if __name__ == "__main__":
    unittest.main()
