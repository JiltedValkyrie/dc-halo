"""First person weapon hand cuts (import/3d). Her ruling 2026-10-26 on the assault rifle: ONE 958 triangle model for every OBJECT DETAIL (the
real ribbed foregrip, her own decimated charging-handle part), Halo's own map and UV layout, no baked texture and no second tier. convert_models
leaves a first person weapon with a hand cut out of the FP_WEAPON_BUDGET pass. The import file is gitignored: its test skips without it; the
built numbers skip a map converted before the cut."""
import json
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))
import convert_models as cm  # noqa: E402

RIFLE = "weapons\\assault rifle\\fp\\fp"


class FpWeaponCutTests(unittest.TestCase):
    def test_a_hand_cut_skips_the_budget_pass(self):
        text = (ROOT / "tools/assets/convert_models.py").read_text(encoding="utf-8")
        self.assertIn('if DECIMATE is None and t.path.startswith("weapons\\\\") and "\\\\fp\\\\" in t.path and not OVERRIDE:', text)
        self.assertNotIn(RIFLE, cm.HERO_TIERS)   # one model, no tier rows
        self.assertEqual(cm.FP_WEAPON_BUDGET, 600)   # the other first person weapons keep the budget

    def test_the_cut_file(self):
        f = ROOT / "import/3d/weapons/assault_rifle_fp/assault_rifle_fp.obj"
        if not f.exists():
            self.skipTest("import/3d hand cut not present (gitignored)")
        lines = f.read_text(encoding="utf-8").splitlines()
        self.assertEqual(sum(1 for ln in lines if ln.startswith("f ")), 958)   # the 920 cut with Halo's own rear slab (her fix 2026-10-26)
        self.assertEqual(sorted(ln.split()[1] for ln in lines if ln.startswith("o ")), [f"G0_P{i}" for i in range(8)])

    def test_built_rifle(self):
        seen = 0
        for models in sorted((ROOT / "assets_build").glob("*/models.json")):
            for r in json.loads(models.read_text(encoding="utf-8")):
                if r.get("name") != RIFLE or "error" in r or r.get("triangles", 0) < 900:
                    continue   # converted before the cut (the 600 budget cut, 767 triangles)
                seen += 1
                self.assertLess(r["triangles"], 1000, models.parent.name)   # the 958 cut as stored (a few two sided duplicates)
                self.assertNotIn("tiers", r, models.parent.name)
        if not seen:
            self.skipTest("no map built with the rifle cut")


if __name__ == "__main__":
    unittest.main()
