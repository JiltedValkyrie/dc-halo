"""The WORLD SERIES / CALIBUR shadow proxy: one hand built low polygon humanoid (crewman_shadow_proxy.json, dc-halo-4a, 78 vertices, 152 triangles, one closed shell, every vertex one
bone at weight 1) retargeted onto every biped that has the same bone names, stored per model in shadow_proxy.pak, and consumed by level.c ws_capture in place of the clustered far mesh
where it is the better shadow.

Why (docs/PERF_NOTES.md "World Series shadows, piece 6", "WORLD SERIES proxy"): the far mesh of a character is 200 to 2000 triangles, over shadow_mesh.h's caps for nearly everyone, so
ws_capture clusters it (sm_cell_size) and still skins 160 to 1000 vertices a frame for 450 to 560 modifier triangles. The proxy is 78 skinned vertices and at most 340 modifier triangles
and, retargeted by node NAME with a per node box map, follows the silhouette as well or better for most bipeds.

The retarget. Every biped of the game has the same 15 bones (the proxy's: pelvis, spine1, head, thighs, calves, feet, upper arms, forearms, hands) under the same names, in a different
order and index per model, in a skeleton whose bind pose is the same T. The proxy's vertices of node k move from the box of the crewman's near mesh vertices weighted to k (the reference,
crewman_reference_boxes.json) to the box of the target's, per axis, the ratio clamped to 0.4 .. 3; a node the target's mesh does not weight (fewer than 4 vertices) takes its nearest
ancestor's map. A model missing a name keeps the clustered mesh (the grunt has no hands).

The gate (a model takes its proxy only where the proxy is the better or the cheaper shadow): the floor silhouette of the retargeted proxy against the near mesh's own, mean over three
lights (straight down, 45 and 30 degrees of elevation, intersection over union, host raster), must reach GATE_FLOOR and come within GATE_TOLERANCE of the clustered far mesh's under the
runtime's own ladder and caps (GATE_TOLERANCE_HERO for the heroes: the Chief, Keyes, the crew: the proxy's 340 modifier triangles against 450 to 560 fit more bodies in the frame's
budget). The row format is src/shadow_proxy.h's."""
import json
import struct
import sys
from pathlib import Path

import numpy as np

HERE = Path(__file__).resolve().parent
PROXY_JSON = HERE / "shadow_proxy" / "crewman_shadow_proxy.json"
REFERENCE_JSON = HERE / "shadow_proxy" / "crewman_reference_boxes.json"
PAK_NAME = "shadow_proxy.pak"
PAK_MAGIC = b"DCSP"
PAK_VERSION = 1
ROW_HEADER = struct.Struct("<HH")            # vertex count, triangle count
ROW_VERTEX = struct.Struct("<3fB3x")         # bind x, y, z, node, pad (16 B)
ROW_TRIANGLE = struct.Struct("<3HH")         # a, b, c, pad (8 B), in the ENGINE's winding ((b - a) x (c - a) points into the solid, level.c back_facing)
MAX_VERTS, MAX_TRIS = 160, 320               # src/shadow_proxy.h
GATE_FLOOR = 0.55
GATE_TOLERANCE = 0.03
GATE_TOLERANCE_HERO = 0.06
HERO_PREFIXES = ("characters\\captain\\", "characters\\cyborg\\", "characters\\crewman\\", "characters\\pilot\\", "characters\\engineer\\", "cinematics\\johnson\\", "characters\\marine_armored\\")   # marine_armored: Johnson is its variant 100
LIGHTS = ((0.0, 0.0, -1.0), (0.7071, 0.0, -0.7071), (0.866, 0.0, -0.5))
CAPS = dict(verts=192, tris=320, lit=100, edges=180, vols=48)   # src/shadow_mesh.h
CELL_FRACTIONS = (0.0, 0.16, 0.25, 0.35, 0.5, 0.7, 1.0, 1.4)    # src/shadow_mesh.c sm_cell_size
GRID = 0.01                                                      # wu, the host raster's cell
RATIO_MIN, RATIO_MAX = 0.4, 3.0
VERT_DTYPE = np.dtype([("p", "<f4", 3), ("pad", "u1", 4), ("uv", "<i2", 2), ("n0", "u1"), ("n1", "u1"), ("w", "<u2")])


