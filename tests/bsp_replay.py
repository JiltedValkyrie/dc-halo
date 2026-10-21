"""Python replay of src/level.c compute_visibility / portal_walk / chunk_in_view / build_chunk_order over the converted a10 BSP files
(assets_build/a10/bsp/<name>.dcb .dcv .dco .dcn .dcc). It reproduces the VERBOSE VIS chunk counts of the Dreamcast build (a10a, widescreen
xsq 0.75: 244 chunks at the start pose), so a culling change can be measured here before it is booted. Used by tests/test_portal_door.py.
`blocked` is a set of portal indices the walk must not flood (portal_door.h: a closed door covers them); the walk remembers (portal, side) of every
gate that fired in V.gated, and chunk_order keeps the chunks a leak table (portal_door.h leak rule) marks for them. The ray tracer at the end renders the
nearest surface per pixel from the chunk sets, so a culling change is compared in pixels, not only in chunk counts."""
import math
from pathlib import Path
import struct

import numpy as np

NEAR = 0.0625
FOCAL = 320.0 / 0.70020753821
LEAF = 0x80000000
NONE = 0xFFFFFFFF


class Bsp:
    pass


class Vis:
    pass


def load(root, name):
    B = Bsp()
    B.name = name
    b = Path(root + name + '.dcb').read_bytes()
    B.raw = b
    B.counts = struct.unpack_from('<7I', b, 8)
    B.offs = struct.unpack_from('<7I', b, 64)
    B.start = struct.unpack_from('<3f', b, 92)
    nm, nc, nch, nv, ni, npo, npv = B.counts
    o = B.offs
    B.clusters = [struct.unpack_from('<IIIIhhhh', b, o[1] + 32 * i) for i in range(nc)]
    B.chunks = []
    for i in range(nch):
        t = struct.unpack_from('<HHIIII6f', b, o[2] + 48 * i)
        B.chunks.append(dict(cluster=t[0], material=t[1], fi=t[2], ic=t[3], fv=t[4], vc=t[5],
                             lo=np.array(t[6:9]), hi=np.array(t[9:12])))
    B.verts = np.frombuffer(b, dtype='<f4', count=nv * 8, offset=o[3]).reshape(nv, 8)
    B.idx = np.frombuffer(b, dtype='<u2', count=ni, offset=o[4])
    B.mats = [struct.unpack_from('<IhHIHH', b, o[0] + 16 * i) for i in range(nm)]  # shader,lightmap,flags,base,kind,two_sided
    B.portals = []
    for i in range(npo):
        f, bk, fv, vc, cx, cy, cz = struct.unpack_from('<hhIIfff', b, o[5] + 28 * i)
        B.portals.append(dict(front=f, back=bk, fv=fv, vc=vc, cen=(cx, cy, cz)))
    B.pverts = np.frombuffer(b, dtype='<f4', count=npv * 3, offset=o[6]).reshape(npv, 3)
    d = Path(root + name + '.dcv').read_bytes()
    magic, cnt, words = struct.unpack_from('<4sII', d, 0)
    B.pvs = np.frombuffer(d, dtype='<u4', count=cnt * words, offset=12).reshape(cnt, words)
    off = 12 + cnt * words * 4
    m2, ln = struct.unpack_from('<4sI', d, off)
    B.leafc = np.frombuffer(d, dtype='<i2', count=ln, offset=off + 8)
    d = Path(root + name + '.dco').read_bytes()
    m, cn = struct.unpack_from('<4sI', d, 0)
    B.owner = np.frombuffer(d, dtype='<u4', count=cn * 8, offset=8).reshape(cn, 8)
    d = Path(root + name + '.dcn').read_bytes()
    m, cn = struct.unpack_from('<4sI', d, 0)
    B.cone = np.frombuffer(d, dtype='<f4', count=cn * 10, offset=8).reshape(cn, 10)
    B.gfirst = [0] * nch
    B.gbox = {}
    first = 0
    for i in range(nch):
        if i == 0 or B.cone[i][9] != B.cone[i - 1][9]:
            first = i
            B.gbox[i] = [B.chunks[i]['lo'].copy(), B.chunks[i]['hi'].copy()]
        B.gfirst[i] = first
        B.gbox[first][0] = np.minimum(B.gbox[first][0], B.chunks[i]['lo'])
        B.gbox[first][1] = np.maximum(B.gbox[first][1], B.chunks[i]['hi'])
    d = Path(root + name + '.dcc').read_bytes()
    magic, ver, nn, npl = struct.unpack_from('<4sIII', d, 0)
    B.nodes = np.frombuffer(d, dtype='<u4', count=nn * 3, offset=16).reshape(nn, 3)  # plane, back, front
    poff = 16 + ((nn * 12 + 15) & ~15)
    B.planes = np.frombuffer(d, dtype='<f4', count=npl * 4, offset=poff).reshape(npl, 4)
    base = poff + npl * 16
    sc = struct.unpack_from('<I', d, base)[0]
    B.sheets = np.frombuffer(d, dtype='<f4', count=sc * 20, offset=base + 16).reshape(sc, 20)
    B.nodes_l = B.nodes.tolist()
    B.planes_l = B.planes.tolist()
    # owner / vis masks as python ints
    B.owner_int = [sum(int(r[w]) << (32 * w) for w in range(8)) for r in B.owner]
    return B


