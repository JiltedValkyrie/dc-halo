"""AI grenades (OpenCE ai/actions.c :3258-3352, actor_combat.c :805-999, units.c :4482 / :11837): the decision runs in gameplay.c (tests/gameplay_test.c grenade_ai); this pins the export, the wiring and the script switch."""
import struct
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tests"))
sys.path.insert(0, str(ROOT / "tools" / "assets"))
import export_weapons as ex  # noqa: E402
from test_weapons import Bin  # noqa: E402

GAMEPLAY = (ROOT / "src" / "gameplay.c").read_text(encoding="utf-8", errors="replace")
LEVEL = (ROOT / "src" / "level.c").read_text(encoding="utf-8", errors="replace")
CONVERT = (ROOT / "tools" / "assets" / "convert_campaign.py").read_text(encoding="utf-8", errors="replace")


class AiGrenades(unittest.TestCase):
    def test_the_variant_record_carries_the_decision(self):
        path = ROOT / "assets_build/a10/weapons.bin"
        if not path.exists(): self.skipTest("a10 weapons.bin not built")
        b = Bin(path)
        self.assertEqual(224, struct.calcsize(ex.AIFIRE))
        marine = b.ai_fire(2408) if hasattr(b, "ai_fire") else None
        rows = [b.fire_named(i) if hasattr(b, "fire_named") else None for i in range(0)]
        del marine, rows
        # the marine_armored assault rifle (tag 2408): visible target, min enemies 3, enemy radius 3.5, 7 wu/s, 3..14 wu, collateral 5
        i = b.variant_tags.index(2408)
        f = b.aifire[i]
        grenade = f[7 + 44: 7 + 52]
        self.assertEqual((1.0, 0.0, 3.0, 3.5), tuple(round(x, 3) for x in grenade[:4]))
        self.assertAlmostEqual(0.2333, grenade[4], places=3)
        self.assertEqual((3.0, 14.0, 5.0), tuple(round(x, 3) for x in grenade[5:]))
        elite = b.aifire[b.variant_tags.index(2412)]
        self.assertEqual(0.0, elite[7 + 44])   # an Elite's grenade stimulus is never

    def test_the_wiring(self):
        self.assertIn("if (grenade_update(g, a, i, world)) continue;", GAMEPLAY)
        self.assertIn("p->grenade_stimulus < 0.5f || p->grenade_velocity <= 0.0f", GAMEPLAY)
        self.assertIn("WPN_DIFF_GRENADE_CHANCE", GAMEPLAY)
        self.assertIn("WPN_DIFF_GRENADE_TIMER", GAMEPLAY)
        self.assertIn("GP_GRENADE_COS_MIN 0.8660254f", GAMEPLAY)

    def test_the_script_switch(self):
        self.assertIn('self.event("player", int(self.constant(args[0]) != 0), PLAYER_AUX["grenades"])', CONVERT)
        self.assertIn("case CAMP_PLAYER_GRENADES: gameplay.grenades_enabled_off=(uint8_t)(e->arg==0);break;", LEVEL)


if __name__ == "__main__":
    unittest.main()
