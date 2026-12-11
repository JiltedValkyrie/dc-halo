#!/usr/bin/env python3
"""Collision feature export: the data OpenCE's collision_move_pill needs from an sbsp collision BSP, as a compact per-BSP file.

  bsp/<name>.dcm   written by tools/assets/convert_collision.py next to bsp/<name>.dcc (same BSP, same leaf and plane index space)

OpenCE sources this replaces the raw tables of (<OpenCE checkout>/source):
  physics/collision_bsp.c        bsp3d_test_sphere_recursive (plane stack), bsp2d_test_sphere_recursive, collision_surface_test_sphere
  physics/collision_features.c   collision_features_from_vertex / _edge / _surface (what a vertex, an edge and a surface must provide)
  physics/collisions.c           collision_get_features_in_sphere (radius + 0.0625), collision_move_pill, collision_move_point
  units/bipeds.c                 biped_get_physics_pill, biped_update_physics (:2633 stick surface, :2300 support surface), biped_update_moving

What the file holds, and what OpenCE's raw structure holds that it does NOT (every drop is checked by tests/test_collision_features.py):
  * leaf -> flat surface list.  OpenCE walks leaf -> bsp2d references -> bsp2d nodes -> surfaces.  Every bsp2d reference of every BSP of
    all ten maps holds only surfaces whose plane designator (index AND flip bit) equals the reference's, so the reference's plane
    designator is the surface's own and the bsp2d nodes can be flattened: each leaf stores the surfaces of its references in the order
    the faithful depth first walk reaches them (first occurrence only; add_feature dedupes the rest).  The walk's distance cuts only skip
    surfaces collision_surface_test_sphere would reject anyway (it tests the exact polygon), see docs/ASSETS.md "Collision features".
    The runtime keeps the plane stack of the bsp3d descent (a surface is tested only when its designator is on it) exactly as OpenCE.
  * surfaces renumbered in the order of first appearance in the leaf lists (locality for the delta codes); vertices in first use order.
    Surface and vertex numbers of this file are NOT the sbsp's.  The sbsp's are not exported (nothing needs them).
  * edges: the 24 byte edge record is gone.  A ring edge is (start vertex, next vertex) of the surface's ring.  Only the edges
    collision_features_from_edge accepts (different plane designators, convex/valid by its triple product test) are marked, the rest
    can only set `hit_feature` in the surface test and need no identity.  A marked edge belongs to its OWNER, the edge's surface_indices[0]:
    the owner's ring runs v0 -> v1 of the edge (canonical direction, OpenCE builds the cylinder from it), the other surface's ring runs
    v1 -> v0.  The feature takes its flags / material / surface id from the owner (collision_features_from_edge uses surface0).  The edge
    is identified by (owner surface, canonical start vertex), a key verified unique per BSP at export.
  * vertex features (collision_features_from_vertex) take the surface edges[vertex.first_edge].surface_indices[0]: one u16 per vertex.
  * breakable_surface_index only exists on surfaces with the breakable flag: a sparse table.
  * the bsp3d nodes / planes stay in the paired .dcc (same plane and leaf indices); this file only repeats their counts to cross check.

DCMF version 2 file (little endian, every section starts on a 4 byte boundary, streams are byte streams: read them bytewise):
  see docs/ASSETS.md "Collision features (.dcm)" for the full specification; the constants below are the single definition in code.
"""
import math
import struct
from pathlib import Path

import numpy as np

MAGIC = b"DCMF"
VERSION = 2
HEADER_WORDS = 31           # u32 words after the magic
HEADER_SIZE = 4 + 4 * HEADER_WORDS

SURFACE_BLOCK = 8           # surfaces per bit stream block
LEAF_BLOCK = 8              # leaves per bit stream block
SUPER_BLOCKS = 32           # blocks per directory superblock
MAX_RING = 8                # MAXIMUM_EDGES_PER_COLLISION_SURFACE
MAT_NONE = 63               # surface material field: 0..62 index, 63 none (sbsp material_index -1)
NONE32 = 0xFFFFFFFF
EG_VERTEX, EG_OWNER, EG_COUNT, EG_SURFACE = 3, 2, 0, 3     # Exp-Golomb orders of the codes (tuned on the ten maps)

VMODE_PACKED, VMODE_RAW = 0, 1

# The header words (after the magic), index -> name
H = ["version", "dcc_nodes", "dcc_planes", "leaves", "surfaces", "vertices", "file_size", "vmode", "nx", "ny", "nz", "bits",
     "off_axis", "off_vert", "off_vsurf", "off_sdir", "off_sbits", "sbit_count", "off_ldir", "off_lbits", "lbit_count",
     "off_breakable", "breakable_count", "off_climb", "climb_count", "off_phys", "phys_bytes", "off_neigh", "neigh_count", "reserved2", "reserved3"]
assert len(H) == HEADER_WORDS

# biped physics row: (name, tag field, kind) ; kind 'u' u32, 'f' f32.  tag_index / gp_kind are filled by the exporter.
BIPED_ROW = [
    ("tag_index", None, "u"), ("gp_kind", None, "u"), ("biped_flags", "biped flags", "u"), ("unit_flags", "unit flags", "u"),
    ("collision_radius", "collision radius", "f"), ("collision_height_standing", "standing collision height", "f"),
    ("collision_height_crouching", "crouching collision height", "f"), ("maximum_slope_angle", "maximum slope angle", "f"),
    ("minimum_normal_k", "cosine maximum slope angle", "f"),
    ("downhill_k0", "negative sine downhill falloff angle", "f"), ("downhill_k1", "negative sine downhill cutoff angle", "f"),
    ("downhill_velocity_scale", "downhill velocity scale", "f"),
    ("uphill_k0", "sine uphill falloff angle", "f"), ("uphill_k1", "sine uphill cutoff angle", "f"),
    ("uphill_velocity_scale", "uphill velocity scale", "f"),
    ("jump_velocity", "jump velocity", "f"), ("crouch_transition_velocity", "crouch camera velocity", "f"),
    ("crouch_transition_time", "crouch transition time", "f"),
    ("maximum_soft_landing_time", "maximum soft landing time", "f"), ("maximum_hard_landing_time", "maximum hard landing time", "f"),
    ("minimum_soft_landing_velocity", "minimum soft landing velocity", "f"), ("minimum_hard_landing_velocity", "minimum hard landing velocity", "f"),
    ("maximum_hard_landing_velocity", "maximum hard landing velocity", "f"), ("death_hard_landing_velocity", "death hard landing velocity", "f"),
    ("flying_velocity", "max velocity", "f"), ("flying_sidestep_velocity", "max sidestep velocity", "f"),
    ("flying_acceleration", "acceleration", "f"), ("flying_deceleration", "deceleration", "f"),
    ("flying_crouch_velocity_modifier", "crouch velocity modifier", "f"), ("stunned_movement_threshold", "stunned movement threshold", "f"),
    ("standing_camera_height", "standing camera height", "f"), ("crouching_camera_height", "crouching camera height", "f"),
]
BIPED_ROW_SIZE = 4 * len(BIPED_ROW)
# matg player_information (game_globals.h), then OpenCE's global_gravity (physics/physics.c:287, a code constant)
PLAYER_INFO = [("walking_speed", "walking speed"), ("double_speed_multiplier", "double speed multiplier"), ("run_forward_speed", "run forward"),
               ("run_backward_speed", "run backward"), ("run_sideways_speed", "run sideways"), ("run_acceleration", "run acceleration"),
               ("sneak_forward_speed", "sneak forward"), ("sneak_backward_speed", "sneak backward"), ("sneak_sideways_speed", "sneak sideways"),
               ("sneak_acceleration", "sneak acceleration"), ("airborne_acceleration", "airborne acceleration"),
               ("multiplayer_only_speed_multiplier", "speed multiplier"), ("stun_movement_penalty", "stun movement penalty"),
               ("stun_turning_penalty", "stun turning penalty"), ("stun_jumping_penalty", "stun jumping penalty"),
               ("minimum_stun_time", "minimum stun time"), ("maximum_stun_time", "maximum stun time")]
