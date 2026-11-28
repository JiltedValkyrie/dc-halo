"""The plain marine's far arm cut (2026-10-29, docs/archive/graphics/PROP_REDUCTIONS.md "Far arms of the Warthog crew"): import/3d/<map>/characters/marine/marine.obj + marine.skin.json.

Data pins on the files themselves (a build needs them to stay consistent): the sidecar parses and every row finds a vertex of its part with node indices
inside the model, the elbow ring is mirrored left / right, the triangle counts stay inside her +40 over Halo's own super low, and the blended parts are not
decimated again. Skipped when import/3d has no such file (a checkout without the hand cuts)."""
import re
import sys
import unittest
from pathlib import Path

import numpy as np

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))
import import_3d as i3  # noqa: E402

MAPS = ("a30", "a50", "c10")
SOURCE_TRIS = {(16, 0): 104, (24, 0): 110, (29, 0): 110}   # Halo's own super low arms of characters/marine (export/3d, 2026-10-29)
NODES = 20                                                  # characters/marine has 20 nodes (13 / 14 upper arm, 15 / 17 forearm)
RING_Y = 0.205
HEAD_KEYS = [(17, 0), (34, 0), (44, 0), (69, 0)]                 # the four bare far heads appended to the same OBJ (test_marine_far_heads.py, F-MARINE-FAR-HEADS)


def folder(m):
    return ROOT / "import" / "3d" / m / "characters" / "marine"


def parts(obj):
    v, vt, vn, groups = i3.parse_obj_groups(obj)
    out = {}
    for g in groups:
        m = re.match(r"G(\d+)_P(\d+)", g["name"])
        pos, uv, nrm, tris = i3.weld(dict(v=v, vt=vt, vn=vn, faces=g["faces"]))
        key = (int(m.group(1)), int(m.group(2)))
        if key in SOURCE_TRIS:   # the arm cuts; the heads have their own test
            out[key] = (pos, tris, g)
    return out


class FarArms(unittest.TestCase):
    def files(self):
        found = [m for m in MAPS if (folder(m) / "marine.obj").exists()]
        if not found:
            self.skipTest("import/3d has no characters/marine far arm cut")
        return found

    def test_the_three_maps_hold_the_same_files(self):
        found = self.files()
        self.assertEqual(found, list(MAPS))
        for name in ("marine.obj", "marine.skin.json"):
            self.assertEqual(len({(folder(m) / name).read_bytes() for m in MAPS}), 1, name)

    def test_the_sidecar_rows_check_against_the_vertices(self):
        for m in self.files():
            obj = folder(m) / "marine.obj"
            blends, ps = i3.load_skin_blends(obj), parts(obj)
            self.assertEqual(sorted(blends), sorted(SOURCE_TRIS))
            for key, rows in blends.items():
                i3.check_skin_rows(ps[key][0], rows, NODES, f"{m} G{key[0]}_P{key[1]}")   # raises on a row without a vertex or a node outside the model
                self.assertEqual(sorted({(int(r[3]), int(r[4])) for r in rows}), [(13, 15), (14, 17)])
                self.assertEqual({round(float(r[5]), 4) for r in rows}, {0.0909})   # Halo's own elbow rows (marine_skin_high.json)

    def test_triangle_counts_stay_inside_plus_40(self):
        for m in self.files():
            for key, (pos, tris, g) in parts(folder(m) / "marine.obj").items():
                self.assertLessEqual(len(tris) - SOURCE_TRIS[key], 40, (m, key))
                self.assertGreater(len(tris), SOURCE_TRIS[key], (m, key))   # the elbow loop is there

    def test_the_elbow_ring_is_mirrored_and_fuller_than_the_far_tube(self):
        for m in self.files():
            for key, (pos, tris, g) in parts(folder(m) / "marine.obj").items():
                ring = np.unique(np.round(pos[np.abs(np.abs(pos[:, 1]) - RING_Y) < 1e-4], 5), axis=0)
                left, right = ring[ring[:, 1] > 0], ring[ring[:, 1] < 0]
                self.assertEqual(len(left), len(right), (m, key))
                for p in left:
                    self.assertLess(np.min(np.linalg.norm(right - np.array([p[0], -p[1], p[2]]), axis=1)), 1e-4, (m, key))
                radius = float(np.sqrt(((left[:, [0, 2]] - left[:, [0, 2]].mean(0)) ** 2).sum(1)).mean())
                self.assertGreater(radius, 0.015, (m, key))   # the shipped far tube is 0.013 there, the near LOD 0.020 (G4_P0) / 0.023 (G21_P0, G26_P0)

    def test_every_part_builds_with_its_own_rows_on_the_real_tag(self):
        """The real conversion path (regression: build() once late bound the part key, so the second part of a sidecar model stopped the build):
        model_overrides on the map's tag, then every callable on Halo's own part. Skipped where the disc data is not loadable."""
        import convert_models as cm
        import halotags as ht
        for m in self.files():
            try:
                hm = ht.load_map(m)
                tags = hm.find("mode")
                names = i3.model_names(tags)
                tag = next(t for t in tags if names[t.index] == "characters/marine")
            except Exception as error:   # noqa: BLE001  (no disc data on this machine)
                self.skipTest(f"map {m} not loadable: {error}")
            res = i3.model_overrides(hm, tag, names, map_id=m)
            self.assertEqual(sorted(res), sorted(list(SOURCE_TRIS) + HEAD_KEYS))
            for key in reversed(sorted(SOURCE_TRIS)):   # the order of the builds must not matter
                part = tag.node["geometries"][key[0]]["parts"][key[1]]
                v, tris = cm.read_part(hm, part)
                out, new_tris = res[key](v, tris)
                self.assertEqual(len(new_tris) // 3, SOURCE_TRIS[key] + {(16, 0): 32, (24, 0): 36, (29, 0): 36}[key], (m, key))
                blended = out[(out["w"] == 2979) & (out["n1"] != 255)]
                self.assertTrue(len(blended), (m, key))
                self.assertEqual({(int(a), int(b)) for a, b in zip(blended["n0"], blended["n1"])}, {(13, 15), (14, 17)}, (m, key))
                self.assertTrue(res[key].skin_blended)

    def test_every_part_names_its_own_shader(self):
        for m in self.files():
            mats = {key: g.get("mat") for key, (pos, tris, g) in parts(folder(m) / "marine.obj").items()}
            self.assertEqual(mats, {(16, 0): "marine_body", (24, 0): "marine_body_johnson", (29, 0): "marine_body"})


if __name__ == "__main__":
    unittest.main()
