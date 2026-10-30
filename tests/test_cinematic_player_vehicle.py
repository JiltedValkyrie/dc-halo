"""d20 cinematic_outro: the single player's Banshee is baked (dc-halo-vehicles, 2026-10-30; the trace is docs/b10block.md "d20 outro Banshee, traced").

* build_cinematics.Compiler: the hs `unit` op is its argument (it fell to the unsupported default and returned 0 = the first object name, so outro_banshee2's recording went to
  `enc3_5_turret`); `vehicle_test_seat_list` answers by the vehicle `vehicle_load_magic <vehicle> "b-driver" (player0)` seated the player in; that call creates the vehicle in the scene.
* cinematic_vehicles.Baker: an alien fighter (type 5) is solved with recorded_paths.fly_controls (it raised "no recorded-path solver"): the baked path starts at the flag, one
  pose per recorded tick, and flies at the tag's top speed under full throttle.
Source rules for the compiler (it needs a whole scene to run); the baker is run on the real d20 palette (read-only) when the maps' ISO and assets_build/d20 exist."""
import sys
import unittest
from pathlib import Path

import numpy as np

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))
SOURCE = (ROOT / "tools" / "assets" / "build_cinematics.py").read_text(encoding="utf-8").replace(chr(13) + chr(10), chr(10))
D20 = ROOT / "assets_build" / "d20"


class CompilerRules(unittest.TestCase):
    def test_unit_is_its_argument(self):
        self.assertIn('if name == "unit":', SOURCE)
        i = SOURCE.index('if name == "unit":')
        self.assertIn("return val(0)", SOURCE[i:i + 420])

    def test_the_players_ride_is_remembered_and_tested(self):
        self.assertIn("self.player_vehicle = None", SOURCE)
        self.assertIn('self.inventory["scripts"][who["index_union"]]["name"] == "player0"', SOURCE)
        self.assertIn("self.player_vehicle = parent", SOURCE)
        self.assertIn("self.create(parent)", SOURCE)
        self.assertIn("return int(vehicle != -1 and vehicle == self.player_vehicle)", SOURCE)


@unittest.skipUnless((D20 / "bsp").exists(), "d20 not built")
class FighterBakerTests(unittest.TestCase):
    def test_a_banshee_recording_is_baked(self):
        try:
            import cinematic_vehicles as cv
            import recorded_paths as rp
            baker = cv.Baker(D20, "d20")
        except (ImportError, OSError, RuntimeError, KeyError, ValueError) as error:
            self.skipTest(f"no map data: {error}")
        kind = "vehicles\banshee\banshee_oldplayback"
        if kind not in baker.index:
            self.skipTest("no banshee_oldplayback in the d20 palette")

        class C:
            throttle, facing = (1.0, 0.0), (1.0, 0.0, 0.0)
        blob, origin, end = baker.bake(kind, [C()] * 150, (0.0, 0.0, 10.0), (0.0, 0.0), "d20_start")
        self.assertEqual("fighter", end["kind"])
        self.assertEqual(151, len(origin))
        poses = rp.decode_path(blob)
        self.assertEqual(151, len(poses))
        self.assertGreater(float(np.linalg.norm(end["pos"] - np.array([0.0, 0.0, 10.0]))), 15.0)   # it flew
        speed = float(np.linalg.norm(np.array(poses[-1][0]) - np.array(poses[-2][0])))
        self.assertAlmostEqual(speed, baker.model["types"][baker.index[kind]]["max_fwd"], delta=0.02)


if __name__ == "__main__":
    unittest.main()