GLOBAL_GRAVITY = 0.0035651792   # physics/physics.c:287, world units per tick^2 (3.2087 wu/s^2 at 30 Hz)
PHYS_HEAD = 16                  # biped_count, row_size, player_unit_tag, variant_count (the actv -> bipd pairs after the rows)
PHYS_PLAYER_BYTES = 4 * (len(PLAYER_INFO) + 1)


# ---------------------------------------------------------------------------------------------------------------- parsing

class Bsp:
    """The raw tables of an sbsp collision bsp (collision_bsp_definitions.h struct collision_bsp), validated."""
    SIZES = (12, 16, 8, 8, 20, 12, 24, 16)
    NAMES = ("nodes", "planes", "leaves", "refs", "b2nodes", "surfaces", "edges", "vertices")

    def __init__(self, blob, off):
        counts, offs = [], []
        for i in range(8):
            c, o, _ = struct.unpack_from("<III", blob, off + 12 * i)
            if o + c * self.SIZES[i] > len(blob):
                raise ValueError(f"collision bsp table {self.NAMES[i]} leaves the tag")
            counts.append(c)
            offs.append(o)

        def arr(i, dtype, width=1):
            return np.frombuffer(blob, dtype=dtype, count=counts[i] * width, offset=offs[i]).copy() if counts[i] else np.zeros(0, dtype)
        self.n3 = arr(0, "<u4", 3).reshape(-1, 3)
        self.pl = arr(1, "<f4", 4).reshape(-1, 4)
        self.leaf = arr(2, [("flags", "<u2"), ("count", "<i2"), ("first", "<u4")])
        self.ref = arr(3, "<u4", 2).reshape(-1, 2)
        self.n2 = arr(4, [("n0", "<f4"), ("n1", "<f4"), ("d", "<f4"), ("c0", "<u4"), ("c1", "<u4")])
        self.surf = arr(5, [("plane", "<u4"), ("first", "<u4"), ("flags", "u1"), ("brk", "u1"), ("mat", "<i2")])
        self.edge = arr(6, "<u4", 6).reshape(-1, 6)
        self.vert = arr(7, [("p", "<f4", 3), ("first", "<u4")])
        self.check()

    def check(self):
        nn, pn, nl = len(self.n3), len(self.pl), len(self.leaf)
        ns, ne, nv, nr, n2 = len(self.surf), len(self.edge), len(self.vert), len(self.ref), len(self.n2)
        for p, b, f in self.n3.tolist():
            if p >= pn:
                raise ValueError("bsp3d node plane out of range")
            for c in (b, f):   # a leaf child is 0x80000000 | leaf, NONE (all ones) is solid, anything else a node
                if c & 0x80000000:
                    if c != NONE32 and (c & 0x7fffffff) >= nl:
                        raise ValueError("bsp3d leaf child out of range")
                elif c >= nn:
                    raise ValueError("bsp3d node child out of range")
        for first, count in zip(self.leaf["first"].tolist(), self.leaf["count"].tolist()):
            if count < 0 or (count and first + count > nr):    # an empty leaf may carry first = NONE
                raise ValueError("leaf reference range out of the references")
        for plane, root in self.ref.tolist():
            if (plane & 0x7fffffff) >= pn:
                raise ValueError("reference plane out of range")
            if not root & 0x80000000 and root >= n2:
                raise ValueError("reference root out of the bsp2d nodes")
        for c0, c1 in zip(self.n2["c0"].tolist(), self.n2["c1"].tolist()):
            for c in (c0, c1):
                if not c & 0x80000000 and c >= n2:
                    raise ValueError("bsp2d child out of range")
                if c & 0x80000000 and c != NONE32 and (c & 0x7fffffff) >= ns:
                    raise ValueError("bsp2d surface out of range")
        for plane, first in zip(self.surf["plane"].tolist(), self.surf["first"].tolist()):
            if (plane & 0x7fffffff) >= pn or first >= ne:
                raise ValueError("surface plane or first edge out of range")
        if len(self.edge) and (self.edge[:, :2].max() >= nv or self.edge[:, 2:4].max() >= ne or self.edge[:, 4:6].max() >= ns):
            raise ValueError("edge index out of range (a NONE surface on an edge is not supported)")


# ---------------------------------------------------------------------------------------------------------------- model

def plane_of(bsp, designator):
    p = bsp.pl[designator & 0x7fffffff].astype(np.float32)
    return -p if designator & 0x80000000 else p


def edge_validity(bsp):
    """bool per edge: collision_features_from_edge makes a cylinder of it (physics/collision_features.c:321), float32 like the engine."""
    e, s, pl, v = bsp.edge, bsp.surf, bsp.pl, bsp.vert["p"]
    if not len(e):
        return np.zeros(0, bool)
    p0, p1 = s["plane"][e[:, 4]], s["plane"][e[:, 5]]
    i0, i1 = (p0 & 0x7fffffff).astype(np.int64), (p1 & 0x7fffffff).astype(np.int64)
    n0, n1 = pl[i0][:, :3].astype(np.float32), pl[i1][:, :3].astype(np.float32)
    vec = (v[e[:, 1]] - v[e[:, 0]]).astype(np.float32)
    f32 = np.float32
    cx = n0[:, 1] * n1[:, 2] - n0[:, 2] * n1[:, 1]
    cy = n0[:, 2] * n1[:, 0] - n0[:, 0] * n1[:, 2]
    cz = n0[:, 0] * n1[:, 1] - n0[:, 1] * n1[:, 0]
    triple = (cx * vec[:, 0] + cy * vec[:, 1]) + cz * vec[:, 2]    # dot_product3d: i*i + j*j + k*k, float32
    neg0, neg1 = (p0 & 0x80000000) != 0, (p1 & 0x80000000) != 0
    eps = f32(0.0001)
    valid = np.where(i0 == i1, True, np.where(neg0 == neg1, triple > -eps, triple < eps))
    return np.where(p0 == p1, False, valid)


