"""The DCMF collision feature export (tools/assets/collision_features.py, bsp/<name>.dcm): structure, flattened leaf lists against the faithful
OpenCE bsp2d walk and a brute force reference, the biped physics rows, and the per BSP size gate.

Real data: assets_build/<map>/tags.pak (the sbsp collision bsp is read from there) and the written bsp/<name>.dcm; tests skip when absent.
Run:  PATH="/c/Program Files/Python312:/c/msys64/mingw64/bin:$PATH" python -m unittest tests.test_collision_features
Offline verification of more maps:  python tests/test_collision_features.py --verify a30:a30_b b30:b30a c20:c20_3 --queries 3000
"""
import json
import math
import random
import struct
import sys
import unittest
from unittest import mock
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools/assets"))
import numpy as np  # noqa: E402

import collision_features as cf  # noqa: E402
import convert_collision as cc  # noqa: E402

BUILD = ROOT / "assets_build"
MAPS = ("a10", "a30", "a50", "b30", "b40", "c10", "c20", "c40", "d20", "d40")
SIZE_LIMIT = 600 * 1024        # hard limit per BSP (AGENTS: Dreamcast RAM peaks at 14.7-14.9 of 16 MB)
SIZE_TARGET = 400 * 1024


# ---------------------------------------------------------------------------------------------------------------- real data

def sbsp_blobs(map_name):
    """{bsp name: sbsp blob} of a built map, or {} when its tags are absent."""
    d = BUILD / map_name
    if not (d / "tags.pak").exists() or not (d / "tagindex.bin").exists():
        return {}
    index, pak = cc.read_index(d), cc.read_pak(d)
    return {index[i][1].replace("\\", "/").split("/")[-1]: blob for i, (cls, blob) in pak.items() if cls == "sbsp"}


def load_real(map_name, bsp_name):
    blob = sbsp_blobs(map_name).get(bsp_name)
    if blob is None:
        return None
    _, off, _ = struct.unpack_from("<III", blob, cc.SBSP_COLL_BSP)
    return cf.Bsp(blob, off)


def dcc_geometry(bsp):
    """nodes and planes as the query functions take them (the .dcc carries the same tables)."""
    return bsp.n3.tolist(), bsp.pl.astype(np.float64).tolist()


# ---------------------------------------------------------------------------------------------------------------- comparison

def sample_queries(bsp, model, count, seed):
    """(center, radius) pairs near the geometry: a vertex of a random surface plus noise, or a point above a surface."""
    rng = random.Random(seed)
    pts = bsp.vert["p"].astype(np.float64)
    out = []
    ns = len(model.surfaces)
    for _ in range(count):
        s = model.order[rng.randrange(ns)]
        ring = cf_ring(bsp, s)
        v = pts[ring[rng.randrange(len(ring))]]
        scale = rng.choice((0.05, 0.3, 0.8, 1.6))
        c = tuple(float(v[k] + rng.uniform(-1, 1) * scale) for k in range(3))
        out.append((c, rng.choice((0.2625, 0.35, 0.6, 1.0, 1.7))))
    return out


def cf_ring(bsp, s):
    rings = getattr(bsp, "_rings", None)
    if rings is None:
        rings = bsp._rings = cf.rings_of(bsp)
        bsp._pts = bsp.vert["p"].astype(np.float64).tolist()
    return [x[2] for x in rings[s]]


