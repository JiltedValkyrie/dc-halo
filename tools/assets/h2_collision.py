#!/usr/bin/env python3
"""Halo 2 multiplayer collision BSP (+ its placed instances) -> a Halo CE layout collision bsp, so the port's own back end writes the files.

Halo: DCE DEPARTURE, no OpenCE counterpart. H2b P4. The Halo 2 collision bsp (sbsp +0x14, and the one inside every instance definition at +0x70) has
the same eight tables as the Halo CE one with narrower integers (layouts and confidence: Halo 2 decomp clone, branch dce-notes, h2_mp_bsp.md section 2).
This module widens them into the CE `collision_bsp` struct, merges the placed instances into the level's tree, and then convert_collision.py
(`.dcc` with its two-sided sheets and plane materials) and collision_features.py (`.dcm`, OpenCE's collision_move_pill data) run unchanged on the result.

Widening (every row confirmed against the data of 10 BSPs: all surface loops close, every start falls in a leaf):
  node child: signed 24 bit, bit 23 = leaf, -1 (0xFFFFFF) = NONE (solid)  ->  u32 node | 0x80000000 | leaf | 0xFFFFFFFF
  plane designator / bsp2d child: s16 with bit 15 (flip / surface)       ->  u32 with bit 31
  surface flags: bits 1 two sided, 2 invisible, 4 climbable kept; 8 breakable and 16 / 32 dropped (a glass pane is plain solid: departure)
  surface material: the surface's own index into the sbsp's collision materials (shader
    references; the footstep type is a name map, convert_h2bsp.h2_foot_types). A level surface
    with no shader (raw index -1) gets the index one past the shader list. Instance surfaces,
    and every surface while SURFACE_MATERIALS is off, get -1
Instances: an instance placed at position P, rotation rows (forward, left, up), scale s is merged into the level tree by sinking its own tree into the
level's empty leaves it touches: at a level node the instance goes whole to the side its surface vertices lie on (within EPS) or, when they straddle
the plane, into both sides (correct, only redundant). In every level leaf the instance's tree reaches, a new leaf lists the level leaf's surfaces and the
instance leaf's that touch it, and the graft is closed by the instance box's faces (Merge._bound): outside the box the level leaf stays as it was. An instance surface's plane is n' = n @ R, d' = n' . P + s d. The instance's bsp2d trees are not carried (a rotated plane changes the
projection axis): a leaf lists each of its surfaces through a one-surface reference (root = the surface itself), which is what collision_features.leaf_lists
reads anyway."""
import struct
import sys
from pathlib import Path

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parent))
import h2bsp  # noqa: E402

NONE32, LEAF = 0xFFFFFFFF, 0x80000000
EPS = 1e-3
TOUCH = 1e-4   # a region this close to a plane counts as touching it
SURFACE_MATERIALS = False   # on only inside convert_h2bsp.collision_files for an arena bake
SURFACE_FLAGS_KEPT = 0x7   # surface flag bits kept: 1 two sided, 2 invisible, 4 climbable
CE_SIZES = (12, 16, 8, 8, 20, 12, 24, 16)   # nodes, planes, leaves, refs, bsp2d nodes, surfaces, edges, vertices (collision_features.Bsp.SIZES)


def _plane(p):
    p = int(p)
    return (p & 0x7FFF) | (LEAF if p < 0 or p & 0x8000 else 0)


def _child24(v):
    v = int(v)
    if v == -1:
        return NONE32
    return LEAF | (v & 0x7FFFFF) if v < 0 else v


def _child16(v):
    v = int(v)
    if v == -1:
        return NONE32
    return LEAF | (v & 0x7FFF) if v < 0 else v


def _surface_material(raw: int, b: "h2bsp.Bsp", level: bool) -> int:
    """The material index a surface row keeps. Only a level surface, while SURFACE_MATERIALS
    is set, keeps one: its shader index, or for raw -1 (no shader) the index one past the
    shader list. Every other surface gets -1 (NONE)."""
    if not (SURFACE_MATERIALS and level):
        return -1
    return len(b.coll_shaders) if raw == -1 else raw


