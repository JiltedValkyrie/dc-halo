"""d40 trench Banshees fly their recordings (trench_attack_banshee_1 / _2: object_teleport to a flag, recording_play with no end action; docs/archive/feature/VEHICLES.md "d40 and c10").

* recorded_paths.fly_controls: the recorded unit control (throttle, desired facing) through the fighter model: a straight throttle-1 recording reaches the tag's maximum forward speed
  and keeps the heading; a facing change turns the ship at the tag's rate; the path has one pose per control plus the start.
* The built vehpaths.bin of d40 holds exactly the two recordings (rows keyed by the object name index and the scenario recorded animation index), each starting at its cutscene flag,
  one pose per recorded tick, ending in a hold, flying the ~23 s the recording lasts at about the maximum speed (so 135-150 wu, the trench). #355 adds the dropship and Pelican rows.
Reads assets_build/d40; skipped without it."""
import json
import sys
import unittest
from pathlib import Path

import numpy as np

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))
import campaign_maps  # noqa: E402
import recorded_paths as rp  # noqa: E402

D40 = ROOT / "assets_build" / "d40"


class Ctl:
    def __init__(self, throttle, facing):
        self.throttle, self.facing = (throttle, 0.0), facing


class Model:
    max_fwd, max_rev, accel, decel, turn = 0.22, 0.03, 0.008, 0.016, 2.0


class FlyControlsTests(unittest.TestCase):
    def test_straight_throttle_reaches_the_maximum_speed_and_keeps_the_heading(self):
        s = rp.flight_state((0.0, 0.0, 10.0), (1.0, 0.0, 0.0))
        poses, end = rp.fly_controls(Model, s, [Ctl(1.0, (1.0, 0.0, 0.0))] * 200)
        self.assertEqual(len(poses), 201)
        self.assertAlmostEqual(float(np.linalg.norm(end.vel)), Model.max_fwd, places=3)
        self.assertGreater(end.pos[0], 30.0)
        self.assertAlmostEqual(float(end.pos[1]), 0.0, places=6)

    def test_a_facing_change_turns_the_ship(self):
        s = rp.flight_state((0.0, 0.0, 10.0), (1.0, 0.0, 0.0))
        _, end = rp.fly_controls(Model, s, [Ctl(1.0, (0.0, 1.0, 0.0))] * 120)
        self.assertGreater(end.fwd[1], 0.99)


@unittest.skipUnless((D40 / "vehpaths.bin").exists() and (D40 / "campaign/inventory.json").exists(), "d40 vehpaths.bin not built")
class D40PathTests(unittest.TestCase):
    def test_the_module_declares_the_recordings(self):
        m = campaign_maps.load("d40")
        self.assertEqual(("v_trench_banshee_1", "v_trench_banshee_2"), tuple(m.VEHICLE_PATH_OBJECTS)[:2])   # #355 adds the two ships (tests/test_d40_ship_paths_355.py)
        self.assertTrue(m.RECORDING_PLAY_ENDS_IN_HOVER)
        self.assertEqual({"v_trench_banshee_1": (332, 10), "v_trench_banshee_2": (333, 9)}, rp.D40_BANSHEE_RECORDINGS)

    def test_the_built_paths(self):
        inv = json.loads((D40 / "campaign/inventory.json").read_text())
        index = {n["name"]: i for i, n in enumerate(inv["object names"])}
        rows = rp.unpack_paths((D40 / "vehpaths.bin").read_bytes())
        banshees = {(index["v_trench_banshee_1"], 10), (index["v_trench_banshee_2"], 9)}
        self.assertTrue(banshees <= set(rows.keys()))
        self.assertEqual(4, len(rows))   # #355: and enc6_5_dropship, v_trench_pelican
        for key in banshees:
            poses = rp.decode_path(rows[key])
            self.assertIn(len(poses), (697, 674))                                      # 696 / 673 recorded ticks + the start
            length = float(sum(np.linalg.norm(poses[i + 1][0] - poses[i][0]) for i in range(len(poses) - 1)))
            self.assertTrue(120.0 < length < 160.0, length)
            self.assertTrue(abs(poses[-1][0][1] - poses[0][0][1]) > 100.0)           # down the trench


if __name__ == "__main__":
    unittest.main()
