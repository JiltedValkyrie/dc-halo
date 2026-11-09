"""tools/assets/h2map.py, the Halo 2 map reader: the skinned vertex layouts (types 8 / 6 / 4 / 2), the P8 bump decode (format 17, the sunflower palette),
the map search path and the two-map gate. Synthetic parts always run; the parts on real data skip without the user's Halo 2 maps (export/h2/maps or the
folders in DCE_H2_MAPS): the Master Chief needs single_player_shared.map AND mainmenu.map (his raw geometry and maps live there)."""
import os
import sys
import unittest
from pathlib import Path

import numpy as np

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools/assets"))
import h2map  # noqa: E402

B = chr(92)
CHIEF = "objects/characters/masterchief/masterchief".replace("/", B)
SMG = "objects/weapons/rifle/smg/smg".replace("/", B)
FP_ARMS = "objects/characters/masterchief/fp/fp".replace("/", B)
FP_BODY = "objects/characters/masterchief/fp_body/fp_body".replace("/", B)
CHIEF_BUMP = "objects/characters/masterchief/bitmaps/masterchief_bump".replace("/", B)
SPS = h2map.find_map("single_player_shared.map")
HAVE_CHIEF = SPS is not None and h2map.find_map("mainmenu.map") is not None


class AnimationCodecs(unittest.TestCase):
    """jmad animation data (h2map.H2Map.animation_rotations): codec 1 static rotations + codec 3 animated tracks, node flags after them."""

    @staticmethod
    def blob(frames=3, animated_codec=3):
        import struct
        q = lambda x, y, z, w: struct.pack("<4h", *(int(round(c * 32767)) for c in (x, y, z, w)))
        static = bytes([1, 1, 0, 0]) + bytes(28) + q(0, 0, 0.6, 0.8)                     # node 2 still
        tracks = [[q(0, 0, 0, 1), q(0.6, 0, 0, 0.8), q(0, 0, 0, 1)], [q(0, 0.6, 0, 0.8)] * 3]  # nodes 0 and 5
        head = bytes([animated_codec, 2, 0, 0]) + struct.pack("<2f5I", 0.0, 0.5, 32 + 2 * 8 * frames, 32 + 2 * 8 * frames, 8 * frames, 12 * frames, 4 * frames)
        animated = head + b"".join(b"".join(t) for t in tracks)
        bits = lambda nodes: sum(1 << n for n in nodes).to_bytes(12, "little")
        flags = bits([2]) + bits([]) + bits([]) + bits([0, 5]) + bits([]) + bits([])
        data = static + animated + flags
        graph = dict(name="g", nodes=[], groups=[(len(data), 0)],
                     animations=[dict(name="idle", frames=frames, group=0, offset=0, default_size=len(static), data_size=len(animated))])

        class Fake:
            raw = staticmethod(lambda locator, size: data[:size])
        return Fake(), graph

    def test_static_and_animated_rotations(self):
        mp, graph = self.blob()
        frames, rot = h2map.H2Map.animation_rotations(mp, graph, "idle")
        self.assertEqual((frames, sorted(rot)), (3, [0, 2, 5]))
        np.testing.assert_allclose(rot[2], [[0, 0, 0.6, 0.8]] * 3, atol=1e-4)
        np.testing.assert_allclose(rot[0][1], [0.6, 0, 0, 0.8], atol=1e-4)
        np.testing.assert_allclose(rot[5][2], [0, 0.6, 0, 0.8], atol=1e-4)

    def test_keyframe_codecs_are_refused(self):
        mp, graph = self.blob(animated_codec=4)
        with self.assertRaises(h2map.H2Error):
            h2map.H2Map.animation_rotations(mp, graph, "idle")


class Layouts(unittest.TestCase):
    def rows(self, stride, tail):
        pv = np.zeros((len(tail), stride), np.uint8)
        pv[:, 6:6 + len(tail[0])] = tail
        return pv

    def test_type8_three_nodes_three_weights(self):
        local, w = h2map.skin_columns(0x08, self.rows(12, [[1, 2, 3, 178, 76, 0]]))
        self.assertEqual(local[0].tolist(), [1, 2, 3])
        self.assertAlmostEqual(w[0, 0], 178 / 254)
        self.assertAlmostEqual(w[0].sum(), 1.0)

    def test_type6_two_nodes_after_two_zero_bytes(self):
        local, w = h2map.skin_columns(0x06, self.rows(12, [[0, 0, 14, 3, 200, 55]]))
        self.assertEqual(local[0].tolist(), [14, 3, 0])
        self.assertAlmostEqual(w[0, 0], 200 / 255)
        self.assertAlmostEqual(w[0, 2], 0.0)

    def test_type4_rigid_on_the_first_byte(self):
        local, w = h2map.skin_columns(0x04, self.rows(8, [[2, 0]]))
        self.assertEqual((local[0, 0], w[0].tolist()), (2, [1.0, 0.0, 0.0]))

    def test_type2_rigid_on_the_node_maps_first_node(self):
        local, w = h2map.skin_columns(0x02, np.zeros((3, 6), np.uint8))
        self.assertTrue((local == 0).all() and (w[:, 0] == 1).all())

    def test_morton(self):
        self.assertEqual(h2map.morton_index(4, 4)[:2].tolist(), [[0, 1, 4, 5], [2, 3, 6, 7]])

    def test_morton_rectangle(self):
        """#163: a wide level interleaves while y has bits, then x's remaining bits go on top; every offset used once."""
        m = h2map.morton_index(8, 2)
        self.assertEqual(m.tolist(), [[0, 1, 4, 5, 8, 9, 12, 13], [2, 3, 6, 7, 10, 11, 14, 15]])
        self.assertEqual(sorted(h2map.morton_index(512, 128).ravel().tolist()), list(range(512 * 128)))
        self.assertEqual(h2map.morton_index(2, 8)[:, 0].tolist(), [0, 2, 4, 6, 8, 10, 12, 14])


