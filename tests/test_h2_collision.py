"""tools/assets/h2_collision.py (H2b P4): the Halo 2 collision bsp widened to the Halo CE layout, the placed instances merged into the tree, and the .dcc / .dcm
the port's own writers make of it. Halo: DCE departure. The Lockout parts skip without her lockout.map (export/h2/maps or DCE_H2_MAPS)."""
import struct
import sys
import tempfile
import unittest
from pathlib import Path

import numpy as np

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools/assets"))
import collision_features as cf  # noqa: E402
import convert_collision as cc  # noqa: E402
import convert_h2bsp as c2  # noqa: E402
import h2_collision as hc  # noqa: E402
import h2bsp  # noqa: E402

LOCKOUT = h2bsp.h2map.find_map("lockout.map")


class PolyClip(unittest.TestCase):
    def test_half_space_cuts_a_box_in_two(self):
        box = hc.Poly.box(np.zeros(3), np.ones(3))
        n = np.array([1.0, 0, 0])
        front, back = box.clip(n, 0.5, 1), box.clip(n, 0.5, -1)
        self.assertAlmostEqual(front.v[:, 0].min(), 0.5)
        self.assertAlmostEqual(back.v[:, 0].max(), 0.5)
        self.assertAlmostEqual(front.v[:, 0].max(), 1.0)

    def test_a_plane_that_misses_or_only_touches_leaves_nothing_or_all(self):
        box = hc.Poly.box(np.zeros(3), np.ones(3))
        n = np.array([0.0, 0, 1.0])
        self.assertIs(box.clip(n, -1.0, 1), box)        # all in front: the box itself
        self.assertIsNone(box.clip(n, -1.0, -1))        # nothing behind
        self.assertIsNone(box.clip(n, 1.0, 1))          # the plane only touches the top face: no volume in front

    def test_a_slanted_cut_makes_a_cap(self):
        box = hc.Poly.box(np.zeros(3), np.ones(3))
        n = np.array([1.0, 1.0, 0]) / np.sqrt(2)
        half = box.clip(n, 1 / np.sqrt(2), 1)
        self.assertGreater(len(half.faces), 4)
        self.assertTrue(((half.v @ n - 1 / np.sqrt(2)) >= -1e-7).all())


class Widening(unittest.TestCase):
    def test_child_and_plane_codes(self):
        self.assertEqual(hc._child24(-1), hc.NONE32)                 # 0xFFFFFF: solid
        self.assertEqual(hc._child24(-0x800000 + 5), hc.LEAF | 5)    # bit 23 set: leaf 5
        self.assertEqual(hc._child24(7), 7)
        self.assertEqual(hc._plane(-0x8000 + 3), hc.LEAF | 3)        # bit 15: the plane flipped
        self.assertEqual(hc._plane(3), 3)
        self.assertEqual(hc._child16(-0x8000 + 9), hc.LEAF | 9)