def rings_of(bsp):
    """Per surface the ring [(edge, reverse, start vertex)] in first_edge order (collision_surface_polygon), checked closed, 3..8 long."""
    edges, firsts = bsp.edge.tolist(), bsp.surf["first"].tolist()
    out = []
    for s, first in enumerate(firsts):
        e, ring = first, []
        while True:
            a, b, fwd, bwd, left, right = edges[e]
            if left == s:
                ring.append((e, 0, a, b))
                e = fwd
            elif right == s:
                ring.append((e, 1, b, a))
                e = bwd
            else:
                raise ValueError(f"surface {s}: edge {e} does not border it")
            if e == first:
                break
            if len(ring) >= MAX_RING:
                raise ValueError(f"surface {s}: edge ring does not close within {MAX_RING}")
        if len(ring) < 3:
            raise ValueError(f"surface {s}: ring of {len(ring)} edges")
        for i, (_, _, start, end) in enumerate(ring):
            if ring[(i + 1) % len(ring)][2] != end:
                raise ValueError(f"surface {s}: ring vertices are not continuous")
        out.append(ring)
    return out


def leaf_lists(bsp):
    """Per leaf the surfaces its references reach, in the faithful depth first order (first occurrence only)."""
    refs, b2 = bsp.ref.tolist(), list(zip(bsp.n2["c0"].tolist(), bsp.n2["c1"].tolist()))
    cache = {}

    def reach(root):
        if root in cache:
            return cache[root]
        out, seen, stack = [], set(), [root]
        while stack:       # c0 subtree first, then c1: push c1 before c0
            c = stack.pop()
            while not c & 0x80000000:
                c0, c1 = b2[c]
                stack.append(c1)
                c = c0
            if c != NONE32 and (c & 0x7fffffff) not in seen:
                seen.add(c & 0x7fffffff)
                out.append(c & 0x7fffffff)
        cache[root] = out
        return out
    lists = []
    sp = bsp.surf["plane"].tolist()
    for first, count in zip(bsp.leaf["first"].tolist(), bsp.leaf["count"].tolist()):
        out, seen = [], set()
        for r in range(first, first + count):
            reached = reach(refs[r][1])
            for s in reached:
                if sp[s] != refs[r][0]:
                    raise ValueError(f"reference {r}: surface {s} plane designator {sp[s]:#x} differs from the reference's {refs[r][0]:#x}")
            for s in reached:
                if s not in seen:
                    seen.add(s)
                    out.append(s)
        lists.append(out)
    return lists, refs


class Model:
    """The renumbered logical content of a .dcm (what encode() writes and decode() returns)."""


def build_model(bsp, objects=False):
    ns, nv = len(bsp.surf), len(bsp.vert)
    if ns > 0xFFFF or nv > 0x7FFF + 1 or len(bsp.pl) > 0x8000:
        raise ValueError(f"counts too large for 16 bit tables: surfaces {ns} vertices {nv} planes {len(bsp.pl)}")
    rings = rings_of(bsp)
    lists, refs = leaf_lists(bsp)
    order, new = [], {}
    for lst in lists:
        for s in lst:
            if s not in new:
                new[s] = len(order)
                order.append(s)
    unref = [s for s in range(ns) if s not in new]
    for s in unref:
        new[s] = len(order)
        order.append(s)
    valid = edge_validity(bsp).tolist()
    vnew, vorder = {}, []
    for s in order:
        for (_, _, start, _) in rings[s]:
            if start not in vnew:
                vnew[start] = len(vorder)
                vorder.append(start)
    edges = bsp.edge.tolist()
    m = Model()
    m.order, m.new, m.vorder, m.vnew, m.unreferenced = order, new, vorder, vnew, len(unref)
    m.valid_edges = np.array(valid, bool)
    m.leaf_lists = [[new[s] for s in lst] for lst in lists]
    m.surfaces, m.rings = [], []
    keys = {}
    for sid, s in enumerate(order):
        sf = bsp.surf[s]
        designator = int(sf["plane"])
        flags, mat, brk = int(sf["flags"]), int(sf["mat"]), int(sf["brk"])
        if flags & ~0xF:
            raise ValueError(f"surface {s}: unknown flag bits {flags:#x}")
        if mat < -1 or mat >= MAT_NONE:
            raise ValueError(f"surface {s}: material index {mat} does not fit 6 bits")
        entries = []
        for (e, rev, start, end) in rings[s]:
            v = vnew[start]
            if valid[e]:
                owner = edges[e][4]
                if edges[e][4] == edges[e][5]:
                    raise ValueError("edge with the same surface on both sides")
                own = new[owner]
                canon0 = vnew[start] if not rev else vnew[end]
                key = (own, canon0)
                if keys.setdefault(key, e) != e:
                    raise ValueError(f"valid edge key {key} not unique: edges {keys[key]} and {e}")
                if rev == 0 and owner != s or rev == 1 and owner == s:
                    raise ValueError("edge owner / ring direction mismatch")
                entries.append((v, True, own))
            else:
                entries.append((v, False, -1))
        m.surfaces.append(dict(plane=designator, flags=flags, mat=MAT_NONE if mat < 0 else mat, brk=brk, orig=s))
        m.rings.append(entries)
    m.edge_keys = keys
    # vertex feature surface: collision_features_from_vertex -> edges[vertex.first_edge].surface_indices[0]
    vs = []
    for v in vorder:
        fe = int(bsp.vert["first"][v])
        if fe >= len(bsp.edge):
            raise ValueError(f"vertex {v}: first edge out of range")
        vs.append(new[edges[fe][4]])
    m.vertex_surface = vs
    # axis tables / vertices
    P = bsp.vert["p"][vorder] if vorder else np.zeros((0, 3), np.float32)
    m.positions = P
    # breakable table
    m.breakable = sorted((sid, sp_["brk"]) for sid, sp_ in enumerate(m.surfaces) if sp_["flags"] & 8)
    for sid, sp_ in enumerate(m.surfaces):
        if not sp_["flags"] & 8 and sp_["brk"]:
            raise ValueError("breakable index on a surface without the breakable flag")
        if sp_["brk"] > 255:
            raise ValueError("breakable index above 255")
    # climbable neighbors: for every surface, ring edges whose neighbor has the climbable flag (bipeds.c:2709 with the flag only)
    climb = []
    for sid, s in enumerate(order):
        row = []
        for k, (e, rev, start, end) in enumerate(rings[s]):
            nb = edges[e][4 + (0 if rev else 1)]
            if int(bsp.surf["flags"][nb]) & 4:
                row.append((new[nb], k, rev))
        if row:
            climb.append((sid, row))
    m.climb = climb
    if objects:     # a coll tag part of a placed object (convert_object_collision.py): no biped sticks to it or climbs it, so the neighbour tables stay empty (the surfaces, rings, vertices and leaves are the same)
        m.climb, m.neigh, m.neigh_unreachable = [], [], 0
        return m
    # Neighbours a runtime vertex-pair lookup cannot give (climbs_anything, bipeds.c:2709 walks EVERY ring edge). The runtime finds the neighbour across ring edge
    # (start -> end) of S as the one other surface whose ring runs end -> start, looking at the surfaces around the edge middle (bipmove.c neighbour_across: a tiny
    # sphere query, then the surface lists of the leaves a sphere of NEIGH_LEAF_RADIUS visits). That is exact when exactly one such surface exists, it is the edge's
    # other surface, and a leaf that sphere visits lists it. Every other ring edge is listed here with the true neighbour (0xFFFF = NONE: an open edge).
    directed = {}
    for s in range(ns):
        for (_, _, start, end) in rings[s]:
            directed.setdefault((start, end), []).append(s)
    todo = []                      # (order index, ring index, true neighbour or -1, rev) of the edges the simple rule gets right so far
    unique, mids, targets = [], [], []
    for sid, s in enumerate(order):
        for k, (e, rev, start, end) in enumerate(rings[s]):
            t = edges[e][4 + (0 if rev else 1)]
            t = t if 0 <= t < ns and t != s else -1   # s on both sides: an open edge
            cands = [x for x in directed.get((end, start), []) if x != s]
            ok = not cands if t < 0 else (len(cands) == 1 and cands[0] == t)
            todo.append((sid, k, t, rev, ok))
            if ok and t >= 0:
                p0, p1 = bsp.vert["p"][start], bsp.vert["p"][end]
                mids.append((p0 + p1) * np.float32(0.5))
                targets.append(new[t])
                unique.append(len(todo) - 1)
    reach = leaves_reaching(bsp, m.leaf_lists, np.array(mids, np.float64).reshape(-1, 3), np.array(targets, np.int64), NEIGH_LEAF_RADIUS)
    unreachable = {unique[i] for i in np.flatnonzero(~reach)}
    m.neigh_unreachable = len(unreachable)
    neigh, row, row_sid = [], [], -1
    for i, (sid, k, t, rev, ok) in enumerate(todo):
        if not ok or i in unreachable:
            if sid != row_sid and row:
                neigh.append((row_sid, row))
                row = []
            row_sid = sid
            row.append((0xFFFF if t < 0 else new[t], k, rev))
    if row:
        neigh.append((row_sid, row))
    m.neigh = neigh
    return m


