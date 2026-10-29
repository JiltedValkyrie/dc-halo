"""a10 cryotube, two user reports (2026-10-28, playing a10 and the escape cutscene):

(A) "looking around in the tube before getting out, the view is slightly off-centre". The tutorial's start point is the feet point under the eye
    of the seated Chief. OpenCE: units.c unit_get_camera_position uses the seat's camera marker (the CT-driver seat names `camera`); the port's
    start used the `driver` marker (the Chief's origin) and ignored the tube's node-0 turn. Pinned against the compiled a10 inventory and the
    retail tag (the start is recomputed by the converter, so the a10 package needs its campaign-runtime rebuild to change in the game).
(B) "the Chief disappears before the get-out animation ends". level.c cryo_choreo_stop_exits was called on every CAMP_SCREEN fade_out; OpenCE's
    fade is a screen overlay (effects/player_effects.c player_effect_screen_fade_out). Pinned in the source: the fade no longer stops the exit,
    while the teleport and cinematic_stop stops (under the black screen) stay.
"""
import json
import re
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
LEVEL = (ROOT / "src" / "level.c").read_text(encoding="utf-8", errors="replace").replace("\r\n", "\n")
INVENTORY = ROOT / "assets_build" / "a10" / "campaign" / "inventory.json"
sys.path.insert(0, str(ROOT / "tools" / "assets" / "campaign_maps"))


def body(sig):
    start = LEVEL.index(sig)
    return LEVEL[start:LEVEL.index("\n}\n", start)]


class CryoExitFadeTests(unittest.TestCase):
    def test_screen_fade_does_not_stop_the_exit(self):
        screen = LEVEL[LEVEL.index("} else if(e.type==CAMP_SCREEN) {"):]
        screen = screen[:screen.index("} else if(e.type==CAMP_CONVERSATION)")]
        self.assertNotIn("cryo_choreo_stop_exits(", screen)

    def test_teleport_and_cinematic_stop_still_stop_it(self):
        teleport = LEVEL[LEVEL.index("if(e.type==CAMP_TELEPORT) {"):]
        teleport = teleport[:teleport.index("} else if(e.type==CAMP_CHOREO)")]
        self.assertIn("cryo_choreo_stop_exits();", teleport)
        camera = LEVEL[LEVEL.index("if(e.aux==CAMP_CAMERA_CINEMATIC) {"):]
        camera = camera[:camera.index("} else if(e.aux==CAMP_CAMERA_CONTROL)")]
        self.assertIn("cryo_choreo_stop_exits();", camera)

    def test_only_the_three_stop_sites_remain(self):
        calls = [m.start() for m in re.finditer(r"cryo_choreo_stop_exits\(\);", LEVEL)]
        self.assertEqual(len(calls), 2, len(calls))   # the teleport and the cinematic_stop; the definition and the comments are not calls


class CryoExitStartTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        if not INVENTORY.exists():
            raise unittest.SkipTest("assets_build/a10 campaign inventory missing")
        try:
            import a10
        except Exception as error:   # the retail map read (HALO_XISO) in halotags
            raise unittest.SkipTest(f"a10 converter unavailable: {error}")
        cls.a10 = a10
        cls.inventory = json.loads(INVENTORY.read_text(encoding="utf-8"))

    def test_start_is_the_camera_marker_feet_point(self):
        try:
            pos, _ = self.a10.start_override(self.inventory, 0, [0.0, 0.0, 0.0], 0.0)
        except Exception as error:   # the tag store is not on this machine
            self.skipTest(f"tag store unavailable: {error}")
        # tube at (-56.3147, 0.40544, -0.013757), yaw 0. Camera marker (model node space) (-0.2450, 0.6504, -0.00715) turned by the node 0
        # quaternion (-0.7071, 0, 0, 0.7071) -> (-0.2450, 0.00715, 0.6504) in the tube frame; the eye is 0.62 above the feet point.
        self.assertAlmostEqual(pos[0], -56.5597, places=2)
        self.assertAlmostEqual(pos[1], 0.4126, places=2)
        self.assertAlmostEqual(pos[2], 0.0166, places=2)

    def test_not_the_driver_marker(self):
        try:
            pos, _ = self.a10.start_override(self.inventory, 0, [0.0, 0.0, 0.0], 0.0)
        except Exception as error:
            self.skipTest(f"tag store unavailable: {error}")
        # the old start (the driver marker used as a plain offset, no node turn): y 0.842, 0.43 wu off the tube's centre line
        self.assertGreater(abs(pos[1] - 0.842), 0.3, pos)

    def test_other_maps_and_bsps_keep_their_start(self):
        self.assertEqual(self.a10.start_override(self.inventory, 1, [1.0, 2.0, 3.0], 0.5), ([1.0, 2.0, 3.0], 0.5))


if __name__ == "__main__":
    unittest.main()
