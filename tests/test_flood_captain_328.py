"""#328 (her pick, 2026-11-13, "I like the 1294 honestly"; Halo: DCE DEPARTURE, RAM): the d20 Flood captain (Keyes, characters\\flood_captain\\flood_captain) is drawn from a 1,294 triangle hand cut of
Halo's geometries 0 (body) and 1 (head) instead of their 2,650 (import/3d/d20/characters/flood_captain/flood_captain.obj, Halo's own vertices, the skin exact). Geometry 2, the punched head
(permutation punched_head-100, super high only), is NOT in the file and stays Halo's whole.

Static pins on the files and the converter rows always; the converted blob is checked against the tag when the d20 tags are readable (skipped otherwise)."""
import re
import sys
import unittest
from pathlib import Path

import numpy as np

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))
import convert_models as cm  # noqa: E402

BS = chr(92)
TAG = f"characters{BS}flood_captain{BS}flood_captain"
FOLDER = ROOT / "import" / "3d" / "d20" / "characters" / "flood_captain"
OBJ, MTL = FOLDER / "flood_captain.obj", FOLDER / "flood_captain.mtl"


def obj_stats(path):
    objects, faces, mats, libs = [], 0, set(), []
    for line in path.read_text(encoding="utf-8").splitlines():
        w = line.split()
        if not w:
            continue
        if w[0] == "o":
            objects.append(w[1])
        elif w[0] == "f":
            faces += 1
            assert len(w) == 4, "every face a triangle"
        elif w[0] == "usemtl":
            mats.add(w[1])
        elif w[0] == "mtllib":
            libs.append(w[1])
    return objects, faces, mats, libs


class Files(unittest.TestCase):
    def test_the_cut_has_geometries_0_and_1_only(self):
        objects, faces, mats, libs = obj_stats(OBJ)
        self.assertEqual(objects, ["G0_P0", "G1_P0"])      # no G2: the punched head stays Halo's
        self.assertEqual(faces, 1294)
        self.assertEqual(mats, {"flood_captain"})
        self.assertEqual(libs, ["flood_captain.mtl"])

    def test_the_material_library_points_into_the_d20_export_folder(self):
        text = MTL.read_text(encoding="utf-8")
        self.assertEqual([w[1] for w in (l.split() for l in text.splitlines()) if w and w[0] == "newmtl"], ["flood_captain"])
        maps = [l.split(None, 1)[1].strip() for l in text.splitlines() if l.startswith("map_Kd")]
        self.assertEqual(maps, ["../../../../../export/3d/d20/textures/flood_captain_64.png"])   # from this folder five levels up is the repository root; d20 exports to export/3d/d20
        self.assertNotIn(BS, maps[0])
        self.assertFalse(re.match(r"^[A-Za-z]:", maps[0]))
        self.assertEqual((FOLDER / maps[0]).resolve(), (ROOT / "export" / "3d" / "d20" / "textures" / "flood_captain_64.png").resolve())

    def test_no_local_path_in_the_files(self):
        for p in (OBJ, MTL):
            text = p.read_text(encoding="utf-8")
            self.assertNotIn("Users", text)
            self.assertNotIn(":" + BS, text)


class Converter(unittest.TestCase):
    def test_it_never_takes_the_tier_blobs_and_is_not_decimated_again(self):
        self.assertIn(TAG, cm.CHARACTER_TIERS_OFF)
        text = (ROOT / "tools" / "assets" / "convert_models.py").read_text(encoding="utf-8")
        self.assertIn("or tag.path in CHARACTER_TIERS_OFF or halo_lods_of(tag.path):", text)    # character_tiered: the tiers would copy the cut into every slot and drop G2
        self.assertIn("hand_cut = bool(OVERRIDE) and (tag.path in FAR_ONLY or tag.path in CHARACTER_TIERS_OFF)", text)   # no budget pass over the cut, nor over G2