NEIGH_LEAF_RADIUS = 0.25    # bipmove.c NEIGHBOUR_LEAF_RADIUS (0.25 keeps the leaf count under the 256 entry cap on outdoor maps: radius 1.0 listed 7,652 edges of d20_exterior)


def visited_leaves(bsp, points, radius):
    """(point index, leaf) arrays: the leaves bsp3d_test_sphere_recursive visits for a sphere (point, radius). Vectorised descent of all points together."""
    nodes = bsp.n3.astype(np.int64)
    planes = bsp.pl.astype(np.float64)
    nleaf = len(bsp.leaf)
    pt = np.arange(len(points))
    node = np.zeros(len(points), np.int64)
    hit_pt, hit_leaf = [], []
    while len(pt):
        nd = nodes[node]
        pl = planes[nd[:, 0]]
        dist = (pl[:, :3] * points[pt]).sum(1) - pl[:, 3]
        first, second = dist > -radius, dist < radius       # descend(): first = front child c1 reachable, second = back child c0 reachable
        back = second | ~first
        front = first
        child = np.concatenate([nd[back, 1], nd[front, 2]])
        cpt = np.concatenate([pt[back], pt[front]])
        leaf = (child & 0x80000000) != 0
        solid = child == NONE32
        lv = leaf & ~solid & ((child & 0x7fffffff) < nleaf)
        hit_pt.append(cpt[lv])
        hit_leaf.append(child[lv] & 0x7fffffff)
        inner = ~leaf
        pt, node = cpt[inner], child[inner]
    return np.concatenate(hit_pt), np.concatenate(hit_leaf)


def leaves_reaching(bsp, leaf_lists, points, targets, radius):
    """bool per point: does a leaf that the runtime scan sees (a sphere of `radius`, at most the first 256 leaves like bipmove's query_state_t.leaf) list targets[i]?
    Decided with a 10% smaller radius (float noise) and the leaf cap with a 10% larger one."""
    out = np.zeros(len(points), bool)
    if not len(points):
        return out
    keys = np.unique(np.array([li * 65536 + s for li, lst in enumerate(leaf_lists) for s in lst], np.int64))
    hp, hl = visited_leaves(bsp, points, radius * 0.9)
    found = np.isin(hl * 65536 + targets[hp], keys)
    out[hp[found]] = True
    big, _ = visited_leaves(bsp, points, radius * 1.1)
    out &= np.bincount(big, minlength=len(points)) < 250
    return out


# ---------------------------------------------------------------------------------------------------------------- bit streams

class BitWriter:
    """LSB first bit stream: bit i of the stream is bit (i & 7) of byte (i >> 3)."""

    def __init__(self):
        self.buf, self.acc, self.n, self.total = bytearray(), 0, 0, 0

    def put(self, value, nbits):
        if value < 0 or value >> nbits:
            raise ValueError(f"{value} does not fit {nbits} bits")
        self.acc |= value << self.n
        self.n += nbits
        self.total += nbits
        while self.n >= 8:
            self.buf.append(self.acc & 255)
            self.acc >>= 8
            self.n -= 8

    def eg(self, value, k):
        """Exp-Golomb of order k: q ones, a zero, then the q + k low bits of value + 2^k (its leading one is implied)."""
        v = value + (1 << k)
        nb = v.bit_length() - 1
        q = nb - k
        self.put((1 << q) - 1, q)
        self.put(0, 1)
        self.put(v & ((1 << nb) - 1), nb)

    def finish(self):
        if self.n:
            self.buf.append(self.acc & 255)
            self.acc, self.n = 0, 0
        return bytes(self.buf)


class BitReader:
    def __init__(self, data, pos=0):
        self.data, self.pos = data, pos

    def get(self, nbits):
        if not nbits:
            return 0
        lo = self.pos >> 3
        hi = (self.pos + nbits + 7) >> 3
        v = int.from_bytes(self.data[lo:hi], "little") >> (self.pos & 7)
        self.pos += nbits
        return v & ((1 << nbits) - 1)

    def eg(self, k):
        q = 0
        while self.get(1):
            q += 1
        nb = q + k
        return ((1 << nb) | self.get(nb)) - (1 << k)