def compare_queries(bsp, model, dcm, queries):
    """Run OpenCE's pruned bsp2d walk, the unpruned walk and the .dcm leaf lists on every query.
    The surfaces, valid edges and vertices (sbsp ids mapped to the .dcm's) must be the same SETS for the pruned walk and EXACTLY the same
    sequences for the unpruned walk (the flattening and dedupe is exact; OpenCE's own order depends on which bsp2d cell of a surface it
    reaches first, which the distance cuts decide).  Returns (queries, mismatches, queries whose pruned order differs)."""
    nodes, planes = dcc_geometry(bsp)
    edge_of_key = {e: key for key, e in model.edge_keys.items()}
    valid = model.valid_edges
    bad, order_differs, capped = [], 0, 0
    for qi, (c, r) in enumerate(queries):
        bs, be, bv, bl = cf.query_baked(dcm, nodes, planes, c, r)
        got = (bs, bv, be)
        for pruned in (False, True):
            fs, fe, fv, fl = cf.query_faithful(bsp, c, r, prune=pruned)
            want = ([model.new[s] for s in fs], [model.vnew[v] for v in fv], [edge_of_key[e] for e in fe if valid[e]])
            if len(fe) >= cf.RESULT_CAP or len(fs) >= cf.RESULT_CAP or len(fv) >= cf.RESULT_CAP:
                # OpenCE's 256 entry result arrays are full: the engine drops the rest (invalid edges take slots the .dcm has no identity for),
                # which entries survive depends on the visiting order. Compare what both kept.
                capped += 1
                if not pruned and want[:2] != got[:2]:
                    bad.append((qi, c, r, "capped surfaces/vertices", want[:2], got[:2]))
                continue
            if fl != bl:
                bad.append((qi, c, r, "leaves"))
            elif not pruned and want != got:
                bad.append((qi, c, r, "unpruned order", want, got))
            elif pruned and [sorted(x) for x in want] != [sorted(x) for x in got]:
                bad.append((qi, c, r, "pruned set", want, got))
            elif pruned and want != got:
                order_differs += 1
    compare_queries.capped = capped
    return len(queries), bad, order_differs


def check_structure(bsp, model, dcm):
    """Everything the .dcm says about surfaces, rings, leaves and vertices must equal what the sbsp tables say; returns problems."""
    problems = []
    rings = cf.rings_of(bsp)
    pts = bsp.vert["p"]
    valid = model.valid_edges
    edges = bsp.edge.tolist()
    for sid, s in enumerate(model.order):
        designator, flags, n, mat, verts, owners = dcm.surface(sid)
        sf = bsp.surf[s]
        ring = rings[s]
        if designator != int(sf["plane"]) or flags != int(sf["flags"]) or n != len(ring):
            problems.append(("surface header", sid))
        if mat != int(sf["mat"]):
            problems.append(("material", sid))
        for k, (e, rev, start, end) in enumerate(ring):
            if tuple(dcm.vertex(verts[k])) != tuple(float(x) for x in pts[start]):
                problems.append(("vertex position", sid, k))
            has, owner = owners[k]
            if has != bool(valid[e]):
                problems.append(("valid bit", sid, k))
            elif has and owner != model.new[edges[e][4]]:
                problems.append(("owner", sid, k))
        if len(problems) > 20:
            break
    for li, lst in enumerate(model.leaf_lists):
        if dcm.leaf(li) != lst:
            problems.append(("leaf list", li))
            if len(problems) > 20:
                break
    for v, s in enumerate(model.vertex_surface):
        if dcm.vsurf[v] != s:
            problems.append(("vertex surface", v))
            break
    return problems


# ---------------------------------------------------------------------------------------------------------------- synthetic bsp