# ---------------------------------------------------------------- the source
def load_proxy(path=PROXY_JSON):
    """(points (N, 3) float64, node names [N], triangles [(a, b, c)] in the source's outward counter clockwise winding, fan triangulated)."""
    data = json.loads(Path(path).read_text(encoding="utf-8"))
    verts = sorted(data["vertices"], key=lambda v: v["index"])
    pts = np.array([v["co"] for v in verts], float)
    names = [v["node"] for v in verts]
    tris = []
    for face in sorted(data["faces"], key=lambda f: f["index"]):
        ring = face["verts"]
        for k in range(1, len(ring) - 1):
            tris.append((ring[0], ring[k], ring[k + 1]))
    return pts, names, tris


def required_names(names):
    return sorted(set(names))


# ---------------------------------------------------------------- a model blob
def parse_model(blob):
    """The geometry level.c draw_regions walks: every region's first permutation that is not a speed blur, the opaque parts. -> dict(pos, n0, n1, w, near, far, nodes)."""
    nodes, markers, regions, perms, shaders, geoms, parts, _ = struct.unpack_from("<8H", blob, 4)
    nv, ni = struct.unpack_from("<2I", blob, 20)
    off = struct.unpack_from("<9I", blob, 36)
    verts = np.frombuffer(blob, VERT_DTYPE, nv, off[7])
    idx = np.frombuffer(blob, "<u2", ni, off[8])
    out = {"pos": verts["p"].astype(np.float64), "n0": verts["n0"].astype(int), "n1": verts["n1"].astype(int), "w": verts["w"] / 32767.0, "nodes": nodes}
    for name, lod in (("near", 0), ("far", 1)):
        tris = []
        for r in range(regions):
            first_perm, perm_count = struct.unpack_from("<2H", blob, off[1] + r * 40 + 32)
            pick = None
            for pi in range(first_perm, first_perm + perm_count):
                if pi < perms and blob[off[2] + pi * 48:off[2] + pi * 48 + 1] != b"~":
                    pick = pi
                    break
            if pick is None:
                continue
            geom = struct.unpack_from("<2h", blob, off[2] + pick * 48 + 32)
            g = geom[lod] if geom[lod] >= 0 else geom[1 - lod]
            if g < 0 or g >= geoms:
                continue
            first_part, part_count = struct.unpack_from("<2H", blob, off[5] + g * 8)
            for q in range(part_count):
                part = off[6] + (first_part + q) * 40
                shader, _flags = struct.unpack_from("<hH", blob, part)
                if shader < 0 or shader >= shaders or struct.unpack_from("<H", blob, off[4] + shader * 16 + 6)[0] != 0:
                    continue   # not an opaque shader: ws_part does not take it either
                fv, _vc, fi, ic = struct.unpack_from("<4I", blob, part + 4)
                for t in range(0, ic - 2, 3):
                    tris.append(tuple(int(idx[fi + t + k]) + fv for k in range(3)))
        out[name] = np.array(tris, int).reshape(-1, 3)
    return out


def node_boxes(pos, n0, tris, min_verts=4):
    """{node index: (lo, hi)} of the vertices the near mesh uses, by the node they are weighted to (first node); a node with fewer than min_verts has none."""
    used = np.unique(tris.ravel()) if len(tris) else np.zeros(0, int)
    boxes = {}
    for k in np.unique(n0[used]) if len(used) else []:
        sel = used[n0[used] == k]
        if len(sel) >= min_verts:
            boxes[int(k)] = (pos[sel].min(0), pos[sel].max(0))
    return boxes