class Blob(unittest.TestCase):
    """The converted model against the d20 tag (skipped without the maps)."""
    @classmethod
    def setUpClass(cls):
        try:
            import halotags as ht
            import import_3d as i3
            cls.ht, cls.i3 = ht, i3
            cls.m = ht.load_map("d20")
            tags = cls.m.find("mode")
            cls.names = i3.model_names(tags)
            cls.tag = next(t for t in tags if t.path == TAG)
        except (Exception, SystemExit) as e:   # noqa: BLE001 - no map data here, or no disc (HALO_XISO unset: halotags exits)
            raise unittest.SkipTest(f"d20 tags not readable: {e!r}")
        cm.OVERRIDE.clear()
        cm.FAR_OVERRIDE.clear()
        cm.OVERRIDE.update(i3.model_overrides(cls.m, cls.tag, cls.names, "d20"))
        cls.blob, cls.stats, _ = cm.convert(cls.m, cls.tag)
        cm.OVERRIDE.clear()
        sys.path.insert(0, str(ROOT))
        from tools.mapeditor import formats as F
        cls.F = F
        cls.dm = F.parse_dcmd_blob(cls.blob)

    def drawn(self, variant, lod):
        return self.F.select_geometry(self.dm, variant, lod)

    def test_the_normal_captain_is_the_cut_near_and_far(self):
        for lod in (0, 1):
            sel = self.drawn(0, lod)
            self.assertEqual(sum(len(p["tris"]) for p in sel), 1305, lod)        # 1,294 faces welded (+ 11 the weld splits at seams), body 856 + head 449
            self.assertEqual(sum(p["vertex_count"] for p in sel), 956, lod)      # game verts 1,712 -> 956

    def test_the_punched_head_is_halos_geometry_2_untouched(self):
        g2 = self.tag.node["geometries"][2]["parts"]
        raw_verts = sum(p["vertex count"] for p in g2)
        near = [p for p in self.drawn(100, 0) if p["region_name"] == "head"]
        self.assertEqual(sum(p["vertex_count"] for p in near), raw_verts)       # every vertex of G2, none dropped or merged
        self.assertEqual(sum(len(p["tris"]) for p in near), 563)                # G2's welded triangles, no budget pass
        base_head = [p for p in self.drawn(0, 0) if p["region_name"] == "head"]
        self.assertNotEqual(sum(len(p["tris"]) for p in near), sum(len(p["tris"]) for p in base_head))
        # the punched head's vertices are Halo's own: same positions as the tag's G2 part
        part = g2[0]
        v, _ = cm.read_part(self.m, part)
        self.assertEqual(len(v), raw_verts)
        got = self.dm.verts[near[0]["first_vertex"]:near[0]["first_vertex"] + near[0]["vertex_count"]]
        a, b = np.round(v["p"].astype(np.float64), 3), np.round(got["p"].astype(np.float64), 3)
        self.assertTrue(np.array_equal(a[np.lexsort(a.T)], b[np.lexsort(b.T)]))

    def test_the_skin_is_halos_own(self):
        """Every vertex of the cut sits where a vertex of Halo's G0 / G1 sits (to the OBJ's 6 decimals) and carries that vertex's bones and weight."""
        pos, skin = [], []
        for gi in (0, 1):
            for part in self.tag.node["geometries"][gi]["parts"]:
                v, _ = cm.read_part(self.m, part)
                pos.append(v["p"].astype(np.float64))
                skin.append(np.stack([v["n0"], v["n1"], v["w"]], 1).astype(np.int64))
        pos, skin = np.concatenate(pos), np.concatenate(skin)
        checked = 0
        for p in self.drawn(0, 0):
            got = self.dm.verts[p["first_vertex"]:p["first_vertex"] + p["vertex_count"]]
            for q, n0, n1, w in zip(got["p"].astype(np.float64), got["n0"].tolist(), got["n1"].tolist(), got["w"].tolist()):
                near = np.flatnonzero(np.abs(pos - q).max(1) <= 1e-3)
                self.assertTrue(len(near), f"a vertex that is not Halo's at {q.tolist()}")
                self.assertTrue(any((skin[k] == (n0, n1, w)).all() for k in near), f"skin at {q.tolist()}")
                checked += 1
        self.assertEqual(checked, 956)


if __name__ == "__main__":
    unittest.main()