def synthetic_blob():
    """A closed L shaped room (the box [0,4]x[0,4]x[0,3] without the corner [2,4]x[2,4]) in two leaves split by x = 2: flipped designators
    (ceilings, walls facing -x / -y), coplanar split floors and walls (invalid edges), one convex edge (the notch corner at x = y = 2), five
    sided rings, and bsp2d nodes with two surfaces on the floor of leaf A.  Returns (blob, collision bsp offset)."""
    FLIP = 0x80000000
    planes = [(1, 0, 0, 2.0), (1, 0, 0, 0.0), (1, 0, 0, 4.0), (0, 1, 0, 0.0), (0, 1, 0, 2.0), (0, 1, 0, 4.0), (0, 0, 1, 0.0), (0, 0, 1, 3.0)]
    X2, X0, X4, Y0, Y2, Y4, Z0, Z3 = range(8)
    surfaces = [   # (designator, polygon) in the order: leaf A (x < 2) 0..6, leaf B 7..11
        (Z0, [(0, 0, 0), (2, 0, 0), (2, 2, 0), (0, 2, 0)]),                                       # 0 floor A0
        (Z0, [(0, 2, 0), (2, 2, 0), (2, 4, 0), (0, 4, 0)]),                                       # 1 floor A1
        (FLIP | Z3, [(0, 0, 3), (2, 0, 3), (2, 2, 3), (2, 4, 3), (0, 4, 3)]),                      # 2 ceiling A (five sided)
        (Y0, [(0, 0, 0), (2, 0, 0), (2, 0, 3), (0, 0, 3)]),                                       # 3 wall y0 A
        (FLIP | Y4, [(0, 4, 0), (2, 4, 0), (2, 4, 3), (0, 4, 3)]),                                # 4 wall y4 A
        (X0, [(0, 0, 0), (0, 2, 0), (0, 4, 0), (0, 4, 3), (0, 0, 3)]),                            # 5 wall x0 (five sided)
        (FLIP | X2, [(2, 2, 0), (2, 4, 0), (2, 4, 3), (2, 2, 3)]),                                # 6 wall x2, y 2..4, faces -x
        (Z0, [(2, 0, 0), (4, 0, 0), (4, 2, 0), (2, 2, 0)]),                                       # 7 floor B
        (FLIP | Z3, [(2, 0, 3), (4, 0, 3), (4, 2, 3), (2, 2, 3)]),                                # 8 ceiling B
        (Y0, [(2, 0, 0), (4, 0, 0), (4, 0, 3), (2, 0, 3)]),                                       # 9 wall y0 B
        (FLIP | Y2, [(2, 2, 0), (4, 2, 0), (4, 2, 3), (2, 2, 3)]),                                # 10 wall y2, x 2..4, faces -y
        (FLIP | X4, [(4, 0, 0), (4, 2, 0), (4, 2, 3), (4, 0, 3)]),                                # 11 wall x4
    ]
    leaf_surfaces = {0: [0, 1, 2, 3, 4, 5, 6], 1: [7, 8, 9, 10, 11]}

    def axis_of(n):
        return 2 if abs(n[2]) >= abs(n[1]) and abs(n[2]) >= abs(n[0]) else (1 if abs(n[1]) >= abs(n[0]) else 0)
    verts, vidx, rings = [], {}, []
    for designator, pts in surfaces:
        n = planes[designator & 0x7fffffff][:3]
        axis = axis_of(n)
        sign = 1 if ((n[axis] > 0) != bool(designator & FLIP)) else 0
        m = cf.PM[axis][sign]
        two = [(p[m[0]], p[m[1]]) for p in pts]
        area = sum(two[i][0] * two[(i + 1) % len(two)][1] - two[(i + 1) % len(two)][0] * two[i][1] for i in range(len(two)))
        if area < 0:
            pts = pts[::-1]
        ids = []
        for p in pts:
            if p not in vidx:
                vidx[p] = len(verts)
                verts.append(p)
            ids.append(vidx[p])
        rings.append(ids)
    directed = {}
    for s, ids in enumerate(rings):
        for i in range(len(ids)):
            directed[(ids[i], ids[(i + 1) % len(ids)])] = (s, i)
    edges, edge_of = [], {}
    for (a, b), (s, i) in directed.items():
        if (a, b) in edge_of:
            continue
        twin = directed[(b, a)]                      # KeyError: an edge with one surface only (the room must be closed)
        edge_of[(a, b)] = edge_of[(b, a)] = len(edges)
        edges.append([a, b, 0, 0, s, twin[0]])
    for s, ids in enumerate(rings):
        for i in range(len(ids)):
            e = edge_of[(ids[i], ids[(i + 1) % len(ids)])]
            nxt = edge_of[(ids[(i + 1) % len(ids)], ids[(i + 2) % len(ids)])]
            edges[e][2 if edges[e][4] == s else 3] = nxt
    surf_first = [edge_of[(ids[0], ids[1])] for ids in rings]
    vert_first = [0] * len(verts)
    for e, (a, b, _, _, _, _) in enumerate(edges):
        vert_first[a] = e
    nodes = []

    def chain(cuts, leaf):
        """cuts: [(plane index, interior is the back side)]; the interior side continues, the other side is solid."""
        first = len(nodes)
        for i, (p, back) in enumerate(cuts):
            nxt = (0x80000000 | leaf) if i == len(cuts) - 1 else first + i + 1
            nodes.append([p, nxt, 0xFFFFFFFF] if back else [p, 0xFFFFFFFF, nxt])
        return first
    nodes.append([X2, 0, 0])
    a = chain([(X0, False), (Y0, False), (Y4, True), (Z0, False), (Z3, True)], 0)
    b = chain([(X4, True), (Y0, False), (Y2, True), (Z0, False), (Z3, True)], 1)
    nodes[0][1], nodes[0][2] = a, b
    refs, b2 = [], []
    leaf_refs = {0: [(Z0, "b2"), (FLIP | Z3, 2), (Y0, 3), (FLIP | Y4, 4), (X0, 5), (FLIP | X2, 6)],
                 1: [(Z0, 7), (FLIP | Z3, 8), (Y0, 9), (FLIP | Y2, 10), (FLIP | X4, 11)]}
    leaves = []
    for li in (0, 1):
        first = len(refs)
        for designator, target in leaf_refs[li]:
            if target == "b2":
                b2.append((0.0, 1.0, 2.0, 0x80000000 | 0, 0x80000000 | 1))      # y - 2: the back child (y < 2) first
                refs.append((designator, len(b2) - 1))
            else:
                refs.append((designator, 0x80000000 | target))
        leaves.append((0, len(refs) - first, first))
    blob = bytearray(12 * 8)
    tables = [
        b"".join(struct.pack("<III", *n) for n in nodes),
        b"".join(struct.pack("<4f", *p) for p in planes),
        b"".join(struct.pack("<HhI", *l) for l in leaves),
        b"".join(struct.pack("<II", *r) for r in refs),
        b"".join(struct.pack("<3f2I", *n) for n in b2),
        b"".join(struct.pack("<IIBBh", d, surf_first[i], 0, 0, i % 3) for i, (d, _) in enumerate(surfaces)),
        b"".join(struct.pack("<6I", *e) for e in edges),
        b"".join(struct.pack("<3fI", *v, vert_first[i]) for i, v in enumerate(verts)),
    ]
    counts = [len(nodes), len(planes), len(leaves), len(refs), len(b2), len(surfaces), len(edges), len(verts)]
    for i, t in enumerate(tables):
        struct.pack_into("<III", blob, 12 * i, counts[i], len(blob), 0)
        blob += t
    synthetic_blob.leaf_surfaces = leaf_surfaces
    synthetic_blob.vertices = verts
    return bytes(blob), 0


