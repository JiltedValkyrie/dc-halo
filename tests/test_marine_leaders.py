"""Marine unique leaders (FEATURE_GAPS F35). OpenCE ai/encounters.c:2220-2264 encounter_create: a marine squad of unique leader type `normal` makes the first leader when the encounter's
actors placed so far plus the squad's count reach 4 and the second at 10; `random` always; sgt johnson / sgt lehto are variant number 100 / 101 (random: 100 + random(0..2)); the variant goes
to the FIRST actor placed (:2265-2267) and selects the model region permutations (objects.c:5024-5070). convert_campaign.py marks the squad's first spawn row (flags bits 18-19,
src/campaign.h CAMPAIGN_SPAWN_LEADER_SHIFT); level.c sets the actor placement's variant, which draw_regions / region_permutation read.
Needs the built a30 / b40 campaigns."""
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools/assets"))


def read(name):
    return (ROOT / name).read_text(encoding="utf-8", errors="replace").replace("\r\n", "\n")


def compile_map(name):
    import campaign_maps
    import convert_campaign as cc
    report = {}
    cc.package(ROOT / "assets_build" / name, None, campaign_maps.load(name), dry_run=True, report=report)
    return report["audit"]["spawns"]


class Compile(unittest.TestCase):
    @unittest.skipUnless((ROOT / "assets_build/a30/campaign/inventory.json").exists(), "a30 not built")
    def test_a30_sergeants_and_normal_leaders(self):
        rows = compile_map("a30")
        by_leader = {}
        for r in rows:
            by_leader.setdefault(r.get("leader", 0), []).append(r)
        self.assertEqual(1, len(by_leader.get(1, [])))   # sgt johnson's squad: one leader row
        self.assertEqual(1, len(by_leader.get(2, [])))   # sgt lehto's
        self.assertGreater(len(by_leader.get(3, [])), 0)  # a normal / random leader of the marine encounters of four or more
        for r in by_leader.get(3, []):
            self.assertIn("marine", r["unit"].lower())     # only marines get a leader

    @unittest.skipUnless((ROOT / "assets_build/b40/campaign/inventory.json").exists(), "b40 not built")
    def test_a_leader_is_one_row_of_its_squad_and_at_most_two_per_encounter(self):
        rows = compile_map("b40")
        seen = {}
        for r in rows:
            if r.get("leader"):
                seen.setdefault((r["encounter"], r["squad"]), 0)
                seen[(r["encounter"], r["squad"])] += 1
        self.assertTrue(seen)
        self.assertTrue(all(n == 1 for n in seen.values()), seen)   # the first row of the squad only
        per_encounter = {}
        for (encounter, squad) in seen:
            per_encounter[encounter] = per_encounter.get(encounter, 0) + 1
        sergeants = {(r["encounter"]) for r in rows if r.get("leader") in (1, 2)}   # (no `random` squads in b40: those lead every time)
        for encounter, n in per_encounter.items():
            if encounter not in sergeants:
                self.assertLessEqual(n, 2, encounter)   # `normal` makes at most two (4 and 10 actors)


class Wiring(unittest.TestCase):
    def test_runtime(self):
        h = read("src/campaign.h")
        self.assertIn("#define CAMPAIGN_SPAWN_LEADER_SHIFT 18u", h)
        self.assertIn("code == 0u ? 0u : code == 1u ? 100u : code == 2u ? 101u : 100u + id % 3u", h)
        c = read("src/campaign.c")
        self.assertIn("CAMPAIGN_SPAWN_NAMED_MASK", c)
        self.assertIn("CAMPAIGN_SPAWN_LEADER_MASK", c)
        self.assertIn("p->variant=(int16_t)campaign_spawn_leader_variant(campaign.spawns[a->id].flags,a->id);", read("src/level.c"))
        self.assertIn("SPAWN_LEADER_SHIFT = 18", read("tools/assets/convert_campaign.py"))


if __name__ == "__main__":
    unittest.main()