def _surface_row(r, b: "h2bsp.Bsp", level: bool) -> tuple:
    """The surf row (plane, first edge, flags, breakable, material) of one 8 byte surface record."""
    plane = _plane(int(r[0:2].view("<i2")[0]))
    first_edge = int(r[2:4].view("<i2")[0])
    flags = int(r[4]) & SURFACE_FLAGS_KEPT
    material = _surface_material(int(r[6:8].view("<i2")[0]), b, level)
    return (plane, first_edge, flags, 0, material)


def read_tables(b: "h2bsp.Bsp", element: int, level: bool = False) -> dict:
    """The collision bsp element at file offset `element` as CE layout python lists: n3 [(plane, back, front)], pl [(a, b, c, d)], leaf [(flags, count, first)],
    ref [(designator, root)], n2 [(n0, n1, d, c0, c1)], surf [(designator, first, flags, brk, mat)], edge [6 x int], vert [(x, y, z, first_edge)]."""
    rg, m = b.rg, b.mp.m
    t = {}

    def blk(rel):
        return rg.block(element, rel)
    n, o = blk(0x00)
    nb = np.frombuffer(m, np.uint8, n * 8, o).reshape(-1, 8) if n else np.zeros((0, 8), np.uint8)

    def c24(a):
        v = a[:, 0].astype(np.int64) | (a[:, 1].astype(np.int64) << 8) | (a[:, 2].astype(np.int64) << 16)
        return np.where(v & 0x800000, v - 0x1000000, v)
    plane = nb[:, 0:2].copy().view("<i2").reshape(-1)
    t["n3"] = [(_plane(p), _child24(bk), _child24(f)) for p, bk, f in zip(plane, c24(nb[:, 2:5]), c24(nb[:, 5:8]))]
    n, o = blk(0x08)
    t["pl"] = [tuple(float(x) for x in r) for r in np.frombuffer(m, "<f4", n * 4, o).reshape(-1, 4)] if n else []
    n, o = blk(0x10)
    lf = np.frombuffer(m, np.uint8, n * 4, o).reshape(-1, 4) if n else np.zeros((0, 4), np.uint8)
    first = lf[:, 2:4].copy().view("<i2").reshape(-1)
    t["leaf"] = [(int(f), int(c), NONE32 if fi < 0 else int(fi)) for f, c, fi in zip(lf[:, 0], lf[:, 1], first)]
    n, o = blk(0x18)
    rf = np.frombuffer(m, "<i2", n * 2, o).reshape(-1, 2) if n else np.zeros((0, 2), np.int16)
    t["ref"] = [(_plane(p), _child16(q)) for p, q in rf]
    n, o = blk(0x20)
    nb2 = np.frombuffer(m, np.uint8, n * 16, o).reshape(-1, 16) if n else np.zeros((0, 16), np.uint8)
    f3 = nb2[:, :12].copy().view("<f4").reshape(-1, 3)
    ch = nb2[:, 12:16].copy().view("<i2").reshape(-1, 2)
    t["n2"] = [(float(a), float(b_), float(d), _child16(l), _child16(r)) for (a, b_, d), (l, r) in zip(f3, ch)]
    n, o = blk(0x28)
    sf = np.frombuffer(m, np.uint8, n * 8, o).reshape(-1, 8) if n else np.zeros((0, 8), np.uint8)
    t["surf"] = [_surface_row(r, b, level) for r in sf]
    # The arena's .dcc reads these indices: each names a shader, or the one past the list.
    if SURFACE_MATERIALS and level:
        bad = sum(1 for x in t["surf"] if not (x[4] == -1 or 0 <= x[4] <= len(b.coll_shaders)))
        print(f"h2_collision: {len(t['surf'])} level surfaces, {len(b.coll_shaders)} collision materials, {bad} surface material indices out of range")
        assert bad == 0, f"{bad} surface material indices out of range"
    n, o = blk(0x30)
    t["edge"] = [tuple(int(x) & 0xFFFFFFFF for x in r) for r in np.frombuffer(m, "<i2", n * 6, o).reshape(-1, 6)] if n else []
    n, o = blk(0x38)
    vt = np.frombuffer(m, np.uint8, n * 16, o).reshape(-1, 16) if n else np.zeros((0, 16), np.uint8)
    t["vert"] = [(*(float(x) for x in r[:12].view("<f4")), int(r[12:14].view("<i2")[0])) for r in vt]
    return t