class P8Bump(unittest.TestCase):
    def test_flat_index_and_unit_length(self):
        n = h2map.p8_bump_normals(np.arange(256))
        self.assertTrue(np.allclose(n[:11], [0, 0, 1]))   # 0-9 unused, 10 flat
        self.assertTrue(np.allclose(np.linalg.norm(n, axis=1), 1.0))
        self.assertAlmostEqual(float(np.hypot(n[255, 0], n[255, 1])), 0.8, places=6)

    def test_golden_angle_step(self):
        n = h2map.p8_bump_normals(np.arange(11, 256))
        ang = np.degrees(np.arctan2(n[:, 1], n[:, 0]))
        step = (np.diff(ang) + 180.0) % 360.0 - 180.0
        self.assertTrue(np.allclose(step, -h2map.GOLDEN_ANGLE + 360.0 * np.round((step + h2map.GOLDEN_ANGLE) / 360.0)))

    def test_handedness_leans_away_from_the_measured_direction(self):
        th = np.radians(39.8 - h2map.GOLDEN_ANGLE * 230)
        n = h2map.p8_bump_normals(np.array([240]))[0]
        self.assertLess(n[0] * np.cos(th) + n[1] * np.sin(th), 0.0)


class Gate(unittest.TestCase):
    def test_missing_maps_name_both_with_the_extract_command(self):
        with self.assertRaises(SystemExit) as cm:
            h2map.require_maps("no_such_map_a.map", "no_such_map_b.map")
        msg = str(cm.exception)
        for name in ("no_such_map_a.map", "no_such_map_b.map"):
            self.assertIn(name, msg)
            self.assertIn("python tools/audio/xiso.py extract", msg)
            self.assertIn("export/h2/maps/" + name, msg)


@unittest.skipUnless(HAVE_CHIEF, "needs single_player_shared.map and mainmenu.map from the user's Halo 2 disc")
class ChiefData(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.mp = h2map.H2Map(SPS)

    def top(self, rm):
        return [rm["sections"][r["permutations"][0]["sections"][5]] for r in rm["regions"]]

    def test_every_chief_section_decodes_with_its_triangle_count(self):
        rm = self.mp.render_model(CHIEF)   # raises on a vertex / triangle count mismatch in any of the 20 sections
        self.assertEqual((len(rm["nodes"]), len(rm["sections"])), (33, 20))
        top = self.top(rm)
        self.assertEqual((sum(len(s["triangles"]) for s in top), sum(len(s["positions"]) for s in top)), (3086, 2719))
        for s in rm["sections"]:
            self.assertTrue(np.allclose(s["weights"].sum(1), 1.0))

    def test_low_levels_are_rigid(self):
        rm = self.mp.render_model(CHIEF)
        low = rm["sections"][0]   # arms, lowest level: type 4
        self.assertTrue((low["weights"][:, 0] == 1.0).all())

    def test_smg_and_first_person_models(self):
        smg = self.mp.render_model(SMG)
        s = self.top(smg)[0]
        self.assertEqual((len(s["triangles"]), len(s["positions"])), (690, 767))
        arms = self.mp.render_model(FP_ARMS)
        self.assertEqual(sum(len(r["triangles"]) for r in arms["sections"]), 1660)
        body = self.mp.render_model(FP_BODY)
        self.assertEqual(len(body["sections"][0]["triangles"]), 976)

    def test_chief_bump_is_p8_with_the_flat_index_most_common(self):
        idx = self.mp.p8_bump_indices(CHIEF_BUMP)
        self.assertEqual(idx.shape, (512, 512))
        counts = np.bincount(idx.ravel(), minlength=256)
        self.assertEqual(int(counts.argmax()), h2map.P8_FLAT)
        self.assertEqual(int(counts[:h2map.P8_FLAT].sum()), 0)
        img = self.mp.bitmap(CHIEF_BUMP)
        self.assertEqual((img.size, img.mode), ((512, 512), "RGB"))


if __name__ == "__main__":
    unittest.main()
