"""The Hunter's far cut (#376 / F-LOD-ALL-TIERS, her rule 2026-11-15: every mob, every tier): Halo's own far slot (2,006 t / 2,164 v, heavier than the near) is cut by tools/assets/blender_cut_character.py (the hunter
recipe) to 1184 triangles by the tool, 1,200 t / 1,440 v in the baked blob (100% / 93% of the Performance near's 1,204 / 1,551, down from the far's 167% / 140%), written as import/3d/<map>/characters/hunter/hunter_far.obj for the six
maps that carry the model. Data pins on the files (every face a triangle, the copies identical, the
material library by its own name, no drive letter or user folder, no near-slot file) and the converter row; skipped without import/3d."""
import re
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))
import convert_models as cm  # noqa: E402

MAPS = ("a50", "b30", "b40", "c40", "d20", "d40")
TRIS = 1184


def folder(m):
    base = ROOT / "import" / "3d"
    return base / m / "characters" / "hunter"


def obj(m):
    return folder(m) / "hunter_far.obj"


class Converter(unittest.TestCase):
    def test_the_hunter_is_a_far_cut_model_with_a_far_head(self):
        tag = "characters\\hunter\\hunter"
        self.assertIn(tag, cm.CHARACTER_FAR_CUTS)

    def test_the_recipe_is_in_the_cut_tool(self):
        text = (ROOT / "tools" / "assets" / "blender_cut_character.py").read_text(encoding="utf-8")
        self.assertIn('"hunter": {"dir": "characters/hunter"', text)

    def test_doc_row(self):
        doc = (ROOT / "docs" / "archive" / "graphics" / "PROP_REDUCTIONS.md").read_text(encoding="utf-8")
        row = next((l for l in doc.splitlines() if l.startswith("| `characters\\hunter\\hunter` |")), None)
        self.assertIsNotNone(row)
        self.assertIn(str(TRIS), row)
        self.assertIn("hunter_far.obj", row)


class Files(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        if not all(obj(m).exists() for m in MAPS):
            raise unittest.SkipTest("import/3d has no hunter far cuts")

    def test_triangles(self):
        for m in MAPS:
            faces, tri, libs = 0, True, []
            for line in obj(m).read_text(encoding="utf-8").splitlines():
                w = line.split()
                if w and w[0] == "f":
                    faces += 1
                    tri = tri and len(w) == 4
                elif w and w[0] == "mtllib":
                    libs.append(" ".join(w[1:]))
            self.assertTrue(tri, m)
            self.assertEqual(faces, TRIS, m)
            self.assertEqual(libs, ["hunter_far.mtl"], m)

    def test_copies_identical_and_clean(self):
        ref, mref = obj("c40").read_bytes(), obj("c40").with_suffix(".mtl").read_bytes()
        for m in MAPS:
            self.assertEqual(obj(m).read_bytes(), ref, m)
            self.assertEqual(obj(m).with_suffix(".mtl").read_bytes(), mref, m)
        for suffix in (".obj", ".mtl"):
            txt = obj("c40").with_suffix(suffix).read_text(encoding="utf-8")
            self.assertIsNone(re.search(r"[A-Za-z]:[\\/]", txt), suffix)
            self.assertNotIn("Users", txt)
        mtl = obj("c40").with_suffix(".mtl").read_text(encoding="utf-8")
        self.assertTrue(all(l.startswith("map_Kd ../../../../../export") for l in mtl.splitlines() if l.startswith("map_Kd")))

    def test_no_near_slot_file(self):
        for m in MAPS:
            self.assertFalse((folder(m) / "hunter.obj").exists(), m)


if __name__ == "__main__":
    unittest.main()