def pack(t: dict) -> bytes:
    """The CE `collision_bsp` struct (8 reflexives of count, offset, pad) at offset 0 followed by its tables."""
    fmts = ["<III", "<ffff", "<HhI", "<II", "<fffII", "<IIBBh", "<6I", "<fffI"]
    keys = ["n3", "pl", "leaf", "ref", "n2", "surf", "edge", "vert"]
    head, body = bytearray(96), bytearray()
    for i, (k, f) in enumerate(zip(keys, fmts)):
        while (96 + len(body)) % 16:
            body.append(0)
        struct.pack_into("<III", head, 12 * i, len(t[k]), 96 + len(body), 0)
        for row in t[k]:
            body += struct.pack(f, *row)
        assert struct.calcsize(f) == CE_SIZES[i], (k, struct.calcsize(f))
    return bytes(head + body)


def solid(t: dict, p) -> bool:
    """Whether the CE layout tree holds p in solid (the runtime's collision.c point test)."""
    n = 0 if t["n3"] else NONE32
    for _ in range(100000):
        if n == NONE32:
            return True
        if n & LEAF:
            return False
        plane, back, front = t["n3"][n]
        a, b, c, d = t["pl"][plane]
        n = front if a * p[0] + b * p[1] + c * p[2] - d >= 0 else back
    raise ValueError("tree walk did not end")


MIN_RING = 3   # edges a surface ring needs to enclose an area
SURFACE_INDEX = 0x7FFFFFFF   # the surface index bits of a LEAF reference


def ring_step(edge, s: int):
    """(start vertex, end vertex, next edge) of `edge` on surface s's ring, None when it does not
    border s."""
    a, b, fwd, bwd, left, right = edge
    if left == s:
        return a, b, fwd
    if right == s:
        return b, a, bwd
    return None


def ring_closes(t: dict, s: int) -> bool:
    """Whether surface s's edge ring walks back to its first edge as a closed loop of at least
    MIN_RING edges (what collision_features.rings_of needs)."""
    edges = t["edge"]
    first = t["surf"][s][1]
    e = first
    ring = []
    while 0 <= e < len(edges) and len(ring) < len(edges):
        step = ring_step(edges[e], s)
        if step is None:
            return False
        ring.append(step)
        e = step[2]
        if e == first:
            break
    if e != first or len(ring) < MIN_RING:
        return False
    return all(ring[i][1] == ring[(i + 1) % len(ring)][0] for i in range(len(ring)))


def listed_surfaces(t: dict) -> set:
    """The surfaces a leaf reaches: one-surface references and bsp2d tree leaves."""
    roots = [root for _des, root in t["ref"]]
    roots += [child for row in t["n2"] for child in row[3:5]]
    return {r & SURFACE_INDEX for r in roots if r != NONE32 and r & LEAF}


def renumber_root(root: int, new: dict) -> int:
    """A reference root with its surface renumbered; a bsp2d node or NONE stays."""
    if root == NONE32 or not root & LEAF:
        return root
    return LEAF | new[root & SURFACE_INDEX]


def rewire_edge(e: int, edge, dropped: set, new: dict):
    """Edge e with its surfaces renumbered. A side on a dropped surface takes the other side's
    surface, so the edge is no longer a collision edge (collision_features.edge_validity: same
    plane). An edge whose left side goes is reversed, so the kept ring still walks it. An edge
    with both sides dropped stops the bake."""
    a, b, fwd, bwd, left, right = edge
    if left in dropped and right in dropped:
        raise ValueError(f"edge {e}: both surfaces have an open edge ring")
    if left in dropped:
        return (b, a, bwd, fwd, new[right], new[right])
    if right in dropped:
        return (a, b, fwd, bwd, new[left], new[left])
    return (a, b, fwd, bwd, new[left], new[right])