# ---------------------------------------------------------------------------------------------------------------- encoding

def build_directory(starts, states):
    """Block directory: a (u32 bit offset, u32 state) row per superblock, a (u16, u16) row per block relative to its superblock's."""
    supers, blocks = [], []
    for b, (st, sv) in enumerate(zip(starts, states)):
        if b % SUPER_BLOCKS == 0:
            supers.append((st, sv))
        ro, rs = st - supers[-1][0], sv - supers[-1][1]
        if not (0 <= ro < 65536 and 0 <= rs < 65536):
            raise ValueError("block directory entry above 16 bits")
        blocks.append((ro, rs))
    return b"".join(struct.pack("<II", *x) for x in supers) + b"".join(struct.pack("<HH", *x) for x in blocks)


def encode_surfaces(model):
    """The surface bit stream: blocks of SURFACE_BLOCK surfaces, each surface
         plane   1 bit same designator as the previous surface of the block (never for the first), else 16 bits (index 15 bits, flip bit 15)
         fm      1 bit same flags/material as the previous surface of the block, else flags (4 bits) | material (6 bits) << 4
         n - 3   3 bits
         ring    n x [1 bit back reference? (0 = a new vertex, id = vertex top), else EG3(top - 1 - id)]
         valid   1 bit any valid edge; if so n mask bits (bit k = the ring edge starting at vertex k) and, for each set bit in order,
                 1 bit this surface owns the edge, else 1 bit owner id is above this surface's + EG2(|delta| - 1)
       Returns (stream bytes, bit count, directory bytes)."""
    w = BitWriter()
    starts, states = [], []
    top = 0
    prev_plane = prev_fm = None
    for sid, (sf, entries) in enumerate(zip(model.surfaces, model.rings)):
        if sid % SURFACE_BLOCK == 0:
            starts.append(w.total)
            states.append(top)
            prev_plane = prev_fm = None
        plane16 = (sf["plane"] & 0x7fff) | ((sf["plane"] >> 31) << 15)
        if plane16 == prev_plane:
            w.put(1, 1)
        else:
            w.put(0, 1)
            w.put(plane16, 16)
        fm = sf["flags"] | (sf["mat"] << 4)
        if fm == prev_fm:
            w.put(1, 1)
        else:
            w.put(0, 1)
            w.put(fm, 10)
        prev_plane, prev_fm = plane16, fm
        n = len(entries)
        w.put(n - 3, 3)
        for e in entries:
            v = e[0]
            if v == top:
                w.put(0, 1)
                top += 1
            else:
                if v > top:
                    raise ValueError("ring vertex ids are not in first use order")
                w.put(1, 1)
                w.eg(top - 1 - v, EG_VERTEX)
        mask = sum(1 << k for k, e in enumerate(entries) if e[1])
        if not mask:
            w.put(0, 1)
            continue
        w.put(1, 1)
        w.put(mask, n)
        for e in entries:
            if not e[1]:
                continue
            if e[2] == sid:
                w.put(1, 1)
            else:
                w.put(0, 1)
                delta = e[2] - sid
                w.put(1 if delta > 0 else 0, 1)
                w.eg(abs(delta) - 1, EG_OWNER)
    total = w.total
    return w.finish(), total, build_directory(starts, states)


def encode_leaves(model):
    """The leaf bit stream: blocks of LEAF_BLOCK leaves, each leaf EG0(count) then per item [1 bit back reference? (0 = the next new
       surface, id = surface top), else EG3(top - 1 - id)]."""
    w = BitWriter()
    starts, states = [], []
    top = 0
    for li, items in enumerate(model.leaf_lists):
        if li % LEAF_BLOCK == 0:
            starts.append(w.total)
            states.append(top)
        w.eg(len(items), EG_COUNT)
        for s in items:
            if s == top:
                w.put(0, 1)
                top += 1
            else:
                if s > top:
                    raise ValueError("leaf list surface ids are not in first appearance order")
                w.put(1, 1)
                w.eg(top - 1 - s, EG_SURFACE)
    total = w.total
    return w.finish(), total, build_directory(starts, states)


def axis_tables(P):
    """Bit exact per axis tables (unique bit patterns, ascending as u32) and the vertex index arrays."""
    bits = P.view(np.uint32)
    tables, idx = [], []
    for a in range(3):
        u, inv = np.unique(bits[:, a], return_inverse=True)
        tables.append(u.view(np.float32))
        idx.append(inv.astype(np.int64))
    return tables, idx


def choose_vertex_mode(P):
    n = len(P)
    tables, idx = axis_tables(P) if n else ([np.zeros(0, np.float32)] * 3, [np.zeros(0, np.int64)] * 3)
    counts = [len(t) for t in tables]
    nbits = [max(1, math.ceil(math.log2(max(2, c)))) for c in counts]
    sizes = {VMODE_RAW: 12 * n}
    if sum(nbits) <= 48:
        sizes[VMODE_PACKED] = (n * sum(nbits) + 7) // 8 + 4 * sum(counts)
    mode = min(sizes, key=lambda k: (sizes[k], k))
    return mode, tables, idx, nbits, sizes


def pack_vertices(idx, nbits):
    """Vertex records of sum(nbits) bits each, back to back (LSB first): x index, y index, z index."""
    w = BitWriter()
    for x, y, z in zip(*[a.tolist() for a in idx]):
        w.put(x | (y << nbits[0]) | (z << (nbits[0] + nbits[1])), sum(nbits))
    return w.finish()


def align4(b):
    b.extend(b"\0" * (-len(b) % 4))


def pack_rows(table):
    """A sorted row table: {u16 surface, u16 first} per row, a sentinel {0xFFFF, total}, then {u16 neighbour, u8 ring edge k, u8 reverse} entries (b'' when empty)."""
    rows, entries, first = bytearray(), bytearray(), 0
    for sid, row in table:
        rows += struct.pack("<HH", sid, first)
        first += len(row)
        for nb, k, rev in row:
            entries += struct.pack("<HBB", nb, k, rev)
    if table:
        rows += struct.pack("<HH", 0xFFFF, first)
        if first > 0xFFFF:
            raise ValueError("neighbour table above 16 bits")
    return bytes(rows) + bytes(entries)


