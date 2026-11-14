"""#353 d20 ending Banshees fly their recordings (ending_banshee1 / _2: object_create, object_teleport to cutscene flag 13 / 14, recording_play_and_hover of recording 17 / 18,
called by ending_banshees from enc7_2; OpenCE cutscene/recorded_animations.c:651 recorded_animation_play_and_hover). Before the fix d20's vehpaths.bin held only the two dropships,
so the runtime logged "no baked path", recording_time answered 0 and the Elites left the ships at once at the flags.
Reads assets_build/d20; the built rows need a d20 rebake (skipped without the file)."""
import json
import sys
import unittest
from pathlib import Path

import numpy as np

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))
import campaign_maps  # noqa: E402
import recorded_paths as rp  # noqa: E402

D20 = ROOT / "assets_build" / "d20"


class D20BansheeModuleTests(unittest.TestCase):
    def test_the_module_declares_the_recordings(self):
        m = campaign_maps.load("d20")
        self.assertEqual(("enc5_7_dropship", "outro_dropship", "ending_banshee1", "ending_banshee2"), tuple(m.VEHICLE_PATH_OBJECTS))
        self.assertEqual({"ending_banshee1": (13, 17), "ending_banshee2": (14, 18)}, rp.D20_BANSHEE_RECORDINGS)   # (cutscene flag, recorded animation), from the compiled scripts
        src = (ROOT / "tools" / "assets" / "recorded_paths.py").read_text(encoding="utf-8")
        self.assertIn('chains = {"d40": D40_BANSHEE_RECORDINGS, "d20": D20_BANSHEE_RECORDINGS}.get(root.name, {})', src)


@unittest.skipUnless((D20 / "vehpaths.bin").exists() and (D20 / "campaign/inventory.json").exists(), "d20 vehpaths.bin not built")
class D20BansheePathTests(unittest.TestCase):
    def test_the_built_paths(self):
        inv = json.loads((D20 / "campaign/inventory.json").read_text())
        index = {n["name"]: i for i, n in enumerate(inv["object names"])}
        rows = rp.unpack_paths((D20 / "vehpaths.bin").read_bytes())
        want = {(index["ending_banshee1"], 17), (index["ending_banshee2"], 18)}
        self.assertTrue(want <= set(rows.keys()), "rebake d20: the ending Banshees have no path")
        self.assertEqual(4, len(rows))   # the two dropships and the two Banshees
        for key in want:
            poses = rp.decode_path(rows[key])
            self.assertIn(len(poses), (654, 597))                                       # 653 / 596 recorded ticks + the start (host bake 2026-11-14)
            length = float(sum(np.linalg.norm(poses[i + 1][0] - poses[i][0]) for i in range(len(poses) - 1)))
            self.assertTrue(70.0 < length < 100.0, length)                              # 84 / 83 wu toward the hangar


if __name__ == "__main__":
    unittest.main()