def brute_force_query(bsp, leaf_surfaces, center, r):
    """Reference without the bsp2d: every surface of every overlapped leaf whose plane designator is on the stack, tested exactly."""
    nodes, planes = dcc_geometry(bsp)
    rings = cf.rings_of(bsp)
    pts = bsp.vert["p"].astype(np.float64).tolist()
    surfaces, vertices = [], []
    for li, stack in cf.descend(nodes, planes, len(bsp.leaf), center, r):
        for s in leaf_surfaces[li]:
            designator = int(bsp.surf["plane"][s])
            if designator not in stack:
                continue
            axis, sign, c2 = cf.project_center(planes, designator, center)
            v, e, add = cf.surface_events([pts[x[2]] for x in rings[s]], center, r, c2, axis, sign)
            vertices += [rings[s][k][2] for k in v if rings[s][k][2] not in vertices]
            if add and s not in surfaces:
                surfaces.append(s)
    return surfaces, vertices


class BitCodeTests(unittest.TestCase):
    def test_roundtrip(self):
        rng = random.Random(7)
        w = cf.BitWriter()
        ops = []
        for _ in range(4000):
            k = rng.randrange(4)
            if k == 0:
                n = rng.randrange(1, 40)
                v = rng.randrange(1 << n)
                w.put(v, n)
                ops.append(("put", n, v))
            else:
                order = rng.randrange(0, 6)
                v = rng.choice((0, 1, 2, 7, 100, 5000, rng.randrange(1 << 20)))
                w.eg(v, order)
                ops.append(("eg", order, v))
        data = w.finish()
        r = cf.BitReader(data)
        for op, a, v in ops:
            got = r.get(a) if op == "put" else r.eg(a)
            self.assertEqual(got, v)
        self.assertEqual(r.pos, w.total)

    def test_exp_golomb_lengths(self):
        for k, v, bits in ((0, 0, 1), (0, 1, 3), (0, 2, 3), (0, 3, 5), (3, 0, 4), (3, 7, 4), (3, 8, 6)):
            w = cf.BitWriter()
            w.eg(v, k)
            self.assertEqual(w.total, bits, (k, v))


class SyntheticTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        blob, off = synthetic_blob()
        cls.bsp = cf.Bsp(blob, off)
        cls.model = cf.build_model(cls.bsp)
        cls.data, cls.info = cf.encode(cls.model, len(cls.bsp.n3), len(cls.bsp.pl))
        cls.dcm = cf.Dcm(cls.data)

    def test_counts_and_rings(self):
        self.assertEqual((len(self.bsp.surf), len(self.bsp.leaf), len(self.bsp.vert)), (12, 2, 15))
        self.assertEqual(self.dcm.ns, 12)
        self.assertEqual(self.dcm.nl, 2)
        sizes = []
        for sid in range(12):
            designator, flags, n, mat, verts, owners = self.dcm.surface(sid)
            sizes.append(n)
            self.assertEqual(len(set(verts)), n)          # a ring never repeats a vertex
            self.assertTrue(all(0 <= v < self.dcm.nv for v in verts))
        self.assertEqual(sorted(sizes), [4] * 10 + [5, 5])      # ten quads and two five sided rings

    def test_structure_matches_tables(self):
        self.assertEqual(check_structure(self.bsp, self.model, self.dcm), [])

    def test_flip_bits(self):
        flipped = {sid for sid, s in enumerate(self.model.order) if int(self.bsp.surf["plane"][s]) & 0x80000000}
        self.assertEqual(len(flipped), 6)                  # ceilings x2, walls y4, x2, y2 and x4
        for sid in range(self.dcm.ns):
            designator = self.dcm.surface(sid)[0]
            self.assertEqual(bool(designator & 0x80000000), sid in flipped)

    def test_invalid_and_valid_edges(self):
        valid = self.model.valid_edges
        # seen from inside, the corners of a room are concave: not features. The notch corner at x = y = 2 sticks out into the room: the one cylinder
        edges = self.bsp.edge.tolist()
        verts = synthetic_blob.vertices
        convex = [e for e in range(len(edges)) if valid[e]]
        self.assertEqual(len(convex), 1)
        a, b = edges[convex[0]][:2]
        self.assertEqual({verts[a][:2], verts[b][:2]}, {(2, 2)})
        coplanar = [e for e, row in enumerate(edges) if self.bsp.surf["plane"][row[4]] == self.bsp.surf["plane"][row[5]]]
        self.assertTrue(coplanar)
        self.assertFalse(any(valid[e] for e in coplanar))
        self.assertEqual(len(self.model.edge_keys), 1)
        # both rings carry it: the owner (edge surface 0) and the other surface say so, and the dcm names the owner
        owners = [(sid, k, o) for sid in range(self.dcm.ns) for k, o in enumerate(self.dcm.surface(sid)[5]) if o[0]]
        self.assertEqual(len(owners), 2)
        self.assertEqual(len({o[2][1] for o in owners}), 1)
        self.assertIn(owners[0][2][1], (owners[0][0], owners[1][0]))

    def test_leaf_lists_follow_the_bsp2d_order(self):
        # leaf B's floor reference is a bsp2d node: back child (y < 2) first
        lst = self.dcm.leaf(0)
        self.assertLess(lst.index(self.model.new[0]), lst.index(self.model.new[1]))      # floor A0 (y < 2) before A1: the bsp2d node's child order
        self.assertEqual(len(lst), 7)
        self.assertEqual(len(self.dcm.leaf(1)), 5)

    def test_baked_equals_faithful_and_brute_force(self):
        rng = random.Random(3)
        queries = [((rng.uniform(-0.5, 4.5), rng.uniform(-0.5, 4.5), rng.uniform(-0.5, 3.5)), rng.choice((0.2, 0.35, 0.8, 1.5, 2.5)))
                   for _ in range(1500)]
        count, bad, _ = compare_queries(self.bsp, self.model, self.dcm, queries)
        self.assertEqual(bad, [])
        leaf_surfaces = synthetic_blob.leaf_surfaces
        nodes, planes = dcc_geometry(self.bsp)
        for c, r in queries[:400]:
            s, v = brute_force_query(self.bsp, leaf_surfaces, c, r)
            fs, fe, fv, fl = cf.query_faithful(self.bsp, c, r)
            self.assertEqual(sorted(s), sorted(fs), (c, r))
            self.assertEqual(sorted(v), sorted(fv), (c, r))
            bs, be, bv, bl = cf.query_baked(self.dcm, nodes, planes, c, r)
            self.assertEqual(sorted(self.model.order[x] for x in bs), sorted(fs))

    def test_deterministic(self):
        again, _ = cf.encode(cf.build_model(cf.Bsp(*synthetic_blob())), len(self.bsp.n3), len(self.bsp.pl))
        self.assertEqual(again, self.data)

    def test_bad_ring_is_refused(self):
        blob, off = synthetic_blob()
        bad = bytearray(blob)
        # edge 0 continues both of its rings with itself: a ring that never closes (or closes at one edge)
        t = struct.unpack_from("<III", bad, 12 * 6)
        e0 = t[1]
        struct.pack_into("<II", bad, e0 + 8, 0, 0)
        with self.assertRaises(ValueError):
            cf.build_model(cf.Bsp(bytes(bad), off))