def encode(model, dcc_nodes, dcc_planes, phys=b""):
    """The .dcm bytes of a Model. `phys` is the biped physics section (build_phys), empty for none."""
    ns, nv, nl = len(model.surfaces), len(model.positions), len(model.leaf_lists)
    mode, tables, idx, nbits, vsizes = choose_vertex_mode(model.positions)
    body = bytearray()
    off = {}

    def section(name, data):
        align4(body)
        off[name] = HEADER_SIZE + len(body)
        body.extend(data)

    if mode == VMODE_RAW:
        section("off_axis", b"")
        section("off_vert", model.positions.astype("<f4").tobytes())
    else:
        section("off_axis", b"".join(t.astype("<f4").tobytes() for t in tables))
        section("off_vert", pack_vertices(idx, nbits))
    section("off_vsurf", struct.pack(f"<{nv}H", *model.vertex_surface))
    sbits, sbit_count, sdir = encode_surfaces(model)
    section("off_sdir", sdir)
    section("off_sbits", sbits)
    lbits, lbit_count, ldir = encode_leaves(model)
    section("off_ldir", ldir)
    section("off_lbits", lbits)
    section("off_breakable", b"".join(struct.pack("<HBB", s, i, 0) for s, i in model.breakable))
    section("off_climb", pack_rows(model.climb))
    section("off_neigh", pack_rows(model.neigh))
    section("off_phys", phys)
    align4(body)
    size = HEADER_SIZE + len(body)
    words = dict(version=VERSION, dcc_nodes=dcc_nodes, dcc_planes=dcc_planes, leaves=nl, surfaces=ns, vertices=nv, file_size=size,
                 vmode=mode, nx=len(tables[0]), ny=len(tables[1]), nz=len(tables[2]),
                 bits=(nbits[0] | (nbits[1] << 8) | (nbits[2] << 16)) if mode == VMODE_PACKED else 0,
                 sbit_count=sbit_count, lbit_count=lbit_count, breakable_count=len(model.breakable),
                 climb_count=len(model.climb), neigh_count=len(model.neigh), phys_bytes=len(phys), **{k: 0 for k in H if k.startswith("reserved")}, **off)
    head = MAGIC + struct.pack(f"<{HEADER_WORDS}I", *[words[k] for k in H])
    sizes = dict(header=HEADER_SIZE, axis=off["off_vert"] - off["off_axis"], vertices=off["off_vsurf"] - off["off_vert"],
                 vertex_surface=off["off_sdir"] - off["off_vsurf"], surface_dir=off["off_sbits"] - off["off_sdir"],
                 surfaces=off["off_ldir"] - off["off_sbits"], leaf_dir=off["off_lbits"] - off["off_ldir"],
                 leaf_lists=off["off_breakable"] - off["off_lbits"], breakable=off["off_climb"] - off["off_breakable"],
                 climb=off["off_neigh"] - off["off_climb"], neighbours=off["off_phys"] - off["off_neigh"], phys=size - off["off_phys"])
    return head + bytes(body), dict(sizes=sizes, vmode=mode, vertex_sizes=vsizes, total=size, bits=dict(surface=sbit_count, leaf=lbit_count))


# ---------------------------------------------------------------------------------------------------------------- biped table

def build_phys(directory):
    """Biped physics section from the map's tags.pak (bipd tags and the matg player information), or b"" when the tags are absent."""
    import halotags as ht
    import actor_kinds
    import convert_collision as cc
    directory = Path(directory)
    index, pak = cc.read_index(directory), cc.read_pak(directory)
    tags = {i: ht.Tag(None, i, cls, i, name.replace("/", "\\"), 0) for i, (cls, name, _) in enumerate(index)}

    class Packed(ht.HaloMap):
        def __init__(self, blob):
            self.data, self.by_id = blob, tags

        def a2o(self, a):
            return a
    rows, names, actors = [], [], []
    player_unit = NONE32
    info = [0.0] * len(PLAYER_INFO)
    for i, (cls, blob) in sorted(pak.items()):
        if cls == "bipd":
            node = ht.Node(Packed(blob), ht.CLASS_STRUCT["bipd"], 0)
            vals = []
            for name, field, kind in BIPED_ROW:
                if name == "tag_index":
                    vals.append(i)
                elif name == "gp_kind":
                    vals.append(actor_kinds.unit_kind(tags[i].path))
                else:
                    v = node[field]
                    vals.append(int(v) if kind == "u" else float(v))
            rows.append((tags[i].path, vals))
        elif cls == "actv":
            node = ht.Node(Packed(blob), ht.CLASS_STRUCT["actv"], 0)
            unit = node["unit"]
            if unit:
                actors.append((i, unit.id))
        elif cls == "matg":
            node = ht.Node(Packed(blob), ht.CLASS_STRUCT["matg"], 0)
            pi = node["player information"][0]
            info = [float(pi[f]) for _, f in PLAYER_INFO]
            unit = pi["unit"]
            player_unit = unit.id if unit else NONE32
    rows.sort(key=lambda r: r[1][0])
    # actor variant -> unit table (the 4th head word counts it): an actor's spawn row carries its actv tag (variant_tag), whose `unit` is the bipd row to use
    # (OpenCE actors.c actor_customize_unit / unit_new take the variant's unit).  Only variants whose unit has a row; sorted by variant, 8 bytes each, after the rows.
    row_tags = {r[1][0] for r in rows}
    variants = sorted((a, u) for a, u in actors if u in row_tags)
    fmt = "<" + "".join("I" if k == "u" else "f" for _, _, k in BIPED_ROW)
    out = struct.pack("<4I", len(rows), BIPED_ROW_SIZE, player_unit, len(variants))
    out += struct.pack(f"<{len(info) + 1}f", *info, GLOBAL_GRAVITY)
    for _, vals in rows:
        out += struct.pack(fmt, *vals)
    for a, u in variants:
        out += struct.pack("<2I", a, u)
    return out, [r[0] for r in rows]


# ---------------------------------------------------------------------------------------------------------------- decoding (reference)

