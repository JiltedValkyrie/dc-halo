"""tools/assets/convert_h2bsp.py (H2b P2): a Halo 2 multiplayer BSP into DCBS render chunks through convert_bsp.py's back end. Halo: DCE departure.
Skips without her lockout.map (export/h2/maps or DCE_H2_MAPS)."""
import struct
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
import h2_shader_roles as roles  # noqa: E402
from tools.mapeditor.formats import read_dcb, dcb_triangles  # noqa: E402

LOCKOUT = h2bsp.h2map.find_map("lockout.map")


@unittest.skipUnless(LOCKOUT, "no lockout.map")
class Lockout(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.mp = h2bsp.open_map("lockout.map")
        cls.b = h2bsp.Bsp(cls.mp, 0)
        cls.blob, cls.owners, cls.cones, cls.meta, _, cls.tex = c2.convert(cls.b, cls.mp)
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

    def test_textures_are_in_the_pak_the_materials_name(self):
        pak = self.tex
        self.assertEqual(pak[:4], b"DCBM")
        count = struct.unpack_from("<I", pak, 4)[0]
        self.assertEqual(count, self.meta["textures"])
        ids = {struct.unpack_from("<I", pak, 8 + 32 * i)[0] for i in range(count)}
        for i in range(count):
            tag, off, size = struct.unpack_from("<III", pak, 8 + 32 * i)
            self.assertLessEqual(off + size, len(pak))
        used = {m["tag"] for m in self.meta["materials"] if m["tag"] is not None}
        self.assertTrue(used and used <= ids)
        self.assertTrue(all(c["base"] is None or c["tag"] is not None for c in self.meta["h2_materials"]))   # every base bitmap decoded

    def shader(self, short):
        return next(s for s in self.b.shaders if s.split(chr(92))[-1] == short)

    def test_roles_find_the_base_map(self):
        self.assertEqual(roles.role(self.mp, self.shader("tech_panels"))["base"].split(chr(92))[-1], "tech_panels")
        self.assertEqual(roles.role(self.mp, self.shader("floor_grate"))["kind"], roles.TEST)
        self.assertFalse(any(r["guessed"] for r in self.meta["h2_materials"]))   # every Lockout template is in the table

    def test_vertex_colour_is_the_baked_light(self):
        a = np.asarray(self.dcb.vertices["argb"], np.uint32)
        rgb = np.stack([(a >> 16) & 255, (a >> 8) & 255, a & 255], 1)
        self.assertTrue((a >> 24 == 255).all())
        self.assertLess(rgb.mean(), 140)          # not the white of P2
        self.assertGreater(rgb.std(), 20)         # and it varies
        self.assertEqual(self.meta["instances_lit"], {"page": 49, "bucket": 26, "fallback": 0})   # every Lockout instance has a light source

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


class RoleTable(unittest.TestCase):
    def test_guess_skips_stock_bumps_and_masks(self):
        self.assertEqual(roles.guess_base(["default_vector", "foo_bump", "linear_corner_fade", "rock_dif", "x_mask"]), 3)
        self.assertIsNone(roles.guess_base(["default_2d", "color_black", "smooth"]))

    def test_table_rows_are_well_formed(self):
        for tpl, row in roles.ROLES.items():
            self.assertIn(row.get("kind", 0), (0, 1, 2, 3), tpl)
            self.assertTrue(row["base"] is None or row["base"] >= 0, tpl)
