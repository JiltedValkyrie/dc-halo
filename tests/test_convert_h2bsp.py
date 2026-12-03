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


import h2_objects as h2o  # noqa: E402


class ObjectOrientation(unittest.TestCase):
    def test_yaw_turns_forward_about_up(self):
        R = h2o.euler_rotation(np.pi / 2, 0.0, 0.0)   # OpenCE: yaw positive to the left
        np.testing.assert_allclose(R[0], [0, 1, 0], atol=1e-9)    # forward -> +y
        np.testing.assert_allclose(R[1], [-1, 0, 0], atol=1e-9)   # left -> -x
        np.testing.assert_allclose(R[2], [0, 0, 1], atol=1e-9)

    def test_rows_stay_orthonormal(self):
        R = h2o.euler_rotation(0.7, -0.4, 1.1)
        np.testing.assert_allclose(R @ R.T, np.eye(3), atol=1e-9)
        self.assertAlmostEqual(float(np.linalg.det(R)), 1.0)

    def test_pitch_up_lifts_the_nose(self):
        self.assertGreater(h2o.euler_rotation(0.0, 0.5, 0.0)[0][2], 0.0)


@unittest.skipUnless(LOCKOUT, "no lockout.map")
class LockoutObjects(unittest.TestCase):
    def test_placements_and_meshes(self):
        mp = h2bsp.open_map("lockout.map")
        pl = h2o.placements(mp)
        self.assertEqual({k: sum(1 for p in pl if p["kind"] == k) for k in ("scenery", "machine", "crate")}, {"scenery": 5, "machine": 0, "crate": 15})
        for p in pl:
            name = h2o.model_name(mp, p["tag"])
            self.assertTrue(name, p["tag"])
            try:
                m = h2o.model_mesh(mp, name)
            except h2o.h2map.H2Error:
                continue   # the lift tube's vertex format is not read (reported by the converter, not fatal)
            self.assertTrue(len(m["tris"]) and int(m["tris"].max()) < len(m["positions"]))

    def test_objects_join_the_dcb(self):
        mp = h2bsp.open_map("lockout.map")
        b = h2bsp.Bsp(mp, 0)
        plain = c2.convert(b, mp)[3]
        withobj = c2.convert(b, mp, objects=True)[3]
        self.assertGreater(withobj["triangles"], plain["triangles"])
        self.assertEqual(withobj["objects"]["placed"].get("crate"), 14)   # the 15th, the lift tube, has a vertex format that is not read
        self.assertEqual(len(withobj["objects"]["unreadable"]), 1)
        self.assertEqual(plain["triangles"], 14463)


ZANZIBAR = h2bsp.h2map.find_map("zanzibar.map")


@unittest.skipUnless(ZANZIBAR, "no zanzibar.map")
class ZanzibarObjects(unittest.TestCase):
    def test_every_placement_resolves_and_the_machines_read(self):
        mp = h2bsp.open_map("zanzibar.map")
        pl = h2o.placements(mp)
        self.assertEqual({k: sum(1 for p in pl if p["kind"] == k) for k in ("scenery", "machine", "crate")}, {"scenery": 36, "machine": 6, "crate": 61})
        names = {p["tag"]: h2o.model_name(mp, p["tag"]) for p in pl}
        self.assertTrue(all(names.values()))
        wheel = next(n for n in names.values() if n.endswith("big_wheel" + chr(92) + "big_wheel"))
        self.assertEqual(len(h2o.model_mesh(mp, wheel)["tris"]), 552)   # a triangle-list model (part flag 8): the strip reading missed it

    def test_objects_rest_on_the_floor(self):
        import h2_collision as hc
        mp = h2bsp.open_map("zanzibar.map")
        b = h2bsp.Bsp(mp, 0)
        level = hc.level_tables(b)
        near, total = 0, 0
        for p in h2o.placements(mp)[:40]:
            m = h2o.model_mesh(mp, h2o.model_name(mp, p["tag"]))
            if not len(m["tris"]):
                continue
            low = (p["position"] + p["scale"] * (m["positions"] @ p["R"]))[:, 2].min()
            x, y, z = p["position"]
            zz, prev = z + 1.0, hc.solid(level, (x, y, z + 1.0))
            floor = None
            while zz > z - 8 and floor is None:
                zz -= 0.05
                s = hc.solid(level, (x, y, zz))
                floor, prev = (zz if s and not prev else None), s
            if floor is not None:
                total += 1
                near += abs(low - floor) < 0.3
        self.assertGreater(near / total, 0.6)   # 76 of 101 on the full set; the rest hang or are mounted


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
            self.assertTrue("alpha" not in row or row.get("kind") == roles.TEST, tpl)   # #163: only an alpha test takes a cut-out bump


