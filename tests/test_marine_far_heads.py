"""The marine's four bare far heads (F-MARINE-FAR-HEADS, #478; her go 2026-11-27, Cortana's recut): import/3d/<map>/characters/marine/marine.obj carries G17_P0 (Marcus), G34_P0 (Charles),
G44_P0 (Fred) and G69_P0 (Rob) after the arm cuts, 85 triangles each (Halo's super low had 67), every index inside the file, nothing but triangles, the arm cuts untouched.
Skipped when import/3d has no such file (a checkout without the hand cuts)."""
import re
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))
import import_3d as i3  # noqa: E402

MAPS = ("a30", "a50", "c10")
HEADS = {(17, 0): "face_marcus", (34, 0): "face_charles", (44, 0): "face_fred", (69, 0): "face_rob"}
HEAD_TRIS = 85
SOURCE_HEAD_TRIS = 67   # Halo's own super low head


class FarHeads(unittest.TestCase):
    def test_heads_in_every_map(self):
        found = [m for m in MAPS if (ROOT / "import/3d" / m / "characters/marine/marine.obj").exists()]
        if not found:
            self.skipTest("no marine hand cuts")
        self.assertEqual(found, list(MAPS))
        for m in found:
            f = ROOT / "import/3d" / m / "characters/marine/marine.obj"
            v, vt, vn, groups = i3.parse_obj_groups(f)
            tris = {}
            for g in groups:
                k = re.match(r"G(\d+)_P(\d+)", g["name"])
                tris[(int(k.group(1)), int(k.group(2)))] = g
            for key, mat in HEADS.items():
                self.assertIn(key, tris, (m, key))
                faces = tris[key]["faces"]
                self.assertEqual(len(faces), HEAD_TRIS, (m, key))
                self.assertGreater(HEAD_TRIS, SOURCE_HEAD_TRIS)
                self.assertTrue(all(len(t) == 3 for t in faces), (m, key, "triangles only"))
                for t in faces:
                    for vi, ti, ni in t:
                        self.assertTrue(0 <= vi < len(v) and 0 <= ti < len(vt) and 0 <= ni < len(vn), (m, key))
            for arm in ((16, 0), (24, 0), (29, 0)):
                self.assertIn(arm, tris, (m, arm))   # the arm cuts stay (test_marine_far_arms.py)

    def test_the_three_maps_share_the_heads(self):
        txt = [(ROOT / "import/3d" / m / "characters/marine/marine.obj") for m in MAPS]
        if not all(p.exists() for p in txt):
            self.skipTest("no marine hand cuts")
        heads = []
        for p in txt:
            s = p.read_text(encoding="utf-8")
            heads.append(s[s.index("o G17_P0"):])
        self.assertEqual(heads[0].count("\no G"), heads[1].count("\no G"))


if __name__ == "__main__":
    unittest.main()
