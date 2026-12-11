"""tools/assets/h2_level_cut.py on Zanzibar's level: the cut opens no edge that was closed, no
point on the kept ground's border moves, and no two-sided surface loses its back face.
Skips without zanzibar.map (export/h2/maps or DCE_H2_MAPS)."""
import sys
import unittest
from collections import Counter
from pathlib import Path

import numpy as np

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools/assets"))
import h2_level_cut as h2lc  # noqa: E402
import h2bsp  # noqa: E402

ZANZIBAR = h2bsp.h2map.find_map("zanzibar.map")


def level_mesh(b):
    """Every cluster and placed instance of the level in one mesh, a copy of the vertices for each
    material, as the converter splits its parts -> (pos, uv, tris)."""
    parts = []
    for c in b.clusters:
        if c["positions"] is not None and len(c["tris"]):
            parts += split_by_material(c, c["positions"])
    for inst in b.instances:
        d = b.defs[inst["definition"]]
        if d["positions"] is not None and len(d["tris"]):
            placed = inst["position"] + inst["scale"] * (d["positions"] @ inst["R"])
            parts += split_by_material(d, placed)
    pos, uv, tris, n = [], [], [], 0
    for p, u, t in parts:
        pos.append(p)
        uv.append(u)
        tris.append(t + n)
        n += len(p)
    return np.concatenate(pos), np.concatenate(uv), np.concatenate(tris)


def split_by_material(src, positions):
    """[(pos, uv, tris)], one for each material of a cluster or instance definition."""
    out = []
    material = np.array([p["material"] for p in src["parts"]], np.int64)[src["tri_part"]]
    for m in np.unique(material):
        used, inv = np.unique(src["tris"][material == m], return_inverse=True)
        if src["uv"] is None:
            uv = np.zeros((len(used), 2))
        else:
            uv = np.asarray(src["uv"], np.float64)[used]
        out.append((np.asarray(positions, np.float64)[used], uv, inv.reshape(-1, 3)))
    return out


def welded(pos):
    """A position id per vertex: vertices at the same rounded position share it."""
    _, ids = np.unique(np.round(pos, h2lc.ROUND_DECIMALS), axis=0, return_inverse=True)
    return ids.reshape(-1)


def open_edges(tris, ids):
    """The edges, by position, that only one triangle uses."""
    count = Counter()
    for a, b, c in ids[tris]:
        for e in ((a, b), (b, c), (c, a)):
            count[(min(e), max(e))] += 1
    return {e for e, k in count.items() if k == 1}


def as_set(tris):
    """Each triangle as its sorted vertex indices."""
    return {tuple(sorted(t)) for t in tris.tolist()}


@unittest.skipUnless(ZANZIBAR, "no zanzibar.map")
class ZanzibarCut(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        b = h2bsp.Bsp(h2bsp.open_map("zanzibar.map"), 0)
        cls.pos, uv, cls.tris = level_mesh(b)
        one_material = np.zeros(len(cls.pos), np.int64)   # the hardest case: every surface meets
        cls.kept, cls.report = h2lc.cut(cls.pos, uv, cls.tris, one_material)
        cls.ids = welded(cls.pos)

    def test_the_cut_takes_vertices(self):
        before, after = self.report["vertices"]
        self.assertLess(after, before)

    def test_no_new_open_edge(self):
        new = open_edges(self.kept, self.ids) - open_edges(self.tris, self.ids)
        self.assertEqual(len(new), 0)

    def test_ground_border_stays(self):
        back, _twin, front = h2lc._back_faces(self.pos, self.tris)
        ground = h2lc._ground(self.pos, self.tris, back, front)
        border = set(self.ids[self.tris[ground]].reshape(-1))
        border &= set(self.ids[self.tris[~ground]].reshape(-1))
        moved = border - set(self.ids[self.kept].reshape(-1))
        self.assertEqual(len(moved), 0)

    def test_no_sheet_collapses_onto_a_one_sided_vertex(self):
        """A changed triangle with both a two-sided corner and a one-sided one has no back face."""
        _back, twin, _front = h2lc._back_faces(self.pos, self.tris)
        source = as_set(self.tris)
        mixed = 0
        for t in as_set(self.kept) - source:
            sheet_corners = sum(v in twin for v in t)
            if 0 < sheet_corners < 3:
                mixed += 1
        self.assertEqual(mixed, 0)


if __name__ == "__main__":
    unittest.main()
