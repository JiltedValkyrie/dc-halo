"""The Flood forms' far tier (#304 / #287, Lead GO 2026-11-13; Halo: DCE DEPARTURE, performance): a sealed cut of Halo's own far geometry (the lowest authored slot, whole),
made with tools/assets/blender_cut_character.py (the Jackal's recipe, #254) and written as import/3d/<map>/characters/<form>/<form>_far.obj on the maps that carry the form
(carrier d20, and since #376 d40 c40 c20; combat human c10 d20, and since #376 c20 c40 d40; combat elite c10 d20, and since #376 c20 c40 d40). Like the Jackal they follow the grunts and elites (her ruling 2026-11-13: OBJECT DETAIL BALANCED's near set, CHARACTER_FAR_HEAD).

Data pins on the files, so a re-export that drops a part or grows the cut fails here before a bake: the triangle counts (every face a triangle), the copies identical, the material
library by its own name, no drive letter or user folder. Skipped without import/3d. The converter rows and the doc row are pinned always."""
import re
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))
import convert_models as cm  # noqa: E402

# tag path -> (import dir name, maps, far triangles after the cut, Halo's far geometry before it)
FORMS = {
    "characters\\floodcombat_human\\floodcombat_human": ("floodcombat_human", ("c10", "c20", "c40", "d20", "d40"), 288, 504),   # c20 c40 d40: #376, the same file, no new cut
    "characters\\floodcombat elite\\floodcombat elite": ("floodcombat_elite", ("c10", "c20", "c40", "d20", "d40"), 389, 509),   # c20 c40 d40: #376, the same file, no new cut (the 235 t cut was refused by Gouache: hump a tent, legs fused)
    "characters\\floodcarrier\\floodcarrier": ("floodcarrier", ("d20",), 356, 1022),
    "characters\\floodcarrier\\floodcarrier#376": ("floodcarrier", ("c20", "c40", "d40"), 212, 1022),   # #376: the redone cut (265 of the near's 590 vertices) on the maps that had none; d20 keeps its first one
}


def path(m, name):
    return ROOT / "import" / "3d" / m / "characters" / name / f"{name}_far.obj"


def parse(p):
    faces, tri, libs, mats = 0, True, [], set()
    for line in p.read_text(encoding="utf-8").splitlines():
        w = line.split()
        if not w:
            continue
        if w[0] == "f":
            faces += 1
            tri = tri and len(w) == 4
        elif w[0] == "mtllib":
            libs.append(" ".join(w[1:]))
        elif w[0] == "usemtl":
            mats.add(w[1])
    return faces, tri, libs, mats


class Converter(unittest.TestCase):
    def test_the_three_forms_have_a_far_cut_and_a_far_head(self):
        for tag in FORMS:
            tag = tag.split("#")[0]
            self.assertIn(tag, cm.CHARACTER_FAR_CUTS, tag)
            self.assertIn(tag, cm.CHARACTER_FAR_HEAD, tag)

    def test_the_cut_recipe_lists_the_three_forms(self):
        text = (ROOT / "tools" / "assets" / "blender_cut_character.py").read_text(encoding="utf-8")
        for key in ('"floodcombat_human"', '"floodcarrier"', '"floodcombat_elite"'):
            self.assertIn(key, text)

    def test_listed_as_character_cuts(self):
        if not (ROOT / "docs" / "archive" / "graphics" / "PROP_REDUCTIONS.md").exists():
            self.skipTest("docs/archive is git-ignored")
        doc = (ROOT / "docs" / "archive" / "graphics" / "PROP_REDUCTIONS.md").read_text(encoding="utf-8")
        for tag, (name, _maps, tris, before) in FORMS.items():
            rows = [l for l in doc.splitlines() if l.startswith("| `" + tag.split("#")[0] + "` |")]
            self.assertTrue(any(str(tris) in r and f"{name}_far.obj" in r for r in rows), tag)


