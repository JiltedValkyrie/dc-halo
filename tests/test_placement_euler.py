"""#16: every scenario placement is oriented the OpenCE way (objects/objects.c:4101 object_new_from_scenario -> math/matrix_math.c:656-686
matrix4x3_rotation_from_angles; src/euler_ce.h), not by level.c rotation() (Rz(yaw) Ry(pitch) Rx(roll), pitch down positive). The two agree for yaw alone or roll alone;
a pitch or two angles tilted trees, rocks, crashed ships and the c10 door_blast_collision slabs the wrong way (collision and mesh, objcoll takes the same p->r).
The a10 command displays (F78, machines 'command display') have no angle at all: their matrix is identical under both, proven here from the baked scenario when it is present."""
import json
import math
import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
LEVEL = (ROOT / "src" / "level.c").read_text(encoding="utf-8", errors="replace").replace("\r\n", "\n")


def old_rotation(yaw, pitch, roll):   # level.c rotation()
    cy, sy, cp, sp, cr, sr = math.cos(yaw), math.sin(yaw), math.cos(pitch), math.sin(pitch), math.cos(roll), math.sin(roll)
    return [cy * cp, cy * sp * sr - sy * cr, cy * sp * cr + sy * sr,
            sy * cp, sy * sp * sr + cy * cr, sy * sp * cr - cy * sr,
            -sp, cp * sr, cp * cr]


def ce_rotation(yaw, pitch, roll):    # matrix_math.c:656-686, axes (forward, left, up) as columns
    cy, sy, cp, sp, cr, sr = math.cos(yaw), math.sin(yaw), math.cos(pitch), math.sin(pitch), math.cos(roll), math.sin(roll)
    n = [[cy * cp, sy * cr - cy * sp * sr, cy * sp * cr + sy * sr],
         [-sy * cp, sy * sp * sr + cy * cr, cy * sr - sy * sp * cr],
         [-sp, -cp * sr, cp * cr]]
    return [n[c][r] for r in range(3) for c in range(3)]   # r[3 * row + column]


def differs(a, b):
    return max(abs(x - y) for x, y in zip(a, b)) > 1e-3


class PlacementEulerTests(unittest.TestCase):
    def test_every_placement_uses_the_opence_matrix(self):
        i = LEVEL.index("memcpy(p->pos, f, 12);")
        self.assertIn("euler_ce_rotation(f[3], f[4], f[5], 0.0f, p->r);", LEVEL[i:i + 200])
        self.assertNotIn("rotation(f[3], f[4], f[5], p->r);", LEVEL.replace("euler_ce_rotation(f[3], f[4], f[5], 0.0f, p->r);", ""))

    def test_the_two_formulas_agree_for_one_angle_and_part_for_pitch_and_pairs(self):
        for angle in (0.5, -1.2, 2.9):
            self.assertFalse(differs(old_rotation(angle, 0, 0), ce_rotation(angle, 0, 0)))    # yaw alone
            self.assertFalse(differs(old_rotation(0, 0, angle), ce_rotation(0, 0, angle)))    # roll alone
            self.assertTrue(differs(old_rotation(0, angle, 0), ce_rotation(0, angle, 0)))     # pitch alone (Parity p16)
        self.assertTrue(differs(old_rotation(0.5, 0.3, 0), ce_rotation(0.5, 0.3, 0)))         # two angles

    def test_a10_command_displays_keep_their_matrix(self):
        inv = ROOT / "assets_build" / "a10" / "campaign" / "inventory.json"
        if not inv.exists():
            self.skipTest("a10 campaign inventory not built")
        data = json.loads(inv.read_text(encoding="utf-8"))
        palette = data["machine palette"]
        seen = 0
        for m in data["machines"]:
            if "command display" not in palette[m["type"]]["name"]["path"]:
                continue
            seen += 1
            yaw, pitch, roll = m["rotation"]
            self.assertFalse(differs(old_rotation(yaw, pitch, roll), ce_rotation(yaw, pitch, roll)), m)   # F78 stays byte identical
        self.assertGreater(seen, 0)
        for s in data["scenery"]:   # the F78 command display model also stands as scenery on some builds: same rule
            if "command display" in data["scenery palette"][s["type"]]["name"]["path"]:
                yaw, pitch, roll = s["rotation"]
                self.assertFalse(differs(old_rotation(yaw, pitch, roll), ce_rotation(yaw, pitch, roll)), s)


if __name__ == "__main__":
    unittest.main()
