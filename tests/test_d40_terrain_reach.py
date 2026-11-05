"""F-D40-TERRAIN-REACH (Lead ruling 2026-11-05): d40_terrain is one cluster whose union box is 1400 x 1508 x 447 wu, so the vehicle census put every machine and free sentinel loop
of the map "in terrain". On d40 a placement held by more than one BSP now keeps the BSPs whose nearest render chunk AABB is within the loop's reach (+ SEAM_REACH).
Run: python -m unittest tests.test_d40_terrain_reach"""
import importlib.util
import json
import struct
import sys
import tempfile
import unittest
from pathlib import Path

import numpy as np

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tools" / "assets"))
sys.path.insert(0, str(ROOT / "tools" / "audio"))


def load(name):
    spec = importlib.util.spec_from_file_location(name, ROOT / "tools/assets" / f"{name}.py")
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


va = load("vehicle_audio")


def aabb(*boxes):
    return np.array([b[0] for b in boxes], dtype=np.float64), np.array([b[1] for b in boxes], dtype=np.float64)


NEAR = aabb(((0, 0, 0), (10, 10, 10)))
FAR = aabb(((100, 0, 0), (110, 10, 10)))
TWO = aabb(((0, 0, 0), (10, 10, 10)), ((100, 0, 0), (110, 10, 10)))   # an area of two chunks: the nearest counts


class ChunkMath(unittest.TestCase):
    def test_distance_to_the_nearest_chunk_aabb(self):
        self.assertEqual(va.chunk_distance(NEAR, (5, 5, 5)), 0.0)    # inside
        self.assertEqual(va.chunk_distance(NEAR, (15, 5, 5)), 5.0)   # one axis
        self.assertAlmostEqual(va.chunk_distance(NEAR, (13, 14, 5)), 5.0)   # 3-4-5 off the edge
        self.assertEqual(va.chunk_distance(TWO, (95, 5, 5)), 5.0)    # the second chunk is the nearest
        self.assertEqual(va.chunk_distance((np.zeros((0, 3)), np.zeros((0, 3))), (1, 2, 3)), 0.0)   # no chunks: always reachable

    def test_chunk_aabbs_reads_the_dcbs_records(self):
        rec = np.dtype([("h", "<u2", 2), ("i", "<u4", 4), ("lo", "<f4", 3), ("hi", "<f4", 3), ("p", "<u4")])
        self.assertEqual(rec.itemsize, 48)
        recs = np.zeros(2, dtype=rec)
        recs["lo"] = [(1, 2, 3), (-5, -6, -7)]
        recs["hi"] = [(4, 5, 6), (8, 9, 10)]
        # the record count sits at 16, the record offset at 72: the records follow a 76 byte header
        head = bytearray(76)
        struct.pack_into("<I", head, 16, 2)
        struct.pack_into("<I", head, 72, 76)
        with tempfile.TemporaryDirectory() as d:
            p = Path(d) / "x.dcb"
            p.write_bytes(bytes(head) + recs.tobytes())
            lo, hi = va.chunk_aabbs(p)
        self.assertEqual(lo.tolist(), [[1, 2, 3], [-5, -6, -7]])
        self.assertEqual(hi.tolist(), [[4, 5, 6], [8, 9, 10]])
        self.assertEqual(lo.dtype, np.float64)


