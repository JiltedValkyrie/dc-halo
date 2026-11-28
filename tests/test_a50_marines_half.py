"""F-A50-MARINES-HALF (her order 2026-11-27 via Lead, framerate): a50 keeps ceil(n/2) of every ordinary marine squad, by the Recommended Settings profile (spawn rows `disabled`), no code.

The rule: in each marine squad, rows k = 1, 3, 5 ... (id order) are disabled; row 0 (the squad leader, flag bits 18-19) and every scripted named-biped row (flag bits 8-17) stay. Enemies, cutscene allies and
the other marines are not listed. The package check runs only where the a50 bake (assets_build/a50/campaign/a50.dccp) is present."""
import json
import sys
import unittest
from collections import OrderedDict
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))
PROFILE = ROOT / "tools" / "mapeditor" / "recommended" / "profiles" / "a50.json"
PACKAGE = ROOT / "assets_build" / "a50" / "campaign" / "a50.dccp"
AUDIT = ROOT / "assets_build" / "a50" / "campaign" / "runtime_audit.json"

IDS = [4, 121, 123, 222, 225, 228, 231, 233, 235, 237, 239, 241, 244, 246, 249, 251, 422, 424]
NAMED_MASK = 0x3FF << 8     # src/campaign.h CAMPAIGN_SPAWN_NAMED_SHIFT 8, ten bits


class A50MarinesHalf(unittest.TestCase):
    def setUp(self):
        self.rows = json.loads(PROFILE.read_text(encoding="utf-8"))["spawns"]

    def test_rows_are_the_halving_and_nothing_else(self):
        self.assertEqual([r["id"] for r in self.rows], IDS)
        for r in self.rows:
            self.assertEqual(sorted(r), ["disabled", "encounter", "id", "squad"])   # no lod / model override rides with it
            self.assertIs(r["disabled"], True)
        self.assertTrue(all("marine" in r["encounter"] for r in self.rows))

    def test_rule_against_the_package(self):
        if not PACKAGE.exists() or not AUDIT.exists():
            self.skipTest("no a50 bake here")
        import convert_campaign as cc
        spawns = cc.read_package(str(PACKAGE))["spawns"]
        audit = json.loads(AUDIT.read_text(encoding="utf-8"))["spawns"]
        squads = OrderedDict()
        for i, (s, a) in enumerate(zip(spawns, audit)):
            if "marine" in a["unit"]:
                squads.setdefault((a["encounter"], a["squad"]), []).append((i, s[-1], a))
        want = []
        for rows in squads.values():
            want += [i for k, (i, fl, _) in enumerate(rows) if k % 2 == 1 and not fl & NAMED_MASK]
        self.assertEqual(sorted(want), IDS)
        by_id = {r["id"]: r for r in self.rows}
        for rows in squads.values():
            gone = [i for i, _, _ in rows if i in by_id]
            self.assertLess(len(gone), len(rows), "a squad must keep a row")
            for i, fl, a in rows:
                if i in by_id:
                    self.assertEqual((by_id[i]["encounter"], by_id[i]["squad"]), (a["encounter"], a["squad"]))
                    self.assertFalse(fl & NAMED_MASK, f"spawn {i}: a scripted named marine is never halved")
            self.assertNotIn(rows[0][0], by_id, "the squad's first row (its leader) stays")
            if not any(fl & NAMED_MASK for _, fl, _ in rows):
                self.assertEqual(len(rows) - len(gone), (len(rows) + 1) // 2)   # round UP: a squad of 1 stays 1, 2 -> 1, 3 -> 2, 5 -> 3

    def test_tracker_row(self):
        text = (ROOT / "docs" / "plans" / "FEATURE_GAPS.md").read_text(encoding="utf-8")
        self.assertIn("F-A50-MARINES-HALF", text)


if __name__ == "__main__":
    unittest.main()
