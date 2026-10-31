"""The actors each squad places per difficulty (OpenCE ai/encounters.c:2205 encounter_create): min_count on easy and normal, (min_count + max_count) / 2 on hard,
max_count on impossible. The package holds one row per actor of the largest count, at starting location k mod the location count, and marks with
CAMPAIGN_SPAWN_SKIP_SHIFT + d the rows difficulty d does not place (src/campaign.c skips them like an editor-disabled row).

For every built map the rows each difficulty places equal OpenCE's count over the squads the port places at all (a squad whose actor type is unresolved, or with
no starting location, places nothing in OpenCE either: encounter_place_actor :3235), and the totals are pinned (docs/archive/campaign/CAMPAIGN_RUNTIME.md "Squads per difficulty").
Run: python -m unittest tests.test_squad_counts
"""
import json
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools/assets"))
import convert_campaign as cc  # noqa: E402

MAPS = ("a10", "a30", "a50", "b30", "b40", "c10", "c20", "c40", "d20", "d40")
# placed on easy / normal, hard (heroic), impossible (legendary): the package rows (editor-disabled rows included, they are a separate departure)
PINS = {"a10": (210, 193, 213), "a30": (200, 174, 188), "a50": (467, 457, 462), "b30": (178, 182, 219), "b40": (523, 553, 625),
        "c10": (1125, 1082, 1077), "c20": (615, 705, 843), "c40": (669, 691, 770), "d20": (484, 528, 606), "d40": (795, 855, 950)}


def placed(package):
    """Rows each difficulty 0..3 places: squad rows (no named biped) without the difficulty's skip bit."""
    out = [0, 0, 0, 0]
    for row in package["spawns"]:
        flags = row[-1]
        if (flags >> cc.SPAWN_NAMED_SHIFT) & 1023:   # bits 8..17 (18-19: the marine leader)
            continue
        for d in range(4):
            if not flags >> (cc.SPAWN_SKIP_SHIFT + d) & 1:
                out[d] += 1
    return out


def opence(inventory, palette_count, bsp_count):
    """OpenCE's actors per difficulty: every squad's count, each actor at its starting location; an actor whose type (the location's, else the squad's)
    is no actor palette entry is refused by encounter_place_actor (:3235), a squad without a starting location places none, an encounter of no BSP is not placed."""
    out = [0, 0, 0, 0]
    for encounter in inventory["encounters"]:
        if encounter["precomputed bsp index"] >= bsp_count:
            continue
        for squad in encounter["squads"]:
            locations = squad["starting locations"]
            if not locations:
                continue
            for d, n in enumerate(cc.squad_difficulty_counts(squad)):
                for k in range(n):
                    kind = locations[k % len(locations)]["actor type"]
                    if kind < 0: kind = squad["actor type"]
                    out[d] += 0 <= kind < palette_count
    return out


class SquadCounts(unittest.TestCase):
    def test_counts(self):
        self.assertEqual((2, 2, 4, 6), cc.squad_difficulty_counts({"normal diff count": 2, "insane diff count": 6}))   # (2 + 6) / 2 on hard
        self.assertEqual((3, 3, 2, 2), cc.squad_difficulty_counts({"normal diff count": 3, "insane diff count": 2}))   # (3 + 2) / 2 = 2: integer division as the C short
        self.assertEqual(3, cc.SPAWN_SKIP_SHIFT)
        self.assertIn("#define CAMPAIGN_SPAWN_SKIP_SHIFT 3u", (ROOT / "src/campaign.h").read_text(encoding="utf-8"))

    def test_every_map(self):
        for name in MAPS:
            path = ROOT / f"assets_build/{name}/campaign/{name}.dccp"
            if not path.is_file():
                continue
            with self.subTest(name):
                package = cc.read_package(path)
                inventory = json.loads((ROOT / f"assets_build/{name}/campaign/inventory.json").read_text(encoding="utf-8"))
                from inspect_campaign import load_scenario
                scenario, _, _ = load_scenario(ROOT / "assets_build" / name)
                got = placed(package)
                self.assertEqual(got[0], got[1], name)   # easy and normal place the same
                self.assertEqual(opence(inventory, len(scenario["actor palette"]), len(scenario["structure bsps"])), got, name)
                if name in PINS:
                    self.assertEqual(PINS[name], (got[1], got[2], got[3]), name)


class RequiredFirst(unittest.TestCase):
    def test_required_locations_come_first_and_the_rest_keep_their_order(self):
        squad = {"starting locations": [{"flags": 0, "n": 0}, {"flags": 1, "n": 1}, {"flags": 0, "n": 2}, {"flags": 1, "n": 3}]}
        self.assertEqual([1, 3, 0, 2], [x["n"] for x in cc.squad_locations(squad)])
        self.assertEqual([], cc.squad_locations({"starting locations": []}))

    def test_later_cycles_run_in_the_tags_order(self):
        """Review 2026-10-30: when every location was used OpenCE refills the set without preferring the required ones again (encounters.c:1592 clears the bit as each is picked)."""
        squad = {"starting locations": [{"flags": 0, "n": 0}, {"flags": 1, "n": 1}, {"flags": 0, "n": 2}]}
        self.assertEqual([1, 0, 2, 0, 1, 2, 0], [cc.squad_location_row(squad, k)["n"] for k in range(7)])

    def test_the_package_and_the_voice_census_use_the_same_rows(self):
        for name in ("tools/assets/convert_campaign.py", "tools/assets/aivox.py"):
            src = (ROOT / name).read_text(encoding="utf-8")
            self.assertIn("squad_location_row(", src, name)


if __name__ == "__main__":
    unittest.main()
