"""OpenCE `artificially bright` object flag (object flags bit 2): every weapon tag carries it, so a weapon's lighting is brightened (ambient +0.2, light 0 +0.3, light 1 +0.2,
reflection tint +0.5; object_lights.c:2414-2419, :2594-2596, :1676-1698). The port had the function (objlight.c brighten) but never passed OBJLIGHT_BRIGHTEN. The flag is read
from weapons.bin (weapon items and the WPN_* model tags), no model blob flag, no rebake. The equipment pickups (health pack, over shield, active camouflage, frag and plasma grenades), c10's blood_pool
and a10's chair pod carry the bit too and are brightened by model tag name (her word 2026-10-30)."""
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
LEVEL = (ROOT / "src" / "level.c").read_text(encoding="utf-8", errors="replace")
OBJ = (ROOT / "src" / "objlight.c").read_text(encoding="utf-8", errors="replace")


class Bright(unittest.TestCase):
    def test_placement_lighting_passes_the_flag_for_weapons(self):
        self.assertEqual(2, LEVEL.count("objlight_object(&light_grid, c, r, model_light_flags(m), &L->desired);"))
        self.assertIn("if (it && it->kind == WPN_ITEM_WEAPON) return OBJLIGHT_BRIGHTEN;", LEVEL)
        self.assertIn("if (weapon_def(k)->model_tag == m->tag && m->tag != WPN_NONE) return OBJLIGHT_BRIGHTEN;", LEVEL)

    def test_the_viewmodel_light_is_brightened(self):
        self.assertIn("objlight_track(&fp_light, &light_grid, cam, 0.25f, OBJLIGHT_BRIGHTEN,", LEVEL)

    def test_the_other_carriers(self):
        for name in ("powerups\\healthpack\\healthpack", "powerups\\active camoflage\\active camoflage", "powerups\\over shield\\over shield",
                     "weapons\\frag grenade\\frag grenade", "weapons\\plasma grenade\\plasma grenade", "scenery\\blood_pool\\blood_pool"):
            self.assertIn('"' + name.replace("\\", "\\\\") + '"', LEVEL)   # C source: escaped backslashes
        # a10's chair pod is its own line (the frozen map: revert = delete the line)
        self.assertEqual(1, sum("chair pod" in ln and "return OBJLIGHT_BRIGHTEN" in ln for ln in LEVEL.splitlines()))

    def test_nothing_else_is_brightened(self):   # bipeds, vehicles, machines, other scenery: flag 0 as before
        self.assertNotIn("objlight_object(&light_grid, c, r, 0,", LEVEL)
        self.assertEqual(4, LEVEL.count("return OBJLIGHT_BRIGHTEN;"))   # the weapon item, the WPN_* model, the name table, the chair pod, nothing more

    def test_the_formula_is_opence_s(self):   # objlight.c brighten: the constants of build_distant_lights :2376-2381
        self.assertIn("brighten(o->ambient, 0.2f)", OBJ)
        self.assertIn("brighten(o->light0_color, 0.3f)", OBJ)
        self.assertIn("brighten(o->light1_color, 0.2f)", OBJ)


if __name__ == "__main__":
    unittest.main()
