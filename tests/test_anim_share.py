"""F-HEAP-GATE: byte-equal clips of a DCN2 graph stored once; every row still reads the same clip."""
import struct
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools/assets"))
from tests import invader_defs   # the invader schema: skipped, named, when the definitions are absent (no KeyError)
INVADER = invader_defs.present()
if INVADER:
    import convert_anims as ca   # noqa: E402
else:
    ca = None


def graph(clips):
    table = 64 + 4
    start = table + 48 * len(clips)
    head = bytearray(b"DCN2" + struct.pack("<HH", 1, len(clips)) + b"\xff" * 56 + struct.pack("<h", -1) + b"\0\0")
    data, rows = bytearray(), bytearray()
    for i, (frames, body) in enumerate(clips):
        rows += (b"c%d" % i).ljust(32, b"\0") + struct.pack("<HHhHIBBH", frames, 0, -1, 0, start + len(data), 0, 0, 0)
        data += body
    return bytes(head + rows + data)


def read(blob):
    n = struct.unpack_from("<H", blob, 6)[0]
    return [struct.unpack_from("<I", blob, 68 + 48 * i + 40)[0] for i in range(n)]


@unittest.skipUnless(INVADER, invader_defs.REASON)
class Share(unittest.TestCase):
    def test_equal_clips_share_and_read_the_same(self):
        a, b = b"\1" * 16, b"\2" * 8
        out = ca.share_equal_clips(graph([(2, a), (1, b), (2, a)]))
        self.assertEqual(len(out), 68 + 3 * 48 + 24)
        off = read(out)
        self.assertEqual(off[0], off[2])
        self.assertEqual(out[off[0]:off[0] + 16], a)
        self.assertEqual(out[off[1]:off[1] + 8], b)

    def test_other_frame_count_stays_apart(self):
        a = b"\1" * 16
        off = read(ca.share_equal_clips(graph([(2, a), (4, a)])))
        self.assertNotEqual(off[0], off[1])

    def test_bake_check_and_clip_bytes_fail_loud(self):
        a, b = b"\1" * 16, b"\2" * 8
        whole = graph([(2, a), (1, b), (2, a)])
        out = ca.share_equal_clips(whole)
        self.assertEqual(ca.check_shared_clips(whole, out), 16)
        bad = bytearray(out)
        bad[-1] ^= 1
        with self.assertRaises(ValueError):
            ca.check_shared_clips(whole, bytes(bad))
        self.assertEqual(ca.clip_bytes(whole), [16, 8, 16])
        with self.assertRaises(AssertionError):
            ca.clip_bytes(out)

    def test_baked_sizes_read_a_shared_graph(self):
        a, b = b"\1" * 16, b"\2" * 8
        self.assertEqual(ca.baked_clip_bytes(ca.share_equal_clips(graph([(2, a), (1, b), (2, a)]))), [16, 8, 16])

    def test_only_the_heap_gate_maps(self):   # a30 (a30_b), b40 (b40_a / b40_b): F-HEAP-GATE; a10 and the rest keep their bytes
        self.assertEqual(ca.SHARE_CLIP_MAPS, frozenset({"a30", "b40"}))


if __name__ == "__main__":
    unittest.main()