@unittest.skipUnless(ZANZIBAR, "no zanzibar.map")
class ZanzibarFoliageCutout(unittest.TestCase):
    """#163: palm_frond_a_dif and treefol are DXT1 with no punch-through; the cut-out comes from the bump (index 255 outside the leaf) -> 1555."""

    def test_fronds_and_tree_get_the_bump_cutout(self):
        import convert_bitmaps as cbm
        mp = h2bsp.open_map("zanzibar.map")
        for short, cut in (("palm_frond_a", 0.57), ("treefol", 0.68)):
            sh = next(s for s in h2bsp.Bsp(mp, 0).shaders if s and s.split(chr(92))[-1] == short)
            r = roles.role(mp, sh)
            self.assertEqual((r["kind"], r["alpha"].split(chr(92))[-1]), (roles.TEST, short + "_bump"))
            self.assertEqual(c2.texture_entry(mp, r["base"], r["kind"], c2.TEXTURE_LIMIT)[3], cbm.FMT_565)   # without the bump: no alpha at all
            ow, oh, side, fmt, flags, mips, blob = c2.texture_entry(mp, r["base"], r["kind"], c2.TEXTURE_LIMIT, r["alpha"])
            self.assertEqual(fmt, cbm.FMT_1555)
            mask = c2.bump_cutout(mp, r["alpha"], (ow, oh))
            self.assertAlmostEqual(float((np.asarray(mask) == 0).mean()), cut, delta=0.02)


@unittest.skipUnless(ZANZIBAR, "no zanzibar.map")
class ZanzibarHires(unittest.TestCase):
    """#101 (her go 2026-11-08): Zanzibar's 16 biggest base maps allow 256 px and 8 terrain bases get a detail map. Pinned in bytes (VRAM, KB per step)."""

    @classmethod
    def setUpClass(cls):
        cls.mp = h2bsp.open_map("zanzibar.map")
        cls.b = h2bsp.Bsp(cls.mp, 0)

    def table(self, hires, detail):
        saved = c2.H2_HIRES.get("zanzibar"), c2.H2_DETAIL.get("zanzibar")
        c2.H2_HIRES["zanzibar"], c2.H2_DETAIL["zanzibar"] = hires, detail
        try:
            details = {}
            _t, entries, _r = c2.material_table(self.b, self.mp, c2.TEXTURE_LIMIT, c2.TAG_BASES["zanzibar"], None, details)
        finally:
            c2.H2_HIRES["zanzibar"], c2.H2_DETAIL["zanzibar"] = saved
        return entries, details

    def test_every_listed_name_is_a_base_or_detail_of_the_map(self):
        leaves = set()
        bitmaps = set()
        for sh in self.b.shaders:
            if not sh:
                continue
            r = roles.role(self.mp, sh)
            if r["base"]:
                leaves.add(r["base"].split(chr(92))[-1])
            bitmaps |= {x.split(chr(92))[-1] for x in r["bitmaps"]}
        self.assertEqual(len(c2.H2_HIRES["zanzibar"]), 16)
        self.assertLessEqual(c2.H2_HIRES["zanzibar"], leaves)
        self.assertLessEqual(set(c2.H2_DETAIL["zanzibar"]), leaves)
        for _base, (detail, scale) in c2.H2_DETAIL["zanzibar"].items():
            self.assertIn(detail, bitmaps)
            self.assertTrue(1.0 < scale < 40.0)
        self.assertEqual(len({d for d, _s in c2.H2_DETAIL["zanzibar"].values()}), 6)   # 6 detail maps: sand_grey, slate, poured, stucco_rough_a, zanzibar_dirt_pebble, zanzibar_concrete

    def test_vram_steps_in_bytes(self):
        base, _ = self.table(set(), {})
        big, _ = self.table(c2.H2_HIRES["zanzibar"], {})
        full, details = self.table(c2.H2_HIRES["zanzibar"], c2.H2_DETAIL["zanzibar"])
        total = lambda es: sum(len(e[7]) for e in es)
        self.assertEqual((len(base), total(base)), (34, 236230))   # the 128 px bake: 34 textures, 231 KB
        self.assertEqual(sum(1 for e in big if e[3] == 256), 15)   # beach_deep is 64 x 128 at the source: stays 128
        self.assertEqual(total(big) - total(base), 15 * 16384)     # +240 KB
        self.assertEqual((len(full) - len(big), total(full) - total(big)), (6, 45060))   # the 6 detail maps, +44 KB
        self.assertEqual(len(details), 8)                          # on 8 bases