class Dcm:
    """Reference reader of a .dcm; the spec in code.  Used by the tests and as the template of the runtime loader."""

    def __init__(self, data):
        if data[:4] != MAGIC:
            raise ValueError("not a DCMF file")
        words = struct.unpack_from(f"<{HEADER_WORDS}I", data, 4)
        self.h = dict(zip(H, words))
        h = self.h
        if h["version"] != VERSION or h["file_size"] != len(data):
            raise ValueError("bad DCMF version or size")
        self.data = data
        self.ns, self.nv, self.nl = h["surfaces"], h["vertices"], h["leaves"]
        o = h["off_axis"]
        self.axis = []
        if h["vmode"] == VMODE_PACKED:
            for n in (h["nx"], h["ny"], h["nz"]):
                self.axis.append(struct.unpack_from(f"<{n}f", data, o))
                o += 4 * n
        self.bits = (h["bits"] & 255, h["bits"] >> 8 & 255, h["bits"] >> 16 & 255)
        self.vsurf = struct.unpack_from(f"<{self.nv}H", data, h["off_vsurf"])
        self.sdir = self._directory(h["off_sdir"], self.ns, SURFACE_BLOCK)
        self.ldir = self._directory(h["off_ldir"], self.nl, LEAF_BLOCK)
        self.sbits = data[h["off_sbits"]:h["off_sbits"] + (h["sbit_count"] + 7) // 8]
        self.lbits = data[h["off_lbits"]:h["off_lbits"] + (h["lbit_count"] + 7) // 8]
        self._sblocks, self._lblocks = {}, {}

    def _directory(self, off, count, block):
        nblocks = (count + block - 1) // block
        nsuper = (nblocks + SUPER_BLOCKS - 1) // SUPER_BLOCKS
        supers = [struct.unpack_from("<II", self.data, off + 8 * i) for i in range(nsuper)]
        base = off + 8 * nsuper
        out = []
        for b in range(nblocks):
            ro, rs = struct.unpack_from("<HH", self.data, base + 4 * b)
            so, ss = supers[b // SUPER_BLOCKS]
            out.append((so + ro, ss + rs))
        return out

    # vertices ---------------------------------------------------------------------------------------------------
    def vertex(self, v):
        h, d = self.h, self.data
        if h["vmode"] == VMODE_RAW:
            return struct.unpack_from("<3f", d, h["off_vert"] + 12 * v)
        bx, by, bz = self.bits
        r = BitReader(d, h["off_vert"] * 8 + v * (bx + by + bz))
        x, y, z = r.get(bx), r.get(by), r.get(bz)
        return (self.axis[0][x], self.axis[1][y], self.axis[2][z])

    # surfaces ---------------------------------------------------------------------------------------------------
    def _surface_block(self, b):
        if b in self._sblocks:
            return self._sblocks[b]
        pos, top = self.sdir[b]
        r = BitReader(self.sbits, pos)
        out, prev_plane, prev_fm = [], None, None
        for _ in range(min(SURFACE_BLOCK, self.ns - b * SURFACE_BLOCK)):
            sid = b * SURFACE_BLOCK + len(out)
            plane16 = prev_plane if r.get(1) else r.get(16)
            fm = prev_fm if r.get(1) else r.get(10)
            prev_plane, prev_fm = plane16, fm
            n = r.get(3) + 3
            verts = []
            for _ in range(n):
                if r.get(1):
                    verts.append(top - 1 - r.eg(EG_VERTEX))
                else:
                    verts.append(top)
                    top += 1
            owners = [(False, -1)] * n
            if r.get(1):
                mask = r.get(n)
                owners = []
                for k in range(n):
                    if mask >> k & 1:
                        if r.get(1):
                            owners.append((True, sid))
                        else:
                            above = r.get(1)
                            delta = r.eg(EG_OWNER) + 1
                            owners.append((True, sid + (delta if above else -delta)))
                    else:
                        owners.append((False, -1))
            mat = fm >> 4
            out.append(((plane16 & 0x7fff) | ((plane16 >> 15) << 31), fm & 15, n, -1 if mat == MAT_NONE else mat, verts, owners))
        self._sblocks[b] = out
        return out

    def surface(self, s):
        """(plane designator, flags, n, material or -1, ring vertices, [(valid, owner)] per ring edge) of surface s."""
        return self._surface_block(s // SURFACE_BLOCK)[s % SURFACE_BLOCK]

    # leaves -----------------------------------------------------------------------------------------------------
    def _leaf_block(self, b):
        if b in self._lblocks:
            return self._lblocks[b]
        pos, top = self.ldir[b]
        r = BitReader(self.lbits, pos)
        out = []
        for _ in range(min(LEAF_BLOCK, self.nl - b * LEAF_BLOCK)):
            items = []
            for _ in range(r.eg(EG_COUNT)):
                if r.get(1):
                    items.append(top - 1 - r.eg(EG_SURFACE))
                else:
                    items.append(top)
                    top += 1
            out.append(items)
        self._lblocks[b] = out
        return out

    def leaf(self, li):
        """Surface ids of leaf li in query order."""
        return self._leaf_block(li // LEAF_BLOCK)[li % LEAF_BLOCK]

    def breakable(self):
        h = self.h
        return [struct.unpack_from("<HBB", self.data, h["off_breakable"] + 4 * i)[:2] for i in range(h["breakable_count"])]

    def climb(self):
        return self._rows("off_climb", "climb_count")

    def neigh(self):
        """[(surface, [(neighbour or 0xFFFF, ring edge k, reverse)])]: the ring edges whose neighbour a vertex-pair lookup cannot give."""
        return self._rows("off_neigh", "neigh_count")

    def _rows(self, offset, count):
        h, d = self.h, self.data
        n = h[count]
        if not n:
            return []
        rows = [struct.unpack_from("<HH", d, h[offset] + 4 * i) for i in range(n + 1)]
        base = h[offset] + 4 * (n + 1)
        out = []
        for i in range(n):
            ents = [struct.unpack_from("<HBB", d, base + 4 * j) for j in range(rows[i][1], rows[i + 1][1])]
            out.append((rows[i][0], ents))
        return out

    def phys(self):
        h, d = self.h, self.data
        if not h["phys_bytes"]:
            return None
        o = h["off_phys"]
        count, row_size, unit, variant_count = struct.unpack_from("<4I", d, o)
        o += PHYS_HEAD
        info = struct.unpack_from(f"<{len(PLAYER_INFO) + 1}f", d, o)
        o += PHYS_PLAYER_BYTES
        fmt = "<" + "".join("I" if k == "u" else "f" for _, _, k in BIPED_ROW)
        rows = [dict(zip((n for n, _, _ in BIPED_ROW), struct.unpack_from(fmt, d, o + i * row_size))) for i in range(count)]
        v = o + count * row_size
        variants = dict(struct.unpack_from("<2I", d, v + 8 * i) for i in range(variant_count))
        return dict(player_unit=unit, player=dict(zip((n for n, _ in PLAYER_INFO), info)), gravity=info[-1], rows=rows, variants=variants)


# ---------------------------------------------------------------------------------------------------------------- queries (reference)

PM = (((2, 1), (1, 2)), ((0, 2), (2, 0)), ((1, 0), (0, 1)))   # global_projection3d_mappings[axis][sign]


def proj_axis(n):
    i, j, k = abs(n[0]), abs(n[1]), abs(n[2])
    return 2 if (k >= j and k >= i) else (1 if j >= i else 0)


def projection_sign(n, axis):
    return 1 if n[axis] > 0.0 else 0


def project(p, axis, sign):
    m = PM[axis][sign]
    return (p[m[0]], p[m[1]])


def fast_vector_intersects_sphere(p0, vec, c, r):
    p = (p0[0] - c[0], p0[1] - c[1], p0[2] - c[2])
    cc = p[0] * p[0] + p[1] * p[1] + p[2] * p[2] - r * r
    if cc < 0:
        return True
    b = vec[0] * p[0] + vec[1] * p[1] + vec[2] * p[2]
    if b >= 0:
        return False
    a = vec[0] * vec[0] + vec[1] * vec[1] + vec[2] * vec[2]
    disc = b * b - a * cc
    if disc <= 0:
        return False
    nab = -a - b
    if nab < 0:
        return True
    return nab * nab < disc


def surface_events(pts, center, r, c2, axis, sign):
    """collision_surface_test_sphere on a ring of points: (vertex hit ring indices, edge hit ring indices, add the surface)."""
    n = len(pts)
    r2 = r * r
    vh = [k for k, p in enumerate(pts) if (p[0] - center[0]) ** 2 + (p[1] - center[1]) ** 2 + (p[2] - center[2]) ** 2 <= r2]
    eh = []
    for k in range(n):
        a, b = pts[k], pts[(k + 1) % n]
        if fast_vector_intersects_sphere(a, (b[0] - a[0], b[1] - a[1], b[2] - a[2]), center, r):
            eh.append(k)
    if not (vh or eh):
        for k in range(n):
            a, b = project(pts[k], axis, sign), project(pts[(k + 1) % n], axis, sign)
            va, vb = (a[0] - c2[0], a[1] - c2[1]), (b[0] - c2[0], b[1] - c2[1])
            if va[0] * vb[1] - va[1] * vb[0] < 0:
                return vh, eh, False
    return vh, eh, True


RESULT_CAP = 256   # collision_bsp.h: leaf_indices / surface_indices / edge_indices / vertex_indices[256] of a sphere test; add_feature drops the rest


def add_feature(out, seen, value):
    """collision_bsp.c add_feature: first occurrence only, at most RESULT_CAP entries."""
    if value not in seen and len(out) < RESULT_CAP:
        seen.add(value)
        out.append(value)


def descend(nodes, planes, nleaf, center, r):
    """bsp3d_test_sphere_recursive: yields (leaf, plane stack) in OpenCE's visiting order."""
    out = []

    def go(n, stack):
        while not n & 0x80000000:
            plane, c0, c1 = nodes[n]
            p = planes[plane]
            dist = p[0] * center[0] + p[1] * center[1] + p[2] * center[2] - p[3]
            second, first = dist < r, dist > -r
            if first and second:
                go(c0, stack + [plane | 0x80000000])
                stack = stack + [plane]
                n = c1
                continue
            n = c1 if first else c0
        if n != NONE32 and (n & 0x7fffffff) < nleaf:
            out.append((n & 0x7fffffff, stack))
    go(0, [])
    return out


def project_center(planes, designator, center):
    p = planes[designator & 0x7fffffff]
    pd = -(p[0] * center[0] + p[1] * center[1] + p[2] * center[2] - p[3])
    cp = (p[0] * pd + center[0], p[1] * pd + center[1], p[2] * pd + center[2])
    axis = proj_axis(p)
    sign = projection_sign(p, axis) != (1 if designator & 0x80000000 else 0)
    return axis, 1 if sign else 0, project(cp, axis, 1 if sign else 0)


def query_faithful(bsp, center, r, prune=True):
    """OpenCE collision_bsp_test_sphere over the raw sbsp tables (bsp2d walk). Returns (surfaces, edges, vertices, leaves) as sbsp indices
    in discovery order; `edges` are all ring edges hit, valid or not.  prune=False skips the bsp2d node distance cuts (the whole subtree
    of a reference is walked): the result set is the same, and the order is the one the flattened leaf lists reproduce."""
    nodes = bsp.n3.tolist()
    planes = bsp.pl.astype(np.float64).tolist()
    n2 = list(zip(bsp.n2["n0"].tolist(), bsp.n2["n1"].tolist(), bsp.n2["d"].tolist(), bsp.n2["c0"].tolist(), bsp.n2["c1"].tolist()))
    leaves = list(zip(bsp.leaf["first"].tolist(), bsp.leaf["count"].tolist()))
    refs = bsp.ref.tolist()
    rings = getattr(bsp, "_rings", None)
    if rings is None:
        rings = bsp._rings = rings_of(bsp)
        bsp._pts = bsp.vert["p"].astype(np.float64).tolist()
    pts = bsp._pts
    surfaces, edges, vertices, leaf_ids = [], [], [], []
    seen_s, seen_e, seen_v = set(), set(), set()

    def test_surface(s, c2, axis, sign):
        ring = rings[s]
        v, e, add = surface_events([pts[x[2]] for x in ring], center, r, c2, axis, sign)
        for k in v:
            add_feature(vertices, seen_v, ring[k][2])
        for k in e:
            add_feature(edges, seen_e, ring[k][0])
        if add:
            add_feature(surfaces, seen_s, s)

    def walk2(child, c2, axis, sign):
        while not child & 0x80000000:
            n0, n1, d, c0, c1 = n2[child]
            dist = n0 * c2[0] + n1 * c2[1] - d
            if dist <= r or not prune:
                walk2(c0, c2, axis, sign)
            if not dist >= -r and prune:
                return
            child = c1
        if child != NONE32:
            test_surface(child & 0x7fffffff, c2, axis, sign)
    for li, stack in descend(nodes, planes, len(leaves), center, r):
        if len(leaf_ids) < RESULT_CAP:
            leaf_ids.append(li)
        first, count = leaves[li]
        for ri in range(first, first + count):
            designator, root = refs[ri]
            if designator in stack:
                axis, sign, c2 = project_center(planes, designator, center)
                walk2(root, c2, axis, sign)
    return surfaces, edges, vertices, leaf_ids


def query_baked(dcm, nodes, planes, center, r):
    """The same query over a .dcm: leaf lists instead of references and bsp2d nodes.  Returns (surfaces, edges, vertices, leaves) in .dcm
    numbering; edges are (owner surface, canonical start vertex) keys of valid edges only."""
    surfaces, edges, vertices, leaf_ids = [], [], [], []
    seen_s, seen_e, seen_v = set(), set(), set()
    cache = {}
    for li, stack in descend(nodes, planes, dcm.nl, center, r):
        if len(leaf_ids) < RESULT_CAP:
            leaf_ids.append(li)
        for s in dcm.leaf(li):
            if s not in cache:
                cache[s] = dcm.surface(s)
            designator, flags, n, mat, verts, owners = cache[s]
            if designator not in stack:
                continue
            axis, sign, c2 = project_center(planes, designator, center)
            v, e, add = surface_events([dcm.vertex(x) for x in verts], center, r, c2, axis, sign)
            for k in v:
                add_feature(vertices, seen_v, verts[k])
            for k in e:
                valid, owner = owners[k]
                if valid:
                    add_feature(edges, seen_e, (owner, verts[k] if owner == s else verts[(k + 1) % n]))
            if add:
                add_feature(surfaces, seen_s, s)
    return surfaces, edges, vertices, leaf_ids
