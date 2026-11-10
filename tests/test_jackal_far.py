"""The Jackal's far tier (#254, her pick in Blender 2026-11-10; docs/archive/graphics/PROP_REDUCTIONS.md "Character cuts"): a sealed cut of Halo's super low
with Halo's own heads kept, written as import/3d/<map>/characters/jackal/jackal_far.obj on every Jackal map (a30 a50 b30 b40 c10 c40 d20).

Data pins on the file itself, so a re-export that drops a part or grows the cut fails here before a bake: 11 objects (the geometry x part names the converter
matches), 491 triangles in all (every face a triangle), the per-object counts, the seven copies identical, the material library by its own name, the MTL without
a drive letter or a user folder. The baked blob's numbers (774 vertices, the 349 triangles drawn) are tests/test_model_tier.py's. Skipped without import/3d."""
import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
MAPS = ("a30", "a50", "b30", "b40", "c10", "c40", "d20")
# geometry G<n> part P<m>: G4 the armoured head (Halo's, kept), G8 the hand shield, G22 the arms, G23 the head (Halo's, kept), G24 the legs, G25 the torso,
# G30 the shield arm without the shield
PARTS = {"G4_P0": 114, "G4_P1": 12, "G8_P0": 54, "G22_P0": 11, "G22_P1": 48, "G23_P0": 25, "G23_P1": 27, "G23_P2": 12, "G24_P0": 104, "G25_P0": 68, "G30_P0": 16}
TRIANGLES = 491


def path(m):
    return ROOT / "import" / "3d" / m / "characters" / "jackal" / "jackal_far.obj"


def parse(p):
    """({object name without Blender's .001 suffix: face count}, every face a triangle, the mtllib lines, the materials used)."""
    counts, tri, libs, mats, obj = {}, True, [], set(), None
    for line in p.read_text().splitlines():
        w = line.split()
        if not w:
            continue
        if w[0] in ("o", "g"):
            obj = re.sub(r"\.\d+$", "", w[1])
            counts.setdefault(obj, 0)
        elif w[0] == "f":
            counts[obj] += 1
            tri = tri and len(w) == 4
        elif w[0] == "mtllib":
            libs.append(" ".join(w[1:]))
        elif w[0] == "usemtl":
            mats.add(w[1])
    return counts, tri, libs, mats


class JackalFar(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        if not all(path(m).exists() for m in MAPS):
            raise unittest.SkipTest("import/3d has no jackal_far")

    def test_parts_and_triangles(self):
        counts, tri, libs, mats = parse(path("a50"))
        self.assertTrue(tri)                                   # no quad, no n-gon: the count is the triangle count
        self.assertEqual(counts, PARTS)                        # 11 objects, each part as she picked it
        self.assertEqual(sum(counts.values()), TRIANGLES)
        self.assertEqual(sum(PARTS.values()), TRIANGLES)
        self.assertEqual(libs, ["jackal_far.mtl"])             # its own library, by a bare name
        self.assertEqual(mats, {"jackal_head", "jackal_eyes", "jackal_shield", "jackal_teeth_and_spikes", "jackal_arms", "jackal_legs", "jackal_torso"})

    def test_seven_copies_identical(self):
        ref, mref = path("a50").read_bytes(), path("a50").with_suffix(".mtl").read_bytes()
        for m in MAPS:
            self.assertEqual(path(m).read_bytes(), ref, m)
            self.assertEqual(path(m).with_suffix(".mtl").read_bytes(), mref, m)

    def test_no_local_path(self):
        for suffix in (".obj", ".mtl"):
            txt = path("a50").with_suffix(suffix).read_text()
            self.assertIsNone(re.search(r"[A-Za-z]:[\\/]", txt), suffix)   # no drive letter
            self.assertNotIn("Users", txt)
        mtl = path("a50").with_suffix(".mtl").read_text()
        self.assertTrue(all(line.startswith("map_Kd ../../../../../export") for line in mtl.splitlines() if line.startswith("map_Kd")))

    def test_listed_as_a_character_cut(self):
        doc = (ROOT / "docs" / "archive" / "graphics" / "PROP_REDUCTIONS.md").read_text(encoding="utf-8")
        row = next(l for l in doc.splitlines() if l.startswith("| `characters\\jackal\\jackal` |"))
        self.assertIn("491", row)
        self.assertIn("jackal_far.obj", row)


if __name__ == "__main__":
    unittest.main()