def point_leaf(B, p):
    n = 0
    for _ in range(len(B.nodes_l) + 1):
        if n == NONE:
            return -1
        if n & LEAF:
            return n & ~LEAF
        pl, bk, fr = B.nodes_l[n]
        a, b, c, d = B.planes_l[pl]
        n = fr if a * p[0] + b * p[1] + c * p[2] - d >= 0 else bk
    return -1


def cluster_at(B, p):
    l = point_leaf(B, p)
    return int(B.leafc[l]) if 0 <= l < len(B.leafc) else -1


def camera(yaw, pitch, pos, xsq=1.0, far=90.0):
    cy, sy, cp, sp = math.cos(yaw), math.sin(yaw), math.cos(pitch), math.sin(pitch)
    fwd = np.array([cp * cy, cp * sy, sp])
    right = np.array([sy, -cy, 0.0])
    up = np.array([-sp * cy, -sp * sy, cp])
    return dict(pos=np.array(pos, dtype=float), R=np.stack([right, up, fwd]), fwd=fwd, xsq=xsq,
                fx=320.0 / (FOCAL * xsq), fy=240.0 / FOCAL, far=far)


def to_view(C, P):
    return (np.asarray(P, dtype=float) - C['pos']) @ C['R'].T


def screen_rect(C, q):
    if (q[:, 2] < NEAR).any():
        return None
    x = q[:, 0] / q[:, 2] / C['fx']
    y = q[:, 1] / q[:, 2] / C['fy']
    return [x.min(), y.min(), x.max(), y.max()]


def adjacency(B):
    adj = [[] for _ in range(B.counts[1])]
    for i, p in enumerate(B.portals):
        if 0 <= p['front'] < len(adj):
            adj[p['front']].append(i)
        if 0 <= p['back'] < len(adj) and p['back'] != p['front']:
            adj[p['back']].append(i)
    return adj


def portal_plane(B, pi):
    """level.c / portal_door.h portal_door_plane_init: Newell normal and the vertex mean."""
    p = B.portals[pi]
    pv = B.pverts[p['fv']:p['fv'] + p['vc']].astype(float)
    nxt = np.roll(pv, -1, axis=0)
    n = np.array([((pv[:, 1] - nxt[:, 1]) * (pv[:, 2] + nxt[:, 2])).sum(), ((pv[:, 2] - nxt[:, 2]) * (pv[:, 0] + nxt[:, 0])).sum(),
                  ((pv[:, 0] - nxt[:, 0]) * (pv[:, 1] + nxt[:, 1])).sum()])
    return n / np.linalg.norm(n), pv.mean(axis=0)


def portal_side(B, pi, pos):
    """portal_door_side: 0 when the point is in front (+n) of the portal's plane, 1 behind."""
    n, o = portal_plane(B, pi)
    return 0 if float((np.asarray(pos, dtype=float) - o) @ n) >= 0.0 else 1