def drop_broken_surfaces(t: dict):
    """(tables, count): t without the surfaces whose edge ring does not close (no area). No leaf
    may list such a surface: one that does stops the bake."""
    dropped = {s for s in range(len(t["surf"])) if not ring_closes(t, s)}
    if not dropped:
        return t, 0
    listed = dropped & listed_surfaces(t)
    if listed:
        raise ValueError(f"surfaces {sorted(listed)} have an open edge ring and a leaf lists them")
    kept = [s for s in range(len(t["surf"])) if s not in dropped]
    new = {s: k for k, s in enumerate(kept)}
    out = dict(t)
    out["surf"] = [t["surf"][s] for s in kept]
    out["edge"] = [rewire_edge(e, edge, dropped, new) for e, edge in enumerate(t["edge"])]
    out["ref"] = [(des, renumber_root(root, new)) for des, root in t["ref"]]
    out["n2"] = [(*row[:3], renumber_root(row[3], new), renumber_root(row[4], new))
                 for row in t["n2"]]
    return out, len(dropped)


def leaf_surface_lists(t: dict):
    """Per leaf the surfaces its references reach (collision_features.leaf_lists on this table set)."""
    import collision_features as cf
    return cf.leaf_lists(cf.Bsp(pack(t), 0))[0]


class Poly:
    """A convex polytope as polygon faces (numpy (k, 3) loops), clipped by half spaces: the level cell an instance part is sunk into."""
    TOL, CAP_AREA = 1e-7, 1e-9

    def __init__(self, faces):
        self.faces = faces
        self.v = np.concatenate(faces) if faces else np.zeros((0, 3))

    @staticmethod
    def box(lo, hi):
        x0, y0, z0 = lo
        x1, y1, z1 = hi
        c = np.array([[x0, y0, z0], [x1, y0, z0], [x1, y1, z0], [x0, y1, z0], [x0, y0, z1], [x1, y0, z1], [x1, y1, z1], [x0, y1, z1]])
        return Poly([c[[0, 1, 2, 3]], c[[4, 5, 6, 7]], c[[0, 1, 5, 4]], c[[1, 2, 6, 5]], c[[2, 3, 7, 6]], c[[3, 0, 4, 7]]])

    def clip(self, n, d, sign):
        """The part where sign * (n . p - d) >= 0: self when the plane cuts nothing, None when nothing of positive volume is left."""
        ds = sign * (self.v @ n - d)
        pos, neg = (ds > self.TOL).any(), (ds < -self.TOL).any()
        if not pos:
            return None
        if not neg:
            return self
        faces, cap = [], []
        for f in self.faces:
            df = sign * (f @ n - d)
            out = []
            for i in range(len(f)):
                j = (i + 1) % len(f)
                if df[i] >= -self.TOL:
                    out.append(f[i])
                    if abs(df[i]) <= self.TOL:
                        cap.append(f[i])
                if (df[i] > self.TOL and df[j] < -self.TOL) or (df[i] < -self.TOL and df[j] > self.TOL):
                    p = f[i] + (f[j] - f[i]) * (df[i] / (df[i] - df[j]))
                    out.append(p)
                    cap.append(p)
            if len(out) >= 3:
                faces.append(np.array(out))
        if len(cap) < 3:
            return None
        c = np.unique(np.round(np.array(cap), 9), axis=0)
        if len(c) < 3:
            return None
        mid = c.mean(0)
        a = np.cross(n, [1.0, 0, 0]) if abs(n[0]) < 0.9 else np.cross(n, [0, 1.0, 0])
        a /= np.linalg.norm(a)
        b = np.cross(n, a)
        order = np.argsort(np.arctan2((c - mid) @ b, (c - mid) @ a))
        loop = c[order]
        area = 0.5 * np.linalg.norm(np.cross(loop[1:] - loop[0], np.roll(loop, -1, 0)[1:] - loop[0]).sum(0))
        if area < self.CAP_AREA:
            return None
        faces.append(loop)
        return Poly(faces)


