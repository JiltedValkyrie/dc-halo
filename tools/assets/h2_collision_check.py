#!/usr/bin/env python3
"""Halo 2 arena collision checker (Halo: DCE DEPARTURE, no OpenCE counterpart; host side only): the converted collision (h2_collision.merged_tables, what
convert_h2bsp.py packs into .dcc / .dcm) against its source, the Halo 2 level collision bsp plus every placed instance's own bsp.

  python tools/assets/h2_collision_check.py zanzibar.map [lockout.map ...] [--step 0.5] [--show 20]

Probes over the map's footprint (the level's collision vertex box), every --step wu:
  floor  a column straight down from over the level's top to under its bottom, sampled every 0.1 wu: every place the SOURCE goes from empty to solid
         (the level tree or any instance tree, in its own frame) is refined to 0.1 mm and must be the same in the converted tree, AND the converted empty
         leaf above it must list a surface on the plane the two points part at: OpenCE's mover (collision_bsp_test_vector, collision_move_pill) only
         stops on a surface its leaf references, so a solid crossing with no listed surface is a floor the player falls through.
  wall   from 0.5 and 1.2 wu over each floor, 1 wu along +x, -x, +y, -y (every 0.05 wu): the same two rules for the first wall met (one you walk through).
Each miss is counted and the worst 1 wu cells printed; exit status 1 when any floor misses."""
import argparse
import sys
from collections import Counter
from pathlib import Path

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parent))
import h2bsp  # noqa: E402
import h2_collision as h2c  # noqa: E402

NONE32, LEAF = h2c.NONE32, h2c.LEAF
DZ, DW, BISECT = 0.1, 0.05, 12


class Tree:
    """One CE layout table set as numpy (nodes, planes), the per leaf surface planes (`lists`) and its placement (world = P + s * (x @ R))."""

    def __init__(self, t, lists=None, P=None, R=None, scale=1.0):
        self.n3 = np.array(t["n3"], np.int64).reshape(-1, 3)
        self.pl = np.array(t["pl"], np.float64).reshape(-1, 4)
        self.planes = [{t["surf"][s][0] & 0x7FFFFFFF for s in lst} for lst in lists] if lists is not None else None
        self.P, self.Ri, self.s = P, (np.linalg.inv(R) if R is not None else None), scale
        v = np.array([x[:3] for x in t["vert"]]) if t["vert"] else np.zeros((1, 3))
        if R is not None:
            v = P + scale * (v @ R)
        self.lo, self.hi = v.min(0) - 0.01, v.max(0) + 0.01

    def local(self, p):
        return p if self.Ri is None else ((p - self.P) / self.s) @ self.Ri

    def walk(self, p):
        """(leaf reference per point: NONE32 = solid, LEAF | i = empty leaf i)."""
        p = self.local(p)
        n = np.zeros(len(p), np.int64)
        if not len(self.n3):
            return np.full(len(p), NONE32, np.int64)
        live = np.ones(len(p), bool)
        while live.any():
            i = np.where(live)[0]
            row = self.n3[n[i]]
            pl = self.pl[row[:, 0] & 0x7FFFFFFF]
            d = (pl[:, :3] * p[i]).sum(1) - pl[:, 3]
            n[i] = np.where(d >= 0, row[:, 2], row[:, 1])
            live[i] = (n[i] != NONE32) & ((n[i] & LEAF) == 0)
        return n

    def solid(self, p):
        return self.walk(p) == NONE32

    def part_plane(self, a, b):
        """Per pair: the plane of the first node a and b go different ways at (-1: none)."""
        a, b = self.local(a), self.local(b)
        n = np.zeros(len(a), np.int64)
        out = np.full(len(a), -1, np.int64)
        live = np.ones(len(a), bool)
        while live.any():
            i = np.where(live)[0]
            row = self.n3[n[i]]
            pli = row[:, 0] & 0x7FFFFFFF
            pl = self.pl[pli]
            fa, fb = ((pl[:, :3] * a[i]).sum(1) - pl[:, 3]) >= 0, ((pl[:, :3] * b[i]).sum(1) - pl[:, 3]) >= 0
            split = fa != fb
            out[i[split]] = pli[split]
            n[i] = np.where(fa, row[:, 2], row[:, 1])
            live[i] = ~split & (n[i] != NONE32) & ((n[i] & LEAF) == 0)
        return out


