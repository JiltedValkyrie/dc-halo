"""Approved Cortana hips / bob tips, separate from the existing chest pad byte.

PART_BODY_MOTION (0x2000), part +36: model-relative offset to sparse channel.
Channel = count u16, sorted local vertex indices u16[count], weights u8[count].
Byte 0 = fixed; 1..127 = hip weight; 129..255 = hair weight (low 7 bits).
Only weighted vertices consume a weight byte; indices cost two bytes each.
Only parts with nonzero weights have a channel. The old vertices are untouched.
Topology identifies the isolated bob shell in every H2 tier: head-owned, spans
both cheeks, reaches the crown, and has no connection to neck/body/face.
The mask is computed from geometry, not a blanket head-bone weight.
"""
from __future__ import annotations
import numpy as np

VERSION = 2
PART_BODY_MOTION = 0x2000
HAIR = 128
HEAD_HEIGHT = 0.02881
HAIR_LIMIT = HEAD_HEIGHT * 0.08  # same fraction as BODY_HAIR_CAP
FACE_CLEARANCE = HEAD_HEIGHT * 0.02
# Model faces +x; y is left/right. The measured hip band is pelvis-owned only.
HIP_Z_LO, HIP_Z_HI = 0.086, 0.1055
# The lowest band of the pelvis region skins to the thigh bones: a fraction of the
# pelvis weight, rear only, faded out before the leg.
LOWER_PEAK = 0.40
LOWER_Z_LO, LOWER_Z_FULL, LOWER_Z_HOLD, LOWER_Z_HI = 0.080, 0.090, 0.096, 0.104


def smooth(x, lo, hi):
    t = np.clip((np.asarray(x) - lo) / (hi - lo), 0, 1)
    return t * t * (3 - 2 * t)


def hair_island(pos, nodes, triangles):
    p = np.asarray(pos, float)
    parent = np.arange(len(p))
    def find(i):
        while parent[i] != i:
            parent[i] = parent[parent[i]]
            i = parent[i]
        return i
    def join(a, b):
        parent[find(a)] = find(b)
    # Weld geometry seams for classification only; never edit actual vertices.
    seen = {}
    for i, v in enumerate(p):
        key = tuple(np.round(v, 7))
        if key in seen:
            join(i, seen[key])
        else:
            seen[key] = i
    for a, b, c in np.asarray(triangles).reshape(-1, 3):
        join(a, b); join(a, c)
    groups = {}
    for i in range(len(p)):
        groups.setdefault(find(i), []).append(i)
    selected = []
    for ids in groups.values():
        q = p[ids]
        if (len(ids) >= 50 and q[:, 2].min() > 0.15 and q[:, 2].min() < 0.156
            and q[:, 2].max() > 0.175 and q[:, 1].min() < -0.008
            and q[:, 1].max() > 0.008 and np.isin(nodes[ids], (12, 26, 27, 28, 29)).all()):
            selected.append(ids)
    result = np.zeros(len(p), bool)
    if len(selected) == 1:  # unknown/ambiguous mesh fails closed, never paint face
        result[selected[0]] = True
    return result


def mesh_distance(points, triangles):
    """Exact point-to-triangle distances, including edges; build-time NumPy only."""
    tri = np.asarray(triangles, float).reshape(-1, 3, 3)
    if not len(tri):
        return np.full(len(points), np.inf)
    a, b, c = tri[:, 0], tri[:, 1], tri[:, 2]
    ab, ac = b - a, c - a
    normal = np.cross(ab, ac)
    n2 = np.einsum('ij,ij->i', normal, normal)
    result = []
    for point in points:
        distance2 = np.full(len(tri), np.inf)
        for start, edge in ((a, ab), (a, ac), (b, c-b)):
            e2 = np.einsum('ij,ij->i', edge, edge)
            t = np.clip(np.einsum('ij,ij->i', point-start, edge) / np.maximum(e2, 1e-30), 0, 1)
            delta = point - (start + t[:, None]*edge)
            distance2 = np.minimum(distance2, np.einsum('ij,ij->i', delta, delta))
        d = np.einsum('ij,ij->i', point-a, normal)
        projected = point - (d / np.maximum(n2, 1e-30))[:, None]*normal
        inside = n2 > 1e-24
        for start, end in ((a,b),(b,c),(c,a)):
            inside &= np.einsum('ij,ij->i', np.cross(end-start, projected-start),normal) >= -1e-20
        distance2 = np.where(inside, np.minimum(distance2, d*d/np.maximum(n2,1e-30)), distance2)
        result.append(np.sqrt(distance2.min()))
    return np.asarray(result)