class Merge:
    """The level tables with instances sunk into the tree (see the module doc)."""

    def __init__(self, level: dict):
        self.t = {k: list(v) for k, v in level.items()}
        self.stats = dict(instances=0, grafted_nodes=0, merged_leaves=0, clipped_away=0, bound_nodes=0)
        self._boxes, self._reach = {}, {}
        self.origin = {}   # merged leaf index -> the level leaf it grew from

    def add(self, d: dict, scale: float, R: np.ndarray, P: np.ndarray):
        """Sink one instance: d = its definition's tables (read_tables), R rows forward / left / up, P position."""
        t = self.t
        if not d["n3"] or not d["surf"]:
            return
        pb, vb, eb, sb = len(t["pl"]), len(t["vert"]), len(t["edge"]), len(t["surf"])
        for a, b_, c, dd in d["pl"]:
            n = np.array([a, b_, c]) @ R
            t["pl"].append((float(n[0]), float(n[1]), float(n[2]), float(n @ P + scale * dd)))
        for x, y, z, fe in d["vert"]:
            w = P + scale * (np.array([x, y, z]) @ R)
            t["vert"].append((float(w[0]), float(w[1]), float(w[2]), fe + eb))
        for r in d["edge"]:
            t["edge"].append((r[0] + vb, r[1] + vb, r[2] + eb, r[3] + eb, r[4] + sb, r[5] + sb))
        for des, first, fl, brk, mat in d["surf"]:
            t["surf"].append((((des & 0x7FFFFFFF) + pb) | (des & LEAF), first + eb, fl, brk, mat))
        info = definition_info(d)
        inst_refs = [[(t["surf"][sb + s][0], LEAF | (sb + s)) for s in lst] for lst in info["leaf_surfaces"]]
        vw = np.array([(v[0], v[1], v[2]) for v in t["vert"][vb:]])
        pad = 1e-3
        lo, hi = vw.min(0) - pad, vw.max(0) + pad
        ctx = dict(pb=pb, refs=inst_refs, d=d, key=self.stats["instances"], lo=lo, hi=hi, box_planes={})
        self.stats["instances"] += 1
        root = self._sink(0, Poly.box(lo, hi), ctx)   # the level root against the instance root (both node 0)
        assert root == 0

    def _planes(self, plane):
        a, b, c, d = self.t["pl"][plane]
        return np.array([a, b, c]), d

    def _sink(self, a, poly, ctx):
        """Merge the instance into the level subtree `a` (a node index, a leaf reference or NONE) inside the convex region `poly`; returns a's new reference."""
        t = self.t
        if a == NONE32:
            return NONE32
        if a & LEAF:
            g = self._graft(0, a, poly, ctx)
            return a if g == a else self._bound(g, a, poly, ctx)
        plane, back, front = t["n3"][a]
        n, d = self._planes(plane)
        pf, pk = poly.clip(n, d, 1), poly.clip(n, d, -1)
        if pf is not None:
            front = self._sink(front, pf, ctx)
        if pk is not None:
            back = self._sink(back, pk, ctx)
        t["n3"][a] = (plane, back, front)
        return a

    def _bound(self, g, level_leaf, poly, ctx):
        """The graft `g` of the level leaf `level_leaf` kept inside the instance's box: a node per box face the region reaches (the leaf's cell may go on past
        it), the outside the level leaf as it was. Without them the graft stood for the whole cell, and the merged leaves' lists, cut down to the box, lost
        the level's floors and walls away from the instance (b3 boot: fell through Zanzibar's beach; every Halo 2 arena had such holes)."""
        t = self.t
        for k in range(3):
            for side in (1, -1):
                edge = ctx["hi"][k] if side > 0 else ctx["lo"][k]
                reach = poly.v[:, k].max() >= edge - Poly.TOL if side > 0 else poly.v[:, k].min() <= edge + Poly.TOL
                if not reach:
                    continue
                key = (k, side)
                if key not in ctx["box_planes"]:
                    n = [0.0, 0.0, 0.0]
                    n[k] = float(side)
                    t["pl"].append((n[0], n[1], n[2], float(side * edge)))
                    ctx["box_planes"][key] = len(t["pl"]) - 1
                t["n3"].append((ctx["box_planes"][key], g, level_leaf))   # front (past the face) = the level leaf, back = the graft
                g = len(t["n3"]) - 1
                self.stats["bound_nodes"] += 1
        return g

    def _graft(self, node, level_leaf, poly, ctx):
        """The definition subtree `node` (a node index, LEAF | leaf or NONE) inside the level leaf `level_leaf`, within the convex region `poly` (never empty)."""
        t, d = self.t, ctx["d"]
        if node == NONE32:
            return NONE32
        if node & LEAF:
            return self._merged_leaf(level_leaf, node & 0x7FFFFFFF, poly, ctx)
        plane, back, front = d["n3"][node]
        pl = t["pl"][(plane & 0x7FFFFFFF) + ctx["pb"]]
        n, dd = np.array(pl[:3]), pl[3]
        pf, pk = poly.clip(n, dd, 1), poly.clip(n, dd, -1)
        if pf is None or pk is None:   # the region lies on one side of the plane
            self.stats["clipped_away"] += 1
            dist = poly.v @ n - dd
            keep = back if pf is None else front
            g = self._graft(keep, level_leaf, poly, ctx)
            touches = (dist.max() if pf is None else -dist.min()) >= -TOUCH
            if not touches or g == level_leaf:
                return g
            # the plane is a surface plane the region touches from its own side: keep it on the descent (the mover tests a surface only when its plane is on the stack)
            idx = len(t["n3"])
            t["n3"].append(((plane & 0x7FFFFFFF) + ctx["pb"], g, level_leaf) if pf is None else ((plane & 0x7FFFFFFF) + ctx["pb"], level_leaf, g))
            self.stats["grafted_nodes"] += 1
            return idx
        gb, gf = self._graft(back, level_leaf, pk, ctx), self._graft(front, level_leaf, pf, ctx)
        if gb == gf:
            return gb
        idx = len(t["n3"])
        t["n3"].append(((plane & 0x7FFFFFFF) + ctx["pb"], gb, gf))
        self.stats["grafted_nodes"] += 1
        return idx

    def _surface_box(self, s):
        """(lo, hi) of surface s's ring vertices (cached)."""
        if s not in self._boxes:
            t = self.t
            first = t["surf"][s][1]
            pts, e, guard = [], first, 0
            while True:
                st, en, fw, rv, left, _r = t["edge"][e]
                if left == s:
                    pts.append(t["vert"][st][:3])
                    e = fw
                else:
                    pts.append(t["vert"][en][:3])
                    e = rv
                guard += 1
                if e == first or guard > 256:
                    break
            a = np.array(pts)
            self._boxes[s] = (a.min(0), a.max(0))
        return self._boxes[s]

    def _ref_surfaces(self, root):
        """The surfaces a bsp2d reference root reaches (depth first, c0 before c1)."""
        if root not in self._reach:
            t, out, stack = self.t, [], [root]
            while stack:
                c = stack.pop()
                while c != NONE32 and not c & LEAF:
                    _a, _b, _d, c0, c1 = t["n2"][c]
                    stack.append(c1)
                    c = c0
                if c != NONE32 and (c & 0x7FFFFFFF) not in out:
                    out.append(c & 0x7FFFFFFF)
            self._reach[root] = out
        return self._reach[root]

    def _merged_leaf(self, level_leaf, dleaf, poly, ctx):
        """A new leaf for the level leaf cut by the instance leaf inside `poly`: the surfaces of both whose boxes touch the region (a superset of what touches
        the cell). Level references become one-surface references, which is what collision_features reads."""
        extra = ctx["refs"][dleaf] if dleaf < len(ctx["refs"]) else []
        if not extra:
            return level_leaf
        t = self.t
        lo, hi = poly.v.min(0) - EPS, poly.v.max(0) + EPS
        flags, count, first = t["leaf"][level_leaf & 0x7FFFFFFF]
        rows, seen = [], set()
        for des, root in (t["ref"][first:first + count] if count else []):
            for s in self._ref_surfaces(root) if not root & LEAF or root == NONE32 else [root & 0x7FFFFFFF]:
                if s not in seen:
                    seen.add(s)
                    rows.append((t["surf"][s][0], LEAF | s))
        for des, root in extra:
            if (root & 0x7FFFFFFF) not in seen:
                seen.add(root & 0x7FFFFFFF)
                rows.append((des, root))
        keep = []
        for des, root in rows:
            slo, shi = self._surface_box(root & 0x7FFFFFFF)
            if (slo <= hi).all() and (shi >= lo).all():
                keep.append((des, root))
        start = len(t["ref"])
        t["ref"].extend(keep)
        t["leaf"].append((flags, len(keep), start if keep else NONE32))
        self.origin[len(t["leaf"]) - 1] = self.origin.get(level_leaf & 0x7FFFFFFF, level_leaf & 0x7FFFFFFF)
        self.stats["merged_leaves"] += 1
        return LEAF | (len(t["leaf"]) - 1)

    def finish(self):
        """The tables with the leaves renumbered so a merged leaf sits next to the level leaf it grew from: collision_features packs each leaf's surface list
        with back references to earlier leaves, and a superblock's bit stream must stay under 16 bits of offset."""
        t = self.t
        order = sorted(range(len(t["leaf"])), key=lambda i: (self.origin.get(i, i), i))
        new = {old: n for n, old in enumerate(order)}
        t["leaf"] = [t["leaf"][i] for i in order]
        t["n3"] = [(p, (LEAF | new[b & 0x7FFFFFFF]) if b != NONE32 and b & LEAF else b, (LEAF | new[f & 0x7FFFFFFF]) if f != NONE32 and f & LEAF else f)
                   for p, b, f in t["n3"]]
        return t


