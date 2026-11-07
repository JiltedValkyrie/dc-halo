"""Synthetic collision BSPs for tests/test_bipmove.py: closed polyhedra turned into the raw sbsp tables (vertices, edge records with their two
surfaces and ring links, surfaces with plane designators, a plane chain bsp3d) and then through the real exporter
(tools/assets/collision_features.py build_model / encode), so the fixtures take exactly the path of a level BSP.

A scene is one convex ROOM (faces turned to look into the room) plus at most one convex SOLID standing in it (faces looking out of it).
The bsp3d is a plane chain: room planes (front continues, back is solid), then the solid's planes (front is an empty leaf, back continues,
the last back is solid). Every leaf lists every surface; the plane stack filter of the query (a surface is tested only when its plane
is on the stack) decides which are tested, exactly as for a level.
"""
import math
import struct
import sys
from pathlib import Path

import numpy as np

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools/assets"))
import collision_features as cf  # noqa: E402

NONE32 = 0xFFFFFFFF


def _cross(a, b):
    return (a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0])


def _sub(a, b):
    return (a[0] - b[0], a[1] - b[1], a[2] - b[2])


def _dot(a, b):
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]


def _unit(a):
    m = math.sqrt(_dot(a, a))
    return (a[0] / m, a[1] / m, a[2] / m)


def newell(loop):
    """Unit normal of a planar polygon (counter clockwise seen from the front), Newell's method."""
    nx = ny = nz = 0.0
    for i, p in enumerate(loop):
        q = loop[(i + 1) % len(loop)]
        nx += (p[1] - q[1]) * (p[2] + q[2])
        ny += (p[2] - q[2]) * (p[0] + q[0])
        nz += (p[0] - q[0]) * (p[1] + q[1])
    return _unit((nx, ny, nz))


def centroid(points):
    n = len(points)
    return tuple(sum(p[i] for p in points) / n for i in range(3))


def oriented(loop, toward=None, away=None):
    """The loop in the winding whose normal looks toward `toward` (a room face) or away from `away` (a solid face)."""
    n = newell(loop)
    c = centroid(loop)
    if toward is not None:
        ok = _dot(n, _sub(toward, c)) > 0
    else:
        ok = _dot(n, _sub(c, away)) > 0
    return list(loop) if ok else list(reversed(loop))


def box_faces(lo, hi):
    """The six quads of an axis aligned box (unoriented)."""
    x0, y0, z0 = lo
    x1, y1, z1 = hi
    return [
        [(x0, y0, z0), (x1, y0, z0), (x1, y1, z0), (x0, y1, z0)],   # -z
        [(x0, y0, z1), (x1, y0, z1), (x1, y1, z1), (x0, y1, z1)],   # +z
        [(x0, y0, z0), (x0, y1, z0), (x0, y1, z1), (x0, y0, z1)],   # -x
        [(x1, y0, z0), (x1, y1, z0), (x1, y1, z1), (x1, y0, z1)],   # +x
        [(x0, y0, z0), (x1, y0, z0), (x1, y0, z1), (x0, y0, z1)],   # -y
        [(x0, y1, z0), (x1, y1, z0), (x1, y1, z1), (x0, y1, z1)],   # +y
    ]


def fan(loop):
    """Triangle fan of a convex polygon (the exporter holds 3..8 vertex rings, a 32-gon floor must be cut)."""
    return [[loop[0], loop[i], loop[i + 1]] for i in range(1, len(loop) - 1)]