class TrimRule(unittest.TestCase):
    def test_a_far_area_is_dropped_a_near_one_kept(self):
        aabbs = {"terrain": FAR, "a": NEAR}
        self.assertEqual(va.trim_areas([((5, 5, 5), {"terrain", "a"})], aabbs, 8.0), {"a"})

    def test_the_reach_is_inclusive(self):
        aabbs = {"terrain": NEAR, "a": FAR}
        self.assertEqual(va.trim_areas([((18, 5, 5), {"terrain", "a"})], aabbs, 8.0), {"terrain"})        # 8 wu from NEAR: kept
        self.assertEqual(va.trim_areas([((18.5, 5, 5), {"terrain", "a"})], aabbs, 8.0), {"terrain", "a"})   # 8.5 from NEAR and 81.5 from FAR: none in reach, the set stays

    def test_the_distance_counts_the_z_axis(self):
        up = aabb(((0, 0, 25), (10, 10, 35)))   # directly over NEAR: 20 wu up, no offset in x or y
        self.assertEqual(va.chunk_distance(NEAR, (5, 5, 30)), 20.0)
        self.assertEqual(va.trim_areas([((5, 5, 30), {"terrain", "a"})], {"terrain": NEAR, "a": up}, 8.0), {"a"})   # a mutant that drops z keeps terrain too

    def test_a_placement_held_by_one_area_is_never_trimmed(self):
        self.assertEqual(va.trim_areas([((500, 500, 500), {"terrain"})], {"terrain": NEAR}, 5.0), {"terrain"})

    def test_a_placement_without_a_position_is_never_trimmed(self):
        self.assertEqual(va.trim_areas([(None, {"terrain", "a"})], {"terrain": FAR, "a": NEAR}, 1.0), {"terrain", "a"})

    def test_an_area_without_chunk_data_is_kept(self):
        self.assertEqual(va.trim_areas([((5, 5, 5), {"space", "a"})], {"a": NEAR}, 1.0), {"space", "a"})

    def test_when_no_area_is_within_reach_the_whole_set_stays(self):
        aabbs = {"terrain": FAR, "a": FAR}
        self.assertEqual(va.trim_areas([((5, 5, 5), {"terrain", "a"})], aabbs, 8.0), {"terrain", "a"})

    def test_the_union_over_the_placements_keeps_an_area_one_placement_reaches(self):
        aabbs = {"terrain": NEAR, "a": FAR}
        held = [((200, 5, 5), {"terrain", "a"}),   # 90 from FAR... and 190 from NEAR: nothing in reach, both kept
                ((105, 5, 5), {"terrain", "a"})]   # inside FAR: terrain dropped
        self.assertEqual(va.trim_areas(held, aabbs, 8.0), {"terrain", "a"})
        self.assertEqual(va.trim_areas(held[1:], aabbs, 8.0), {"a"})
        self.assertEqual(va.trim_areas([((5, 5, 5), {"terrain", "a"})] + held[1:], aabbs, 8.0), {"terrain", "a"})   # one placement near terrain keeps it

    def test_the_map_list_and_the_default(self):
        self.assertEqual(va.REACH_TRIM_MAPS, ("d40",))
        source = (ROOT / "tools/assets/vehicle_audio.py").read_text(encoding="utf-8")
        self.assertIn("def machine_census(m, name, index, boxes, aabbs=None):", source)
        self.assertIn("def actor_census(m, name, index, boxes, aabbs=None):", source)
        self.assertIn("aabbs = {} if name in REACH_TRIM_MAPS else None", source)
        self.assertEqual(source.count("aabbs is not None"), 3)   # the two census att rows and the chunk loading in build()
        self.assertEqual(source.count("snds[att[\"track\"][\"snd\"]][\"max_dist\"] + SEAM_REACH"), 2)   # both census add the seam margin to the loop reach


class D40RealData(unittest.TestCase):
    """The shipped d40 census against its own converted BSPs (skipped without assets_build/d40)."""
    @classmethod
    def setUpClass(cls):
        cls.base = ROOT / "assets_build" / "d40"
        if not (cls.base / "bsp" / "bsp_index.json").exists():
            raise unittest.SkipTest("no assets_build/d40")
        try:
            import halotags as ht
            import sfx_areas as sa
            cls.m = ht.load_map("d40")
        except Exception as e:   # no tag data on this machine
            raise unittest.SkipTest(f"no d40 tags: {e}")
        scn = cls.m.find("scnr")[0].node
        cls.index = json.loads((cls.base / "bsp" / "bsp_index.json").read_text(encoding="utf-8"))
        cls.boxes, cls.aabbs = [], {}
        for e in scn["structure bsps"]:
            short = e["structure bsp"].path.split("\\")[-1]
            path = cls.base / "bsp" / f"{short}.dcb"
            cls.boxes.append(sa.chunk_boxes(path) if path.exists() else None)
            if path.exists():
                cls.aabbs[short] = va.chunk_aabbs(path)

    def bsps(self, census):
        return {a["track"]["snd_path"].split("\\")[-1]: a["bsps"] for a in census["atts"] if a["track"]}

    def test_the_door_and_sentinel_loops_leave_the_terrain_and_the_long_ones_stay(self):
        mc = va.machine_census(self.m, "d40", self.index, self.boxes, self.aabbs)
        ac = va.actor_census(self.m, "d40", self.index, self.boxes, self.aabbs)
        got = {**self.bsps(mc), **self.bsps(ac)}
        for loop in ("blast_loop", "airlock_loop", "klaxonlp", "sent_laser_loop", "sent_engine"):
            self.assertNotIn("d40_terrain", got[loop], loop)
            self.assertTrue(got[loop], loop)
        for loop in ("oven_door_loop", "c10elevator_loop"):   # their reach touches the terrain geometry: unproven, kept
            self.assertIn("d40_terrain", got[loop], loop)

    def test_without_aabbs_the_census_is_unchanged(self):
        mc = va.machine_census(self.m, "d40", self.index, self.boxes)
        self.assertEqual(mc, va.machine_census(self.m, "d40", self.index, self.boxes, None))
        self.assertIn("d40_terrain", self.bsps(mc)["blast_loop"])


if __name__ == "__main__":
    unittest.main()
