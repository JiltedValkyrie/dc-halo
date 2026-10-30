"""Baked chunk visibility sidecar (bsp/<name>.vis, src/chunkvis.h): which render chunks can be seen from each cell of walkable space of an OUTDOOR BSP.

Halo: DCE DEPARTURE (OpenCE draws every chunk its cluster flood reaches; the terrain and buildings hide ~30 % of those on a50_exterior, PERF_NOTES 2026-10-30). Conservative by
construction (sampled, not proven: a chunk is judged by up to POINTS surface samples, so a sliver between samples can pop; tests/test_chunkvis.py and
PERF_NOTES give the measured rate), so a culled chunk is not visible from the cells' sampled eyes:
  - the cells: a plan grid of CELL wu squares; per column the floors found by a ray down from above the map (walkable slope, headroom), each floor one cell whose band is
    [lowest floor under the cell samples + 0.4, highest + 4.2] (a camera above it, in a vehicle or in the air, has no cell and draws everything);
  - the eyes of a cell: a PLAN_N x PLAN_N grid in plan (corners, edges, centre) x 6 heights (0.4 .. 4.2, the band's own edges) above the floor under each sample, an eye with solid within 1 wu above it
    dropped; fewer than MIN_EYES valid eyes, or a floor that varies over the cell by more than MAX_FLOOR_SPREAD: no cell (no data = draw everything);
  - a chunk is HIDDEN only if no ray from any eye reaches any surface sample of the chunk (up to POINTS triangle centroids, evenly strided, on the chunk's own triangles) past the
    opaque triangles (the same materials pvs_replay counted as opaque); a chunk within NEAR_DRAW wu of any eye is always drawn.
Only BSPs whose plan grid fits MAX_COLUMNS at a cell of up to MAX_CELL wu are written (a huge terrain like b30a gets no file: a cell that wide hides almost nothing).
Needs numba (the build Python); the occluders sit in a median split BVH.

Usage: python export_chunk_vis.py --map a50 [--bsp a50_exterior] [--assets DIR] [--out DIR]"""
import argparse
import json
import math
import struct
import sys
from pathlib import Path

import numpy as np

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(Path(__file__).resolve().parent))

VERSION = 1
HEADER = struct.Struct("<4sIIfffIII4x")
assert HEADER.size == 40
CELL = 3.0
PLAN_N = 5   # eye samples along each side of a cell
MAX_CELL = 6.0
MAX_COLUMNS = 6000
MIN_EYES = 30
MAX_FLOOR_SPREAD = 3.0
EYE_HEIGHTS = (0.4, 1.2, 2.0, 2.8, 3.6, 4.2)   # spans the whole band: an eye at its bottom and top edge
BAND_LO, BAND_HI = 0.4, 4.2
HEADROOM = 2.0
POINTS = 96
NEAR_DRAW = 3.0
WALK_NZ = 0.5
MIN_OUTDOOR_CHUNKS = 20
# The BSPs worth a table: PERF_NOTES 2026-10-29 "baked chunk visibility sizing" (a ray test removes 33-57 % of the portal-visible chunks of these outdoor BSPs; a50_exterior 44 %,
# measured 43 % with this table on foot). Not a10 (her order: its cutscenes stay as they were; its BSPs are rooms), not the hangars / interiors (3 %), not the 2.4 km terrains
# (b30a, d40_terrain: a cell that wide hides nothing, bake_bsp refuses them anyway). Adding one is a measured decision (docs/PERF_NOTES.md), not a default.
OUTDOOR_BSPS = ("a50_exterior", "d20_exterior", "d40g", "a30_b", "b40_b", "c40_c")


