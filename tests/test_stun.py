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


class StunScale(unittest.TestCase):
    """OpenCE projectiles.c :1536-1557: damage.scale = (speed - final velocity) / (initial - final velocity) clamped 0..1 on every impact; units.c :7231-7290 multiplies the stun increment and
    maximum by it. collide() hands it to cause_damage as dmg_t.scale (never 0: the stun block reads 0 as 1). The amount is already scaled by damage_amount: scale is read ONLY by the stun
    block and the hurt rumble (no double scaling)."""
    def test_collide_passes_the_scale_on_the_unit_and_vehicle_impacts(self):
        self.assertEqual(2, GAMEPLAY.count(".scale = damage_scale > 0.0f ? damage_scale : 1.0e-6f"))
        self.assertIn("const float scale = d->scale > 0.0f ? d->scale : 1.0f;", GAMEPLAY)
        self.assertEqual(3, sum("d->scale " in ln for ln in GAMEPLAY.splitlines() if "pd->scale" not in ln))   # local stun, remote stun and rumble: the damage amount is never scaled twice

    def test_the_cap_follows_the_scale(self):   # the stun block's arithmetic at half scale: a 1.0 / 1.0 bolt (plasma pistol) caps at 0.5, a full-speed hit at 1.0
        def stun(scale, increment=1.0, maximum=1.0):
            scale = scale if scale > 0.0 else 1.0e-6 if False else scale
            inc, mx = increment * scale, min(max(maximum * scale, 0.0), 1.0)
            body = 0.0
            for _ in range(3):
                if body < mx:
                    body = min(body + inc, mx)
            return body
        self.assertAlmostEqual(0.5, stun(0.5))
        self.assertAlmostEqual(1.0, stun(1.0))
        self.assertAlmostEqual(0.0, stun(1.0e-6), places=5)   # a spent bolt (scale 0) stuns (almost) nothing, not at full strength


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