def weights(pos, nodes, triangles):
    p, n = np.asarray(pos, float), np.asarray(nodes)
    z = p[:, 2]
    hip = (n == 0) * smooth(z, HIP_Z_LO, 0.095) * (1 - smooth(z, 0.095, HIP_Z_HI))
    hip *= (1 - smooth(p[:, 0], -0.014, -0.004)) * smooth(np.abs(p[:, 1]), 0.0005, 0.004)
    # Blend across three mesh rings at the pelvis/thigh ownership join. Weld
    # geometric duplicates for the mask, so a UV seam cannot get two weights.
    key = [tuple(np.round(v,7)) for v in p]
    adjacency = {k:set() for k in key}
    for a,b,c in np.asarray(triangles).reshape(-1,3):
        for u,v in ((a,b),(b,c),(c,a)):
            adjacency[key[u]].add(key[v]); adjacency[key[v]].add(key[u])
    distance = {key[i]:0 for i in range(len(p)) if n[i] != 0}
    frontier = set(distance)
    for ring in range(1,4):
        follow = set()
        for k in frontier:
            for neighbor in adjacency[k]:
                if neighbor not in distance: distance[neighbor]=ring; follow.add(neighbor)
        frontier=follow
    hip *= smooth(np.array([distance.get(k,3) for k in key]),0,3)
    for side in (p[:,1]>=0,p[:,1]<0):
        peak = hip[side].max() if side.any() else 0
        if peak>0: hip[side]/=peak
    lower = ((n == 1) | (n == 2)).astype(np.float64)
    lower *= smooth(z, LOWER_Z_LO, LOWER_Z_FULL) * (1.0 - smooth(z, LOWER_Z_HOLD, LOWER_Z_HI))
    lower *= (1.0 - smooth(p[:, 0], -0.016, -0.009))
    lower *= smooth(np.abs(p[:, 1]), 0.003, 0.008)
    hip = np.maximum(hip, lower * LOWER_PEAK)
    out = np.rint(127 * hip).astype(np.uint8)
    hair = hair_island(p, n, triangles)
    if hair.any():
        lo, hi = p[hair, 2].min(), p[hair, 2].max()
        tip = 1 - smooth(z, lo, lo + 0.35 * (hi - lo))
        tip *= smooth(np.abs(p[:, 1]), 0.005, 0.0075)
        # The facing-away plane: hair moves only laterally OUT from the head.
        # Exclude the face/neck proximity using nearest non-hair geometry.
        tri = np.asarray(triangles).reshape(-1,3)
        face_tri = p[tri[(~hair[tri]).all(1) & (p[tri,2].max(1) > 0.145)]]
        for i in np.flatnonzero(hair & (tip > 0)):
            side = 1 if p[i, 1] >= 0 else -1
            step = np.linspace(0, HAIR_LIMIT, 17)
            q = p[i] + np.c_[np.zeros(17), side * step, np.zeros(17)]
            distances = mesh_distance(q, face_tri)
            if distances[0] < FACE_CLEARANCE or distances.min() < distances[0] * 0.998:
                continue
            weight = int(round(127 * tip[i]))
            if weight:
                out[i] = HAIR | weight
    return out