def reference_boxes(blob, node_names):
    """The crewman's boxes by node NAME (the retarget's source), as a json friendly dict."""
    geo = parse_model(blob)
    boxes = node_boxes(geo["pos"], geo["n0"], geo["near"])
    return {node_names[k]: [lo.tolist(), hi.tolist()] for k, (lo, hi) in boxes.items() if k < len(node_names)}


# ---------------------------------------------------------------- the retarget
def retarget(pts, names, ref, tgt_boxes, name_index, parents):
    """The proxy's vertices on the target skeleton: (positions (N, 3) float32, node indices (N,) uint8), None when the target lacks a bone of the proxy or the reference a box.
    ref: {name: (lo, hi)} of the crewman; tgt_boxes: {node index: (lo, hi)} of the target; name_index: {bone name: node index}; parents: [parent node index] per node."""
    out = np.zeros_like(pts)
    node = np.zeros(len(pts), np.uint8)
    names_of_index = {v: k for k, v in name_index.items()}
    for i, (p, nm) in enumerate(zip(pts, names)):
        if nm not in name_index or nm not in ref:
            return None
        k = name_index[nm]
        node[i] = k
        # the box pair of this bone, or of its nearest ancestor that has both
        j, rname = k, nm
        while j not in tgt_boxes or rname not in ref:
            j = parents[j] if 0 <= j < len(parents) else -1
            if j < 0:
                return None
            rname = names_of_index.get(j)
            if rname is None:
                return None
        lo_c, hi_c = (np.array(x, float) for x in ref[rname])
        lo_t, hi_t = tgt_boxes[j]
        ratio = np.clip(np.maximum(hi_t - lo_t, 1e-4) / np.maximum(hi_c - lo_c, 1e-4), RATIO_MIN, RATIO_MAX)
        out[i] = (lo_t + hi_t) / 2 + (p - (lo_c + hi_c) / 2) * ratio
    return out.astype(np.float32), node


def engine_triangles(tris):
    """The source's outward counter clockwise winding -> the engine's ((b - a) x (c - a) into the solid): a, c, b."""
    return [(a, c, b) for a, b, c in tris]


# ---------------------------------------------------------------- the host raster (the gate)
def _drops(pos, light, foot_z):
    t = (foot_z - pos[:, 2]) / light[2]
    return (pos + light * t[:, None])[:, :2]


def _fill(grid, p2, tri, org, parity):
    (x0, y0), (x1, y1), (x2, y2) = p2[list(tri)]
    xa, xb = int(np.floor((min(x0, x1, x2) - org[0]) / GRID)), int(np.ceil((max(x0, x1, x2) - org[0]) / GRID))
    ya, yb = int(np.floor((min(y0, y1, y2) - org[1]) / GRID)), int(np.ceil((max(y0, y1, y2) - org[1]) / GRID))
    xa, ya, xb, yb = max(xa, 0), max(ya, 0), min(xb, grid.shape[1]), min(yb, grid.shape[0])
    if xb <= xa or yb <= ya:
        return
    ys, xs = np.mgrid[ya:yb, xa:xb]
    px, py = org[0] + (xs + 0.5) * GRID, org[1] + (ys + 0.5) * GRID
    area = (x1 - x0) * (y2 - y0) - (x2 - x0) * (y1 - y0)
    if abs(area) < 1e-12:
        return
    w0 = ((x1 - px) * (y2 - py) - (x2 - px) * (y1 - py)) / area
    w1 = ((x2 - px) * (y0 - py) - (x0 - px) * (y2 - py)) / area
    inside = (w0 >= 0) & (w1 >= 0) & (w0 + w1 <= 1)
    if parity:
        grid[ya:yb, xa:xb] ^= inside
    else:
        grid[ya:yb, xa:xb] |= inside


