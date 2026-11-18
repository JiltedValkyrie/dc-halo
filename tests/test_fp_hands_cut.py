"""The first person hands' Performance lod0 (tracker F158, her pick 2026-11-01: convert_models.py HAND_PART_CUTS): each finger cut alone from the source, so no stakes and
no flat slabs, within LOW + 80 triangles of the old 0.5 cut (990), and no hole where the cut pieces meet. Needs the a10 tags; skips without them."""
import struct
import sys
import unittest
from pathlib import Path
from unittest import mock

import numpy as np

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))
sys.path.insert(0, str(ROOT / "tests"))
import xiso_config  # noqa: E402   (HALO_XISO: the environment, then config/config.local, else a skip naming the key)
import convert_models as cm  # noqa: E402

HANDS = "characters\\cyborg\\fp\\fp"
OLD_LOW_TRIS = 990
SOURCE_OPEN_EDGES = 20   # both parts of the whole source together


def lod0(blob):
    """The base geometry of a DCMD blob -> (vertices as VOUT, triangles (T, 3), [(shader, triangles)])."""
    offs = struct.unpack_from("<9I", blob, 36)
    vcount, icount = struct.unpack_from("<II", blob, 20)
    first, count = struct.unpack_from("<HH", blob, offs[5])
    vertices = np.frombuffer(blob, cm.VOUT, vcount, offs[7])
    indices = np.frombuffer(blob, "<u2", icount, offs[8])
    vs, ts, parts, base = [], [], [], 0
    for k in range(first, first + count):
        shader, _, fv, vn, fi, inn = struct.unpack_from("<hHIIII", blob, offs[6] + 40 * k)
        vs.append(vertices[fv:fv + vn])
        ts.append(indices[fi:fi + inn].reshape(-1, 3).astype(np.int64) + base)
        parts.append((shader, inn // 3))
        base += vn
    return np.concatenate(vs), np.concatenate(ts), parts


def open_edges(v, tris):
    """Edges (rounded position pairs) only one triangle uses: a texture seam's two vertices count as one position."""
    keys = [tuple(round(float(c), 4) for c in p) for p in v["p"]]
    use = {}
    for tri in np.asarray(tris).reshape(-1, 3):
        for x, y in ((tri[0], tri[1]), (tri[1], tri[2]), (tri[2], tri[0])):
            e = tuple(sorted((keys[x], keys[y])))
            use[e] = use.get(e, 0) + 1
    return {e for e, n in use.items() if n == 1}


def distance_to(points, p, t):
    """Each point's distance to the nearest triangle."""
    a, b, c = (p[t[:, k]].astype(np.float64) for k in range(3))
    ab, ac = b - a, c - a
    d00, d01, d11 = (ab * ab).sum(1), (ab * ac).sum(1), (ac * ac).sum(1)
    out = []
    for q in points:
        ap = q - a
        d20, d21 = (ap * ab).sum(1), (ap * ac).sum(1)
        de = np.maximum(d00 * d11 - d01 * d01, 1e-14)
        v, w = np.clip((d11 * d20 - d01 * d21) / de, 0, 1), np.clip((d00 * d21 - d01 * d20) / de, 0, 1)
        s = np.maximum(v + w, 1e-9)
        f = np.where(s > 1, 1 / s, 1)
        out.append(np.linalg.norm(a + ab * (v * f)[:, None] + ac * (w * f)[:, None] - q, axis=1).min())
    return np.array(out)


class HandsCut(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        try:
            import halotags as ht
            cls.m = xiso_config.load_map("a10")
            cls.tag = next(t for t in cls.m.find("mode") if t.path == HANDS)
        except Exception as e:  # noqa: BLE001
            raise unittest.SkipTest(f"a10 tags unavailable: {e!r}")
        cls.names = [x["name"] for x in cls.tag.node["nodes"]]
        with mock.patch.object(cm, "DECIMATE", cm.MODEL_DECIMATE[HANDS]):
            cls.blob, cls.stats, _ = cm.convert(cls.m, cls.tag)
        cls.v, cls.t, cls.parts = lod0(cls.blob)

    def test_budget(self):
        self.assertLessEqual(self.stats["triangles"], OLD_LOW_TRIS + 80)
        self.assertGreater(self.stats["triangles"], OLD_LOW_TRIS)
        self.assertEqual(len(self.t), self.stats["triangles"])

    def test_every_finger_keeps_its_share(self):
        count = {}
        tips = {}
        for tri in self.t:
            nodes = [self.names[int(self.v["n0"][i])] for i in tri]
            hit = next((x for x in nodes if any(f in x for f in cm.HAND_FINGERS)), None)
            if hit:
                key = (hit.split()[1], next(f for f in cm.HAND_FINGERS if f in hit))
                count[key] = count.get(key, 0) + 1
        for i in np.unique(self.t):
            name = self.names[int(self.v["n0"][i])]
            if name.endswith(" tip"):
                tips[name] = tips.get(name, 0) + 1
        self.assertEqual(len(count), 10)
        self.assertGreaterEqual(min(count.values()), 30, count)   # the old cut: 26 a finger on average, spent unevenly
        self.assertEqual(len(tips), 10)
        self.assertGreaterEqual(min(tips.values()), 4, tips)

    def source_part(self):
        v, tris = cm.read_part(self.m, self.tag.node["geometries"][0]["parts"][cm.HAND_PART_CUTS[HANDS][0]])
        return v, tris

    def test_the_pieces_meet_without_a_hole(self):
        """Before orient (which doubles a weak triangle and would hide a gap): the cut part's open edges are the source part's, and no vertex moved."""
        v, tris = self.source_part()
        cut_v, cut_t = cm.hand_part_cut(v, tris, self.names, cm.HAND_PART_CUTS[HANDS][1:])
        self.assertEqual(open_edges(cut_v, cut_t), open_edges(v, tris))
        self.assertTrue({tuple(x) for x in cut_v["p"].tolist()} <= {tuple(x) for x in v["p"].tolist()})

    def test_skin_and_uv_are_the_sources(self):
        v, tris = self.source_part()
        cut_v, _ = cm.hand_part_cut(v, tris, self.names, cm.HAND_PART_CUTS[HANDS][1:])
        self.assertTrue(set(cut_v.tobytes()[i:i + 24] for i in range(0, len(cut_v) * 24, 24)) <= set(v.tobytes()[i:i + 24] for i in range(0, len(v) * 24, 24)))

    def test_fingers_stay_near_the_source(self):
        v, tris = self.source_part()
        t = np.array(tris).reshape(-1, 3)
        finger = np.array([any(f in n for f in cm.HAND_FINGERS) for n in self.names])
        points = v["p"][np.unique(t[finger[v["n0"][t]].any(1)])].astype(np.float64)
        d = distance_to(points, self.v["p"], self.t)
        self.assertLess(d.max(), 0.003)    # the old cut: 0.00423 wu
        self.assertLess(d.mean(), 0.0005)  # the old cut: 0.00118 wu

    def test_tiers_and_armour_part_untouched(self):
        self.assertEqual(self.parts[1][1], 367)   # the armour part keeps the 0.5 cut (368 before the RT audit dropped its one no-area sliver: Junior fp part 1, cm.drop_no_area)
        self.assertEqual([(x["tier"], x["triangles"]) for x in self.stats["tiers"]], [("balanced", 1299), ("fidelity", 1618)])

    def test_same_bytes_every_bake(self):
        with mock.patch.object(cm, "DECIMATE", cm.MODEL_DECIMATE[HANDS]):
            again, _, _ = cm.convert(self.m, self.tag)
        self.assertEqual(again, self.blob)


if __name__ == "__main__":
    unittest.main()
