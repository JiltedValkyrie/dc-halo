"""Simplified collision for a placed object: a few oriented boxes in place of the coll tag's full hull BSP (a Dreamcast departure, named per model in
tools/assets/simple_collision.json and read by convert_object_collision.py).

Why: a player move next to a dense OpenCE hull costs 187 features and 791 vertex decodes (the a30 crashed lifepod: 865 BSP nodes, 17.7 us per move on the host,
about 2 ms on the SH-4), while a box costs 6 faces. The boxes are baked through the SAME pipeline as every other part: a raw collision bsp (the layout of an sbsp's
`collision bsp` struct that collision_features.Bsp reads) goes through convert_collision.convert_bsp (DCCB v3) and collision_features.build_model/encode (DCMF v2), so the
runtime (objcoll.c, bipmove.c) needs no new path. One box is one part (a convex solid: six planes, a six node chain, one quad surface per face, twelve edges, eight vertices);
parts are only gathered when the query sphere reaches their own bounds, so a body far from a box pays nothing for it.

A box is {"center": [x y z], "half": [hx hy hz], "rot": [[r00 r01 r02] [r10 r11 r12] [r20 r21 r22]]} in the model's space (rot optional: identity; its COLUMNS are the box's axes in
model space). Faces: plane normal outward, polygon counter clockwise seen from outside (the convention of the real parts: ring x oriented normal > 0).
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import convert_collision as coll  # noqa: E402

NONE32 = 0xFFFFFFFF
LEAF = 0x80000000
# corner k of a box: bit 0 = +x, bit 1 = +y, bit 2 = +z. Each face: the corner indices counter clockwise seen from outside, the axis and sign of its outward normal.
FACES = (
    ((1, 3, 7, 5), 0, 1),   # +x
    ((0, 4, 6, 2), 0, -1),  # -x
    ((2, 6, 7, 3), 1, 1),   # +y
    ((0, 1, 5, 4), 1, -1),  # -y
    ((4, 5, 7, 6), 2, 1),   # +z
    ((0, 2, 3, 1), 2, -1),  # -z
)


def box_corners(box):
    c, h = box["center"], box["half"]
    r = box.get("rot") or [[1, 0, 0], [0, 1, 0], [0, 0, 1]]
    out = []
    for k in range(8):
        s = ((1 if k & 1 else -1) * h[0], (1 if k & 2 else -1) * h[1], (1 if k & 4 else -1) * h[2])
        out.append([c[i] + r[i][0] * s[0] + r[i][1] * s[1] + r[i][2] * s[2] for i in range(3)])
    return out


def box_axes(box):
    r = box.get("rot") or [[1, 0, 0], [0, 1, 0], [0, 0, 1]]
    return [[r[0][a], r[1][a], r[2][a]] for a in range(3)]


def _tables(box):
    """(planes, nodes, leaves, refs, b2nodes, surfaces, edges, vertices) of one box as raw sbsp tables (lists of tuples)."""
    corners, axes = box_corners(box), box_axes(box)
    planes, surfaces = [], []
    for f, (ring, axis, sign) in enumerate(FACES):
        n = [sign * axes[axis][i] for i in range(3)]
        d = sum(n[i] * corners[ring[0]][i] for i in range(3))
        planes.append((n[0], n[1], n[2], d))
    # edges: the first face to traverse a directed pair owns it as `left`, the face that traverses the reverse pair is `right`
    edge_of, edges = {}, []
    for f, (ring, _, _) in enumerate(FACES):
        for i in range(4):
            a, b = ring[i], ring[(i + 1) % 4]
            if (b, a) in edge_of:
                edges[edge_of[(b, a)]]["right"] = f
                edge_of[(a, b)] = edge_of[(b, a)]
            else:
                edge_of[(a, b)] = len(edges)
                edges.append(dict(v0=a, v1=b, left=f, right=-1))
    for f, (ring, _, _) in enumerate(FACES):
        for i in range(4):
            a, b, nxt = ring[i], ring[(i + 1) % 4], ring[(i + 2) % 4]
            e = edge_of[(a, b)]
            following = edge_of[(b, nxt)]
            if edges[e]["left"] == f and edges[e]["v0"] == a:
                edges[e]["fwd"] = following
            else:
                edges[e]["bwd"] = following
    first_edge = [edge_of[(ring[0], ring[1])] for ring, _, _ in FACES]
    for f, (ring, axis, sign) in enumerate(FACES):
        surfaces.append((f, first_edge[f], 0, 0, 0))     # plane designator f (no flip), first edge, flags 0, breakable 0, material 0
    verts = []
    for k in range(8):
        e = next(i for i, ed in enumerate(edges) if ed["v0"] == k or ed["v1"] == k)
        verts.append((corners[k][0], corners[k][1], corners[k][2], e))
    nodes = [(f, f + 1 if f < 5 else NONE32, LEAF | f) for f in range(6)]   # plane, back (inside: the next plane, the last is solid), front (outside: the face's leaf)
    leaves = [(0, 1, f) for f in range(6)]                                   # flags, reference count, first reference
    refs = [(f, LEAF | f) for f in range(6)]                                 # the face's plane designator, its bsp2d root (the surface itself)
    b2 = []                                                                  # not read by the DCMF builder beyond reachability: every root is a surface leaf
    edge_rows = [(e["v0"], e["v1"], e["fwd"], e["bwd"], e["left"], e["right"]) for e in edges]
    return planes, nodes, leaves, refs, b2, surfaces, edge_rows, verts


def raw_bsp(box):
    """The raw collision bsp bytes (header of eight (count, offset, 0) triples, then the tables) of one box."""
    planes, nodes, leaves, refs, b2, surfaces, edges, verts = _tables(box)
    packed = [
        b"".join(struct.pack("<III", *n) for n in nodes),
        b"".join(struct.pack("<4f", *p) for p in planes),
        b"".join(struct.pack("<HhI", *l) for l in leaves),
        b"".join(struct.pack("<II", *r) for r in refs),
        b"".join(struct.pack("<fffII", *n) for n in b2),
        b"".join(struct.pack("<IIBBh", *s) for s in surfaces),
        b"".join(struct.pack("<6I", *e) for e in edges),
        b"".join(struct.pack("<3fI", *v) for v in verts),
    ]
    counts = (len(nodes), len(planes), len(leaves), len(refs), len(b2), len(surfaces), len(edges), len(verts))
    at, header, body = 96, b"", b""
    for count, blob in zip(counts, packed):
        header += struct.pack("<III", count, at + len(body), 0)
        body += blob + b"\0" * (-len(blob) % 4)
    return header + b"\0" * (96 - len(header)) + body


def box_part(box):
    """(to_node, DCCB v3 blob, model-space corner points, DCMF v2 bytes) of one box: the same four things convert_object_collision.collect keeps for a part.
    The box is already in model space, so to_node is the identity (node space = model space)."""
    import collision_features as cf   # numpy: imported lazily like convert_object_collision.object_features
    raw = raw_bsp(box)
    blob, nodes, _ = coll.convert_bsp(raw, 0)
    assert nodes == 6
    bsp = cf.Bsp(raw, 0)
    dcm = cf.encode(cf.build_model(bsp, objects=True), len(bsp.n3), len(bsp.pl), b"")[0]
    return [[1.0, 0.0, 0.0, 0.0], [0.0, 1.0, 0.0, 0.0], [0.0, 0.0, 1.0, 0.0]], blob, box_corners(box), dcm


# ---------------------------------------------------------------------------------------------------------- the override (read by convert_object_collision.bake)

CONFIG = Path(__file__).resolve().parent / "simple_collision.json"


def load_config(path=None):
    """{map: {model tag (str): {"name", "reason", "boxes": [...]}}} from tools/assets/simple_collision.json."""
    import json
    return json.loads(Path(path or CONFIG).read_text(encoding="utf-8"))


def apply_overrides(models, map_name, config=None):
    """models: [(tag, [(to_node 3x4, blob, dcm)], lo, hi)] as convert_object_collision.collect/read gives them. For each model the map's config names, every part is replaced
    by the config's boxes (one part each); lo/hi become the boxes' bounds. Returns (models, notes) where notes lists "tag name: parts -> boxes (bytes before -> after)"."""
    rows = (config if config is not None else load_config()).get(map_name, {})
    out, notes = [], []
    for tag, parts, lo, hi in models:
        row = rows.get(str(tag))
        if not row or not parts:
            out.append((tag, parts, lo, hi))
            continue
        built = [box_part(b) for b in row["boxes"]]
        pts = [p for _, _, points, _ in built for p in points]
        nlo = [min(p[k] for p in pts) for k in range(3)]
        nhi = [max(p[k] for p in pts) for k in range(3)]
        before = sum(len(p[1]) + (len(p[2]) if len(p) > 2 else 0) for p in parts)
        after = sum(len(b) + len(d) for _, b, _, d in built)
        notes.append(f"{tag} {row.get('name', '')}: {len(parts)} parts -> {len(built)} boxes ({before} -> {after} bytes)")
        out.append((tag, [(m, blob, dcm) for m, blob, _, dcm in built], nlo, nhi))
    return out, notes


def simplify_paks(objcoll, objfeat, map_name, config=None):
    """The same override applied to a built objcoll.pak / objfeat.pak pair (tests, hosts without the OpenCE tags): returns (objcoll', objfeat', notes)."""
    import convert_object_collision as oc
    models, scripted = [], oc.read_scripted(objcoll)
    feats = oc.read_feature_pak(objfeat)
    at = 0
    for tag, lo, hi, parts in oc.read_pak(objcoll):
        rows = []
        for m, blob in parts:
            rows.append(([list(m[0:4]), list(m[4:8]), list(m[8:12])], blob, feats[at]))
            at += 1
        models.append((tag, rows, lo, hi))
    models, notes = apply_overrides(models, map_name, config)
    return oc.build_pak(models, scripted), oc.build_feature_pak(models), notes
