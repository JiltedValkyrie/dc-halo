"""#355 d40's two scripted ships fly their recordings (the #353 class audit, 2026-11-14): enc6_5_6 -> enc6_5_dropship (c_dropship: object_create, object_teleport to cutscene flag 44,
recording_play (unit) of recording 0, sleep recording_time, vehicle_hover true) and trench_scene -> trench_pelican_thread -> trench_attack_pelican (v_trench_pelican, pelican_crashing:
object_create, object_teleport to flag 331, recording_play of recording 8, the Echo 419 shoot-down, object_destroy after recording_time). OpenCE cutscene/recorded_animations.c:633
recorded_animation_play (no end action; the module's RECORDING_PLAY_ENDS_IN_HOVER holds the last pose). Before the fix neither type was in d40's SIMULATED_VEHICLES, so every op of
both ships was skipped and vehpaths.bin held only the trench Banshees.
Reads assets_build/d40; the built rows need a d40 rebake (skipped without the file)."""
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
SHIPS = {"enc6_5_dropship": (44, 0, 449), "v_trench_pelican": (331, 8, 924)}   # object: (cutscene flag, recorded animation, its length in ticks)


class D40ShipModuleTests(unittest.TestCase):
    def test_the_module_declares_the_ships(self):
        m = campaign_maps.load("d40")
        self.assertEqual(("v_trench_banshee_1", "v_trench_banshee_2", "enc6_5_dropship", "v_trench_pelican"), tuple(m.VEHICLE_PATH_OBJECTS))
        self.assertIn("c_dropship", m.SIMULATED_VEHICLES)
        self.assertIn("pelican_crashing", m.SIMULATED_VEHICLES)   # the palette type of v_trench_pelican (vehicles\pelican\pelican_crashing)
        self.assertNotIn("banshee_cinematic", m.SIMULATED_VEHICLES)
        self.assertTrue(m.RECORDING_PLAY_ENDS_IN_HOVER)

    def test_the_chains(self):
        self.assertEqual({"enc6_5_dropship": ("c_dropship", 44, ((0, "hover"),)), "v_trench_pelican": ("pelican_crashing", 331, ((8, "hover"),))}, rp.D40_PLANE_CHAINS)
        self.assertEqual({"enc6_5_dropship": "d40g", "v_trench_pelican": "d40h"}, rp.D40_GROUND_BSP)   # the BSP loaded while each script runs (the trench is past "bsp 6,7")
        src = (ROOT / "tools" / "assets" / "recorded_paths.py").read_text(encoding="utf-8")
        self.assertIn('"d20": D20_PLANE_CHAINS, "d40": D40_PLANE_CHAINS}.get(root.name, A30_PLANE_CHAINS)', src)
        self.assertIn('else D40_GROUND_BSP[name] if root.name == "d40"', src)

    def test_no_hull(self):
        src = (ROOT / "tools" / "assets" / "convert_vehicle_collision.py").read_text(encoding="utf-8")
        solid = src[src.index("SOLID = ("):src.index(")", src.index("SOLID = ("))]
        self.assertNotIn("pelican", solid)      # no shot or boarding on either ship: no hull RAM
        self.assertNotIn("c_dropship", solid)


@unittest.skipUnless((D40 / "vehpaths.bin").exists() and (D40 / "campaign/inventory.json").exists(), "d40 vehpaths.bin not built")
class D40ShipPathTests(unittest.TestCase):
    def test_the_built_paths(self):
        inv = json.loads((D40 / "campaign/inventory.json").read_text(encoding="utf-8"))
        index = {n["name"]: i for i, n in enumerate(inv["object names"])}
        rows = rp.unpack_paths((D40 / "vehpaths.bin").read_bytes())
        for name, (flag, recording, ticks) in SHIPS.items():
            self.assertIn((index[name], recording), rows, f"rebake d40: {name} has no path")
            blob = rows[(index[name], recording)]
            flags = rp.PATH_HEADER.unpack_from(blob, 0)[5]
            self.assertTrue(flags & rp.PATH_FLAG_HOLD, name)                                    # plain recording_play ends in a hold (RECORDING_PLAY_ENDS_IN_HOVER)
            poses = rp.decode_path(blob)
            self.assertTrue(ticks <= len(poses) <= ticks + 2, (name, len(poses)))
            start = np.array(inv["cutscene flags"][flag]["position"])
            self.assertLess(float(np.linalg.norm(poses[0][0] - start)), 0.25, name)            # starts at its flag (object_teleport)
            length = float(sum(np.linalg.norm(poses[i + 1][0] - poses[i][0]) for i in range(len(poses) - 1)))
            self.assertGreater(length, 10.0, (name, length))                                    # it flies
        self.assertEqual(4, len(rows))   # the two trench Banshees and the two ships


if __name__ == "__main__":
    unittest.main()
