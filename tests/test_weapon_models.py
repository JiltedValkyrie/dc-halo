"""Weapon far versions are Halo's own super low (the user, 2026-10-26: "just use the in-game's own super-low"). halo-64's FAR_SHARE cut the
authored 36-64 triangle super low again down to 8-32 (the plasma rifle drew a box and a triangle). The policy is tested on the converter's
text; the numbers are read from the built assets_build/<map>/models.json and skip when a map is not built with this rule
(`build_map.py --map X --only models`)."""
import json
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
BUILD = ROOT / "assets_build"
sys.path.insert(0, str(ROOT / "tools" / "assets"))
import convert_models as cm  # noqa: E402

# Halo's super low slot of every third person weapon model with a geometry of its own there (triangles, from the tags)
SUPER_LOW = {
    "weapons\\flag\\flag": 131,   # the 13 match maps' CTF flag and Oddball ball: Cortana's hand cuts replace the tag's near and lowest geometries (import/3d/<map>/weapons/, F-MP-FLAG-BALL-CUTS)
    "weapons\\ball\\ball": 99,
    "weapons\\assault rifle\\assault rifle": 36,
    "weapons\\pistol\\pistol": 40,
    "weapons\\plasma grenade\\plasma grenade": 42,
    "weapons\\plasma pistol\\plasma pistol": 48,
    "weapons\\plasma rifle\\plasma rifle": 52,
    "weapons\\frag grenade\\frag grenade": 54,
    "weapons\\needler\\needler": 54,
    "weapons\\shotgun\\shotgun": 64,
    "weapons\\sniper rifle\\sniper rifle": 182,
    "weapons\\fuel rod gun\\fuel rod gun": 443,
}


class WeaponFarTests(unittest.TestCase):
    def test_policy(self):
        text = (ROOT / "tools/assets/convert_models.py").read_text(encoding="utf-8")
        self.assertIn('weapon_own_far = tag.path.startswith("weapons\\\\") and "\\\\fp\\\\" not in tag.path and '
                      'any(0 <= l != b for _, b, l, _, _ in perms)', text)
        self.assertIn("if weapon_own_far:\n        far_ratio = 1.0", text)
        self.assertEqual((cm.GROUP_BUDGETS["weap"], cm.FAR_SHARE), (600, 0.25))   # the near version keeps the "weap" budget

    def test_built_far_is_halos_super_low(self):
        seen = 0
        for models in sorted(BUILD.glob("*/models.json")):
            rows = json.loads(models.read_text())
            if not any("weapon_lod" in r for r in rows):
                continue   # built before this rule
            for r in rows:
                name = r.get("name", "")
                if r.get("skull"):
                    continue   # the found-skull pickup's ball (skull_model.py): one 123-triangle shape, not the match ball's hand cuts
                if name in cm.DROPPED_MODELS:
                    continue   # the flamethrower is not baked any more (her call 2026-11-18); a pak built before it still holds it until the rebake
                if name in SUPER_LOW:
                    seen += 1
                    self.assertEqual(r.get("weapon_lod"), {"far_tris": SUPER_LOW[name]}, f"{models.parent.name} {name}")
                elif name.startswith("weapons\\"):   # first person, energy sword, rocket launcher, projectiles: one geometry, rule as before
                    self.assertNotIn("weapon_lod", r, f"{models.parent.name} {name}")
        if not seen:
            self.skipTest("no map built with the weapon far rule")


if __name__ == "__main__":
    unittest.main()