def definition_info(d: dict) -> dict:
    """Per definition: leaf_surfaces (collision_features.leaf_lists) and hull {tree reference: surface vertex indices under it} (a node: both children; a leaf:
    its surfaces' ring vertices), all = every surface vertex. Cached on the dict."""
    if "_info" in d:
        return d["_info"]
    lists = leaf_surface_lists(d)
    edges = d["edge"]
    ring = {}

    def verts_of(s):
        if s not in ring:
            first = d["surf"][s][1]
            out, e, guard = set(), first, 0
            while True:
                st, en, fw, rv, left, _r = edges[e]
                if left == s:
                    out.add(st)
                    e = fw
                else:
                    out.add(en)
                    e = rv
                guard += 1
                if e == first or guard > 256:
                    break
            ring[s] = out
        return ring[s]
    hull = {}
    for li, lst in enumerate(lists):
        v = set()
        for s in lst:
            v |= verts_of(s)
        hull[LEAF | li] = v
    sys.setrecursionlimit(20000)

    def walk(n):
        if n == NONE32:
            return None
        if n & LEAF:
            return hull[n]
        _p, bk, fr = d["n3"][n]
        v = set()
        for c in (bk, fr):
            h = walk(c)
            if h:
                v |= h
        hull[n] = v
        return v
    walk(0)
    allv = set()
    for s in range(len(d["surf"])):
        allv |= verts_of(s)
    d["_info"] = dict(leaf_surfaces=lists, hull={k: tuple(sorted(v)) for k, v in hull.items() if v}, all=tuple(sorted(allv)))
    return d["_info"]