class Scene:
    def __init__(self, room_faces, room_inside, solid_faces=(), solid_inside=None, extra_solids=()):
        """extra_solids: more (faces, inside point) solids; all solids are separated by x = const planes (their x extents must not overlap)."""
        self.faces = []       # (loop, kind) kind "room" or "solidN"
        self.solid_x = []     # (lo, hi) x extent of each solid, in index order
        for f in room_faces:
            self.faces.append((oriented(f, toward=room_inside), "room"))
        solids = ([(solid_faces, solid_inside)] if solid_faces else []) + list(extra_solids)
        for si, (sf, inside) in enumerate(solids):
            xs = []
            for f in sf:
                self.faces.append((oriented(f, away=inside), f"solid{si}"))
                xs += [p[0] for p in f]
            self.solid_x.append((min(xs), max(xs)))

    # -- the raw tables ---------------------------------------------------------------------------------------------------------------
    def tables(self):
        faces = [loop for loop, _ in self.faces]
        kinds = [k for _, k in self.faces]
        # planes: coplanar faces with the same front share one plane index (so the edge between them is no feature)
        planes, plane_of = [], []
        for loop in faces:
            n = newell(loop)
            d = _dot(n, loop[0])
            for i, (pn, pd) in enumerate(planes):
                if _dot(n, pn) > 1 - 1e-9 and abs(d - pd) < 1e-6:
                    plane_of.append(i)
                    break
            else:
                planes.append((n, d))
                plane_of.append(len(planes) - 1)
        # vertices
        vkey, verts = {}, []

        def vid(p):
            k = tuple(round(c, 6) for c in p)
            if k not in vkey:
                vkey[k] = len(verts)
                verts.append(p)
            return vkey[k]
        loops = [[vid(p) for p in loop] for loop in faces]
        # edges: (v0, v1, fwd, bwd, left, right)
        edge_of, edges = {}, []
        ring = []
        for fi, loop in enumerate(loops):
            r = []
            for i, a in enumerate(loop):
                b = loop[(i + 1) % len(loop)]
                key = (min(a, b), max(a, b))
                if key not in edge_of:
                    edge_of[key] = len(edges)
                    edges.append([a, b, 0, 0, fi, NONE32])
                else:
                    e = edges[edge_of[key]]
                    if e[5] != NONE32 or (e[0], e[1]) != (b, a):
                        raise ValueError(f"edge {key} is not shared by exactly two oppositely wound faces")
                    e[5] = fi
                r.append(edge_of[key])
            ring.append(r)
        for fi, r in enumerate(ring):
            for i, e in enumerate(r):
                nxt = r[(i + 1) % len(r)]
                if edges[e][4] == fi:
                    edges[e][2] = nxt
                else:
                    edges[e][3] = nxt
        if any(e[5] == NONE32 for e in edges):
            raise ValueError("an edge has one face only: the polyhedra must be closed")
        # vertex -> an edge that starts a ring at it (its left face is the vertex's feature surface)
        first = {}
        for ei, e in enumerate(edges):
            first.setdefault(e[0], ei)
            first.setdefault(e[1], ei)
        # bsp3d: the room chain (front continues, back solid), then a slab tree over the solids, each solid a chain (front an empty leaf, back
        # continues, the last back is its solid inside)
        room = [i for i, k in enumerate(kinds) if k == "room"]
        room_planes = sorted({plane_of[i] for i in room})
        nsolid = len(self.solid_x)
        order = sorted(range(nsolid), key=lambda i: self.solid_x[i][0])
        nodes, leaves, leaf_solid = [], [0], []

        def chain(si):
            ps = sorted({plane_of[i] for i, k in enumerate(kinds) if k == f"solid{si}"})
            first = len(nodes)
            for j, p in enumerate(ps):
                leaf = leaves[0]
                leaves[0] += 1
                leaf_solid.append(si)
                nodes.append([p, len(nodes) + 1 if j + 1 < len(ps) else NONE32, 0x80000000 | leaf])
            return first

        def slabs(lo, hi):          # solids order[lo:hi]
            if hi - lo == 1:
                return chain(order[lo])
            mid = (lo + hi) // 2
            cut = (self.solid_x[order[mid - 1]][1] + self.solid_x[order[mid]][0]) / 2
            planes.append(((1.0, 0.0, 0.0), cut))
            me = len(nodes)
            nodes.append([len(planes) - 1, 0, 0])
            nodes[me][1] = slabs(lo, mid)      # back: x < cut
            nodes[me][2] = slabs(mid, hi)      # front: x > cut
            return me
        for j, p in enumerate(room_planes):
            nodes.append([p, NONE32, len(nodes) + 1])
        if nsolid:
            nodes[-1][2] = len(nodes)
            slabs(0, nsolid)
        else:
            nodes[-1][2] = 0x80000000
            leaves[0] = 1
        nleaf = leaves[0]
        if not nsolid:
            leaf_solid.append(None)
        nodes = [tuple(n) for n in nodes]
        return dict(planes=planes, plane_of=plane_of, verts=verts, first=first, edges=edges, loops=loops, ring=ring, nodes=nodes, nleaf=nleaf, leaf_solid=leaf_solid, kinds=kinds)

    def sbsp(self):
        t = self.tables()
        ns = len(self.faces)
        b = cf.Bsp.__new__(cf.Bsp)
        b.n3 = np.array(t["nodes"], dtype="<u4").reshape(-1, 3)
        b.pl = np.array([[n[0], n[1], n[2], d] for n, d in t["planes"]], dtype="<f4")
        b.leaf = np.zeros(t["nleaf"], dtype=[("flags", "<u2"), ("count", "<i2"), ("first", "<u4")])
        refs = []
        for li in range(t["nleaf"]):
            # the room's surfaces and those of the solid whose chain this leaf ends: other solids are in other slabs
            mine = [s for s in range(ns) if t["kinds"][s] == "room" or t["kinds"][s] == f"solid{t['leaf_solid'][li]}"]
            b.leaf[li] = (0, len(mine), len(refs))
            for s in mine:
                refs.append((t["plane_of"][s], 0x80000000 | s))
        b.ref = np.array(refs, dtype="<u4").reshape(-1, 2)
        b.n2 = np.zeros(0, dtype=[("n0", "<f4"), ("n1", "<f4"), ("d", "<f4"), ("c0", "<u4"), ("c1", "<u4")])
        b.surf = np.zeros(ns, dtype=[("plane", "<u4"), ("first", "<u4"), ("flags", "u1"), ("brk", "u1"), ("mat", "<i2")])
        for s in range(ns):
            b.surf[s] = (t["plane_of"][s], t["ring"][s][0], 0, 0, -1)
        b.edge = np.array(t["edges"], dtype="<u4").reshape(-1, 6)
        b.vert = np.zeros(len(t["verts"]), dtype=[("p", "<f4", 3), ("first", "<u4")])
        for i, p in enumerate(t["verts"]):
            b.vert[i] = (p, t["first"][i])
        b.check()
        return b

    def write(self, directory, name):
        """name.dcc (DCCB v3: the bsp3d) and name.dcm next to each other."""
        b = self.sbsp()
        model = cf.build_model(b)
        nn, npl = len(b.n3), len(b.pl)
        data, _ = cf.encode(model, nn, npl, b"")
        nodes = b.n3.astype("<u4").tobytes()
        dcc = (b"DCCB" + struct.pack("<III", 3, nn, npl) + nodes + b"\0" * (-len(nodes) % 16) + b.pl.astype("<f4").tobytes()
               + struct.pack("<4I", 0, 0, 0, 0))
        directory = Path(directory)
        (directory / f"{name}.dcc").write_bytes(dcc)
        (directory / f"{name}.dcm").write_bytes(data)
        return model


