"""A placement belongs to a BSP by OpenCE's rule: a render cluster holds it and a leaf of the structure bsp's bsp3d holds it
(objects/object_types.c object_types_place_objects, physics/bsp3d.c bsp3d_test_point). Before, a cluster box alone decided and x10hangar's
big cluster box (it overlaps a10a-g in space) took 370 rows, about 200 of them corridor doors and props lying in the hangar's floor."""
import json
from pathlib import Path
import struct
import sys
import unittest

import numpy as np

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools/assets"))
import convert_placements as cpl  # noqa: E402


def slab_tree():
    """One plane z = 1: below it solid, above it a leaf. nodes: plane, back (solid), front (leaf 0)."""
    nodes = np.array([[0, 0xFFFFFFFF, 0x80000000]], np.uint32)
    planes = np.array([[0, 0, 1, 1]], np.float32)
    return nodes, planes


def record(index, pos, kind="machine", flags=0):
    return {"id": f"{kind}:{index}", "kind": kind, "kind_id": 5, "model_tag": 7, "pos": pos, "rot": [0, 0, 0], "pl_disabled": False,
            "pl_representation": 0, "pl_lod": 0, "pl_cull": 0, "bsps": [], "in_campaign": False}


class LeafTests(unittest.TestCase):
    def test_point_in_leaf_walks_the_plane(self):
        tree = slab_tree()
        self.assertTrue(cpl.point_in_leaf(tree, (0, 0, 2)))
        self.assertTrue(cpl.point_in_leaf(tree, (0, 0, 1)))    # on the plane is the front side, as plane3d_distance_to_point >= 0
        self.assertFalse(cpl.point_in_leaf(tree, (0, 0, 0.5)))

    def test_bounding_offset_probe_keeps_a_sunk_floor_object(self):
        tree = slab_tree()
        self.assertTrue(cpl.on_bsp(tree, (0, 0, 0.8)))         # position in solid, 0.3 above it is a leaf
        self.assertFalse(cpl.on_bsp(tree, (0, 0, 0.5)))

    def test_box_and_leaf_both_decide(self):
        box = (np.array([[-1, -1, -1]], np.float32), np.array([[1, 1, 5]], np.float32))
        open_space = (np.array([[0, 0xFFFFFFFF, 0x80000000]], np.uint32), np.array([[0, 0, 1, -100]], np.float32))   # a leaf everywhere above z = -100
        recs = [record(0, [0, 0, 2]), record(1, [0, 0, 0.2]), record(2, [9, 9, 2])]
        out = cpl.build_pl(recs, {"here": box}, {"here": slab_tree(), "other": open_space})
        self.assertEqual(len(out["here"]), 1)                  # row 1 is under the floor (another BSP holds it), row 2 outside the cluster box
        self.assertEqual([r["bsps"] for r in recs], [["here"], [], []])

    def test_without_trees_the_boxes_decide_as_before(self):
        box = (np.array([[-1, -1, -1]], np.float32), np.array([[1, 1, 5]], np.float32))
        recs = [record(0, [0, 0, 2]), record(1, [0, 0, 0.2])]
        self.assertEqual(len(cpl.build_pl(recs, {"here": box})["here"]), 2)

    def test_a_row_no_tree_holds_is_junk_in_a_cutscene_set(self):
        box = (np.array([[-1, -1, -1]], np.float32), np.array([[1, 1, 5]], np.float32))
        recs = [record(0, [0, 0, 0.2])]
        out = cpl.build_pl(recs, {"x10hangar": box, "a10a": box}, {"x10hangar": slab_tree(), "a10a": slab_tree()})
        self.assertEqual((len(out["x10hangar"]), len(out["a10a"])), (0, 1))


class RealA10Tests(unittest.TestCase):
    def setUp(self):
        self.path = ROOT / "assets_build/a10/placements.json"
        if not self.path.is_file() or not (ROOT / "assets_build/a10/bsp/x10hangar.dcc").is_file():
            self.skipTest("a10 placements and collision are not built")

    def test_scenery_leaf_membership_matches_the_stored_flags(self):
        records = json.loads(self.path.read_text())
        names = ["a10a", "a10b", "a10c", "a10d", "a10e", "a10f", "a10g", "a10_space", "x10hangar"]
        trees = {n: cpl.load_collision_tree(ROOT / f"assets_build/a10/bsp/{n}.dcc") for n in names}
        scenery = [r for r in records if r["on_bsp_flags"] is not None and r["model_tag"] is not None]
        same = 0
        for r in scenery:
            stored = {names[i] for i in range(9) if r["on_bsp_flags"] >> i & 1}
            same += stored == {n for n in names if cpl.on_bsp(trees[n], r["pos"])}
        self.assertGreaterEqual(same / len(scenery), 0.98)     # 271 of 273 on the shipped scenario

    def test_the_hangar_holds_its_own_rows_only(self):
        d = (ROOT / "assets_build/a10/bsp/x10hangar.pl").read_bytes()
        self.assertEqual(d[:4], b"DCPL")
        count = struct.unpack_from("<I", d, 4)[0]
        self.assertLess(count, 150)                            # 370 before: the corridors' rows lay in its box
        records = json.loads(self.path.read_text())
        machines = [r for r in records if r["kind"] == "machine" and "x10hangar" in r["bsps"]]
        self.assertLess(len(machines), 30)                     # 105 before
        self.assertFalse([r for r in records if "x10hangar" in r["bsps"] and r["bsps"] == ["x10hangar"] and r["kind"] == "machine"
                          and r["pos"][2] < 0.5 and not r["not_automatic"]])   # nothing buried in the hangar floor (z 0.65 to 0.85)


if __name__ == "__main__":
    unittest.main()