def visibility(B, C, rects=True, blocked=()):
    V = Vis()
    V.gated = set()
    home = cluster_at(B, C['pos'])
    V.home = home
    vis = np.zeros(256, bool)
    if home >= 0:
        vis[home] = True
        for o in range(len(B.pvs)):
            if B.pvs[home][o >> 5] >> (o & 31) & 1:
                vis[o] = True
    V.pvs = vis.copy()
    V.pvs_int = sum(1 << k for k in range(256) if vis[k])
    cr = {}
    V.walks = 0
    V.incomplete = False
    adj = adjacency(B)
    blocked = set(blocked)

    def walk(ci, r, depth):
        if V.incomplete:
            return
        if ci in cr and cr[ci][0] <= r[0] and cr[ci][1] <= r[1] and cr[ci][2] >= r[2] and cr[ci][3] >= r[3]:
            return
        if ci not in cr:
            cr[ci] = list(r)
        else:
            c = cr[ci]
            c[0] = min(c[0], r[0]); c[1] = min(c[1], r[1]); c[2] = max(c[2], r[2]); c[3] = max(c[3], r[3])
        V.walks += 1
        if depth >= 16 or V.walks > 4096:
            V.incomplete = True
            return
        for pi in adj[ci]:
            pt = B.portals[pi]
            other = pt['back'] if pt['front'] == ci else pt['front']
            if other < 0 or other >= B.counts[1] or not V.pvs[other] or pt['vc'] < 3:
                continue
            pv = B.pverts[pt['fv']:pt['fv'] + pt['vc']]
            q = to_view(C, pv)
            if (q[:, 2] < 0).all():
                continue
            if pt['vc'] > 16:
                nr = r
            else:
                pr = screen_rect(C, q)
                if pr is None:
                    nr = r
                else:
                    nr = [max(pr[0], r[0]), max(pr[1], r[1]), min(pr[2], r[2]), min(pr[3], r[3])]
                    if nr[0] >= nr[2] or nr[1] >= nr[3]:
                        continue
            if pi in blocked:   # level.c door_gates_portal, after the rectangle clip: the gate fired, remember the camera's side
                V.gated.add((pi, portal_side(B, pi, C['pos'])))
                continue
            walk(other, nr, depth + 1)

    if home >= 0 and rects:
        walk(home, [-1, -1, 1, 1], 0)
    V.cr = cr
    V.rects_on = rects and home >= 0 and not V.incomplete
    V.vis = np.zeros(256, bool)
    if V.rects_on:
        for k in cr:
            V.vis[k] = True
    else:
        V.vis = vis.copy()
    V.vis_int = sum(1 << k for k in range(256) if V.vis[k])
    return V


def in_view(B, C, V, lo, hi, idx, leak=False):
    corners = np.array([[hi[0] if i & 1 else lo[0], hi[1] if i & 2 else lo[1], hi[2] if i & 4 else lo[2]] for i in range(8)])
    q = to_view(C, corners)
    z = q[:, 2]
    lx = z * C['fx']
    ly = z * C['fy']
    outs = [(z < NEAR).sum(), (z > C['far']).sum(), (q[:, 0] < -lx).sum(), (q[:, 0] > lx).sum(), (q[:, 1] < -ly).sum(), (q[:, 1] > ly).sum()]
    if max(outs) == 8:
        return 0
    if not V.rects_on or leak:   # leak: a chunk the camera sees directly past a gated portal, no portal rectangle applies
        return 1
    r = screen_rect(C, q)
    if r is None:
        return 1
    bits = B.owner_int[idx]
    while bits:
        k = (bits & -bits).bit_length() - 1
        bits &= bits - 1
        if k >= B.counts[1] or k not in V.cr:
            continue
        cr = V.cr[k]
        if r[0] < cr[2] and r[2] > cr[0] and r[1] < cr[3] and r[3] > cr[1]:
            return 1
    return 0


class Leak:
    """Per chunk (and per cell group) the set of (portal, side) pairs whose leak rule marks it (portal_door.h portal_door_leak_chunk)."""
    def __init__(self, B, chunk_pairs):
        self.chunk = chunk_pairs                     # chunk -> frozenset of (portal, side)
        self.group = {}
        for i, pairs in chunk_pairs.items():
            g = B.gfirst[i]
            self.group[g] = self.group.get(g, frozenset()) | pairs


