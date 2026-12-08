"""First person weapon hand cuts (import/3d), one model for every OBJECT DETAIL, Halo's own map and UV layout, no baked texture and no second
tier. Her Blender look pass 2026-12-07 (F-FP-GUN-CUTS): the assault rifle 479 faces (grip, bolt and ammo display whole; was her 958 cut of
2026-10-26), the needler 504 faces (body with its sockets, 16 needles as 6 triangle spindles). convert_models leaves a first person weapon with
a hand cut out of the FP_WEAPON_BUDGET pass. A missing import file skips its test; the built numbers skip a map converted before the cut."""
import json
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))
import convert_models as cm  # noqa: E402

RIFLE = "weapons\\assault rifle\\fp\\fp"
NEEDLER = "weapons\\needler\\fp\\fp"
CUTS = {"assault_rifle_fp": (479, 8), "needler_fp": (504, 3)}   # faces, parts in the OBJ (the needler's core quads, part 3, stay Halo's own)
BUILT = {RIFLE: 520, NEEDLER: 700}   # triangles as stored (a quad face is two): at most this once the cut is in


class FpWeaponCutTests(unittest.TestCase):
    def test_a_hand_cut_skips_the_budget_pass(self):
        text = (ROOT / "tools/assets/convert_models.py").read_text(encoding="utf-8")
        self.assertIn('if DECIMATE is None and t.path.startswith("weapons\\\\") and "\\\\fp\\\\" in t.path and not OVERRIDE:', text)
        self.assertNotIn(RIFLE, cm.HERO_TIERS)   # one model, no tier rows
        self.assertEqual(cm.FP_WEAPON_BUDGET, 600)   # the other first person weapons keep the budget

    def test_the_cut_files(self):
        seen = 0
        for f in sorted((ROOT / "import/3d").glob("**/weapons/*_fp/*_fp.obj")):
            faces, parts = CUTS[f.stem]
            lines = f.read_text(encoding="utf-8").splitlines()
            self.assertEqual(sum(1 for ln in lines if ln.startswith("f ")), faces, f)
            self.assertEqual(sorted(ln.split()[1] for ln in lines if ln.startswith("o ")), [f"G0_P{i}" for i in range(parts)], f)
            self.assertFalse(any(ln.startswith("vn ") for ln in lines), f)   # no normals: Halo's smooth ones come from the nearest original vertex
            seen += 1
            if f.stem == "needler_fp":   # every spindle bound to its own needle node only: the magazine overlay (OpenCE interface/first_person_weapons.c:1289-1327) moves each needle by its node
                rows = json.loads(f.with_name("needler_fp.skin.json").read_text(encoding="utf-8"))["G0_P2"]
                self.assertEqual(sorted({r[3] for r in rows}), list(range(1, 17)), f)
                self.assertTrue(all(r[3] == r[4] and r[5] == 1 for r in rows), f)
        if not seen:
            self.skipTest("import/3d hand cuts not present")

    def test_built_cuts(self):
        seen = 0
        for models in sorted((ROOT / "assets_build").glob("*/models.json")):
            for r in json.loads(models.read_text(encoding="utf-8")):
                if r.get("name") not in BUILT or "error" in r or r.get("triangles", 0) > BUILT[r["name"]]:
                    continue   # converted before the cut
                seen += 1
                self.assertLess(r["vertices"], 700, models.parent.name)   # a30: the rifle 495, the needler 632 (were 908 and 2,069)
                self.assertNotIn("tiers", r, models.parent.name)
        if not seen:
            self.skipTest("no map built with the rifle cut")


if __name__ == "__main__":
    unittest.main()