# ---------------------------------------------------------------------------------------------------------------- scenes

def room_scene(half=3.0, height=3.0, solid=None):
    """A box room [-half, half]^2 x [0, height]; `solid` = (lo, hi) of a box standing in it."""
    inside = (0.0, 0.0, height / 2)
    faces = [f for f in box_faces((-half, -half, 0.0), (half, half, height))]
    solid_faces, solid_inside = (), None
    if solid:
        lo, hi = solid
        solid_faces = box_faces(lo, hi)
        solid_inside = centroid([lo, hi])
    return Scene(faces, inside, solid_faces, solid_inside)


def ramp_scene(degrees, half_x=3.0, half_y=2.0, height=14.0):
    """A wedge room: the floor rises along +x at `degrees` from (-half_x, *, 0); walls and a flat ceiling."""
    h = (2 * half_x) * math.tan(math.radians(degrees))
    if h >= height - 1.0:
        raise ValueError("ramp too tall for the room")
    x0, x1, y0, y1 = -half_x, half_x, -half_y, half_y
    faces = [
        [(x0, y0, 0.0), (x1, y0, h), (x1, y1, h), (x0, y1, 0.0)],                 # floor
        [(x0, y0, height), (x1, y0, height), (x1, y1, height), (x0, y1, height)],  # ceiling
        [(x0, y0, 0.0), (x0, y1, 0.0), (x0, y1, height), (x0, y0, height)],      # low end wall
        [(x1, y0, h), (x1, y1, h), (x1, y1, height), (x1, y0, height)],           # high end wall
        [(x0, y0, 0.0), (x1, y0, h), (x1, y0, height), (x0, y0, height)],         # -y wall
        [(x0, y1, 0.0), (x1, y1, h), (x1, y1, height), (x0, y1, height)],         # +y wall
    ]
    return Scene(faces, (0.0, 0.0, height - 0.5))


