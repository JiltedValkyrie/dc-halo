"""Warthog node poses (vehicles spec P-B3): the children (wheels, suspension arms, turret, gun) must stay on the chassis.

Bug of the 2026-10-18 dev image screenshot: the vehicle overlay clips were baked with the machine rule (overlay_offsets), which keeps every node whose
default value is not the identity.  A vehicle clip's default data is the whole rest pose, so each overlay ADDED every node's bind translation again
(and composed its bind rotation twice): the wheels, turret and gun were drawn at twice their distance from the chassis, with a streak of stretched
triangles to them.  OpenCE models/model_animations.c overlay_animation_apply reads frame data for the nodes the antr flags only.

* tests/vehicle_pose_test.c runs the sequence of level.c pose_vehicle on the real assets_build/a30 models.pak + anims.pak (skipped without them).
* The converter rule (convert_anims.bake_values tag_flags) is checked on a synthetic clip.
Nothing here touches a user directory: the harness lives in a temporary directory and assets_build is only read.
"""
import os
from pathlib import Path
import shutil
import struct
import subprocess
import sys
import tempfile
import unittest

import numpy as np

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))
from tests import invader_defs   # the invader schema: skipped, named, when the definitions are absent (no KeyError)
INVADER = invader_defs.present()
if INVADER:
    import anim_lib as al   # noqa: E402
else:
    al = None
if INVADER:
    import convert_anims as ca   # noqa: E402
else:
    ca = None

A30 = ROOT / "assets_build" / "a30"
CC = shutil.which(os.environ.get("CC", "gcc"))


def clip(rest_rot, rest_pos, rot_flags, pos_flags, frames=2):
    """an overlay clip over 2 nodes whose default (non animated) values are the nodes' rest pose, as the Warthog antr stores them"""
    a = al.Anim()
    a.name, a.type, a.frames, a.loop, a.next, a.data = "x", 1, frames, 0, -1, True
    a.rot = np.tile(np.asarray(rest_rot, np.float32), (frames, 1, 1))
    a.pos = np.tile(np.asarray(rest_pos, np.float32), (frames, 1, 1))
    a.scale = np.ones((frames, 2), np.float32)
    a.rot_flags, a.pos_flags = rot_flags, pos_flags
    return a


@unittest.skipUnless(INVADER, invader_defs.REASON)
class VehicleOverlayBakeTests(unittest.TestCase):
    def flags_of(self, blob, nodes=2):
        table = 64 + ((nodes * 2 + 3) & ~3)
        offset = struct.unpack_from("<I", blob, table + 40)[0]
        return list(blob[offset:offset + nodes])

    def test_vehicle_overlay_keeps_only_the_nodes_the_tag_flags(self):
        rest_rot = [[0, 0, 0, 1], [0, 0.643, 0, 0.766]]   # node 1 rests rotated, as the Warthog's steering wheel does
        rest_pos = [[0, 0, 0.42], [0.147, 0.17, 0.12]]
        a = clip(rest_rot, rest_pos, [False, False], [False, False])
        a.rot[1, 0] = (0, 0.1, 0, 0.995)   # node 0 turns on frame 1 and is flagged
        a.rot_flags = [True, False]
        nodes = [("a", -1), ("b", 0)]
        machine, _, _ = ca.bake_values(nodes, [a], overlay_offsets=True)
        vehicle, _, _ = ca.bake_values(nodes, [a], overlay_offsets=False, tag_flags=True)
        # doors spec F1 and the 2026-10-21 shield tester fix: the machine rule keeps a constant rotation AND a constant translation only for a node the tag flags
        # (overlay_animation_apply_scaled), so node 1's rest offset is no longer baked (a10's `shield charge` gizmo was lifted off its machine by it)
        self.assertEqual(self.flags_of(machine), [1, 0], "the machine rule keeps the flagged rotation of node 0 and nothing of node 1's rest pose")
        self.assertEqual(self.flags_of(vehicle), [1, 0], "a vehicle overlay carries the flagged rotation of node 0 and nothing else")

    def test_vehicle_graph_is_baked_with_the_tag_flags(self):
        source = (ROOT / "tools/assets/convert_anims.py").read_text()
        self.assertIn("tag_flags=bool(vehicle)", source)
        self.assertRegex(source, r"overlay_offsets=model_nodes is not None and not tag_flags")


@unittest.skipUnless(CC and (A30 / "anims.pak").exists() and (A30 / "models.pak").exists(), "host compiler or the built a30 packs unavailable")
@unittest.skipUnless(INVADER, invader_defs.REASON)
class RealWarthogPoseTests(unittest.TestCase):
    def test_every_warthog_node_stays_on_the_chassis(self):
        with tempfile.TemporaryDirectory() as directory:
            exe = Path(directory) / "vehicle_pose_test"
            subprocess.run([CC, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror", "-I" + str(ROOT / "src"), "-I" + str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"),
                            str(ROOT / "tests/vehicle_pose_test.c"), str(ROOT / "src/anim.c"), str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/source/sw/shz_xmtrx_sw.c"),
                            "-lm", "-o", str(exe)], check=True, capture_output=True, text=True)
            run = subprocess.run([str(exe), str(A30)], capture_output=True, text=True)
            self.assertEqual(run.returncode, 0, run.stdout[-3000:] + run.stderr)
            self.assertIn(" 0 failures", run.stdout)


if __name__ == "__main__":
    unittest.main()