def _lit_groups(P, node, tris, light):
    groups = {}
    for a, b, c in tris:
        if np.cross(P[b] - P[a], P[c] - P[a]) @ light > 1e-9:   # the engine's winding: lit when the normal runs WITH the light (shadow_mesh.c sm_light)
            groups.setdefault(int(node[a]), []).append((a, b, c))
    lit = sum(len(v) for v in groups.values())
    edges = 0
    for items in groups.values():
        cnt = {}
        for a, b, c in items:
            for u, v in ((a, b), (b, c), (c, a)):
                key = (min(u, v), max(u, v))
                cnt[key] = cnt.get(key, 0) + 1
        edges += sum(1 for x in cnt.values() if x == 1)
    return groups, lit, edges


def _footprint(P, groups, light, foot_z, org, shape):
    p2 = _drops(P, light, foot_z)
    mask = np.zeros(shape, bool)
    for items in groups.values():
        layer = np.zeros(shape, bool)
        for tri in items:
            _fill(layer, p2, tri, org, True)   # PVR crossing parity inside one volume (one per node), the cheap shadow bit OR across volumes
        mask |= layer
    return mask


def _cluster(pos, node_of, tris, cell):
    """shadow_mesh.c's clustered walk: one vertex per node and cell at the mean, flat and repeated triangles dropped. -> (P, node, tris)."""
    ids, sums, nodes, vmap = {}, [], [], {}
    for t in tris:
        for i in t:
            if i in vmap:
                continue
            key = (int(node_of[i]),) + (tuple(np.floor(pos[i] / cell).astype(int)) if cell > 0 else tuple(np.round(pos[i], 6)))
            if key not in ids:
                ids[key] = len(sums)
                sums.append([np.zeros(3), 0])
                nodes.append(int(node_of[i]))
            c = ids[key]
            vmap[i] = c
            sums[c][0] += pos[i]
            sums[c][1] += 1
    P = np.array([s / n for s, n in sums]) if sums else np.zeros((0, 3))
    seen, out = set(), []
    for a, b, c in tris:
        t = (vmap[a], vmap[b], vmap[c])
        if len(set(t)) < 3:
            continue
        key = tuple(sorted(t))
        if key in seen:
            continue
        seen.add(key)
        out.append(t)
    return P, np.array(nodes), out


def _unit(geo):
    """The model's largest node sphere (what level.c's node_r gives sm_cell_size): the biggest distance of a node's weighted vertices from their box centre."""
    used = np.unique(geo["near"].ravel())
    best = 0.0
    for k in np.unique(geo["n0"][used]):
        sel = [i for i in used if geo["n0"][i] == k or (geo["n1"][i] == k and geo["w"][i] < 0.999)]
        if sel:
            q = geo["pos"][sel]
            c = (q.min(0) + q.max(0)) / 2
            best = max(best, float(np.linalg.norm(q - c, axis=1).max()))
    return best


def _clustered_fit(geo):
    """(P, node, tris) of the far mesh at the finest cell level that fits the caps (the runtime ladder), None when none does."""
    far = geo["far"]
    unit = _unit(geo)
    for frac in CELL_FRACTIONS:
        P, nd, tr = _cluster(geo["pos"], geo["n0"], far, frac * unit)
        worst_lit = worst_edges = worst_vols = 0
        for l in LIGHTS:
            light = np.array(l) / np.linalg.norm(l)
            groups, lit, edges = _lit_groups(P, nd, tr, light)
            worst_lit, worst_edges, worst_vols = max(worst_lit, lit), max(worst_edges, edges), max(worst_vols, len(groups))
        if len(P) <= CAPS["verts"] and len(tr) <= CAPS["tris"] and worst_lit <= CAPS["lit"] and worst_edges <= CAPS["edges"] and worst_vols <= CAPS["vols"]:
            return P, nd, tr
    return None


