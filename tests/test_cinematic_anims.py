"""Offline compressed animation regressions: defaults, interpolation, bounds."""
from pathlib import Path
import struct
import sys
import unittest

import numpy as np

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools/assets"))
from tests import invader_defs   # the invader schema: skipped, named, when the definitions are absent (no KeyError)
INVADER = invader_defs.present()
if INVADER:
    import anim_lib as al   # noqa: E402
else:
    al = None


@unittest.skipUnless(INVADER, invader_defs.REASON)
class CompressedAnimationTests(unittest.TestCase):
    def test_source_packed_quaternion_identity_and_signed_axis(self):
        np.testing.assert_allclose(al.quaternion6(struct.pack("<3H", 0, 0, 0x7ff), 0), [0, 0, 0, 1])
        np.testing.assert_allclose(al.quaternion6(struct.pack("<3H", 0x8000, 0, 0), 0), [-1, 0, 0, 0])

    def test_default_to_later_keyframe_and_hold(self):
        # One node: fixed identity rotation, animated x translation. Its first
        # key is frame 2, so frames 0..1 interpolate from the source default.
        data = bytearray(108)
        struct.pack_into("<11I", data, 0, 44, 44, 50, 52, 56, 60, 72, 96, 96, 96, 96)
        struct.pack_into("<3H", data, 44, 0, 0, 0x7ff)
        struct.pack_into("<I", data, 52, 2)
        struct.pack_into("<2H", data, 56, 2, 4)
        struct.pack_into("<3f", data, 60, 0, 1, 2)
        struct.pack_into("<6f", data, 72, 4, 1, 2, 8, 1, 2)
        r, p, s = al.compressed_frames(data, 1, 6, [False], [True], [False])
        np.testing.assert_allclose(p[:, 0, 0], [0, 2, 4, 6, 8, 8])
        np.testing.assert_allclose(r[:, 0], np.tile([0, 0, 0, 1], (6, 1)))
        np.testing.assert_allclose(s, 1)
        struct.pack_into("<2H", data, 56, 4, 2)
        with self.assertRaises(ValueError):
            al.compressed_frames(data, 1, 6, [False], [True], [False])

    def test_extracted_bridge_clips_move_and_have_finite_rotations(self):
        root = ROOT / "assets_build/a10"
        if not (root / "tags.pak").exists():
            self.skipTest("converted owned tags unavailable")
        from convert_collision import read_pak
        tags = read_pak(root)
        nodes, clips = al.load_antr(tags[1750][1], decode_compressed=True)
        clip = next(a for a in clips if a.name == "how_did_they")
        self.assertEqual(clip.frames, 184)
        self.assertEqual(clip.rot.shape, (184, len(nodes), 4))
        self.assertTrue(np.isfinite(clip.pos).all())
        np.testing.assert_allclose(np.linalg.norm(clip.rot, axis=2), 1, atol=1e-5)
        self.assertGreater(float(np.max(np.ptp(clip.rot, axis=0))), 0.1)


if __name__ == "__main__":
    unittest.main()