def load_bsp(path):
    """-> dict(chunks (n, fields), V (nv, 3) float64, tris per chunk [(k,3,3)], opaque per chunk, sky per cluster)"""
    from convert_bsp import strip_triangles
    d = Path(path).read_bytes()
    counts = struct.unpack_from("<7I", d, 8)
    offs = struct.unpack_from("<7I", d, 64)
    nm, ncl, nch, nv, ni = counts[:5]
    chs = [struct.unpack_from("<HHIIII6f", d, offs[2] + i * 48) for i in range(nch)]
    mats = [struct.unpack_from("<IhHIHH", d, offs[0] + 16 * i) for i in range(nm)]
    sky = [struct.unpack_from("<IIIIhhhh", d, offs[1] + i * 32)[4] for i in range(ncl)]
    V = np.frombuffer(d, dtype="<f4", count=nv * 8, offset=offs[3]).reshape(-1, 8)[:, :3].astype(np.float64)
    I = np.frombuffer(d, dtype="<u2", count=ni, offset=offs[4])
    tris, opaque = [], []
    for c in chs:
        fi, ic, fv = c[2], c[3], c[4]
        if not ic:
            tris.append(np.zeros((0, 3, 3)))
            opaque.append(False)
            continue
        t = np.asarray(strip_triangles(I[fi:fi + ic]), dtype=np.int64).reshape(-1, 3) + fv
        tris.append(V[t])
        opaque.append(mats[c[1]][4] == 0)
    outdoor = sum(1 for c in chs if c[0] < ncl and sky[c[0]] >= 0)
    return {"chunks": chs, "tris": tris, "opaque": opaque, "outdoor": outdoor}


def build_bvh(T, leaf=4):
    """Median split BVH over triangles T (n, 3, 3) -> (bmin, bmax, left, right, start, count, order). Leaves have left = -1."""
    n = len(T)
    cen = T.mean(1)
    tmin, tmax = T.min(1), T.max(1)
    order = np.arange(n)
    nodes = []   # [bmin, bmax, left, right, start, count]
    stack = [(0, n, -1, 0)]
    # iterative: node records are appended in creation order; (lo, hi, parent, side)
    while stack:
        lo, hi, parent, side = stack.pop()
        idx = order[lo:hi]
        bmin, bmax = tmin[idx].min(0), tmax[idx].max(0)
        me = len(nodes)
        nodes.append([bmin, bmax, -1, -1, lo, hi - lo])
        if parent >= 0:
            nodes[parent][2 + side] = me
        if hi - lo <= leaf:
            continue
        axis = int(np.argmax(cen[idx].max(0) - cen[idx].min(0)))
        sub = np.argsort(cen[idx, axis], kind="stable")
        order[lo:hi] = idx[sub]
        mid = (lo + hi) // 2
        nodes[me][4], nodes[me][5] = 0, 0
        stack.append((mid, hi, me, 1))
        stack.append((lo, mid, me, 0))
    bmin = np.array([x[0] for x in nodes]); bmax = np.array([x[1] for x in nodes])
    left = np.array([x[2] for x in nodes], np.int64); right = np.array([x[3] for x in nodes], np.int64)
    start = np.array([x[4] for x in nodes], np.int64); count = np.array([x[5] for x in nodes], np.int64)
    return bmin, bmax, left, right, start, count, order