def silhouette_iou(shadow, geo):
    """Mean over LIGHTS of the intersection over union of shadow = (P, node, engine-winding triangles) projected to the floor, against the near mesh's own silhouette."""
    P, node, tris = shadow
    pos, near = geo["pos"], geo["near"]
    used = np.unique(near.ravel())
    foot_z = pos[used][:, 2].min()
    total = []
    for l in LIGHTS:
        light = np.array(l) / np.linalg.norm(l)
        both = np.vstack([pos[used], P])
        p2 = _drops(both, light, foot_z)
        org = np.array([p2[:, 0].min() - 0.3, p2[:, 1].min() - 0.3])
        shape = (int((p2[:, 1].max() - p2[:, 1].min() + 0.6) / GRID) + 1, int((p2[:, 0].max() - p2[:, 0].min() + 0.6) / GRID) + 1)
        ref = np.zeros(shape, bool)
        p2_model = _drops(pos, light, foot_z)
        for t in near:
            _fill(ref, p2_model, t, org, False)
        groups, _lit, _edges = _lit_groups(P, node, tris, light)
        fp = _footprint(P, groups, light, foot_z, org, shape)
        total.append((ref & fp).sum() / max(1, (ref | fp).sum()))
    return float(np.mean(total))


def modifier_triangles(shadow):
    """The worst of LIGHTS: 2 x (lit triangles + wall edges), what a body costs of the frame's modifier budget."""
    P, node, tris = shadow
    worst = 0
    for l in LIGHTS:
        light = np.array(l) / np.linalg.norm(l)
        _g, lit, edges = _lit_groups(P, node, tris, light)
        worst = max(worst, 2 * (lit + edges))
    return worst


# ---------------------------------------------------------------- the row and the pak
def encode_row(verts, nodes, tris):
    """verts (N, 3), nodes (N,), tris in the engine winding -> the row bytes: sorted by node (level.c loads each node's matrix once), indices remapped."""
    order = sorted(range(len(verts)), key=lambda i: (int(nodes[i]), i))
    remap = {old: new for new, old in enumerate(order)}
    if len(order) > MAX_VERTS or len(tris) > MAX_TRIS:
        raise ValueError("shadow proxy row over the limits: %d vertices, %d triangles" % (len(order), len(tris)))
    out = bytearray(ROW_HEADER.pack(len(order), len(tris)))
    for old in order:
        out += ROW_VERTEX.pack(float(verts[old][0]), float(verts[old][1]), float(verts[old][2]), int(nodes[old]))
    for a, b, c in tris:
        out += ROW_TRIANGLE.pack(remap[a], remap[b], remap[c], 0)
    return bytes(out)


def decode_row(row):
    nv, nt = ROW_HEADER.unpack_from(row, 0)
    at = ROW_HEADER.size
    verts, nodes = [], []
    for _ in range(nv):
        x, y, z, n = ROW_VERTEX.unpack_from(row, at)
        verts.append((x, y, z))
        nodes.append(n)
        at += ROW_VERTEX.size
    tris = []
    for _ in range(nt):
        a, b, c, _pad = ROW_TRIANGLE.unpack_from(row, at)
        tris.append((a, b, c))
        at += ROW_TRIANGLE.size
    return np.array(verts, np.float32), np.array(nodes, np.uint8), tris


def write_pak(rows):
    """[(tag, row bytes)] -> a DCSP pak: magic, version, count, then (tag, offset, size) rows, then the rows 32 B aligned."""
    rows = sorted(rows, key=lambda r: r[0])
    head = (12 + 12 * len(rows) + 31) & ~31
    table, blobs = bytearray(PAK_MAGIC + struct.pack("<II", PAK_VERSION, len(rows))), bytearray()
    for tag, row in rows:
        blobs += b"\0" * (-len(blobs) % 32)
        table += struct.pack("<III", tag, head + len(blobs), len(row))
        blobs += row
    return bytes(table) + b"\0" * (head - len(table)) + bytes(blobs)


def read_pak(data):
    if len(data) < 12 or data[:4] != PAK_MAGIC:
        raise ValueError("not a DCSP shadow proxy pak")
    version, count = struct.unpack_from("<II", data, 4)
    if version != PAK_VERSION or 12 + 12 * count > len(data):
        raise ValueError("bad DCSP header")
    rows = []
    for i in range(count):
        tag, off, size = struct.unpack_from("<III", data, 12 + 12 * i)
        if off + size > len(data):
            raise ValueError("truncated DCSP row")
        rows.append((tag, data[off:off + size]))
    return rows