MIDSHIP = h2bsp.h2map.find_map("midship.map")


@unittest.skipUnless(MIDSHIP, "no midship.map")
class MidshipPlatformCrate(unittest.TestCase):
    """#499: the glowing platform crate (2 nodes: root + center_platform) is solid at the top. Its collision bsp is in node 1's local space (h2_objects.collision_bsps), so it is
    moved by that node's bind translation (h2_objects.node_offsets), and then lies exactly where the render mesh is."""

    @classmethod
    def setUpClass(cls):
        cls.mp = h2bsp.open_map("midship.map")
        cls.crate = next(p for p in h2o.placements(cls.mp) if p["tag"].endswith("midship_platform_crate"))
        cls.name = h2o.model_name(cls.mp, cls.crate["tag"])

    def test_node_offsets_are_the_bind_translations(self):
        off = h2o.node_offsets(self.mp, self.name)
        self.assertEqual(len(off), 2)
        np.testing.assert_allclose(off[0], [0, 0, 0])
        np.testing.assert_allclose(off[1], [0.0919, 1.0297, -1.0803], atol=1e-3)   # 'center_platform'

    def test_the_bsp_names_its_node(self):
        self.assertEqual([n for n, _t in h2o.collision_bsps(self.mp, self.crate["tag"])], [1])
        self.assertEqual(len(h2o.collision_tables(self.mp, self.crate["tag"])), 1)   # the plain reader is unchanged

    def test_the_solid_lies_on_the_render_mesh(self):
        m = h2o.model_mesh(self.mp, self.name)
        world = self.crate["position"] + self.crate["scale"] * (m["positions"] @ self.crate["R"])
        extra = [e for e in c2.object_collision(self.mp) if any(np.array_equal(e[0], t) for _n, t in h2o.collision_bsps(self.mp, self.crate["tag"]))]
        self.assertEqual(len(extra), 1)
        t, scale, R, P = extra[0]
        v = np.array([x[:3] for x in t["vert"]])
        solid = P + scale * (v @ R)
        np.testing.assert_allclose(solid.min(0), world.min(0), atol=0.05)   # all six faces of the box agree: the deck is where it is drawn
        np.testing.assert_allclose(solid.max(0), world.max(0), atol=0.05)

    def test_single_node_models_are_untouched(self):
        pillars = [p for p in h2o.placements(self.mp) if p["tag"].endswith("mid_pillar")]
        tables = h2o.collision_tables(self.mp, pillars[0]["tag"])
        self.assertEqual((len(pillars), len(tables)), (3, 4))
        solids = c2.object_collision(self.mp)
        for p in pillars:   # every bsp of every pillar sits at the placement's own position, exactly (no node offset on a single-node model)
            self.assertEqual(sum(1 for _t, _s, _R, P in solids if np.array_equal(P, p["position"])), 4)