# ---- Flood soft groups (lead spec F1): the infection form's sac and the carrier's sacks -------------------------
# PART_BODY_SOFT (0x1000) with PART_BODY_MOTION on the part: the same sparse channel, the weight byte read as group
# (bits 6..7) and weight / 63 (bits 0..5). The anchor of group g is the node whose DCMD node record pad (+6, s16,
# 0 on every other node) is g + 1. Only the sac bones' vertices move: their skin weight to the group's bones, faded
# to 0 over SOFT_RINGS welded mesh rings from any vertex that is not skinned to a sac (tentacles, body-tail,
# antennas, legs, arms stay still, so no join tears). Only the listed shaders: the infection form's tentacle part
# never gets a channel. Deterministic: bone names + mesh topology, no hand paint.
SOFT_VERSION = 2   # 2: the combat forms (F2)
PART_BODY_SOFT = 0x1000
SOFT_GROUP_SHIFT = 6
SOFT_WEIGHT_MAX = 63
SOFT_RINGS = 2
SOFT_MODELS = {
    "characters\\flood_infection\\flood_infection": {
        "shaders": ("characters\\flood_infection\\shaders\\flood_infection",),
        "groups": (("frame body-sac",),),
    },
    "characters\\floodcarrier\\floodcarrier": {
        "shaders": ("characters\\floodcarrier\\shaders\\floodcarrier skin",),
        "groups": (("frame sack root", "frame sack center"), ("frame sack left",), ("frame sack right",)),
    },
    # F2 (her pick, option 2): the combat forms' growth on the torso, found by the skin texture's growth colour AND the
    # mesh (growth_weights). Groups by the owning torso bone; each actor rolls on / off and a strength (body_motion.h
    # body_soft_pick) on top.
    "characters\\floodcombat_human\\floodcombat_human": {
        "shaders": ("characters\\floodcombat_human\\shaders\\floodhuman",),
        "groups": (("bip01 spine1", "bip01 spine"), ("bip01 l clavicle",), ("bip01 r clavicle",)),
        "growth": True,
    },
    "characters\\floodcombat elite\\floodcombat elite": {
        "shaders": ("characters\\floodcombat elite\\shaders\\floodcombat elite skin",),
        "groups": (("bip01 spine1", "bip01 spine"), ("bip01 l clavicle",), ("bip01 r clavicle",)),
        "growth": True,
    },
}
SOFT_RANDOM = 0x10   # node pad bit beside the group + 1: this model's actors each roll the soft motion on / off and a strength
# growth_weights: the growth colour of the Flood skins (pale cream-yellow: the lumps, cysts and hanging growth) against the
# host's colours (marine camo green, leather brown, the Elite's grey-blue skin, the brown fibres). HSV, smooth edges.
GROWTH_HUE, GROWTH_HUE_IN, GROWTH_HUE_OUT = 45.0, 20.0, 32.0      # degrees
GROWTH_SAT_IN, GROWTH_SAT_OUT = 0.42, 0.58
GROWTH_VAL_OUT, GROWTH_VAL_IN = 0.42, 0.56
GROWTH_COLOUR_LO, GROWTH_COLOUR_HI = 0.15, 0.5   # the colour score to a 0..1 gate
GROWTH_RINGS = 1             # Halo's torso meshes are coarse: one ring from a join is enough of a blend
GROWTH_LIGHT = 0.3            # flat growth skin: this fraction; protruding (bumps, cysts, hanging ends) up to 1
GROWTH_BUMP_LO, GROWTH_BUMP_HI = 0.03, 0.20   # (height above the neighbours' mean - its 2-ring average) / the mean edge length
GROWTH_MIN = 3                # weights under 3 / 63 are dropped (nothing visible)
GROWTH_STRONG = 0.6           # preview legend: strong at or over this, light under it


def ring_fade(key, adjacency, still, rings=SOFT_RINGS):
    """Per vertex: smoothstep of its welded ring distance (capped at rings) from the nearest vertex of `still`."""
    distance = {k: 0 for k in still}
    frontier = set(still)
    for ring in range(1, rings + 1):
        follow = set()
        for k in frontier:
            for neighbour in adjacency[k]:
                if neighbour not in distance:
                    distance[neighbour] = ring
                    follow.add(neighbour)
        frontier = follow
    return smooth(np.array([distance.get(k, rings) for k in key], float), 0, rings)


def welded(pos, triangles):
    key = [tuple(np.round(v, 7)) for v in pos]
    adjacency = {k: set() for k in key}
    edges = {}
    for a, b, c in np.asarray(triangles).reshape(-1, 3):
        for u, v in ((a, b), (b, c), (c, a)):
            adjacency[key[u]].add(key[v]); adjacency[key[v]].add(key[u])
            e = (key[u], key[v]) if key[u] < key[v] else (key[v], key[u])
            edges[e] = edges.get(e, 0) + 1
    boundary = {k for e, count in edges.items() if count == 1 for k in e}   # open edges: the joins to the other regions
    return key, adjacency, boundary


