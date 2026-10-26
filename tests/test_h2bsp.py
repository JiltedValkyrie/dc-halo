"""tools/assets/h2bsp.py, the Halo 2 multiplayer structure BSP reader (OUTPOST WAR GAMES, H2b). Halo: DCE departure, no OpenCE counterpart.
Synthetic parts always run; the parts on real data skip without her Halo 2 multiplayer maps (export/h2/maps or DCE_H2_MAPS): lockout.map and midship.map."""
import struct
import sys
import unittest
from pathlib import Path

import numpy as np

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools/assets"))
import h2bsp  # noqa: E402

LOCKOUT = h2bsp.h2map.find_map("lockout.map")
MIDSHIP = h2bsp.h2map.find_map("midship.map")


def fake_collision(front, back, plane=((0.0, 0.0, 1.0, 0.0),)):
    return dict(node_plane=np.zeros(1, np.int64), node_front=np.array([front]), node_back=np.array([back]), planes=np.array(plane))


class NodeWalk(unittest.TestCase):
    def test_distance_ge_zero_takes_the_second_child(self):
        col = fake_collision(front=-1, back=0x800005 - 0x1000000)   # a leaf is a signed 24 bit with bit 23 set; -1 (0xFFFFFF) is NONE
        self.assertEqual(h2bsp.point_leaf(col, (0, 0, 1.0)), -1)     # above the plane: the second child (bytes 5-7), NONE
        self.assertEqual(h2bsp.point_leaf(col, (0, 0, -1.0)), 5)     # below: the first child (bytes 2-4), leaf 5

    def test_instance_transform_world_formula(self):
        buf = struct.pack("<13f", 2.0, 1, 0, 0, 0, 1, 0, 0, 0, 1, 10, 20, 30)   # scale, forward, left, up, position
        s, R, P = h2bsp.instance_transform(buf, 0)
        self.assertEqual((s, P.tolist()), (2.0, [10, 20, 30]))
        self.assertEqual((P + s * (np.array([1.0, 2.0, 3.0]) @ R)).tolist(), [12, 24, 36])


class Swizzle(unittest.TestCase):
    def test_square_is_morton_and_a_rectangle_runs_linearly_above_the_shorter_side(self):
        data = np.arange(16, dtype=np.uint8)
        sq = h2bsp.unswizzle(data, 4, 4)
        self.assertEqual(sq[0].tolist(), [0, 1, 4, 5])        # x bits on the even, y bits on the odd positions
        self.assertEqual(sq[1].tolist(), [2, 3, 6, 7])
        wide = h2bsp.unswizzle(np.arange(32, dtype=np.uint8), 8, 4)
        self.assertEqual(wide[0].tolist(), [0, 1, 4, 5, 16, 17, 20, 21])   # the 3rd x bit selects the next 16 texel tile


@unittest.skipUnless(LOCKOUT, "no lockout.map")
class Lockout(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.mp = h2bsp.open_map("lockout.map")
        cls.b = h2bsp.Bsp(cls.mp, 0)

    def test_counts_match_the_census(self):
        b = self.b
        self.assertEqual((len(b.clusters), len(b.defs), len(b.instances), len(b.shaders)), (16, 13, 75, 54))
        self.assertEqual(sum(len(t[1]) for t in b.world_triangles()), 14463)   # every section decodes to the triangles it declares (H2Error otherwise)

    def test_every_collision_surface_loop_closes(self):
        loops, bad = h2bsp.surface_loops(self.b.collision)
        self.assertEqual((len(loops), bad), (3162, 0))

    def test_player_starts_fall_in_leaves(self):
        so = self.mp.off(next(t for t in self.mp.tags if t[0] == "scnr")[2])
        n, o = self.mp.block(so, 0x100)
        self.assertEqual(n, 66)
        for i in range(n):
            p = struct.unpack_from("<3f", self.mp.m, o + 0x34 * i)
            self.assertGreaterEqual(h2bsp.point_leaf(self.b.collision, p), 0)

    def test_instances_are_rigid_and_inside_the_collision_bounds(self):
        for i in self.b.instances:
            self.assertTrue(np.allclose(i["R"] @ i["R"].T, np.eye(3), atol=1e-3))
        lo, hi = self.b.collision["verts"].min(0) - 2, self.b.collision["verts"].max(0) + 2
        for pos, tris, mat, ptype, label in self.b.world_triangles():
            if label.startswith("instance"):
                self.assertTrue(((pos >= lo - 20) & (pos <= hi + 20)).all(), label)

    def test_lightmap_uv_lands_on_lit_texels(self):
        lm = self.b.light
        self.assertIsNotNone(lm)
        hit = tot = 0
        for ci, c in enumerate(self.b.clusters):
            if c["lmuv"] is None:
                continue
            idx, w, h = lm.page(int(lm.cluster[ci][0]))
            fill = np.bincount(idx.ravel()).argmax()
            x = np.clip((c["lmuv"][:, 0] * w).astype(int), 0, w - 1)
            y = np.clip((c["lmuv"][:, 1] * h).astype(int), 0, h - 1)
            hit += int((idx[y, x] != fill).sum())
            tot += len(x)
        self.assertGreater(hit / tot, 0.97)   # 98.6 % (v flipped: 72 %)

    def test_per_vertex_lit_instances_have_a_bucket_colour_each(self):
        lm = self.b.light
        got = [k for k in range(len(self.b.instances)) if lm.instance_rgb(k) is not None]
        self.assertEqual(len(got), 26)
        for k in got:
            self.assertEqual(len(lm.instance_rgb(k)), self.b.defs[self.b.instances[k]["definition"]]["vertices"])

    def test_stored_normals_agree_with_winding(self):
        agree = tot = 0
        for c in self.b.clusters:
            if c["normals"] is None or not len(c["tris"]):
                continue
            p, t = c["positions"], c["tris"]
            fn = np.cross(p[t[:, 1]] - p[t[:, 0]], p[t[:, 2]] - p[t[:, 0]])
            ok = np.linalg.norm(fn, axis=1) > 1e-9
            agree += int(((fn[ok] * c["normals"][t[:, 0]][ok]).sum(1) > 0).sum())
            tot += int(ok.sum())
        self.assertGreater(agree / tot, 0.99)


@unittest.skipUnless(MIDSHIP, "no midship.map")
class Midship(unittest.TestCase):
    def test_loads_and_starts_fall_in_leaves(self):
        mp = h2bsp.open_map("midship.map")
        b = h2bsp.Bsp(mp, 0)
        so = mp.off(next(t for t in mp.tags if t[0] == "scnr")[2])
        n, o = mp.block(so, 0x100)
        self.assertEqual(n, 48)
        self.assertTrue(all(h2bsp.point_leaf(b.collision, struct.unpack_from("<3f", mp.m, o + 0x34 * i)) >= 0 for i in range(n)))


if __name__ == "__main__":
    unittest.main()