# ---------------------------------------------------------------- one model
def build_row(path, node_names, parents, blob, reference=None, proxy=None):
    """The proxy row of one converted model (blob: its models.pak DCMD blob; path: its tag name; node_names / parents: its skeleton), or None.
    Returns (row bytes | None, report dict). The report always says why: missing bones, the gate's two figures, the cost."""
    reference = reference if reference is not None else json.loads(REFERENCE_JSON.read_text(encoding="utf-8"))
    pts, names, tris = proxy if proxy is not None else load_proxy()
    name_index = {n: i for i, n in enumerate(node_names)}
    need = required_names(names)
    missing = [n for n in need if n not in name_index]
    report = {"missing": missing}
    if missing:
        return None, report
    geo = parse_model(blob)
    if not len(geo["near"]):
        report["why"] = "no near mesh"
        return None, report
    tgt = node_boxes(geo["pos"], geo["n0"], geo["near"])
    got = retarget(pts, names, {k: tuple(v) for k, v in reference.items()}, tgt, name_index, parents)
    if got is None:
        report["why"] = "no box for a bone"
        return None, report
    verts, node = got
    tri = engine_triangles(tris)
    proxy_iou = silhouette_iou((verts.astype(np.float64), node, tri), geo)
    clustered = _clustered_fit(geo)
    cluster_iou = silhouette_iou((clustered[0], clustered[1], clustered[2]), geo) if clustered else None
    hero = path.startswith(HERO_PREFIXES)
    tolerance = GATE_TOLERANCE_HERO if hero else GATE_TOLERANCE
    report.update(proxy_iou=round(proxy_iou, 3), cluster_iou=None if cluster_iou is None else round(cluster_iou, 3), hero=hero,
                  proxy_modifier_triangles=modifier_triangles((verts.astype(np.float64), node, tri)),
                  cluster_modifier_triangles=modifier_triangles(clustered) if clustered else None)
    ok = proxy_iou >= GATE_FLOOR and (cluster_iou is None or proxy_iou + tolerance >= cluster_iou)
    report["used"] = bool(ok)
    return (encode_row(verts, node, tri) if ok else None), report


# ---------------------------------------------------------------- command line
def main(argv):
    """python tools/assets/shadow_proxy.py reference <map> : (re)writes crewman_reference_boxes.json from <map>'s converted crewman (assets_build/<map>/models.pak).
       python tools/assets/shadow_proxy.py report <map>    : the gate's figures for every biped of <map>'s models.pak."""
    import halotags as ht
    import import_3d as i3
    import custom_models as cu
    if len(argv) != 2 or argv[0] not in ("reference", "report"):
        print(main.__doc__)
        return 2
    root = HERE.parent.parent / "assets_build" / argv[1]
    pak = dict(cu.read_models((root / "models.pak").read_bytes()))
    m = ht.load_map(argv[1])
    tags = m.find("mode")
    names = i3.model_names(tags)
    if argv[0] == "reference":
        t = next(t for t in tags if str(names[t.index]).replace("\\", "/").endswith("characters/crewman/crewman"))
        node_names = [n["name"] for n in t.node["nodes"]]
        boxes = reference_boxes(pak[t.index], node_names)
        REFERENCE_JSON.write_text(json.dumps(boxes, indent=1), encoding="utf-8")
        print("wrote %s: %d bones" % (REFERENCE_JSON, len(boxes)))
        return 0
    for t in tags:
        path = str(names[t.index]).replace("/", "\\")
        if t.index not in pak or not path.startswith(("characters\\", "cinematics\\")):
            continue
        nodes = t.node["nodes"]
        row, rep = build_row(path, [n["name"] for n in nodes], [n["parent node index"] for n in nodes], pak[t.index])
        print("%-48s %s" % (path, rep))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
