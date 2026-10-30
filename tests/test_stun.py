"""Player stun, camouflage damage and knock-back data (weapons.bin v12 damage record) and the wiring (OpenCE units.c :7050, :7231-7290, bipeds.c :1889, :3814, player_control.c :1246)."""
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tests"))
sys.path.insert(0, str(ROOT / "tools" / "assets"))
import export_weapons as ex  # noqa: E402
from test_weapons import Bin  # noqa: E402

LEVEL = (ROOT / "src" / "level.c").read_text(encoding="utf-8", errors="replace")
GAMEPLAY = (ROOT / "src" / "gameplay.c").read_text(encoding="utf-8", errors="replace")


class Stun(unittest.TestCase):
    def test_the_damage_record_carries_the_stun_fields(self):
        path = ROOT / "assets_build/a10/weapons.bin"
        if not path.exists(): self.skipTest("a10 weapons.bin not built")
        b = Bin(path)
        self.assertEqual(164, __import__("struct").calcsize(ex.DAMAGE))
        stunning = [d for d in b.damages if d[-4] > 0]   # stun
        self.assertTrue(stunning, "the plasma and ship bolts stun")
        for d in stunning:
            self.assertGreaterEqual(d[-3], d[-4])        # maximum stun >= stun in every shipped jpt
            self.assertGreater(d[-2], 0.0)               # stun time

    def test_wiring(self):
        self.assertIn("pl->body_stun += increment;", GAMEPLAY)
        self.assertIn("if (!p->stun_ticks) p->body_stun = 0.0f;", GAMEPLAY)
        self.assertIn("pl->camo -= def->camo_damage;", GAMEPLAY)
        self.assertIn("1.0f - pm_info.stun_movement_penalty * gameplay.player.body_stun", LEVEL)
        self.assertIn("1.0f - sp.stun_turning_penalty * gameplay.player.body_stun", LEVEL)
        self.assertIn("pm_info.stun_turning_penalty * gameplay.player.body_stun", LEVEL)   # the jump reads the TURNING penalty (bipeds.c :1889)


class Knockback(unittest.TestCase):
    def test_a_blast_throws_the_chief(self):   # damage.c :1040-1110 biped_accelerate: direction + (0, 0, 0.45), instantaneous acceleration x acceleration scale
        self.assertIn("def->instantaneous_acceleration > 0.0f && source && valid_pos(source)", GAMEPLAY)
        self.assertIn("dir[2] += 0.45f;", GAMEPLAY)
        self.assertIn("walk_vel[0] += gameplay.player.knock[0]; walk_vel[1] += gameplay.player.knock[1];", LEVEL)
        self.assertIn("fall_speed -= gameplay.player.knock[2]; grounded = 0;", LEVEL)


    def test_actors_are_pushed_too(self):   # damage.c :1040-1110, bipeds
        self.assertIn("g->knock_actor[body][0] += dir[0] * inv * k;", GAMEPLAY)
        self.assertIn("static void actor_knock(gameplay_t *g, gameplay_actor_t *a, int slot, const gameplay_world_t *world) {", GAMEPLAY)
        self.assertIn("actor_knock(g, a, i, world);", GAMEPLAY)


if __name__ == "__main__":
    unittest.main()
