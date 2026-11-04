"""F-MP-FLAG-BALL-CUTS (Lead 2026-11-04, Cortana's CTF flag and Oddball ball): her hand cuts of weapons\\flag\\flag and weapons\\ball\\ball sit in import/3d/<map>/weapons/{flag,ball}/
of the 13 match maps ONLY (import_3d.model_overrides, convert_models.py unchanged). Object names are the TAG's geometry numbers: convert_models keeps a region permutation's best
geometry (flag G0, ball G0) and its lowest (flag G2: the tag's medium / low / super low slots all name geometry 2, ball G1); the flag's tag geometry 1 is never baked, so its far cut is G2."""
import re
import sys
import unittest
from collections import Counter
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))
import mp_maps  # noqa: E402

IMPORT = ROOT / "import" / "3d"
CAMPAIGN_MAPS = ("a30", "a50", "b30", "b40", "c10", "c20", "c40", "d20", "d40")
FLAG = {"G0_P0": 140, "G0_P1": 60, "G0_P2": 11, "G2_P0": 42, "G2_P1": 89}   # tag part order (blade, brightmetal, handle); G2: blade, handle
BALL = {"G0_P0": 352, "G1_P0": 99}


def faces(path):
    out, cur = Counter(), None
    for line in path.read_text(encoding="utf-8").splitlines():
        if line.startswith("o "):
            cur = line[2:].strip()
        elif line.startswith("f "):
            out[cur] += 1
    return dict(out)


class FlagBallCuts(unittest.TestCase):
    def test_every_match_map_has_both_cuts_identical(self):
        for kind, want in (("flag", FLAG), ("ball", BALL)):
            blobs = set()
            for name in mp_maps.MP_MAPS:
                d = IMPORT / name / "weapons" / kind
                self.assertEqual(sorted(p.name for p in d.iterdir()), [f"{kind}.mtl", f"{kind}.obj"], (name, kind))   # no texture PNG: the bake keeps its own 128 px VQ maps
                self.assertEqual(faces(d / f"{kind}.obj"), want, (name, kind))
                blobs.add((d / f"{kind}.obj").read_bytes())
            self.assertEqual(len(blobs), 1, kind)

    def test_geometry_numbers_are_the_tags_baked_slots(self):
        self.assertNotIn("G1_P0", FLAG)   # the flag's tag geometry 1 is never baked: its low slot is geometry 2
        self.assertEqual(set(BALL), {"G0_P0", "G1_P0"})   # the ball's near slot is geometry 0, its lowest geometry 1

    def test_match_maps_only(self):
        for name in CAMPAIGN_MAPS:
            for kind in ("flag", "ball"):
                self.assertFalse((IMPORT / name / "weapons" / kind).exists(), (name, kind))
        self.assertFalse((IMPORT / "weapons" / "flag").exists())
        self.assertFalse((IMPORT / "weapons" / "ball").exists())   # the a10 root folder
        for d in IMPORT.glob("*/weapons/flag"):
            self.assertIn(d.parent.parent.name, mp_maps.MP_MAPS)

    def test_obj_is_well_formed(self):
        for kind in ("flag", "ball"):
            text = (IMPORT / "bloodgulch" / "weapons" / kind / f"{kind}.obj").read_text(encoding="utf-8")
            nv, nvt, nvn = (len(re.findall(rf"^{p} ", text, re.M)) for p in ("v", "vt", "vn"))
            top = max(int(i) for f in re.findall(r"^f (.*)$", text, re.M) for c in f.split() for i in c.split("/")[:1])
            self.assertLessEqual(top, nv)
            self.assertGreater(nvt, 0)
            self.assertGreater(nvn, 0)
            self.assertIn(f"mtllib {kind}.mtl", text)


if __name__ == "__main__":
    unittest.main()