def chunk_order(B, C, V, leak=None):
    cam = C['pos']
    out = []
    gcache = {}
    seen = V.gated if leak is not None else frozenset()
    for i in range(len(B.chunks)):
        # build_chunk_order: chunk_gate[i] & door_gate_seen, for a chunk of a cluster the home cluster's PVS still lists
        kept = bool(seen and leak.chunk.get(i, frozenset()) & seen and B.owner_int[i] & V.pvs_int)
        if not (B.owner_int[i] & V.vis_int) and not kept:
            continue
        k = B.cone[i]
        if k[3] >= 0:
            ax = k[0:3]
            dist = np.linalg.norm(cam - k[5:8])
            if cam @ ax - k[4] < -(dist + k[8]) * k[3] - 1e-3:
                continue
        g = B.gfirst[i]
        if g not in gcache:
            gcache[g] = in_view(B, C, V, B.gbox[g][0], B.gbox[g][1], g, bool(seen and leak.group.get(g, frozenset()) & seen))
        if gcache[g]:
            out.append(i)
    return out


# ---------------------------------------------------------------- ray tracer: the image a chunk set draws

def chunk_triangles(B, i):
    """The triangles of chunk i as world vertex triples wound like draw_chunk draws them (DCBS v4 and later: strips, a length then that many
    indices, triangle k is (s[k], s[k+1], s[k+2]) with the odd ones turned round). Returns (A, B, C) arrays of shape (n, 3)."""
    cache = B.__dict__.setdefault('_tri_cache', {})
    if i in cache:
        return cache[i]
    ch = B.chunks[i]
    idx = B.idx[ch['fi']:ch['fi'] + ch['ic']].astype(int)
    V = B.verts[ch['fv']:ch['fv'] + ch['vc'], :3].astype(float)
    tris = []
    if struct.unpack_from('<I', B.raw, 4)[0] >= 4:
        p = 0
        while p < len(idx):
            n = idx[p]
            st = idx[p + 1:p + 1 + n]
            p += 1 + n
            for k in range(len(st) - 2):
                tris.append((st[k + 1], st[k], st[k + 2]) if k & 1 else (st[k], st[k + 1], st[k + 2]))
    else:
        for k in range(0, len(idx) - 2, 3):
            tris.append((idx[k], idx[k + 1], idx[k + 2]))
    T = np.array(tris, dtype=int).reshape(-1, 3)
    out = (V[T[:, 0]], V[T[:, 1]], V[T[:, 2]])
    cache[i] = out
    return out


def chunk_scene(B, chunks):
    """Triangles of a chunk list: A, B, C, cull (drawn one sided: material not two sided), opaque (shader kind 0), owner chunk."""
    As, Bs, Cs, cull, opaque, owner = [], [], [], [], [], []
    wound = struct.unpack_from('<I', B.raw, 4)[0] >= 3
    for i in chunks:
        a, b, c = chunk_triangles(B, i)
        m = B.mats[B.chunks[i]['material']]
        As.append(a); Bs.append(b); Cs.append(c)
        cull.append(np.full(len(a), wound and not m[5], bool))
        opaque.append(np.full(len(a), m[4] == 0, bool))
        owner.append(np.full(len(a), i, int))
    cat = lambda xs, shape: np.concatenate(xs) if xs else np.zeros(shape)
    return dict(A=cat(As, (0, 3)), B=cat(Bs, (0, 3)), C=cat(Cs, (0, 3)), cull=cat(cull, (0,)).astype(bool),
                opaque=cat(opaque, (0,)).astype(bool), owner=cat(owner, (0,)).astype(int))


def join_scenes(*scenes):
    return {k: np.concatenate([s[k] for s in scenes]) for k in ('A', 'B', 'C', 'cull', 'opaque', 'owner')}


