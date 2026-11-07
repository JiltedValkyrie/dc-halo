"""Hunter pin (QA, campaign pass): the OpenCE numbers the Hunter's fuel rod gun is built from, read from the baked weapons.json of every map that has one. Parity's sources (2026-11-01):
items/weapons.c:2963-2985 (the charge cycle of a one-trigger weapon), projectiles.c:1559 (the area damage), the difficulty scales of globals. The fire-rate behaviour itself (first rod on the 41st tick of a
burst, 41 ticks between rods, no 10 a second) is pinned by tests/gameplay_test.c melee_ai (Senior, F144); this file pins the DATA under it, so a rebake or an exporter change that moves a number shows here.
A map whose weapons.json is not built is skipped."""
import json
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
REPORTS = sorted(ROOT.glob("assets_build/*/weapons.json"))
ROD = "weapons\\fuel rod gun\\hunter fuel rod"
CHARGE_TICKS = 37          # weapons.bin charging time of the trigger
ROD_RATE = 10.0            # rounds per second the trigger would fire at once the charge ends (initial and final)
AREA_DAMAGE = 75.0         # the detonation: lo and hi at the centre, on Normal
AREA_RADIUS = (0.5, 1.5)   # falloff (full damage inside) and cutoff (none outside), world units
ENEMY_DAMAGE = [0.3, 1.0, 1.4, 1.8]   # easy, normal, hard, impossible (Legendary); Parity: Easy .3, Normal 1, Hard 1.4, Legendary 1.8


def rod_maps():
    out = []
    for report in REPORTS:
        data = json.loads(report.read_text(encoding="utf-8"))
        rods = [t for t in data["ai_triggers"] if t["weapon"] == ROD]
        if rods:
            out.append((report, data, rods))
    return out


class HunterRod(unittest.TestCase):
    def setUp(self):
        self.maps = rod_maps()
        if not self.maps:
            self.skipTest("no baked map with a Hunter fuel rod gun")

    def test_one_trigger_with_the_37_tick_charge(self):
        for report, data, rods in self.maps:
            self.assertEqual(1, len(rods), f"{report}: the fuel rod gun is one trigger (a two-trigger weapon fires on release)")
            rod = rods[0]
            self.assertEqual(CHARGE_TICKS, rod["charging_ticks"], report)
            self.assertEqual([ROD_RATE, ROD_RATE], rod["rate_of_fire"], report)
            self.assertFalse(rod["hitscan"], report)

    def test_the_rod_is_a_slow_arc_with_area_damage_only(self):
        for report, data, rods in self.maps:
            projectile = data["projectiles"][rods[0]["projectile_def"]]
            self.assertEqual("weapons\\fuel rod gun\\fuel rod", projectile["path"], report)
            self.assertEqual([0.0, 0.0, 0.0], projectile["impact"], f"{report}: no direct hit damage, it blows up")
            _, low, high, falloff, cutoff, *_ = projectile["area"]
            self.assertEqual((AREA_DAMAGE, AREA_DAMAGE), (low, high), report)
            self.assertEqual(AREA_RADIUS, (falloff, cutoff), report)
            self.assertGreater(projectile["decel"], 0.0, f"{report}: the rod slows down, it is thrown, not shot")
            self.assertLess(projectile["v0"], 1.0, report)

    def test_the_difficulty_scale_of_enemy_damage(self):
        for report, data, _ in self.maps:
            self.assertEqual(ENEMY_DAMAGE, [round(v, 4) for v in data["difficulty"]["enemy damage"]], report)

    def test_one_rod_does_not_kill_a_player_at_full_health_on_normal(self):
        """The player has 75 health and 75 shield (150); one rod is 75 at most at the centre on Normal, so a single hit never kills. Impossible scales it to 135: still under 150."""
        for report, data, rods in self.maps:
            area = data["projectiles"][rods[0]["projectile_def"]]["area"]
            worst = max(area[1], area[2]) * data["difficulty"]["enemy damage"][3]
            self.assertLess(worst, 75.0 + 75.0, report)


if __name__ == "__main__":
    unittest.main()