def source_trees(b):
    out = [Tree(h2c.level_tables(b))]
    defs = {}
    for inst in b.instances:
        k = inst["definition"]
        if k not in defs:
            defs[k] = h2c.definition_tables(b, k)
        if defs[k]["n3"] and defs[k]["surf"]:
            out.append(Tree(defs[k], None, inst["position"], inst["R"], inst["scale"]))
    return out


def src_solid(trees, p):
    s = trees[0].solid(p)
    for tr in trees[1:]:
        inb = ((p >= tr.lo) & (p <= tr.hi)).all(1) & ~s
        if inb.any():
            i = np.where(inb)[0]
            s[i] |= tr.solid(p[i])
    return s


def judge(src, conv, e, s):
    """e empty / s solid in the source (pairs): bisect, then (converted agrees on both sides, the converted empty leaf lists the parting plane)."""
    for _ in range(BISECT):
        m = (e + s) / 2
        sm = src_solid(src, m)
        s = np.where(sm[:, None], m, s)
        e = np.where(sm[:, None], e, m)
    le, ls = conv.walk(e), conv.walk(s)
    agree = (le != NONE32) & (ls == NONE32)
    plane = conv.part_plane(e, s)
    ok = agree.copy()
    for k in np.where(agree)[0]:
        ok[k] = int(plane[k]) in conv.planes[int(le[k]) & 0x7FFFFFFF]
    return ok, e


def check(map_name, step=0.5, show=20, tables=None, walls=True):
    b = h2bsp.Bsp(h2bsp.open_map(map_name), 0)
    src = source_trees(b)
    t = tables if tables is not None else h2c.merged_tables(b, True)[0]
    conv = Tree(t, h2c.leaf_surface_lists(t))
    lo, hi = src[0].lo, src[0].hi
    zs = np.arange(hi[2] + 1.0, lo[2] - 1.0, -DZ)
    floor_miss, wall_miss, floors, nwalls = [], [], 0, 0
    for x in np.arange(lo[0] + step / 2, hi[0], step):
        ys = np.arange(lo[1] + step / 2, hi[1], step)
        g = np.stack(np.broadcast_arrays(x, ys[:, None], zs[None, :]), -1).reshape(-1, 3)
        S = src_solid(src, g).reshape(len(ys), len(zs))
        yi, zi = np.where(~S[:, :-1] & S[:, 1:])
        if not len(yi):
            continue
        e = np.stack([np.full(len(yi), x), ys[yi], zs[zi]], 1)
        s = e - (0, 0, DZ)
        ok, ef = judge(src, conv, e, s)
        floors += len(ok)
        floor_miss += [tuple(p) for p in ef[~ok]]
        if not walls:
            continue
        for h in (0.5, 1.2):
            a = ef + (0, 0, h)
            a = a[~src_solid(src, a)]
            for d in ((1, 0, 0), (-1, 0, 0), (0, 1, 0), (0, -1, 0)):
                ts = np.arange(0, 1.0 + 1e-9, DW)
                pts = a[:, None, :] + ts[None, :, None] * np.array(d, float)
                W = src_solid(src, pts.reshape(-1, 3)).reshape(len(a), len(ts))
                hit = W.any(1)
                if not hit.any():
                    continue
                i = np.where(hit)[0]
                k = W[i].argmax(1)
                we, ws = pts[i, k - 1], pts[i, k]
                okw, wf = judge(src, conv, we, ws)
                nwalls += len(okw)
                wall_miss += [tuple(p) for p in wf[~okw]]
    short = Path(map_name).stem
    print(f"{short}: floors {floors}, floor misses {len(floor_miss)}; walls {nwalls}, wall misses {len(wall_miss)}")
    for label, miss in (("floor", floor_miss), ("wall", wall_miss)):
        cells = Counter((int(round(p[0])), int(round(p[1])), int(round(p[2]))) for p in miss)
        for c, k in cells.most_common(show):
            print(f"  {label} miss at x {c[0]:4d} y {c[1]:4d} z {c[2]:4d}: {k}")
    return dict(floors=floors, floor_miss=floor_miss, walls=nwalls, wall_miss=wall_miss)


def main(argv=None):
    ap = argparse.ArgumentParser()
    ap.add_argument("maps", nargs="+")
    ap.add_argument("--step", type=float, default=0.5)
    ap.add_argument("--show", type=int, default=20)
    ap.add_argument("--no-walls", action="store_true")
    a = ap.parse_args(argv)
    bad = 0
    for m in a.maps:
        bad += len(check(m, a.step, a.show, walls=not a.no_walls)["floor_miss"])
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
