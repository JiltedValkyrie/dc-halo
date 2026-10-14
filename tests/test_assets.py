"""Format checks for the a10 asset converters. Synthetic fixtures only; no copyrighted game data."""
import importlib.util
import sys
from pathlib import Path
import struct
import unittest

import numpy as np

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tools" / "assets"))


def load(name):
    spec = importlib.util.spec_from_file_location(name, ROOT / "tools" / "assets" / f"{name}.py")
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


bitmaps = load("convert_bitmaps")
sfx = load("sfx_areas")
models = load("convert_models")


class TextureTests(unittest.TestCase):
    def test_twiddle_is_a_permutation_with_x_on_odd_bits(self):
        t, lin = bitmaps.twiddle_order(8)
        self.assertEqual(sorted(t.tolist()), list(range(64)))
        # pixel (x=1,y=0) -> index 2, (x=0,y=1) -> index 1 (PowerVR layout)
        self.assertEqual(int(t[lin.tolist().index(1)]), 2)
        self.assertEqual(int(t[lin.tolist().index(8)]), 1)

    def test_morton_unswizzle_roundtrip(self):
        w = h = 4
        linear = np.arange(w * h, dtype=np.uint8).reshape(h, w, 1)
        xs = [sum(((x >> i) & 1) << (2 * i) for i in range(2)) for x in range(w)]
        ys = [sum(((y >> i) & 1) << (2 * i + 1) for i in range(2)) for y in range(h)]
        swz = bytearray(w * h)
        for y in range(h):
            for x in range(w):
                swz[xs[x] | ys[y]] = linear[y, x, 0]
        out = bitmaps.morton_unswizzle(bytes(swz), w, h, 1)
        self.assertTrue((out == linear).all())

    def test_vq_blob_size(self):
        side = 32
        px = [np.zeros((s, s), np.uint16) for s in (32, 16, 8, 4, 2, 1)]
        blob = bitmaps.vq_encode(px, bitmaps.FMT_565)
        blocks = sum(max(1, (s // 2)) ** 2 for s in (32, 16, 8, 4, 2, 1))
        self.assertEqual(len(blob), 2048 + blocks)

    def test_side_for_clamps(self):
        self.assertEqual(bitmaps.side_for(512, 512, 128), 128)
        self.assertEqual(bitmaps.side_for(60, 30, 128), 64)


class ModelTests(unittest.TestCase):
    def test_strip_to_list_skips_degenerates(self):
        self.assertEqual(models.strip_to_list([0, 1, 2, 3]), [0, 1, 2, 2, 1, 3])
        self.assertEqual(models.strip_to_list([0, 1, 2, 2]), [0, 1, 2])

    def test_unpack_normal_axes(self):
        n = models.unpack_normal(np.array([0x3FF, 0x1FF << 22], dtype=np.uint32))
        self.assertAlmostEqual(float(n[0][0]), 1.0, places=2)   # x = +max
        self.assertAlmostEqual(float(n[1][2]), 1.0, places=2)   # z = +max


class SfxIndexTests(unittest.TestCase):
    def test_index_layout(self):
        import tempfile
        e = lambda tag, off, ch=1, samples=100: dict(tag=tag, offset=off, size=64, rate=11025, channels=ch, samples=samples)
        groups = {"common": dict(entries=[e(5, 0), e(5, 64), e(9, 128, ch=2)]), "script": dict(entries=[]),
                  "a": dict(entries=[e(7, 0, samples=70000)])}
        preload = {"a": dict(entries=[["a", 0], ["common", 1]])}
        with tempfile.TemporaryDirectory() as d:
            path = Path(d) / "i.bin"
            sfx.write_index(path, groups, preload, ["a"])
            b = path.read_bytes()
        self.assertEqual(b[:4], b"DCSX")
        version, ng, ne, na, nt, npre = struct.unpack_from("<6I", b, 4)
        self.assertEqual((version, ng, ne, na, nt, npre), (1, 3, 4, 1, 3, 2))
        entries = 28 + ng * 24
        flags = [struct.unpack_from("<IIIIHBBHH", b, entries + 24 * i)[8] for i in range(ne)]
        self.assertEqual(flags, [0, 0, 1, 1])      # stereo and over-long sounds are flagged unplayable
        perms = [struct.unpack_from("<IIIIHBBHH", b, entries + 24 * i)[7] for i in range(ne)]
        self.assertEqual(perms, [0, 1, 0, 0])
        self.assertEqual(len(b), entries + ne * 24 + nt * 12 + na * 24 + npre * 4)


if __name__ == "__main__":
    unittest.main()
