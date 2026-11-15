"""#367 (her d20 run: the exit cutscene is a camera pan only, the Banshee is not in it): the outro's banshee_oldplayback has physics radius 1 > 0, so OpenCE flies it on
update_alien_fighter_physics_old (units/vehicles.c:2404-2405, :1051), which never reads the turn rate. The bake took the _new path (recorded_paths.py FighterModel, angle x
turn_rate / pi a tick) with this tag's turn rate 180, a turn of 57x the angle a tick: the ship thrashed in place and ended 125 deg off the camera. tools/assets/cinematic_vehicles.py
Baker.bake now sends a radius > 0 fighter through the lifepod's port of _old (recorded_paths.py pod_tick / simulate_pod). Real d20: assets_build/d20."""
import math
import sys
import unittest
from pathlib import Path

import numpy as np

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))
sys.path.insert(0, str(ROOT / "tests"))
import recorded_paths as rp  # noqa: E402

D20 = ROOT / "assets_build" / "d20"
OLD = "vehicles\\banshee\\banshee_oldplayback"


def controls(throttle, yaw):
    c = rp.Controls()
    facing = (math.cos(yaw), math.sin(yaw), 0.0)
    c.state, c.aiming_speed, c.flags, c.weapon, c.throttle, c.facing, c.aiming, c.looking = 0, 0, 0, 0, (throttle, 0.0), facing, facing, facing
    return c


class Source(unittest.TestCase):
    def test_a_radius_fighter_takes_the_old_path(self):
        text = (ROOT / "tools/assets/cinematic_vehicles.py").read_text(encoding="utf-8")
        self.assertIn('if vtype == 5 and self.model["physics"][t]["radius"] > 0.0:', text)
        old = text[text.index('if vtype == 5 and self.model["physics"][t]["radius"] > 0.0:'):]
        old = old[:old.index("if vtype == 5:   # alien fighter")]
        self.assertIn("rp.simulate_pod(", old)
        self.assertIn("rp.pod_model(self.model, t)", old)
        self.assertNotIn("FighterModel", old)


@unittest.skipUnless((D20 / "vehicles.json").exists() and (D20 / "tags.pak").exists(), "assets_build/d20 not built")
class RealOutroBanshee(unittest.TestCase):
    def test_it_turns_to_its_facing_and_flies_off(self):
        import cinematic_vehicles as cv
        baker = cv.Baker(D20, "d20")
        self.assertGreater(baker.model["physics"][baker.index[OLD]]["radius"], 0.0)
        yaw0, yaw1 = math.radians(179.0), math.radians(135.0)   # recording 5 (outro_banshee1): facing 179 deg, then 130-140 deg, throttle 1 from tick 80
        cs = [controls(0.0, yaw0)] * 80 + [controls(1.0, yaw1)] * 220
        _, origin, end = baker.bake(OLD, cs, (0.0, 0.0, 500.0), (yaw0, 0.0), None)
        self.assertEqual(len(cs), len(origin))
        fwd = end["fwd"]
        self.assertLess(abs(math.degrees(math.atan2(fwd[1], fwd[0])) - 135.0), 15.0, fwd)
        moved = np.array(origin[-1][0]) - np.array(origin[80][0])
        along = float(moved[0] * math.cos(yaw1) + moved[1] * math.sin(yaw1))
        self.assertGreater(along, 20.0)                     # it leaves, not a wobble at the flag
        yaws = [math.atan2(*rp.quat_frame(q)[0][1::-1]) for _, q in origin[120:]]
        steps = [abs(math.remainder(b - a, 2 * math.pi)) for a, b in zip(yaws, yaws[1:])]
        self.assertLess(math.degrees(max(steps)), 10.0)    # no thrash: the heading moves less than 10 deg a tick once it flies


if __name__ == "__main__":
    unittest.main()
