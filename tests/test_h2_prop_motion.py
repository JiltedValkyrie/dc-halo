"""tools/assets/h2_prop_motion.py and h2_props.spin_table: a whole turn bakes as a spin, a turn
that comes back bakes as a swing, and the spin file keeps the layout src/level.c prop_spin_load
reads (the rows first, so an older engine reading only the rows still works; then each swing
row's keys, 4-byte aligned). No Halo 2 map needed."""
import struct
import sys
import unittest
from pathlib import Path

import numpy as np

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools/assets"))
import h2_prop_motion as pm  # noqa: E402
import h2_props  # noqa: E402

ANTENNA_DEG = (0, 0.95, 6.02, 20, 20, 20, 16.3, 7.03, -5, -17.03, -26.29, -30, -30, -30, -20.92,
               -4.07, 5, 5, 5, 2.5, 0)


def turns_about_z(angles):
    c, s = np.cos(angles), np.sin(angles)
    D = np.zeros((len(angles), 3, 3))
    D[:, 0, 0] = c
    D[:, 0, 1] = -s
    D[:, 1, 0] = s
    D[:, 1, 1] = c
    D[:, 2, 2] = 1.0
    return D


class Kinds(unittest.TestCase):
    def test_whole_turn_is_a_spin(self):
        angles = np.linspace(0.0, 2 * np.pi, 101) % (2 * np.pi)
        axis, signed = pm._axis_turn(turns_about_z(angles))
        self.assertEqual(axis, 2)
        self.assertEqual(pm._kind(axis, signed, 100), ("spin", 2, 1, 100))

    def test_turn_back_is_a_swing(self):
        angles = np.radians(ANTENNA_DEG)
        axis, signed = pm._axis_turn(turns_about_z(angles))
        kind = pm._kind(axis, signed, 1200)
        self.assertEqual(kind[:3], ("swing", 2, 1200))
        np.testing.assert_allclose(np.degrees(kind[3]), ANTENNA_DEG, atol=1e-6)

    def test_off_axis_is_refused(self):
        D = turns_about_z(np.linspace(0.0, 1.0, 5))
        D[:, 2, 0] = 0.1
        self.assertIsNone(pm._axis_turn(D))


class SpinFile(unittest.TestCase):
    def test_layout(self):
        keys = np.radians(ANTENNA_DEG)
        protos = {("a", 1.0): dict(spin=(2, 1, 100)),
                  ("b", 1.0): dict(spin=None, swing=(2, 1200, keys))}
        tags = {("a", 1.0): 0x00F60401, ("b", 1.0): 0x00F60403}
        out, _turning, _swinging = h2_props.spin_table(tags, protos)
        self.assertEqual(out[:4], b"DCSP")
        count, = struct.unpack_from("<I", out, 4)
        self.assertEqual(count, 2)
        rows = [h2_props.SPIN_ROW.unpack_from(out, 8 + 8 * k) for k in range(count)]
        self.assertEqual(rows[0], (0x00F60401, 2, 1, 100))
        self.assertEqual(rows[1], (0x00F60403, h2_props.SWING_AXIS0 + 2, 1, 1200))
        at = 8 + 8 * count
        self.assertEqual(at % 4, 0)
        n, zero = h2_props.SWING_KEYS.unpack_from(out, at)
        self.assertEqual((n, zero), (len(keys), 0))
        got = np.frombuffer(out, "<f4", n, at + h2_props.SWING_KEYS.size)
        np.testing.assert_allclose(got, keys, atol=1e-6)
        self.assertEqual(len(out), at + h2_props.SWING_KEYS.size + 4 * n)

    def test_spins_only_unchanged(self):
        protos = {("a", 1.0): dict(spin=(1, -1, 900))}
        out, _t, _s = h2_props.spin_table({("a", 1.0): 7}, protos)
        self.assertEqual(out, b"DCSP" + struct.pack("<I", 1) + struct.pack("<IBbH", 7, 1, -1, 900))


def one_node_poses(offsets, turn=0.0):
    """poses[frame][node] for one node that slides along z by `offsets` (and turns about z)"""
    poses = []
    for z in offsets:
        m = np.eye(4)
        m[2, 3] = z
        m[:3, :3] = turns_about_z(np.array([turn]))[0]
        poses.append([m])
    return poses


class Slide(unittest.TestCase):
    OFFSETS = [0.0, -3.0, -6.0, -6.0, -3.0, 0.0]

    def slide(self, poses):
        loop = list(range(len(poses)))
        return pm._slide(np.zeros(4, np.int64), poses, np.zeros((1, 3)), loop, 300)

    def test_a_node_that_comes_back_is_a_slide(self):
        kind = self.slide(one_node_poses(self.OFFSETS))
        self.assertEqual(kind[:3], ("slide", 2, 300))
        np.testing.assert_allclose(kind[3], self.OFFSETS)

    def test_a_turning_node_is_not(self):
        self.assertIsNone(self.slide(one_node_poses(self.OFFSETS, turn=0.5)))

    def test_a_node_that_does_not_come_back_is_not(self):
        self.assertIsNone(self.slide(one_node_poses([0.0, -3.0, -6.0])))

    def test_layout_slide_rows_come_last_then_the_events(self):
        sound = dict(tick=18, tag=0x4F5B0001, volume=181.0, low=30.0, high=60.0)
        events = dict(sounds=[sound], shake=dict(tick=18, camera=bytes(40)))
        protos = {("a", 1.0): dict(spin=None, slide=(2, 300, np.array(self.OFFSETS)),
                                   events=events),
                  ("b", 1.0): dict(spin=(2, 1, 100))}
        tags = {("a", 1.0): 0x00F60406, ("b", 1.0): 0x00F60404}
        out, _t, _s = h2_props.spin_table(tags, protos)
        self.assertEqual(struct.unpack_from("<I", out, 4)[0], 2)
        self.assertEqual(h2_props.SPIN_ROW.unpack_from(out, 8), (0x00F60404, 2, 1, 100))
        self.assertEqual(h2_props.SPIN_ROW.unpack_from(out, 16),
                         (0x00F60406, h2_props.SLIDE_AXIS0 + 2, 1, 300))
        at = 24 + h2_props.SWING_KEYS.size + 4 * len(self.OFFSETS)
        self.assertEqual(out[at:at + 4], b"DCEV")
        self.assertEqual(struct.unpack_from("<III", out, at + 4), (1, 1, 1))
        self.assertEqual(len(out), at + 16 + 24 + 48)
        self.assertEqual(struct.unpack_from("<III", out, at + 16),
                         (0x00F60406, 18, 0x4F5B0001))


if __name__ == "__main__":
    unittest.main()
