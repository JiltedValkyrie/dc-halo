"""F-MODEL-STRIP-ORDER (Cortana 2026-11-15): tools/assets/model_strips.py reorders the triangles of an opaque part so level.c draw_part's runtime strip join sends fewer
vertices. Same triangles, same winding (a cyclic rotation of a triple only), deterministic; blended parts keep their order."""
import random
import struct
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))
import model_strips as ms  # noqa: E402


def grid(w, h, shuffle_seed=None):
    tris = []
    for y in range(h):
        for x in range(w):
            a, b, c, d = y * (w + 1) + x, y * (w + 1) + x + 1, (y + 1) * (w + 1) + x, (y + 1) * (w + 1) + x + 1
            tris += [(a, c, b), (b, c, d)]
    if shuffle_seed is not None:
        random.Random(shuffle_seed).shuffle(tris)
    return [v for t in tris for v in t]


def triangle_set(indices):
    return sorted(ms._canonical(tuple(indices[i:i + 3])) for i in range(0, len(indices), 3))


class Order(unittest.TestCase):
    def test_same_triangles_same_winding(self):
        for seed in (None, 1, 2, 3):
            src = grid(9, 7, seed)
            out = ms.order_triangles(src)
            self.assertEqual(triangle_set(out), triangle_set(src))
            self.assertEqual(len(out), len(src))

    def test_every_triple_is_a_rotation_of_a_source_triple(self):
        src = grid(6, 6, 5)
        out = ms.order_triangles(src)
        have = {ms._canonical(tuple(src[i:i + 3])) for i in range(0, len(src), 3)}
        for i in range(0, len(out), 3):
            self.assertIn(ms._canonical(tuple(out[i:i + 3])), have)

    def test_a_shuffled_grid_sends_far_fewer_vertices(self):
        src = grid(16, 16, 7)
        before, after = ms.vertices_sent(src), ms.vertices_sent(ms.order_triangles(src))
        self.assertLess(after, before * 0.75)
        self.assertLessEqual(after / (len(src) // 3), 1.7)

    def test_an_ordered_grid_does_not_get_worse(self):
        src = grid(16, 16)
        self.assertLessEqual(ms.vertices_sent(ms.order_triangles(src)), ms.vertices_sent(src))

    def test_deterministic(self):
        src = grid(12, 9, 11)
        self.assertEqual(ms.order_triangles(src), ms.order_triangles(list(src)))

    def test_degenerate_and_tiny_parts(self):
        self.assertEqual(ms.order_triangles([]), [])
        self.assertEqual(ms.order_triangles([0, 1, 2]), [0, 1, 2])
        self.assertEqual(ms.order_triangles([0, 1, 2, 2, 1, 3]), [0, 1, 2, 2, 1, 3])
        dup = [0, 1, 2, 0, 1, 2, 0, 1, 2, 3, 3, 3]   # a repeated triangle and a collapsed one
        self.assertEqual(triangle_set(ms.order_triangles(dup)), triangle_set(dup))

    def test_the_count_matches_draw_parts_join(self):
        self.assertEqual(ms.vertices_sent([0, 1, 2, 2, 1, 3, 2, 3, 4]), 3 + 1 + 1)   # each next triangle shares the last edge
        self.assertEqual(ms.vertices_sent([0, 1, 2, 5, 6, 7]), 6)


class Wiring(unittest.TestCase):
    def test_converter_calls_it_for_opaque_and_tested_parts_only(self):
        s = (ROOT / "tools/assets/convert_models.py").read_text(encoding="utf-8").replace(chr(13) + chr(10), chr(10))
        self.assertIn("import model_strips as ms", s)
        self.assertIn("STRIP_ORDER = True", s)
        self.assertIn('if STRIP_ORDER and not GALLERY and 0 <= sh < len(shaders) and cb.base_map(shaders[sh]["shader"])[1] in ms.STRIP_KINDS:', s)
        self.assertEqual(ms.STRIP_KINDS, (0, 3))
        self.assertLess(s.index("ms.order_triangles("), s.index('parts.append((sh, flags, vcount, nv, icount, len(tris), p["centroid"]))'))


class BakedModels(unittest.TestCase):
    """Real blobs, when a map has been built here: fewer vertices sent, never more."""

    def test_baked_blob_parts(self):
        pak = ROOT / "assets_build" / "d40" / "models.pak"
        if not pak.exists():
            self.skipTest("no baked d40 models.pak here")
        p = pak.read_bytes()
        magic, count = struct.unpack("<4sI", p[:8])
        now = after = tris_n = 0
        for i in range(min(count, 40)):
            _, off, size = struct.unpack("<III", p[8 + 12 * i:20 + 12 * i])
            b = p[off:off + size]
            if b[:4] != b"DCMD":
                continue
            offs = struct.unpack("<9I", b[36:72])
            for g in range(struct.unpack("<8H", b[4:20])[6]):
                po = offs[6] + g * 40
                _, _, fi, ic = struct.unpack("<IIII", b[po + 4:po + 20])
                idx = list(struct.unpack("<%dH" % ic, b[offs[8] + fi * 2:offs[8] + fi * 2 + ic * 2]))
                out = ms.order_triangles(idx)
                self.assertEqual(triangle_set(out), triangle_set(idx))
                now += ms.vertices_sent(idx)
                after += ms.vertices_sent(out)
                tris_n += ic // 3
        self.assertGreater(tris_n, 0)
        self.assertLess(after, now * 0.9)


if __name__ == "__main__":
    unittest.main()
