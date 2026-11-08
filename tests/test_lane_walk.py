"""Lane walk table (tests/lane_walk_table.py): the real mover / structure / scenery / door collision walks the a10 hatch, the #16 door list and the three #16 fall spots on the baked maps.
Skips without assets_build/a10 or a host compiler. LANE_WALK_ASSETS names another assets_build folder. Set LANE_WALK_BASELINE to a saved table (lane_walk_table.py --out) to also hold every lane to it: no pass / block flip."""
import os
import shutil
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tests"))
import lane_walk_table as lwt  # noqa: E402

ASSETS = Path(os.environ.get("LANE_WALK_ASSETS") or ROOT / "assets_build")


@unittest.skipUnless(shutil.which(os.environ.get("CC", "gcc")) and (ASSETS / "a10/placements.json").is_file(), "host compiler or baked a10 unavailable")
class LaneWalk(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        import tempfile
        with tempfile.TemporaryDirectory() as tmp:
            exe = lwt.build_probe(ROOT, Path(tmp))
            cls.rows = [lwt.run_lane(exe, ASSETS, lane) for lane in lwt.lanes(ASSETS)]

    def test_every_lane_ran(self):
        self.assertTrue(any(r["lane"].startswith("a10 hatch") for r in self.rows), "the a10 hatch lane is missing")
        for r in self.rows:
            self.assertRegex(r["status"], r"^([PB]{9}|STANDS|FALL|NOFLOOR)$", f"{r['lane']} {r['bsp']}: {r['status']}")

    def test_the_a10_hatch_has_a_walkable_lane(self):
        """#121: the Jeffries tube hatch lets the body through on at least the centre offsets."""
        hatch = [r for r in self.rows if r["lane"].startswith("a10 hatch")]
        self.assertTrue(any(r["status"][3:6] == "PPP" for r in hatch), [(r["bsp"], r["status"]) for r in hatch])

    @unittest.skipUnless(os.environ.get("LANE_WALK_BASELINE"), "no saved baseline table (LANE_WALK_BASELINE)")
    def test_no_pass_block_flip_against_the_baseline(self):
        import json
        old = json.loads(Path(os.environ["LANE_WALK_BASELINE"]).read_text(encoding="utf-8"))
        verdicts, flips = lwt.compare(old, self.rows)
        self.assertEqual(flips, 0, [v for v in verdicts if "FLIP" in v[2] or "missing" in v[2]])

    def test_the_table_compares_with_itself(self):
        verdicts, flips = lwt.compare(self.rows, self.rows)
        self.assertEqual(flips, 0)
        self.assertTrue(all(v[2] == "identical" for v in verdicts))


if __name__ == "__main__":
    unittest.main()