def level_tables(b):
    n, o = b.rg.block(b.rg.sbsp, h2bsp.SB_COLLISION[0])
    return read_tables(b, o, True)


def definition_tables(b, k):
    """Instance definition k's own collision bsp: the inline element at definition +0x70."""
    return read_tables(b, b.rg.block(b.rg.sbsp, h2bsp.SB_DEFS[0])[1] + 0xC8 * k + h2bsp.DEF_COLL)


# #75 (Halo: DCE DEPARTURE, Lead 2026-11-07): instance definitions whose Halo 2 data carries no collision at all (empty inline bsp at +0x70, empty +0xB0 block)
# but stand in the play space as cover. Each placement gets a box from its definition's render bounds (box_tables), merged as an instance. Keyed by the
# structure bsp name; cyclotron (Ivory Tower): the waist-high broken concrete slabs, definition 16 x10 and 41 x1, +15,216 B .dcc + .dcm.
COLLISION_BOXES = {r"scenarios\multi\cyclotron\cyclotron": (16, 41)}


def box_tables(lo, hi) -> dict:
    """A solid axis-aligned box lo..hi as CE layout tables: six outward planes, a node chain (front: an empty leaf, the last back: NONE = solid), every leaf
    listing the six faces through one-surface references, face loops counter-clockwise about the outward normal (as the Halo 2 data's, h2_collision tests)."""
    C = [((hi if i & 1 else lo)[0], (hi if i & 2 else lo)[1], (hi if i & 4 else lo)[2]) for i in range(8)]
    faces = (((1, 0, 0), (1, 3, 7, 5)), ((-1, 0, 0), (0, 4, 6, 2)), ((0, 1, 0), (2, 6, 7, 3)), ((0, -1, 0), (0, 1, 5, 4)), ((0, 0, 1), (4, 5, 7, 6)), ((0, 0, -1), (0, 2, 3, 1)))
    t = dict(n3=[], pl=[], leaf=[], ref=[], n2=[], surf=[], edge=[], vert=[])
    half = {}
    for s, (n, ring) in enumerate(faces):
        t["pl"].append((float(n[0]), float(n[1]), float(n[2]), float(sum(n[i] * C[ring[0]][i] for i in range(3)))))
        for i in range(4):
            half[(ring[i], ring[(i + 1) % 4])] = s
    eid = {}
    for (a, c), s in half.items():
        if (c, a) not in eid:
            eid[(a, c)] = len(t["edge"])
            t["edge"].append([a, c, 0, 0, s, half[(c, a)]])

    def edge_of(a, c):
        return eid[(a, c)] if (a, c) in eid else eid[(c, a)]

    def after(s, c):   # the next corner pair of face s's loop from corner c
        ring = faces[s][1]
        i = ring.index(c)
        return edge_of(ring[i], ring[(i + 1) % 4])
    for e in t["edge"]:
        e[2], e[3] = after(e[4], e[1]), after(e[5], e[0])
    t["edge"] = [tuple(e) for e in t["edge"]]
    first = {}
    for i, e in enumerate(t["edge"]):
        first.setdefault(e[0], i)
        first.setdefault(e[1], i)
    t["vert"] = [(float(C[i][0]), float(C[i][1]), float(C[i][2]), first[i]) for i in range(8)]
    for s, (_n, ring) in enumerate(faces):
        t["surf"].append((s, edge_of(ring[0], ring[1]), 0, 0, -1))
        t["ref"].append((s, LEAF | s))
        t["leaf"].append((0, 6, 0))
        t["n3"].append((s, s + 1 if s < 5 else NONE32, LEAF | s))
    return t