def nearest(C, A, B_, C_, cull, gx, gy, tile=8):
    """Nearest hit distance along the view z axis per pixel (1e30: none) and the triangle index (-1), by Moller-Trumbore with the engine's
    back face culling (front: the ray runs against (b-a) x (c-a)). Triangles are binned by screen tile first."""
    pos = C['pos']
    xs = (np.arange(gx) + 0.5) / gx * 2 - 1
    ys = (np.arange(gy) + 0.5) / gy * 2 - 1
    X, Y = np.meshgrid(xs, ys)
    dirs = np.stack([X.ravel() * C['fx'], Y.ravel() * C['fy'], np.ones(X.size)], 1) @ C['R']
    best = np.full(len(dirs), 1e30)
    who = np.full(len(dirs), -1)
    if not len(A):
        return best, who
    E1 = B_ - A
    E2 = C_ - A
    q = np.stack([to_view(C, A), to_view(C, B_), to_view(C, C_)])
    z = q[:, :, 2]
    front = (z > NEAR).all(0)
    with np.errstate(all='ignore'):
        sx = q[:, :, 0] / z / C['fx']
        sy = q[:, :, 1] / z / C['fy']
    pxmin, pxmax = (sx.min(0) + 1) / 2 * gx, (sx.max(0) + 1) / 2 * gx
    pymin, pymax = (sy.min(0) + 1) / 2 * gy, (sy.max(0) + 1) / 2 * gy
    for ty in range(0, gy, tile):
        for tx in range(0, gx, tile):
            cand = np.nonzero(~front | ((pxmax >= tx - 0.5) & (pxmin <= tx + tile + 0.5) & (pymax >= ty - 0.5) & (pymin <= ty + tile + 0.5)))[0]
            if not len(cand):
                continue
            px = np.array([(y * gx + x) for y in range(ty, min(ty + tile, gy)) for x in range(tx, min(tx + tile, gx))])
            d = dirs[px]
            e1, e2, a0, cl = E1[cand], E2[cand], A[cand], cull[cand]
            h = np.cross(d[:, None, :], e2[None, :, :])
            det = np.einsum('tk,rtk->rt', e1, h)
            with np.errstate(all='ignore'):
                f = 1.0 / det
                sv = pos - a0[None, :, :]
                u = f * np.einsum('rtk,rtk->rt', sv, h)
                qq = np.cross(sv, e1[None, :, :])
                v = f * np.einsum('rk,rtk->rt', d, qq)
                t = f * np.einsum('tk,rtk->rt', e2, qq)
            ok = (np.abs(det) > 1e-12) & (u >= 0) & (v >= 0) & (u + v <= 1) & (t >= NEAR) & ((det > 0) | ~cl[None, :])
            t = np.where(ok, t, 1e30)
            j = t.argmin(1)
            m = t[np.arange(len(px)), j]
            best[px] = m
            who[px] = np.where(m < 1e29, cand[j], -1)
    return best, who


def render(C, scene, gx, gy):
    """The image a triangle set draws: nearest opaque hit, and the nearest translucent surface in front of it (1e30 none), both distances."""
    op = scene['opaque']
    to, wo = nearest(C, scene['A'][op], scene['B'][op], scene['C'][op], scene['cull'][op], gx, gy)
    tt = ~op
    tr, wt = nearest(C, scene['A'][tt], scene['B'][tt], scene['C'][tt], scene['cull'][tt], gx, gy)
    tr = np.where(tr < to, tr, 1e30)
    owner_t = scene['owner'][tt]
    return dict(opaque=to, translucent=tr, who_opaque=np.where(wo >= 0, scene['owner'][op][np.maximum(wo, 0)], -1),
                who_translucent=np.where(tr < 1e29, owner_t[np.maximum(wt, 0)] if len(owner_t) else -1, -1))


def image_difference(a, b, tol=2e-3):
    """Pixels whose image differs between two renders: a different nearest opaque surface distance (or hit and miss), or a different translucent
    surface in front of it."""
    def differs(x, y):
        miss_x, miss_y = x > 1e29, y > 1e29
        return (miss_x != miss_y) | (~miss_x & ~miss_y & (np.abs(x - y) > tol * np.maximum(1.0, np.minimum(x, y))))
    return differs(a['opaque'], b['opaque']) | differs(a['translucent'], b['translucent'])
