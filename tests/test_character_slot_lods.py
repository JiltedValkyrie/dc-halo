"""Characters drawn with Halo's own slots near and far (convert_models.CHARACTER_SLOT_LODS). Her ruling 2026-10-26 on the Elite special:
"Halo's own medium and low for the special elite are great. Use those for all modes for LODs near and far." The budget rule had drawn a
machine cut of super high near and Halo's super low far (388 triangles, no jaw, no teeth). The rule is tested on the converter; the numbers
are read from the built assets_build/<map>/models.json and skip when a map is built before the rule (`build_map.py --map X --only models`)."""
import json
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))
import convert_models as cm  # noqa: E402

ELITE_SPECIAL = "characters\\elite\\elite_special\\elite_special"


class CharacterSlotLodTests(unittest.TestCase):
    def test_the_elite_special_draws_halos_medium_and_low(self):
        self.assertEqual(cm.CHARACTER_SLOT_LODS, {ELITE_SPECIAL: ("medium", "low"),
                                                 "characters\\jackal\\jackal": ("super low", "super low")})   # the Jackal (her ruling 2026-11-10, test_model_tier JackalTiers)

    def test_no_machine_pass_and_no_tier_pak(self):
        text = (ROOT / "tools/assets/convert_models.py").read_text(encoding="utf-8")
        self.assertIn("best, low = (slot_geometry(p, geoms, s) for s in CHARACTER_SLOT_LODS[tag.path])", text)
        self.assertIn("if biped and tag.path in CHARACTER_SLOT_LODS:\n        budget = None", text)
        self.assertIn("tag.path not in CHARACTER_SLOT_LODS and not character_tiered(tag)", text)   # the same pair on every OBJECT DETAIL

    def test_built_near_and_far_are_halos_slots(self):
        seen = 0
        for models in sorted((ROOT / "assets_build").glob("*/models.json")):
            for r in json.loads(models.read_text(encoding="utf-8")):
                if r.get("name") != ELITE_SPECIAL or "error" in r:
                    continue
                if "slot_lods" not in r:
                    continue   # built before the rule
                seen += 1
                self.assertEqual(r["slot_lods"], {"near_slot": "medium", "far_slot": "low", "near_tris": 820, "far_tris": 592}, models.parent.name)
                self.assertNotIn("character_tiers", r)
        if not seen:
            self.skipTest("no map built with CHARACTER_SLOT_LODS")


if __name__ == "__main__":
    unittest.main()