def _kernels():
    import numba as nb

    @nb.njit(cache=True, fastmath=False)
    def ray_tri(o, d, a, b, c, tmax):
        """Moller-Trumbore, double sided; the t of the hit in (0.02, tmax) or -1."""
        e1x, e1y, e1z = b[0] - a[0], b[1] - a[1], b[2] - a[2]
        e2x, e2y, e2z = c[0] - a[0], c[1] - a[1], c[2] - a[2]
        hx = d[1] * e2z - d[2] * e2y; hy = d[2] * e2x - d[0] * e2z; hz = d[0] * e2y - d[1] * e2x
        det = e1x * hx + e1y * hy + e1z * hz
        if abs(det) < 1e-12:
            return -1.0
        f = 1.0 / det
        sx, sy, sz = o[0] - a[0], o[1] - a[1], o[2] - a[2]
        u = f * (sx * hx + sy * hy + sz * hz)
        if u < 0.0 or u > 1.0:
            return -1.0
        qx = sy * e1z - sz * e1y; qy = sz * e1x - sx * e1z; qz = sx * e1y - sy * e1x
        v = f * (d[0] * qx + d[1] * qy + d[2] * qz)
        if v < 0.0 or u + v > 1.0:
            return -1.0
        t = f * (e2x * qx + e2y * qy + e2z * qz)
        if t > 0.02 and t < tmax:
            return t
        return -1.0

    @nb.njit(cache=True, fastmath=False)
    def box_hit(o, inv, bmin, bmax, tmax):
        t0, t1 = 0.0, tmax
        for k in range(3):
            a = (bmin[k] - o[k]) * inv[k]; b = (bmax[k] - o[k]) * inv[k]
            if a > b:
                a, b = b, a
            if a > t0:
                t0 = a
            if b < t1:
                t1 = b
            if t0 > t1:
                return False
        return True

    @nb.njit(cache=True, fastmath=False)
    def trace(o, d, tmax, any_hit, bmin, bmax, left, right, start, count, order, T):
        """Closest (or any) hit distance along unit d within tmax; -1 none. Also returns the hit triangle's index."""
        inv = np.empty(3)
        for k in range(3):
            inv[k] = 1.0 / d[k] if abs(d[k]) > 1e-12 else 1e12
        stack = np.empty(64, np.int64)
        sp = 0
        stack[0] = 0; sp = 1
        best = tmax; hit = -1.0; tri = -1
        while sp > 0:
            sp -= 1
            n = stack[sp]
            if not box_hit(o, inv, bmin[n], bmax[n], best):
                continue
            if left[n] < 0:
                for j in range(start[n], start[n] + count[n]):
                    ti = order[j]
                    t = ray_tri(o, d, T[ti, 0], T[ti, 1], T[ti, 2], best)
                    if t > 0.0:
                        best = t; hit = t; tri = ti
                        if any_hit:
                            return hit, tri
            else:
                stack[sp] = left[n]; stack[sp + 1] = right[n]; sp += 2
        return hit, tri

    @nb.njit(cache=True, fastmath=False)
    def tri_nz(T, ti):
        e1 = T[ti, 1] - T[ti, 0]; e2 = T[ti, 2] - T[ti, 0]
        nx = e1[1] * e2[2] - e1[2] * e2[1]; ny = e1[2] * e2[0] - e1[0] * e2[2]; nz = e1[0] * e2[1] - e1[1] * e2[0]
        ln = math.sqrt(nx * nx + ny * ny + nz * nz)
        return abs(nz) / ln if ln > 1e-12 else 0.0

    @nb.njit(cache=True, fastmath=False)
    def floors_of(x, y, ztop, zbot, bmin, bmax, left, right, start, count, order, T, out):
        """The walkable surfaces below ztop at (x, y), top down, into out; the count. A surface needs nz >= WALK_NZ and HEADROOM clear above it."""
        n = 0
        z = ztop
        o = np.empty(3); d = np.empty(3); up = np.empty(3)
        d[0] = 0.0; d[1] = 0.0; d[2] = -1.0
        up[0] = 0.0; up[1] = 0.0; up[2] = 1.0
        while z > zbot and n < out.shape[0]:
            o[0] = x; o[1] = y; o[2] = z
            t, ti = trace(o, d, z - zbot, False, bmin, bmax, left, right, start, count, order, T)
            if t < 0.0:
                break
            fz = z - t
            if tri_nz(T, ti) >= WALK_NZ:
                o[2] = fz + 0.05
                th, _ = trace(o, up, HEADROOM, True, bmin, bmax, left, right, start, count, order, T)
                if th < 0.0 and (n == 0 or out[n - 1] - fz > 0.5):
                    out[n] = fz
                    n += 1
            z = fz - 0.2
        return n

    @nb.njit(cache=True, parallel=True, fastmath=False)
    def cell_bits(eyes, eye_n, pts, pt_n, lo, hi, bmin, bmax, left, right, start, count, order, T, near):
        """eyes (cells, E, 3) with eye_n valid per cell; pts (chunks, P, 3) with pt_n per chunk -> drawn (cells, chunks) bool."""
        ncell = eyes.shape[0]; nch = pts.shape[0]
        drawn = np.zeros((ncell, nch), np.bool_)
        for ci in nb.prange(ncell):
            o = np.empty(3); d = np.empty(3)
            for ch in range(nch):
                vis = False
                for e in range(eye_n[ci]):
                    # a chunk within `near` of an eye is drawn
                    dx = max(lo[ch, 0] - eyes[ci, e, 0], 0.0, eyes[ci, e, 0] - hi[ch, 0])
                    dy = max(lo[ch, 1] - eyes[ci, e, 1], 0.0, eyes[ci, e, 1] - hi[ch, 1])
                    dz = max(lo[ch, 2] - eyes[ci, e, 2], 0.0, eyes[ci, e, 2] - hi[ch, 2])
                    if dx * dx + dy * dy + dz * dz < near * near:
                        vis = True
                        break
                if not vis:
                    for e in range(eye_n[ci]):
                        for p in range(pt_n[ch]):
                            vx = pts[ch, p, 0] - eyes[ci, e, 0]; vy = pts[ch, p, 1] - eyes[ci, e, 1]; vz = pts[ch, p, 2] - eyes[ci, e, 2]
                            L = math.sqrt(vx * vx + vy * vy + vz * vz)
                            if L < 0.3:
                                vis = True
                                break
                            o[0] = eyes[ci, e, 0]; o[1] = eyes[ci, e, 1]; o[2] = eyes[ci, e, 2]
                            d[0] = vx / L; d[1] = vy / L; d[2] = vz / L
                            t, _ = trace(o, d, L - (0.15 + 0.002 * L), True, bmin, bmax, left, right, start, count, order, T)
                            if t < 0.0:
                                vis = True
                                break
                        if vis:
                            break
                drawn[ci, ch] = vis
        return drawn

    return {"trace": trace, "floors_of": floors_of, "cell_bits": cell_bits}