def growth_colour(texture, uv):
    """0..1 per vertex: the growth colour score of a 5 x 5 texel average at its uv (texture: H x W x 3 uint8, uv wraps)."""
    h, w = texture.shape[:2]
    x = (np.mod(uv[:, 0], 1.0) * w).astype(int)
    y = (np.mod(uv[:, 1], 1.0) * h).astype(int)
    acc = np.zeros((len(uv), 3))
    for dy in range(-2, 3):
        for dx in range(-2, 3):
            acc += texture[(y + dy) % h, (x + dx) % w].astype(float)
    rgb = acc / 25.0 / 255.0
    mx, mn = rgb.max(1), rgb.min(1)
    val = mx
    sat = np.where(mx > 1e-6, (mx - mn) / np.maximum(mx, 1e-6), 0.0)
    r, g, b = rgb[:, 0], rgb[:, 1], rgb[:, 2]
    d = np.maximum(mx - mn, 1e-6)
    hue = np.where(mx == r, (g - b) / d % 6, np.where(mx == g, (b - r) / d + 2, (r - g) / d + 4)) * 60.0
    hue_off = np.abs((hue - GROWTH_HUE + 180.0) % 360.0 - 180.0)
    return ((1 - smooth(hue_off, GROWTH_HUE_IN, GROWTH_HUE_OUT)) * (1 - smooth(sat, GROWTH_SAT_IN, GROWTH_SAT_OUT))
            * smooth(val, GROWTH_VAL_OUT, GROWTH_VAL_IN))


def growth_bump(pos, normals, key, adjacency):
    """0..1 per vertex: a bump ON the body. Its height along its normal above its welded neighbours' mean, over the mean edge
    length, minus the same measure averaged over its 2-ring (the body's own roundness: a shoulder or a chest is convex
    everywhere and scores nothing; a cyst, a lump or a hanging end stands out from what surrounds it)."""
    where = {}
    for i, k in enumerate(key):
        where.setdefault(k, i)
    h = {}
    for k, i in where.items():
        nb = [pos[where[j]] for j in adjacency[k]]
        if len(nb) < 3:
            h[k] = 0.0
            continue
        nb = np.asarray(nb)
        edge = np.linalg.norm(nb - pos[i], axis=1).mean()
        nrm = normals[i] / max(np.linalg.norm(normals[i]), 1e-9)
        h[k] = float((pos[i] - nb.mean(0)) @ nrm / edge) if edge > 1e-9 else 0.0
    out = np.zeros(len(pos))
    for i, k in enumerate(key):
        ring = set(adjacency[k])
        for j in list(ring):
            ring |= adjacency[j]
        ring.discard(k)
        out[i] = h[k] - (np.mean([h[j] for j in ring]) if ring else 0.0)
    return smooth(out, GROWTH_BUMP_LO, GROWTH_BUMP_HI)


def growth_weights(spec, groups, verts, triangles, texture, uv_scale):
    """F2: weight = growth colour x (GROWTH_LIGHT + (1 - GROWTH_LIGHT) x protrusion) on vertices owned by the torso groups'
    bones, smoothed once over the welded neighbours, faded to 0 over SOFT_RINGS rings from any still vertex and from the
    part's open edges (the joins to the head, arm and leg regions never move). Returns (weight 0..1, group) per vertex."""
    n0, n1 = verts["n0"].astype(int), verts["n1"].astype(int)
    w0 = verts["w"].astype(np.float64) / 32767.0
    owners = [nodes for _, nodes in groups]
    allowed = np.isin(n0, [b for o in owners for b in o])
    owned = allowed * w0 + (np.isin(n1, [b for o in owners for b in o]) & (n1 != 255)) * (1.0 - w0)   # the skin share on the torso bones
    owned *= allowed   # a vertex whose first bone is a limb, the head or a chain never moves, whatever its second bone
    p = verts["p"].astype(np.float64)
    nrm = verts["n"].astype(np.float64) / 127.0
    uv = verts["uv"].astype(np.float64) / 32767.0 * np.asarray(uv_scale, float)
    key, adjacency, boundary = welded(p, triangles)
    colour = smooth(growth_colour(texture, uv), GROWTH_COLOUR_LO, GROWTH_COLOUR_HI)
    raw = colour * (GROWTH_LIGHT + (1.0 - GROWTH_LIGHT) * growth_bump(p, nrm, key, adjacency)) * np.clip(owned, 0, 1)
    by_key = {}
    for i, k in enumerate(key):
        by_key.setdefault(k, []).append(raw[i])
    mean = {k: float(np.mean(v)) for k, v in by_key.items()}   # a uv seam's copies get one weight
    smoothed = np.array([0.75 * mean[k] + 0.25 * np.mean([mean[j] for j in adjacency[k]]) if adjacency[k] else mean[k] for k in key])
    smoothed *= np.clip(owned, 0, 1) > 0
    still = {key[i] for i in range(len(p)) if owned[i] <= 1e-6} | boundary   # host bones and the joins; the colour itself fades the rest
    weight = smoothed * ring_fade(key, adjacency, still, GROWTH_RINGS)
    group = np.zeros(len(p), int)
    for g, nodes in enumerate(owners):
        group[np.isin(n0, nodes)] = g
    return np.clip(weight, 0, 1), group


