"""Cortana's viewer clips (tools/assets/h2_cortana_anims.py, h2_codecs.py): the Halo 2 keyframe decoder on a hand-made block, the graph append
(src/anim.c anim_set_append's Python twin), the 'DCMT' montage table and the clip names. No game data needed."""
import struct
import sys
import unittest
from pathlib import Path

import numpy as np

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))
import h2_codecs as hc  # noqa: E402
import h2_cortana_anims as hca  # noqa: E402


def keyframe_block(codec, frames, keys):
    """One rotation channel, one translation channel; keys: [(frame, quat int16 x4, translation)]."""
    fsize = hc.KEYFRAME_CODECS[codec]
    n = len(keys)
    head = 0x30 + 4                       # header + one rotation run
    truns = head
    rframes = truns + 4
    tframes = rframes + n * fsize
    rkeys = (tframes + n * fsize + 3) & ~3
    tkeys = rkeys + n * 8
    end = tkeys + n * 12
    d = bytearray(end)
    d[0:4] = bytes([codec, 1, 1, 0])
    struct.pack_into("<8i", d, 12, truns, 0, rframes, tframes, 0, rkeys, tkeys, 0)
    struct.pack_into("<I", d, 0x30, n)    # run: first key 0, count n
    struct.pack_into("<I", d, truns, n)
    fmt = "<B" if fsize == 1 else "<H"
    for k, (f, q, t) in enumerate(keys):
        struct.pack_into(fmt, d, rframes + k * fsize, f)
        struct.pack_into(fmt, d, tframes + k * fsize, f)
        struct.pack_into("<4h", d, rkeys + 8 * k, *q)
        struct.pack_into("<3f", d, tkeys + 12 * k, *t)
    return bytes(d)


class KeyframeDecoder(unittest.TestCase):
    def test_byte_and_word_keyframes_blend_between_keys(self):
        for codec in (4, 5, 6, 7):
            d = keyframe_block(codec, 5, [(0, (0, 0, 0, 32767), (0.0, 0.0, 0.0)), (4, (32767, 0, 0, 0), (4.0, 0.0, 2.0))])
            rot, pos, dev, info, _ = hc._keyframe_table(d, [3], [7], 5)
            self.assertEqual(info["bad_runs"], 0)
            q = rot[3]
            self.assertTrue(np.allclose(np.linalg.norm(q, axis=1), 1.0))
            self.assertTrue(np.allclose(q[0], [0, 0, 0, 1]) and np.allclose(q[4], [1, 0, 0, 0]))
            # frame 2: normalize(2 a + 2 b) (weights next - f, f - key)
            self.assertTrue(np.allclose(q[2], np.array([1, 0, 0, 1]) / np.sqrt(2), atol=1e-4))
            self.assertTrue(np.allclose(pos[7][1], [1.0, 0.0, 0.5]))


class GraphAppend(unittest.TestCase):
    def graph(self, names, frames):
        class C:
            pass
        clips = []
        for name, f in zip(names, frames):
            c = hca.Clip(name, np.tile([0.0, 0.0, 0.0, 1.0], (f, 2, 1)) + np.linspace(0, 0.1, f)[:, None, None] * [1, 0, 0, 0],
                         np.zeros((f, 2, 3)))
            clips.append(c)
        import convert_anims as ca
        blob, count, _ = ca.bake_values([("root", -1), ("child", 0)], clips)
        return blob

    def test_base_clips_keep_their_index_and_bytes(self):
        base = self.graph(["stand unarmed idle%1", "b"], [4, 3])
        extra = self.graph(["H2 idle 0", "H2 05b 01", "H1 X20 cross arms"], [5, 2, 6])
        out = hca.append_graph(base, extra)
        g, gb, ge = hca.read_graph(out), hca.read_graph(base), hca.read_graph(extra)
        self.assertEqual([c["name"] for c in g["clips"]], [c["name"] for c in gb["clips"] + ge["clips"]])
        for i in range(2):
            self.assertTrue(np.array_equal(hca.sample_graph(out, i), hca.sample_graph(base, i)))
        for i in range(3):
            self.assertTrue(np.array_equal(hca.sample_graph(out, 2 + i), hca.sample_graph(extra, i)))


class Montages(unittest.TestCase):
    def test_round_trip_and_order(self):
        clips = [(8, "H1 X20 cross arms"), (9, "H2 idle 0"), (10, "H2 idle 1"), (11, "H1 C40 05 sodoff"), (12, "H2 posing 3"), (13, "H2 05b 01")]
        blob, names = hca.montage_blob(clips, 4)
        rows = hca.read_montages(blob)
        self.assertEqual([r[0] for r in rows], list(hca.MONTAGES))
        self.assertEqual(rows[0][1], [(9, 0, 0), (10, 0, 1), (4, 0, 2)])   # the Halo 2 idles, then her gameplay graph's stand idle
        self.assertEqual(rows[1][1], [(8, 1, 0)])
        self.assertEqual(rows[2][1], [(11, 2, 0)])
        self.assertEqual(rows[3][1], [(12, 3, 0), (13, 3, 1)])
        self.assertEqual(len(blob), hca.MONTAGE_HEAD.size + 4 * hca.MONTAGE_ROW.size + 7 * hca.MONTAGE_ENTRY.size)

    def test_key_is_free(self):
        import convert_anims as ca
        used = {ca.GRAPH_KEY, ca.ARMS_KEY, ca.STANCE_KEY, ca.DEVICE_KEY, ca.DAMAGE_KEY, ca.FIRE_KEY, ca.MELEE_KEY, ca.MOUTH_KEY, ca.AIM_KEY}
        self.assertNotIn(hca.MONTAGE_KEY, used)
        self.assertEqual(hca.MONTAGE_KEY & 0x80FFFFFF, 0)


class Names(unittest.TestCase):
    def test_names_short_and_unique(self):
        names = [n for _, n in hca.H1_X20_CLIPS + hca.H2_BODY_CLIPS] + [s[3] for s in hca.H2_SCENES]
        names += [hca.c40_label(n) for n in ("c40-clip00-intronodialoge", "c40-clip05-sodoff", "c40-clip14-weneed")]
        self.assertEqual(len(names), len(set(names)))
        self.assertTrue(all(len(n) <= hca.NAME_MAX for n in names), names)
        self.assertEqual(hca.c40_label("c40-clip05-sodoff"), "H1 C40 05 sodoff")
        self.assertEqual(len(hca.H2_SCENES), 12)
        self.assertEqual(len(hca.H1_X20_CLIPS), 8)


if __name__ == "__main__":
    unittest.main()