def polygon_scene(sides=32, radius=2.0, height=3.0):
    """A regular `sides`-gon prism room (floor and ceiling fanned into triangles): a faceted cylinder wall."""
    ring = [(radius * math.cos(2 * math.pi * i / sides), radius * math.sin(2 * math.pi * i / sides)) for i in range(sides)]
    floor = [(x, y, 0.0) for x, y in ring]
    ceil = [(x, y, height) for x, y in ring]
    faces = fan(floor) + fan(ceil)
    for i in range(sides):
        j = (i + 1) % sides
        faces.append([floor[i], floor[j], ceil[j], ceil[i]])
    return Scene(faces, (0.0, 0.0, height / 2))


def polygon_pillar_scene(sides=32, radius=1.0, height=1.5, half=4.0, room_height=3.0):
    """The box room with a regular `sides`-gon pillar standing in the middle: a faceted convex cylinder (its edges are cylinder features)."""
    ring = [(radius * math.cos(2 * math.pi * i / sides), radius * math.sin(2 * math.pi * i / sides)) for i in range(sides)]
    bottom = [(x, y, 0.0) for x, y in ring]
    top = [(x, y, height) for x, y in ring]
    solid = fan(bottom) + fan(top)
    for i in range(sides):
        j = (i + 1) % sides
        solid.append([bottom[i], bottom[j], top[j], top[i]])
    return Scene(box_faces((-half, -half, 0.0), (half, half, room_height)), (0.0, 0.0, room_height / 2), solid, (0.0, 0.0, height / 2))


def posts_scene(count=24, spacing=0.3, post=0.05, offset=0.06, x0=0.5, half=6.0, room_height=3.0, post_height=1.5):
    """A box room with `count` thin square posts in a row along +x, alternately `offset` to either side of y = 0 (a slalom: every post is
    one contact for a sphere walking along y = 0)."""
    solids = []
    for i in range(count):
        cx, cy = x0 + spacing * i, offset if i % 2 == 0 else -offset
        lo, hi = (cx - post / 2, cy - post / 2, 0.0), (cx + post / 2, cy + post / 2, post_height)
        solids.append((box_faces(lo, hi), centroid([lo, hi])))
    return Scene(box_faces((-half, -half, 0.0), (half, half, room_height)), (0.0, 0.0, room_height / 2), solids[0][0], solids[0][1], solids[1:])

class SheetRoom(Scene):
    """The box room whose bsp3d also holds a thin solid sheet z in [lo, hi] above the floor that has NO collision surfaces (a hole in the surface list): a point of
    the free space above it that probes down to the floor's expanded plane (z = width) lands inside the sheet, which is what collision_fix_pill_nudge_collision
    backs out of (collisions.c:1915)."""

    def __init__(self, lo=0.19, hi=0.21, half=3.0, height=3.0):
        faces = box_faces((-half, -half, 0.0), (half, half, height))
        super().__init__(faces, (0.0, 0.0, height / 2))
        self.sheet = (lo, hi)

    def tables(self):
        t = super().tables()
        lo, hi = self.sheet
        planes = list(t["planes"])
        planes.append(((0.0, 0.0, 1.0), lo))
        planes.append(((0.0, 0.0, 1.0), hi))
        low, high = len(planes) - 2, len(planes) - 1

        def shifted(c):
            return c if c & 0x80000000 else c + 2
        nodes = [(low, 2, 1), (high, NONE32, 2)] + [(p, shifted(b), shifted(f)) for p, b, f in t["nodes"]]    # (plane, back, front)
        t["planes"], t["nodes"] = planes, nodes
        return t


def oceb_bytes(b):
    """The raw tables of a Scene.sbsp() in the OCEB layout the compiled OpenCE oracle reads (nodes, planes, leaves, references, bsp2d nodes, surfaces, edges, vertices)."""
    tables = [b.n3.astype("<u4"), b.pl.astype("<f4"), b.leaf, b.ref.astype("<u4"), b.n2, b.surf, b.edge.astype("<u4"), b.vert]
    return b"OCEB" + struct.pack("<8I", *[len(a) for a in tables]) + b"".join(a.tobytes() for a in tables)