@unittest.skipUnless(LOCKOUT, "no lockout.map")
class Lockout(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.mp = h2bsp.open_map("lockout.map")
        cls.b = h2bsp.Bsp(cls.mp, 0)
        cls.level = hc.level_tables(cls.b)
        cls.merged, cls.stats = hc.merged_tables(cls.b)

    def test_widened_level_agrees_with_the_h2_walk(self):
        rng = np.random.default_rng(3)
        v = self.b.collision["verts"]
        for p in rng.uniform(v.min(0), v.max(0), (400, 3)):
            self.assertEqual(hc.solid(self.level, p), h2bsp.point_leaf(self.b.collision, p) < 0)

    def test_merged_tree_is_the_union_of_level_and_instances(self):
        rng = np.random.default_rng(5)
        defs, bad, tot = {}, 0, 0
        for inst in self.b.instances:
            d = defs.setdefault(inst["definition"], hc.definition_tables(self.b, inst["definition"]))
            if not d["vert"]:
                continue
            V = np.array([x[:3] for x in d["vert"]])
            for _ in range(40):
                pl = rng.uniform(V.min(0) - 0.3, V.max(0) + 0.3)
                pw = inst["position"] + inst["scale"] * (pl @ inst["R"])
                if not hc.solid(self.level, pw) and not hc.solid(d, pl):
                    # outside both: the merged tree is empty unless a NEIGHBOUR instance holds the point (not tested here), so count only
                    tot += 1
                    bad += hc.solid(self.merged, pw)
                else:
                    tot += 1
                    bad += not hc.solid(self.merged, pw)
        self.assertLess(bad / tot, 0.02)   # 4 of 15000 on the full sweep (neighbouring instances and boundary points)

    def test_instance_solids_are_in(self):
        inst = self.b.instances[0]
        d = hc.definition_tables(self.b, inst["definition"])
        V = np.array([x[:3] for x in d["vert"]])
        pl = V.mean(0)
        if hc.solid(d, pl):
            self.assertTrue(hc.solid(self.merged, inst["position"] + inst["scale"] * (pl @ inst["R"])))

    def test_files_load_with_the_ports_own_readers(self):
        dcc, dcm, rep = c2.collision_files(self.b)
        self.assertEqual(dcc[:4], b"DCCB")
        self.assertEqual(struct.unpack_from("<I", dcc, 4)[0], 4)
        d = cf.Dcm(dcm)
        self.assertEqual(d.nl, rep["leaves"])
        # every leaf list decodes to the model's
        bsp = cf.Bsp(hc.pack(self.merged), 0)
        model = cf.build_model(bsp)
        for li in range(0, d.nl, 37):
            self.assertEqual(d.leaf(li), model.leaf_lists[li])
        self.assertEqual(rep["merge"]["instances"], 75)

    def test_arena_bake_reads_the_dcc(self):
        import arena_bake
        dcc, _dcm, _rep = c2.collision_files(self.b, False)
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / "lockout.dcc"
            path.write_bytes(dcc)
            coll = arena_bake.Coll(path)
            rng = np.random.default_rng(1)
            v = self.b.collision["verts"]
            for p in rng.uniform(v.min(0), v.max(0), (200, 3)):
                self.assertEqual(coll.solid(p), h2bsp.point_leaf(self.b.collision, p) < 0)

    def test_lockout_arena_bake(self):
        """tools/assets/arena_bake.py --h2: starts, ring and spawns baked over Lockout's own collision (the ARENA row index is the caller's)."""
        import arena_bake
        with tempfile.TemporaryDirectory() as tmp:
            c2.main(["lockout.map", "--out", tmp, "--no-textures"])
            results = arena_bake.h2_rows(tmp, ["c40"], 12)
            (row, r), = results
            self.assertEqual((row["map"], row["bsp"], row["pick"], row["name"]), ("c40", "lockout", 12, "LOCKOUT"))
            self.assertEqual(len(r["starts"][:arena_bake.STARTS]), arena_bake.STARTS)
            self.assertGreater(len(r["spawns"]), 10)
            coll = arena_bake.Coll(Path(tmp) / "lockout.dcc")
            for x, y, z, *_ in r["starts"] + r["spawns"]:
                self.assertFalse(coll.solid((x, y, z + 0.3)))     # standing room
                self.assertTrue(coll.solid((x, y, z - 0.05)))     # and a floor under it
            text = arena_bake.emit(results)
            self.assertIn('"lockout", {', text)
            self.assertIn('"LOCKOUT", 12,', text)


ZANZIBAR = h2bsp.h2map.find_map("zanzibar.map")


@unittest.skipUnless(h2bsp.h2map.find_map("midship.map"), "needs midship.map")
class MidshipFloorsListed(unittest.TestCase):
    """Her b3 boot (fell through Zanzibar's beach): a merged leaf lost the level floors outside the instance's box. Every floor the source stops a ray on
    is listed in the converted leaf over it (h2_collision_check.py; one Halo 2 seam of its own allowed)."""
    def test_no_fall_through(self):
        import h2_collision_check as chk
        r = chk.check("midship.map", 1.0, 0, walls=False)
        self.assertLessEqual(len(r["floor_miss"]), 1)


@unittest.skipUnless(ZANZIBAR, "no zanzibar.map")
class ZanzibarObjectCollision(unittest.TestCase):
    """H2b P9: the placed scenery and crates' own collision models, merged into the level tree like the instances."""
    @classmethod
    def setUpClass(cls):
        cls.mp = h2bsp.open_map("zanzibar.map")
        cls.b = h2bsp.Bsp(cls.mp, 0)
        cls.extra = c2.object_collision(cls.mp)
        cls.level = hc.level_tables(cls.b)
        cls.merged, cls.stats = hc.merged_tables(cls.b, False, cls.extra)

    def test_solids_found(self):
        self.assertGreater(len(self.extra), 60)                       # 79 of the 36 + 61 placements (some models have several bsps, some none)
        self.assertEqual(sum(1 for t, *_ in self.extra if not t["n3"]), 0)

    def test_machines_are_left_out(self):
        placed = {p["tag"] for p in c2.h2o.placements(self.mp) if p["kind"] == "machine"}
        self.assertTrue(placed)
        self.assertEqual(len(c2.object_collision(self.mp)), len(self.extra))   # the default kinds are scenery and crates; a machine's parts have collision in their own nodes
        tags = {p["tag"] for p in c2.h2o.placements(self.mp) if p["kind"] in ("scenery", "crate")}
        self.assertFalse(placed & tags)

    def test_merged_tree_is_the_union_of_level_and_objects(self):
        rng = np.random.default_rng(9)
        bad = tot = 0
        boxes = []
        for tables, scale, R, P in self.extra:
            V = np.array([v[:3] for v in tables["vert"]])
            W = P + scale * (V @ R)
            boxes.append((W.min(0) - 0.2, W.max(0) + 0.2, tables, scale, R, P))

        def expected(pw):
            if hc.solid(self.level, pw):
                return True
            for lo, hi, tables, scale, R, P in boxes:
                if (pw >= lo).all() and (pw <= hi).all() and hc.solid(tables, ((pw - P) / scale) @ R.T):
                    return True
            return False
        for lo, hi, *_ in boxes[::2]:
            for _ in range(60):
                pw = rng.uniform(lo, hi)
                tot += 1
                bad += expected(pw) != hc.solid(self.merged, pw)
        self.assertLess(bad / tot, 0.02)

    def test_files_encode(self):
        dcc, dcm, rep = c2.collision_files(self.b, False, b"", self.extra)
        self.assertEqual(rep["objects_merged"], len(self.extra))
        self.assertEqual(dcc[:4], b"DCCB")
        self.assertEqual(cf.Dcm(dcm).nl, rep["leaves"])


if __name__ == "__main__":
    unittest.main()