def surface_points(tris, n=None):
    """Up to n surface samples of a chunk: its triangle corners and centroids, evenly strided (corner points catch the sliver of a chunk that only a vertex shows)."""
    n = n or POINTS
    if len(tris) == 0:
        return np.zeros((0, 3))
    c = np.concatenate([tris.reshape(-1, 3), tris.mean(1)])
    if len(c) <= n:
        return c
    return c[np.linspace(0, len(c) - 1, n).astype(int)]


def eye_set(k, bmin, bmax, left, right, start, count, order, T, x, y, zc):
    """The valid eyes of a cell at (x, y) with floor zc -> (eyes (E, 3) list, floor zs) or None."""
    half = CELL_RUN / 2.0
    eyes, floors = [], []
    out = np.empty(8)
    for dx in np.linspace(-half, half, PLAN_N):
        for dy in np.linspace(-half, half, PLAN_N):
            px, py = x + dx, y + dy
            n = k["floors_of"](px, py, zc + 2.6, zc - 2.6, bmin, bmax, left, right, start, count, order, T, out)
            if n == 0:
                continue
            fz = min(out[:n], key=lambda z: abs(z - zc))
            floors.append(fz)
            for h in EYE_HEIGHTS:
                o = np.array([px, py, fz + h]); up = np.array([0.0, 0.0, 1.0])
                t, _ = k["trace"](o, up, 1.0, True, bmin, bmax, left, right, start, count, order, T)
                if t < 0.0:
                    eyes.append(o)
    return eyes, floors


CELL_RUN = CELL


