"""The Pilot's far cut (#376 / F-LOD-ALL-TIERS, her rule 2026-11-15: every mob, every tier): Halo's own far slot (2,036 t / 1,770 v, heavier than the near) is cut by tools/assets/blender_cut_character.py (the pilot
recipe) to 610 triangles by the tool, 643 t / 680 v in the baked blob (53% / 56% of the Performance near's 1,223 / 1,208, down from 167% / 144%), written as import/3d/<map>/characters/pilot/pilot_far.obj for the two
maps that carry the model (a10 keeps the shared root import/3d/characters/pilot: import_3d.import_root). Data pins on the files (every face a triangle, the copies identical, the
material library by its own name, no drive letter or user folder, no near-slot file) and the converter row; skipped without import/3d."""
import re
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))
import convert_models as cm  # noqa: E402

MAPS = ("a10", "a30")
TRIS = 610


def folder(m):
    base = ROOT / "import" / "3d"
    return (base if m == "a10" else base / m) / "characters" / "pilot"


def obj(m):
    return folder(m) / "pilot_far.obj"


class Converter(unittest.TestCase):
    def test_the_pilot_is_a_far_cut_model_with_a_far_head(self):
        tag = "characters\\pilot\\pilot"
        self.assertIn(tag, cm.CHARACTER_FAR_CUTS)

    def test_the_recipe_is_in_the_cut_tool(self):
        text = (ROOT / "tools" / "assets" / "blender_cut_character.py").read_text(encoding="utf-8")
        self.assertIn('"pilot": {"dir": "characters/pilot"', text)

    def test_doc_row(self):
        if not (ROOT / "docs" / "archive" / "graphics" / "PROP_REDUCTIONS.md").exists():
            self.skipTest("docs/archive is git-ignored")
        doc = (ROOT / "docs" / "archive" / "graphics" / "PROP_REDUCTIONS.md").read_text(encoding="utf-8")
        row = next((l for l in doc.splitlines() if l.startswith("| `characters\\pilot\\pilot` |")), None)
        self.assertIsNotNone(row)
        self.assertIn(str(TRIS), row)
        self.assertIn("pilot_far.obj", row)


class Files(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        if not all(obj(m).exists() for m in MAPS):
            raise unittest.SkipTest("import/3d has no pilot far cuts")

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
            self.assertEqual(libs, ["pilot_far.mtl"], m)

    def test_copies_identical_and_clean(self):
        ref, mref = obj("a30").read_bytes(), obj("a30").with_suffix(".mtl").read_bytes()
        for m in MAPS:
            self.assertEqual(obj(m).read_bytes(), ref, m)
            self.assertEqual(obj(m).with_suffix(".mtl").read_bytes(), mref, m)
        for suffix in (".obj", ".mtl"):
            txt = obj("a30").with_suffix(suffix).read_text(encoding="utf-8")
            self.assertIsNone(re.search(r"[A-Za-z]:[\\/]", txt), suffix)
            self.assertNotIn("Users", txt)
        mtl = obj("a30").with_suffix(".mtl").read_text(encoding="utf-8")
        self.assertTrue(all(l.startswith("map_Kd ../../../../../export") for l in mtl.splitlines() if l.startswith("map_Kd")))

    def test_no_near_slot_file(self):
        for m in MAPS:
            self.assertFalse((folder(m) / "pilot.obj").exists(), m)


class BakedBlob(unittest.TestCase):
    """level.c model_far_lighter on the baked models.pak blob: the sum over the regions of the largest permutation's far triangles must be below the near's, or OBJECT DETAIL
    BALANCED's near set skips the pilot (the far slot was 2,011 against 1,204). Mirrors model_geom_tris (every part, no cinematic skip). Skipped without a baked pak."""

    def test_far_is_lighter_than_near(self):
        import json
        import struct
        seen = 0
        for m in MAPS:
            pak = ROOT / "assets_build" / m / "models.pak"
            mj = ROOT / "assets_build" / m / "models.json"
            if not (pak.exists() and mj.exists()):
                continue
            tag = next((r["tag"] for r in json.loads(mj.read_text(encoding="utf-8")) if r.get("name") == "characters\pilot\pilot"), None)
            if tag is None:
                continue
            data = pak.read_bytes()
            count = struct.unpack_from("<I", data, 4)[0]
            row = next((struct.unpack_from("<3I", data, 8 + 12 * i) for i in range(count) if struct.unpack_from("<I", data, 8 + 12 * i)[0] == tag), None)
            blob = data[row[1]:row[1] + row[2]]
            regions, perms, geoms, parts = struct.unpack_from("<8H", blob, 4)[2], struct.unpack_from("<8H", blob, 4)[3], struct.unpack_from("<8H", blob, 4)[5], struct.unpack_from("<8H", blob, 4)[6]
            offs = struct.unpack_from("<9I", blob, 36)

            def tris(g):
                if g < 0 or g >= geoms:
                    return 0
                first, n = struct.unpack_from("<HH", blob, offs[5] + 8 * g)
                return sum(struct.unpack_from("<I", blob, offs[6] + (first + q) * 40 + 16)[0] // 3 for q in range(n) if first + q < parts)

            near = far = 0
            for r in range(regions):
                first, n = struct.unpack_from("<HH", blob, offs[1] + r * 40 + 32)
                best_n = best_f = 0
                for p in range(first, min(first + n, perms)):
                    g0, g1 = struct.unpack_from("<hh", blob, offs[2] + p * 48 + 32)
                    gn = tris(g0)
                    gf = tris(g1) if g1 >= 0 else gn
                    best_n, best_f = max(best_n, gn), max(best_f, gf)
                near += best_n
                far += best_f
            self.assertLess(far, near, m)
            seen += 1
        if not seen:
            self.skipTest("no baked pilot blob")


if __name__ == "__main__":
    unittest.main()