def collision_boxes(b) -> list:
    """[(tables, scale, R, position)]: a render-bounds box for each placement of b's COLLISION_BOXES definitions that has no collision of its own."""
    out, boxes = [], {}
    for inst in b.instances:
        k = inst["definition"]
        if k not in COLLISION_BOXES.get(b.name, ()):
            continue
        if k not in boxes:
            d = definition_tables(b, k)
            v = np.asarray(b.defs[k]["positions"], float).reshape(-1, 3)
            boxes[k] = box_tables(v.min(0), v.max(0)) if not (d["n3"] and d["surf"]) and len(v) else None
        if boxes[k]:
            out.append((boxes[k], inst["scale"], inst["R"], inst["position"]))
    return out


def merged_tables(b, instances=True, extra=()):
    """(tables, stats) of the level collision with every placed instance merged in, then `extra`: (tables, scale, R, position) of more solids (the scenario's scenery and crates,
    h2_objects.collision_tables)."""
    sys.setrecursionlimit(20000)
    m = Merge(level_tables(b))
    if instances:
        defs = {}
        for inst in b.instances:
            k = inst["definition"]
            if k not in defs:
                defs[k] = definition_tables(b, k)
            m.add(defs[k], inst["scale"], inst["R"], inst["position"])
        for tables, scale, R, position in collision_boxes(b):   # #75: cover with no collision in the source data
            m.add(tables, scale, R, position)
    for tables, scale, R, position in extra:
        m.add(tables, scale, R, position)
    return m.finish(), m.stats