def pack_vis(nchunks, cell, ox, oy, nx, ny, cells, rows):
    """The .vis file (src/chunkvis.h). cells: (column index, z_lo, z_hi) in column order, ascending z inside a column; rows: (cells, nchunks) bool, True = drawn."""
    rows = np.asarray(rows, bool).reshape(len(cells), nchunks)
    words = (nchunks + 31) // 32
    colcount = [0] * (nx * ny)
    for c in cells:
        colcount[c[0]] += 1
    offs = [0]
    for n in colcount:
        offs.append(offs[-1] + n)
    blob = [HEADER.pack(b"DCVS", VERSION, nchunks, float(cell), float(ox), float(oy), nx, ny, len(cells))]
    blob.append(np.asarray(offs, "<u4").tobytes())
    blob.append(np.asarray([[c[1], c[2]] for c in cells], "<f4").reshape(-1, 2).tobytes())
    bits = np.zeros((len(cells), words * 32), np.uint64)
    bits[:, :nchunks] = rows
    blob.append((bits.reshape(len(cells), words, 32) << np.arange(32, dtype=np.uint64)).sum(-1).astype("<u4").tobytes())
    return b"".join(blob)


def bake_bsp(bsp, cell=None, log=print):
    """-> (blob, stats) or (None, reason)."""
    global CELL_RUN
    chs = bsp["chunks"]
    if bsp["outdoor"] < MIN_OUTDOOR_CHUNKS:
        return None, f"{bsp['outdoor']} outdoor chunks (< {MIN_OUTDOOR_CHUNKS})"
    lo = np.array([c[6:9] for c in chs]); hi = np.array([c[9:12] for c in chs])
    occ = [t for t, o in zip(bsp["tris"], bsp["opaque"]) if o and len(t)]
    if not occ:
        return None, "no opaque triangles"
    T = np.concatenate(occ)
    ext = hi.max(0) - lo.min(0)
    cell = cell or CELL
    while (math.ceil(ext[0] / cell) * math.ceil(ext[1] / cell)) > MAX_COLUMNS:
        cell *= 1.25
        if cell > MAX_CELL:
            return None, f"plan {ext[0]:.0f} x {ext[1]:.0f} wu needs a cell over {MAX_CELL} wu"
    CELL_RUN = cell
    k = _kernels()
    bmin, bmax, left, right, start, count, order = build_bvh(T)
    ox, oy = math.floor(lo[:, 0].min() / cell) * cell, math.floor(lo[:, 1].min() / cell) * cell
    nx, ny = int(math.ceil((hi[:, 0].max() - ox) / cell)), int(math.ceil((hi[:, 1].max() - oy) / cell))
    ztop, zbot = float(hi[:, 2].max()) + 1.0, float(lo[:, 2].min()) - 1.0
    cells = []   # (column index, z_lo, z_hi, eyes)
    out = np.empty(8)
    for iy in range(ny):
        for ix in range(nx):
            cx, cy = ox + (ix + 0.5) * cell, oy + (iy + 0.5) * cell
            n = k["floors_of"](cx, cy, ztop, zbot, bmin, bmax, left, right, start, count, order, T, out)
            col = []
            for f in range(n):
                eyes, floors = eye_set(k, bmin, bmax, left, right, start, count, order, T, cx, cy, float(out[f]))
                if len(eyes) < MIN_EYES or not floors or max(floors) - min(floors) > MAX_FLOOR_SPREAD:
                    continue
                col.append([min(floors) + BAND_LO, max(floors) + BAND_HI, eyes])
            col.sort(key=lambda c: c[0])
            for a, b in zip(col, col[1:]):   # disjoint ascending bands: the lower one stops under the upper
                if a[1] >= b[0]:
                    a[1] = b[0] - 0.01
            for c in col:
                if c[1] > c[0]:
                    cells.append((iy * nx + ix, c[0], c[1], c[2]))
    if not cells:
        return None, "no cell with enough open eye samples"
    E = max(len(c[3]) for c in cells)
    eyes = np.zeros((len(cells), E, 3)); eye_n = np.zeros(len(cells), np.int64)
    for i, c in enumerate(cells):
        eyes[i, :len(c[3])] = np.array(c[3]); eye_n[i] = len(c[3])
    P = POINTS
    pts = np.zeros((len(chs), P, 3)); pt_n = np.zeros(len(chs), np.int64)
    for i, t in enumerate(bsp["tris"]):
        sp = surface_points(t)
        if len(sp) == 0:   # a chunk with no triangles: its box centre
            sp = ((lo[i] + hi[i]) / 2.0)[None]
        pts[i, :len(sp)] = sp; pt_n[i] = len(sp)
    drawn = k["cell_bits"](eyes, eye_n, pts, pt_n, lo, hi, bmin, bmax, left, right, start, count, order, T, NEAR_DRAW)
    rows = drawn   # cells[] and the drawn rows were built in the same order: column, then ascending band
    blob = pack_vis(len(chs), cell, ox, oy, nx, ny, [(c[0], c[1], c[2]) for c in cells], rows)
    culled = 1.0 - rows.mean()
    return blob, {"cells": len(cells), "columns": nx * ny, "cell": cell, "chunks": len(chs), "culled_share": float(culled), "bytes": len(blob), "eyes_max": E}


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--map", required=True)
    ap.add_argument("--bsp", help="one BSP (default: every BSP of the map)")
    ap.add_argument("--assets", type=Path, help="asset root (default assets_build/<map>)")
    ap.add_argument("--out", type=Path, help="directory for the .vis files (default <assets>/bsp)")
    args = ap.parse_args(argv)
    root = args.assets or ROOT / "assets_build" / args.map
    index = json.loads((root / "bsp" / "bsp_index.json").read_text(encoding="utf-8"))
    out = args.out or root / "bsp"
    out.mkdir(parents=True, exist_ok=True)
    for label in (args.map, args.bsp or ""):
        if "/" in label or "\\" in label or ".." in label:
            ap.error(f"bad name {label!r}")
    summary_path = out / f"vis_{args.map}.json"
    summary = json.loads(summary_path.read_text()) if summary_path.exists() else {}   # a single --bsp run keeps the other records
    for name in ([args.bsp] if args.bsp else index):
        if name not in OUTDOOR_BSPS:
            if (out / f"{name}.vis").exists():   # never leave a table of an earlier list: overwrite it with an empty one (no cells = draw everything)
                bsp = load_bsp(root / "bsp" / f"{name}.dcb")
                (out / f"{name}.vis").write_bytes(HEADER.pack(b"DCVS", VERSION, len(bsp["chunks"]), 8.0, 0.0, 0.0, 1, 1, 0) + struct.pack("<2I", 0, 0))
            continue
        bsp = load_bsp(root / "bsp" / f"{name}.dcb")
        try:
            blob, info = bake_bsp(bsp)
        except BaseException:   # a failed bake never leaves an older table standing for a rebuilt BSP: empty (draw everything), then the error
            if (out / f"{name}.vis").exists():
                (out / f"{name}.vis").write_bytes(HEADER.pack(b"DCVS", VERSION, len(bsp["chunks"]), 8.0, 0.0, 0.0, 1, 1, 0) + struct.pack("<2I", 0, 0))
            raise
        if blob is None:
            print(f"{name:14} no file: {info}")
            summary[name] = {"skipped": info}
            stale = out / f"{name}.vis"
            if stale.exists():   # a rebuilt BSP that no longer qualifies: overwrite the old table with an empty one (no cells = draw everything), never leave it
                stale.write_bytes(HEADER.pack(b"DCVS", VERSION, len(bsp["chunks"]), 8.0, 0.0, 0.0, 1, 1, 0) + struct.pack("<2I", 0, 0))
            continue
        (out / f"{name}.vis").write_bytes(blob)
        summary[name] = info
        print(f"{name:14} cells {info['cells']:5} (cell {info['cell']:.1f} wu)  hidden {100 * info['culled_share']:.1f} % of chunk-cell pairs  {info['bytes'] / 1024:.1f} KB")
    summary_path.write_text(json.dumps(summary, indent=1))


if __name__ == "__main__":
    main()