class UvClamp(unittest.TestCase):
    """The cut keeps every UV inside its source part's range (blender_cut_character.clamp_uv_to_source): the carrier's first far cut came out at -0.023..1.002 while its source part
    spans 0.012..0.986 x 0..0.993, and import_3d.fit_uv refuses a part that leaves the range the model stores (base map scale 1: -1..1)."""

    @classmethod
    def setUpClass(cls):
        import importlib
        sys.path.insert(0, str(ROOT / "tools" / "assets"))
        cls.bcc = importlib.import_module("blender_cut_character")

    def test_the_carrier_case_is_clamped_to_the_source_bounds(self):
        fuv0 = [[(0.012329, 0.0), (0.5, 0.5), (0.986206, 0.99292)], [(0.2, 0.3), (0.4, 0.9), (0.7, 0.1)]]
        fpart0 = [0, 0]
        fuv = [[(-0.022813, -0.049197), (0.5, 0.5), (1.002422, 1.028077)]]
        out = self.bcc.clamp_uv_to_source(fuv0, fpart0, fuv, [0])
        flat = [c for tri in out for c in tri]
        self.assertEqual(min(u for u, _ in flat), 0.012329)
        self.assertEqual(max(u for u, _ in flat), 0.986206)
        self.assertEqual(min(v for _, v in flat), 0.0)
        self.assertEqual(max(v for _, v in flat), 0.99292)
        self.assertEqual(out[0][1], (0.5, 0.5))                       # a corner inside the range does not move

    def test_each_part_has_its_own_bounds(self):
        fuv0 = [[(0.0, 0.0), (0.1, 0.1), (0.2, 0.2)], [(0.8, 0.8), (0.9, 0.9), (1.0, 1.0)]]
        fuv = [[(0.5, 0.5)] * 3, [(0.5, 0.5)] * 3]
        out = self.bcc.clamp_uv_to_source(fuv0, [0, 1], fuv, [0, 1])
        self.assertEqual(out[0][0], (0.2, 0.2))                       # part 0 tops out at 0.2
        self.assertEqual(out[1][0], (0.8, 0.8))                       # part 1 starts at 0.8

    def test_the_inputs_stay_as_they_are(self):
        fuv0 = [[(0.1, 0.1), (0.2, 0.2), (0.3, 0.3)]]
        fuv = [[(-1.0, 2.0), (0.2, 0.2), (0.3, 0.3)]]
        before = [list(t) for t in fuv]
        self.bcc.clamp_uv_to_source(fuv0, [0], fuv, [0])
        self.assertEqual(fuv, before)

    def test_the_cut_calls_it_before_the_write(self):
        text = (ROOT / "tools" / "assets" / "blender_cut_character.py").read_text(encoding="utf-8")
        self.assertIn("fuv = clamp_uv_to_source(fuv0, fpart0, fuv, fpart_cut)", text)


class Files(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        if not all(path(m, name).exists() for name, maps, _t, _b in FORMS.values() for m in maps):
            raise unittest.SkipTest("import/3d has no Flood far cuts")

    def test_triangles_are_smaller_than_halos_far_geometry(self):
        for tag, (name, maps, tris, before) in FORMS.items():
            for m in maps:
                faces, tri, libs, mats = parse(path(m, name))
                self.assertTrue(tri, (name, m))                      # no quad, no n-gon: the count is the triangle count
                self.assertEqual(faces, tris, (name, m))
                self.assertLess(faces, before)
                self.assertEqual(libs, [f"{name}_far.mtl"])          # its own library, by a bare name
                self.assertTrue(mats)

    def test_copies_identical(self):
        for tag, (name, maps, _t, _b) in FORMS.items():
            ref, mref = path(maps[0], name).read_bytes(), path(maps[0], name).with_suffix(".mtl").read_bytes()
            for m in maps:
                self.assertEqual(path(m, name).read_bytes(), ref, (name, m))
                self.assertEqual(path(m, name).with_suffix(".mtl").read_bytes(), mref, (name, m))

    def test_no_local_path(self):
        for tag, (name, maps, _t, _b) in FORMS.items():
            for suffix in (".obj", ".mtl"):
                txt = path(maps[0], name).with_suffix(suffix).read_text(encoding="utf-8")
                self.assertIsNone(re.search(r"[A-Za-z]:[\\/]", txt), (name, suffix))
                self.assertNotIn("Users", txt)
            mtl = path(maps[0], name).with_suffix(".mtl").read_text(encoding="utf-8")
            self.assertTrue(all(line.startswith("map_Kd ../../../../../export") for line in mtl.splitlines() if line.startswith("map_Kd")))

    def test_the_near_slot_file_is_not_there(self):
        """<form>.obj beside the far cut would be taken as the NEAR override: only the _far file may exist."""
        for tag, (name, maps, _t, _b) in FORMS.items():
            for m in maps:
                self.assertFalse(path(m, name).with_name(f"{name}.obj").exists(), (name, m))


if __name__ == "__main__":
    unittest.main()