def soft_groups(model_path, node_names):
    """-> [(anchor node, (node, ...)), ...] for a soft model whose sac bones all exist, else []."""
    spec = SOFT_MODELS.get(model_path)
    if not spec:
        return []
    index = {name: i for i, name in enumerate(node_names)}
    if any(name not in index for group in spec["groups"] for name in group):
        return []   # an unknown skeleton fails closed: nothing moves
    return [(index[group[0]], tuple(index[name] for name in group)) for group in spec["groups"]]


def soft_weights(model_path, node_names, shader_path, verts, triangles, texture=None, uv_scale=(1.0, 1.0), region=None):
    """One part's soft channel bytes (len(verts), 0 = still), or an all-zero array. verts: convert_models VOUT.
    A growth model (F2) needs the part's base map texture (H x W x 3 uint8) and the model's uv scales; without it nothing moves."""
    out = np.zeros(len(verts), np.uint8)
    spec = SOFT_MODELS.get(model_path)
    groups = soft_groups(model_path, node_names)
    if not groups or shader_path not in spec["shaders"] or not len(verts):
        return out
    if spec.get("growth"):
        if texture is None or (spec.get("regions") and region not in spec["regions"]):
            return out
        weight, group = growth_weights(spec, groups, verts, triangles, texture, uv_scale)
        q = np.rint(SOFT_WEIGHT_MAX * weight).astype(int)
        moving = q >= GROWTH_MIN
        out[moving] = (group[moving] << SOFT_GROUP_SHIFT) | q[moving]
        return out
    n0, n1 = verts["n0"].astype(int), verts["n1"].astype(int)
    w0 = verts["w"].astype(np.float64) / 32767.0
    skin = np.zeros((len(groups), len(verts)))
    for g, (_, nodes) in enumerate(groups):
        skin[g] = np.isin(n0, nodes) * w0 + (np.isin(n1, nodes) & (n1 != 255)) * (1.0 - w0)
    total = skin.sum(0)
    p = verts["p"].astype(np.float64)
    key = [tuple(np.round(v, 7)) for v in p]
    adjacency = {k: set() for k in key}
    for a, b, c in np.asarray(triangles).reshape(-1, 3):
        for u, v in ((a, b), (b, c), (c, a)):
            adjacency[key[u]].add(key[v]); adjacency[key[v]].add(key[u])
    still = {key[i] for i in range(len(p)) if total[i] <= 1e-6}
    distance = {k: 0 for k in still}   # rings from the nearest vertex that does not move
    frontier = set(still)
    for ring in range(1, SOFT_RINGS + 1):
        follow = set()
        for k in frontier:
            for neighbour in adjacency[k]:
                if neighbour not in distance:
                    distance[neighbour] = ring
                    follow.add(neighbour)
        frontier = follow
    fade = smooth(np.array([distance.get(k, SOFT_RINGS) for k in key], float), 0, SOFT_RINGS)
    weight = np.clip(total, 0, 1) * fade
    group = skin.argmax(0)
    q = np.rint(SOFT_WEIGHT_MAX * weight).astype(int)
    moving = q > 0
    out[moving] = (group[moving] << SOFT_GROUP_SHIFT) | q[moving]
    return out


def soft_channel(weights):
    """A channel packet (count, indices, weights, even pad) for a part's soft weights, b'' when nothing moves."""
    import struct
    ids = np.flatnonzero(weights).astype("<u2")
    if not len(ids):
        return b""
    packet = struct.pack("<H", len(ids)) + ids.tobytes() + weights[ids].astype(np.uint8).tobytes()
    return packet + b"\0" * (len(packet) & 1)
