"""camera_set_dead (a50 game_lost_script: Keyes dies, the camera looks down on him for four seconds, then game_lost). OpenCE camera_scripting.c scripted_camera_set_dead :150 makes the scripted
camera the unit's dead camera (dead_camera.c); the port starts src/deadcam.c from the scripted pose, focused on the named biped's spawn row, and a camera_set or camera_control false ends it.
Needs the built a50 campaign for the compile check."""
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools/assets"))


def read(name):
    return (ROOT / name).read_text(encoding="utf-8", errors="replace").replace("\r\n", "\n")


class Compile(unittest.TestCase):
    @unittest.skipUnless((ROOT / "assets_build/a50/campaign/inventory.json").exists(), "a50 not built")
    def test_a50_game_lost_compiles_the_dead_camera(self):
        import campaign_maps
        import convert_campaign as cc
        report = {}
        cc.package(ROOT / "assets_build/a50", None, campaign_maps.load("a50"), dry_run=True, report=report)
        comp = report["compiler"]
        self.assertNotIn("camera_set_dead", [k["op"] for k in comp.skips])
        rows = [i for i in comp.code if i[0] == cc.OPS["event"] and i[1] == cc.EVENT["camera"] and int(i[3]) == cc.CAMERA_AUX["dead"]]
        self.assertEqual(1, len(rows))
        self.assertEqual(3, int(rows[0][2]) >> 30)   # CAMP_AI_NAMED: a named biped (captain_keyes)


class Wiring(unittest.TestCase):
    def test_runtime(self):
        level = read("src/level.c")
        self.assertIn("else if(e.aux==CAMP_CAMERA_DEAD) script_camera_set_dead(e.arg);", level)
        self.assertIn("script_dead_camera_frame(dt);", level)
        self.assertIn("sdead_active=0;   /* a point camera replaces the dead camera", level)
        self.assertIn("if(!scam.on) sdead_active=0;", level)
        self.assertIn("&sdead_view : (dead_view_on", level)
        self.assertIn("CAMP_CAMERA_DEAD", read("src/campaign.h"))
        self.assertIn("in->c>CAMP_CAMERA_DEAD", read("src/campaign.c"))


if __name__ == "__main__":
    unittest.main()
