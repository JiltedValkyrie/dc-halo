"""tools/assets/convert_h2bsp.py (H2b P2): a Halo 2 multiplayer BSP into DCBS render chunks through convert_bsp.py's back end. Halo: DCE departure.
Skips without her lockout.map (export/h2/maps or DCE_H2_MAPS)."""
import sys
import tempfile
import unittest
from pathlib import Path

import numpy as np

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))
sys.path.insert(0, str(ROOT / "tools/assets"))
import h2bsp  # noqa: E402
import convert_h2bsp as c2  # noqa: E402
from tools.mapeditor.formats import read_dcb, dcb_triangles  # noqa: E402

LOCKOUT = h2bsp.h2map.find_map("lockout.map")


@unittest.skipUnless(LOCKOUT, "no lockout.map")
class Lockout(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.mp = h2bsp.open_map("lockout.map")
        cls.b = h2bsp.Bsp(cls.mp, 0)
        cls.blob, cls.owners, cls.cones, cls.meta, _ = c2.convert(cls.b, cls.mp)
        cls.tmp = tempfile.TemporaryDirectory()
        cls.path = Path(cls.tmp.name) / "lockout.dcb"
        cls.path.write_bytes(cls.blob)
        cls.dcb = read_dcb(str(cls.path))

    @classmethod
    def tearDownClass(cls):
        cls.tmp.cleanup()

    def test_every_triangle_survives_the_strips(self):
        idx, _start, count = dcb_triangles(self.dcb)
        self.assertEqual(len(idx) // 3, 14463)
        self.assertEqual(int(count.sum()), 14463)
        self.assertLess(int(idx.max()), len(self.dcb.vertices))

    def test_header_and_tables_agree(self):
        d = self.dcb
        self.assertEqual((d.version, len(d.clusters), len(self.owners), len(self.cones)), (6, 16, len(d.chunks), len(d.chunks)))
        self.assertEqual(int(d.clusters[:, 1].sum()), len(d.chunks))   # chunk_count per cluster covers every chunk
        self.assertTrue((d.chunks["vertex_count"] <= 65535).all())
        self.assertEqual(int(d.chunks["vertex_count"].sum()), len(d.vertices))

    def test_winding_came_from_the_stored_normals(self):
        self.assertEqual(sum(m["wind"][1] for m in self.meta["materials"]), 0)   # no triangle needed turning round
        self.assertEqual(sum(m["wind"][2] for m in self.meta["materials"]), 0)   # none had a normal too weak to tell the front

    def test_instances_land_in_a_real_cluster(self):
        homes = self.meta["instance_homes"]
        self.assertEqual(len(homes), 75)
        self.assertTrue(all(0 <= c < 16 for c in homes.values()))
        self.assertLess(self.meta["instance_nearest_box_fallback"], 10)

    def test_leaf_cluster_map_matches_the_render_clusters(self):
        """A vertex pushed 0.05 wu along its stored normal lands in its own cluster in about 60 % of samples (the rest: solid or the next cluster)."""
        ok = tot = 0
        for ci, c in enumerate(self.b.clusters):
            if c["positions"] is None:
                continue
            for i in range(0, len(c["positions"]), max(1, len(c["positions"]) // 200)):
                ok += h2bsp.point_cluster(self.b, c["positions"][i] + 0.05 * c["normals"][i]) == ci
                tot += 1
        self.assertGreater(ok / tot, 0.55)


if __name__ == "__main__":
    unittest.main()
