"""b40 opening Pelican: the players' seats of pelican_up (docs/cutscenes/b40_insertion.md, 2026-11-05).

`(unit_enter_vehicle (player0) insertion_pelican "p-riderlf")` and `(player1) ... "p-riderrf"` are statements of the woken script pelican_up. The baked scene has no player unit; the campaign VM runs
the wake after the movie (CINEMATIC_SCENES option vm), where convert_campaign.py makes player 0's seat the vehicle event `enter` (OpenCE units/units.c:4799 unit_scripting_enter_vehicle) and notes that
player 1 does not exist (single player; co-op is out of scope). The table rows read DEPARTURE for both (tools/assets/cinematic_table.py).
Needs the built b40 campaign (skips without it)."""
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools/assets"))
B40 = ROOT / "assets_build" / "b40"


class Table(unittest.TestCase):
    def test_the_two_seat_rows_are_departures(self):
        source = (ROOT / "tools/assets/cinematic_table.py").read_text(encoding="utf-8")
        self.assertIn('re.match(r"\\(unit_enter_vehicle \\(player([01])\\) ", row["text"])', source)
        doc = (ROOT / "docs/cutscenes/b40_insertion.md").read_text(encoding="utf-8")
        rows = [line for line in doc.splitlines() if "`(unit_enter_vehicle (player" in line]
        self.assertEqual(2, len(rows))
        self.assertTrue(all("| DEPARTURE |" in line for line in rows), rows)
        self.assertNotIn("Missing, by function", doc)


@unittest.skipUnless((B40 / "campaign/inventory.json").exists(), "b40 not built")
class Campaign(unittest.TestCase):
    def test_player0_takes_the_seat_player1_does_not_exist(self):
        import campaign_maps
        import convert_campaign as cc
        report = {}
        cc.package(B40, None, campaign_maps.load("b40"), dry_run=True, report=report)
        comp = report["compiler"]
        pelican = {r["name"]: i for i, r in enumerate(comp.inv["object names"])}["insertion_pelican"]
        events = [i for i in comp.code if i[0] == cc.OPS["event"] and i[1] == cc.EVENT["vehicle"] and int(i[3]) >> 8 == pelican]
        ops = [int(i[3]) & 255 for i in events]
        self.assertEqual(1, ops.count(cc.VEH_OPS["enter"]))   # player0 only: player1 adds none


if __name__ == "__main__":
    unittest.main()