# ---------------------------------------------------------------------------------------------------------------- a10a

A10A = load_real("a10", "a10a") if (BUILD / "a10/tags.pak").exists() else None


@unittest.skipUnless(A10A is not None, "assets_build/a10 not built")
class A10aTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.bsp = A10A
        cls.model = cf.build_model(cls.bsp)
        cls.data, cls.info = cf.encode(cls.model, len(cls.bsp.n3), len(cls.bsp.pl))
        cls.dcm = cf.Dcm(cls.data)

    def test_counts(self):
        b, m = self.bsp, self.model
        self.assertEqual((self.dcm.ns, self.dcm.nl), (len(b.surf), len(b.leaf)))
        self.assertEqual(len(m.order), len(b.surf))
        self.assertEqual(sorted(m.order), list(range(len(b.surf))))            # a permutation of the sbsp's surfaces
        self.assertEqual(self.dcm.nv, len(set(m.vorder)))
        self.assertEqual(int(m.valid_edges.sum()), len(m.edge_keys))
        self.assertEqual(self.dcm.h["dcc_planes"], len(b.pl))

    def test_ring_closure_and_index_ranges(self):
        rings = cf.rings_of(self.bsp)                                          # raises unless every ring closes within 3..8 edges
        self.assertTrue(all(3 <= len(r) <= 8 for r in rings))
        for sid in range(self.dcm.ns):
            designator, flags, n, mat, verts, owners = self.dcm.surface(sid)
            self.assertEqual(len(set(verts)), n)
            self.assertTrue(all(0 <= v < self.dcm.nv for v in verts))
            self.assertLess(designator & 0x7fffffff, len(self.bsp.pl))
            for valid, owner in owners:
                if valid:
                    self.assertTrue(0 <= owner < self.dcm.ns)
        for li in range(self.dcm.nl):
            self.assertTrue(all(0 <= s < self.dcm.ns for s in self.dcm.leaf(li)))

    def test_flip_bits_and_materials(self):
        flips = sum(1 for sid in range(self.dcm.ns) if self.dcm.surface(sid)[0] & 0x80000000)
        want = int((self.bsp.surf["plane"] & 0x80000000 != 0).sum())
        self.assertEqual(flips, want)
        self.assertGreater(flips, 0)

    def test_structure_matches_sbsp(self):
        self.assertEqual(check_structure(self.bsp, self.model, self.dcm), [])

    def test_baked_lists_equal_the_bsp2d_walk(self):
        queries = sample_queries(self.bsp, self.model, 600, 11)
        count, bad, order_differs = compare_queries(self.bsp, self.model, self.dcm, queries)
        self.assertEqual(bad[:3], [])
        self.assertLess(order_differs, count // 4)

    def test_neighbour_table_roundtrip(self):
        """The 'neigh' rows (ring edges a vertex pair lookup cannot resolve) survive encoding, are sorted by surface and name the true neighbour of the raw edge."""
        rows = self.dcm.neigh()
        self.assertEqual(rows, [(sid, [tuple(e) for e in row]) for sid, row in self.model.neigh])
        self.assertEqual([r[0] for r in rows], sorted({r[0] for r in rows}))
        self.assertGreater(len(rows), 0)
        rings, edges = cf.rings_of(self.bsp), self.bsp.edge.tolist()
        for sid, row in rows:
            for nb, k, rev in row:
                e, ring_rev, _, _ = rings[self.model.order[sid]][k]
                self.assertEqual(rev, ring_rev)
                true = edges[e][4 + (0 if ring_rev else 1)]
                self.assertEqual(nb, self.model.new[true])

    def test_written_file_is_current(self):
        path = BUILD / "a10/bsp/a10a.dcm"
        if not path.exists():
            self.skipTest("run tools/assets/convert_collision.py")
        phys = cf.Dcm(path.read_bytes()).h["phys_bytes"]
        data, _ = cf.encode(self.model, len(self.bsp.n3), len(self.bsp.pl), cf.Dcm(path.read_bytes()).data[cf.Dcm(path.read_bytes()).h["off_phys"]:][:phys])
        self.assertEqual(data, path.read_bytes())


# ---------------------------------------------------------------------------------------------------------------- written files

def written_files():
    return sorted(p for m in MAPS for p in (BUILD / m / "bsp").glob("*.dcm"))


class WrittenFileTests(unittest.TestCase):
    def test_size_gate(self):
        files = written_files()
        if not files:
            self.skipTest("no bsp/*.dcm built: run tools/assets/convert_collision.py --map <map>")
        rows = []
        for p in files:
            d = cf.Dcm(p.read_bytes())
            rows.append((p.stat().st_size, p.parent.parent.name, p.stem, d.ns, d.nv, d.nl))
        rows.sort(reverse=True)
        print(f"\n{'map':5s} {'bsp':16s} {'bytes':>8s} {'KB':>7s} {'surfaces':>9s} {'vertices':>9s} {'leaves':>7s}")
        for size, m, name, ns, nv, nl in rows:
            print(f"{m:5s} {name:16s} {size:8d} {size / 1024:7.1f} {ns:9d} {nv:9d} {nl:7d}")
        sizes = [r[0] for r in rows]
        print(f"count {len(rows)}  largest {rows[0][2]} {rows[0][0] / 1024:.1f} KB  mean {sum(sizes) / len(sizes) / 1024:.1f} KB  "
              f"total {sum(sizes) / 1024 / 1024:.2f} MB  (hard limit {SIZE_LIMIT // 1024} KB, target {SIZE_TARGET // 1024} KB)")
        over = [(r[1], r[2], r[0]) for r in rows if r[0] > SIZE_LIMIT]
        self.assertEqual(over, [], "a .dcm is over the 600 KB per BSP limit")

    def test_every_file_pairs_with_its_dcc(self):
        for p in written_files():
            dcc = p.with_suffix(".dcc")
            self.assertTrue(dcc.exists(), p)
            head = struct.unpack_from("<4sIII", dcc.read_bytes()[:16])
            d = cf.Dcm(p.read_bytes())
            self.assertEqual((head[0], head[1]), (b"DCCB", 4))
            self.assertEqual(d.h["dcc_nodes"], head[2], p)
            self.assertEqual(d.h["dcc_planes"], head[3], p)
            raw = dcc.read_bytes()
            nn = head[2]
            nodes = [struct.unpack_from("<III", raw, 16 + 12 * i) for i in range(nn)]
            leaves = [c & 0x7fffffff for _, b, f in nodes for c in (b, f) if c & 0x80000000 and c != 0xFFFFFFFF]
            self.assertLess(max(leaves, default=-1), d.nl, p)


class BipedRowTests(unittest.TestCase):
    def test_rows_of_a_built_map(self):
        files = written_files()
        if not files:
            self.skipTest("no bsp/*.dcm built")
        checked = 0
        for p in files:
            phys = cf.Dcm(p.read_bytes()).phys()
            self.assertIsNotNone(phys, f"{p}: phys_bytes = 0 (a build that lost the biped rows looks valid and breaks the actors later)")
            checked += 1
            self.assertGreater(len(phys["rows"]), 0)
            self.assertAlmostEqual(phys["gravity"], cf.GLOBAL_GRAVITY, places=9)
            self.assertAlmostEqual(phys["player"]["run_forward_speed"], 2.25, places=5)      # matg player information, every map
            # the actv -> bipd table the runtime picks an actor's row with (src/actor_mover.c: an actor's variant_tag is its actv tag index); every unit has a row
            tags = {r["tag_index"] for r in phys["rows"]}
            self.assertGreater(len(phys["variants"]), 0, f"{p}: no actor variant has a biped row")
            for actv, unit in phys["variants"].items():
                self.assertIn(unit, tags, f"{p}: variant {actv} names unit {unit} without a row")
            for row in phys["rows"]:
                if row["collision_radius"] > 0 and row["maximum_slope_angle"] > 0:
                    # the cache tag carries the runtime fields the OpenCE source never computes (biped_definitions.h:103-108)
                    self.assertAlmostEqual(row["minimum_normal_k"], math.cos(row["maximum_slope_angle"]), places=5)
                    if not row["biped_flags"] & 16:          # spherical bipeds (flood forms, flags 28 / 1529 / 3577) carry a standing height of 0
                        self.assertGreaterEqual(row["collision_height_standing"], 2 * row["collision_radius"] - 1e-6)
        self.assertGreater(checked, 0, "no .dcm carries the biped rows")


class BuildTests(unittest.TestCase):
    def test_every_file_carries_biped_rows_and_version_2(self):
        files = written_files()
        if not files:
            self.skipTest("no bsp/*.dcm built")
        for p in files:
            d = cf.Dcm(p.read_bytes())
            self.assertEqual(d.h["version"], 2, p)
            self.assertGreater(d.h["phys_bytes"], 0, p)
            self.assertGreaterEqual(len(d.phys()["rows"]), 1, p)

    def test_a_failing_biped_build_is_fatal_for_a_map_build(self):
        """convert_collision.py must not write rowless .dcm files when the biped rows fail; only --no-features skips them."""
        # The fatal-physics contract does not need a baked tag index or pak.
        with mock.patch.object(cc, "read_index", return_value={}), mock.patch.object(cc, "read_pak", return_value={}):
            with mock.patch.object(cf, "build_phys", side_effect=RuntimeError("tags.pak unreadable")):
                with self.assertRaisesRegex(SystemExit, "biped physics rows.*tags.pak unreadable"):
                    cc.main(["--map", "a10", "--features-only"])
            with mock.patch.object(cf, "build_phys", return_value=(b"", [])):
                with self.assertRaisesRegex(SystemExit, "biped physics rows.*no bipd tag"):
                    cc.main(["--map", "a10", "--features-only"])
            with mock.patch.object(cf, "build_phys") as build_phys:
                cc.main(["--map", "a10", "--no-features"])
                build_phys.assert_not_called()


def verify_cli(args):
    queries = int(args[args.index("--queries") + 1]) if "--queries" in args else 1000
    for spec in [a for a in args if ":" in a]:
        m, name = spec.split(":")
        bsp = load_real(m, name)
        model = cf.build_model(bsp)
        data, _ = cf.encode(model, len(bsp.n3), len(bsp.pl))
        dcm = cf.Dcm(data)
        problems = check_structure(bsp, model, dcm)
        count, bad, order_differs = compare_queries(bsp, model, dcm, sample_queries(bsp, model, queries, 5))
        print(f"{m}:{name}: {len(data)} bytes, structure problems {len(problems)}, {count} queries, {len(bad)} set/order mismatches, "
              f"{order_differs} with a different discovery order than OpenCE's pruned walk, {compare_queries.capped} hit the 256 entry cap", flush=True)
        for b in bad[:3]:
            print("   ", b)


if __name__ == "__main__":
    if "--verify" in sys.argv:
        verify_cli(sys.argv[1:])
    else:
        unittest.main()
