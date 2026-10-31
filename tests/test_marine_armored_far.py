"""marine_armored far body (2026-10-29, her review of the Warthog seat poses): Halo's own super-low arms (option B) and Halo's own 20 triangle faces
replace the shipped hand cut's 56 / 40 triangle arms and folded 6 triangle faces, in the six per-map copies of
import/3d/[<map>/]characters/marine_armored/marine_armored.obj (docs/archive/graphics/PROP_REDUCTIONS.md "Far arms of the Warthog crew").

Data pins on the files: the eight replaced objects, the far body count of the base permutation (arms + head + face + legs + torso = 314, was 256),
the face UV range (u 0.339 .. 1.016, the shipped cut's folded 0.305 .. 0.702 is gone), every other object byte-for-geometry the committed one (the
Balanced / Fidelity tiers stay), the six copies identical, and every override callable accepted for each map's tag. Skipped without import/3d."""
import hashlib
import re
import sys
import unittest
from pathlib import Path

import numpy as np

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))
import import_3d as i3  # noqa: E402

COPIES = {"a10": "import/3d/characters/marine_armored/marine_armored.obj",
          **{m: f"import/3d/{m}/characters/marine_armored/marine_armored.obj" for m in ("a30", "a50", "b30", "b40", "c10")}}
FACES = ("G17_P1", "G25_P1", "G30_P1", "G40_P1", "G45_P1", "G50_P1")   # the six helmet heads' face parts (face_marcus / face_charles)
ARMS = {"G16_P0": 100, "G59_P0": 84}                                    # Halo's own super low arms (shipped cut: 56 / 40)
REPLACED = set(FACES) | set(ARMS)
BASE_FAR = {"G16_P0": 100, "G17_P0": 50, "G17_P1": 20, "G18_P0": 75, "G19_P0": 69}   # the base permutation's far parts (helmet shell, legs, torso: the shipped cut)
OLD_TRIS = {"G16_P0": 56, "G59_P0": 40, **{k: 6 for k in FACES}}
# sha256 over the 103 objects the merge did not touch (name + geometry fingerprint + material), taken from the committed pre-merge copy 2026-10-29: the Balanced /
# Fidelity tiers, the helmet shells, every other head. It must never change with this work (a re-export of the old cut or a bad merge breaks it).
UNTOUCHED_SHA = "32ff39a554e9ff52fcc5c98e97c019a0e6bb8b371a8ba9897c17bef01be1a492"


def parts(text_or_path):
    v, vt, vn, groups = i3.parse_obj_groups(Path(text_or_path))
    out = {}
    for g in groups:
        pos, uv, nrm, tris = i3.weld(dict(v=v, vt=vt, vn=vn, faces=g["faces"]))
        fp = sorted(tuple(sorted((tuple(np.round(pos[i], 5)), tuple(np.round(uv[i], 4))) for i in t)) for t in tris)
        out[g["name"].split(".")[0]] = {"tris": len(tris), "mat": g.get("mat"), "fp": hashlib.sha256((str(fp) + str(g.get("mat"))).encode()).hexdigest(), "uv": uv}
    return out


class FarBody(unittest.TestCase):
    def setUp(self):
        if not all((ROOT / rel).exists() for rel in COPIES.values()):
            self.skipTest("import/3d has no marine_armored copies")
        self.parts = {m: parts(ROOT / rel) for m, rel in COPIES.items()}

    def test_the_six_copies_are_identical(self):
        self.assertEqual(len({(ROOT / rel).read_bytes() for rel in COPIES.values()}), 1)

    def test_the_eight_objects_are_halos_own(self):
        for m, p in self.parts.items():
            self.assertEqual(len(p), 111, m)
            for k, n in ARMS.items():
                self.assertEqual(p[k]["tris"], n, (m, k))
            for k in FACES:
                self.assertEqual(p[k]["tris"], 20, (m, k))

    def test_the_far_body_of_the_base_permutation_is_314(self):
        for m, p in self.parts.items():
            self.assertEqual({k: p[k]["tris"] for k in BASE_FAR}, BASE_FAR, m)
            self.assertEqual(sum(p[k]["tris"] for k in BASE_FAR), 314, m)   # was 256 with the shipped cut (arms 56, face 6)
            self.assertEqual(sum(OLD_TRIS[k] for k in ("G16_P0", "G17_P1")) + 50 + 75 + 69, 256)

    def test_the_faces_are_no_longer_folded(self):
        for m, p in self.parts.items():
            for k in FACES:
                u = p[k]["uv"][:, 0]
                self.assertGreater(float(u.max()), 1.0, (m, k))   # the shipped 6 triangle face stopped at u 0.702, Halo's runs to 1.016
                self.assertGreaterEqual(float(u.min()), 0.33, (m, k))
                self.assertLessEqual(float(u.max()), 1.02, (m, k))
                self.assertTrue(p[k]["mat"] in ("face_marcus", "face_charles"), (m, k, p[k]["mat"]))

    def test_every_other_object_is_the_pre_merge_one(self):
        for m, p in self.parts.items():
            rest = {k: v for k, v in p.items() if k not in REPLACED}
            self.assertEqual(len(rest), 103, m)
            digest = hashlib.sha256("".join(k + rest[k]["fp"] for k in sorted(rest)).encode()).hexdigest()
            self.assertEqual(digest, UNTOUCHED_SHA, m)

    def test_every_override_callable_is_accepted_for_the_maps_tag(self):
        import halotags as ht
        for m, rel in COPIES.items():
            try:
                hm = ht.load_map(m)
                tags = hm.find("mode")
                names = i3.model_names(tags)
                tag = next(t for t in tags if names[t.index] == "characters/marine_armored")
            except Exception as error:   # noqa: BLE001  (no disc data on this machine)
                self.skipTest(f"map {m} not loadable: {error}")
            res = i3.model_overrides(hm, tag, names, map_id=m)
            self.assertEqual(len(res), 111, m)
            import convert_models as cm
            for k in REPLACED:
                g, pi = (int(x) for x in re.fullmatch(r"G(\d+)_P(\d+)", k).groups())
                self.assertIn((g, pi), res, (m, k))
                v, tris = cm.read_part(hm, tag.node["geometries"][g]["parts"][pi])
                out, new_tris = res[(g, pi)](v, tris)   # the callable itself runs (a stale index or a bad row would raise here)
                self.assertEqual(len(new_tris) // 3, ARMS.get(k, 20), (m, k))


if __name__ == "__main__":
    unittest.main()
