"""x30 look-out nudge (DEPARTURE, user ruling 2026-10-28; docs/archive/campaign/CUTSCENE_CENSUS.md "x30 look-out nudge").

The Chief's look_out_hatch clip (x30, tick 1456, chief_autumn_look_base facing the pod's rear) carries root motion that puts his head and
hands 0.04 to 0.09 wu behind the closed rear panel and the rear glass. OpenCE keeps the same root translation, so the clip is an OpenCE data
result; the Dreamcast departure moves the drawn Chief 0.12 wu toward the pod's front for that clip only (OP_OFFSET 26, reset after its last frame).
Pins: the key and the vector, the helper, that the compiler emits the nudge at the clip's start and the reset after its last frame, and that the
vector is 0.12 along the pod's forward in the scenario (inventory vehicles[50], lifeboat_x30_space).
"""
import json
import math
import re
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))
SOURCE = (ROOT / "tools" / "assets" / "build_cinematics.py").read_text(encoding="utf-8").replace("\r\n", "\n")
INVENTORY = ROOT / "assets_build" / "a10" / "campaign" / "inventory.json"
POD_VEHICLE = 50   # inventory "object names" lifeboat_x30_space -> vehicles[50]


class LookoutNudgeTests(unittest.TestCase):
    def test_key_and_vector(self):
        import build_cinematics as bc
        self.assertEqual(bc.LOOKOUT_NUDGE_KEY, ("x30", "look_out_hatch", 1386))   # 1386 = characters\cyborg\cyborg
        self.assertEqual(bc.LOOKOUT_NUDGE, (0.0, -0.12, 0.0))

    def test_helper_only_for_the_look_out_clip(self):
        import build_cinematics as bc
        self.assertEqual(bc.lookout_nudge("x30", "look_out_hatch", 1386), (0.0, -0.12, 0.0))
        self.assertIsNone(bc.lookout_nudge("x30", "escapepod_idle2hand", 1386))   # the escape clip stays as OpenCE has it
        self.assertIsNone(bc.lookout_nudge("x30", "look_out_hatch", 1387))
        self.assertIsNone(bc.lookout_nudge("x10", "look_out_hatch", 1386))

    def test_vector_is_toward_the_pod_front(self):
        import build_cinematics as bc
        if not INVENTORY.exists():
            self.skipTest("assets_build/a10 campaign inventory missing")
        pod = json.loads(INVENTORY.read_text(encoding="utf-8"))["vehicles"][POD_VEHICLE]
        yaw = pod["rotation"][0]
        forward = (math.cos(yaw), math.sin(yaw))   # the pod's forward in world axes (the same rotation as cinematic_models)
        dx, dy, _ = bc.LOOKOUT_NUDGE
        self.assertAlmostEqual(dx * forward[0] + dy * forward[1], 0.12, places=6)   # along the forward by 0.12 wu
        self.assertAlmostEqual(-dx * forward[1] + dy * forward[0], 0.0, places=6)   # not sideways
        self.assertAlmostEqual(yaw, -math.pi / 2, places=4)                          # the pod was pinned at -pi/2 when the nudge was measured

    def test_compiler_emits_the_nudge_and_its_reset(self):
        branch = SOURCE[SOURCE.index('elif name in ("custom_animation", "unit_custom_animation_at_frame") and self.animations:'):]
        branch = branch[:branch.index('elif name in ("unit_open", "unit_close")')]
        self.assertIn("lookout_nudge(self.scene_names[self.scene_index], animation, model)", branch)
        self.assertIn("self.emit(OFFSET, index, 1, (*nudge, 0.0))", branch)
        self.assertIn("self.emit_at(self.tick + frames - start, OFFSET, index, 1, (0.0, 0.0, 0.0, 0.0))", branch)
        # the nudge is written before the clip's own animation_end bookkeeping is used by anything else, and the reset is after its last frame
        self.assertLess(branch.index("self.emit(ANIMATION"), branch.index("lookout_nudge("))

    def test_the_departure_is_marked(self):
        head = SOURCE[SOURCE.index("# DEPARTURE (user ruling 2026-10-28, OpenCE data clips"):SOURCE.index("def lookout_nudge(")]
        self.assertIn("OpenCE", head)
        self.assertIn("objects.c object_compute_node_matrices", head)
        self.assertTrue(re.search(r"0\.036 to the glass, 0\.051 to the panel", head))


if __name__ == "__main__":
    unittest.main()
