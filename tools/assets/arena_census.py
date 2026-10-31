#!/usr/bin/env python3
"""FIREFIGHT arena census (docs/archive/firefight/FIREFIGHT.md, 69 ARENA A0; Halo: DCE DEPARTURE, no OpenCE counterpart).

Reads a host map's converted BSPs (assets_build/disc/<map>/bsp/*.dcb, the render mesh the game draws) and, per BSP:
  - rasterises every triangle top down at CELL wu a pixel: the walkable floor heights (|nz| >= cos 45 deg, facing up), how many
    floor layers a pixel has (a bridge over ground, a ramp under a catwalk), and whether anything lies over the floor (roofed);
  - slides candidate circles (radius 14 / 18 / 22 wu) over it and scores each: walkable share, open sky share, Warthog ground
    (open, slope <= 30 deg, the largest connected patch), height range (ramps), layered share (bridges), and what the circle's
    edge cuts (a layered or steep pixel on the barrier line is a ramp or bridge the barrier would cut);
  - writes a PNG per BSP (height colour, roofed darker, layered in magenta, the best circles drawn) and one JSON + text table.
  python tools/assets/arena_census.py b30 d40 [--out DIR]"""
import argparse
import json
import math
import sys
import time
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT))
from tools.mapeditor.formats import read_dcb, dcb_triangles  # noqa: E402

CELL = 0.5            # wu a pixel
WALK_NZ = math.cos(math.radians(45))
HOG_NZ = math.cos(math.radians(30))   # the Warthog climbs about 30 degrees (9c)
ROOF_GAP = 1.2        # anything this far above a floor counts as over it (the Chief is 0.7 wu tall)
LAYER_GAP = 1.5       # two floors this far apart in one pixel: layered (bridge / catwalk / ramp over ground)
RADII = (14.0, 18.0, 22.0)
WADE = 0.4           # wu of water a player may stand in (a beach's shallows)
BIG_EDGE = 40.0      # wu: a triangle with a longer edge is a horizon / sea sheet, not ground
STEP = 2.0            # candidate centre spacing, wu


def rasterise(dcb):
    idx, t_start, t_count = dcb_triangles(dcb)
    p = dcb.vertices["p"].astype(np.float64)
    tri = p[idx.reshape(-1, 3)]
    # opaque materials only (convert_bsp.py kind 0): water, glass and blended sheets are no ground and no roof
    kinds = dcb.materials["kind"][dcb.chunks["material"].astype(np.int64)]
    opaque = np.repeat(kinds == 0, t_count.astype(np.int64))
    sheets = tri[~opaque]   # water and other blended sheets: their flat ones give the water level
    tri = tri[opaque]
    # no vast sheets (b30a's sea floor and horizon planes, edges of hundreds of wu): nobody stands there
    edge = np.max([np.linalg.norm(tri[:, i] - tri[:, (i + 1) % 3], axis=1) for i in range(3)], axis=0)
    tri = tri[edge < BIG_EDGE]
    a, b, c = tri[:, 0], tri[:, 1], tri[:, 2]
    n = np.cross(b - a, c - a)
    ln = np.linalg.norm(n, axis=1)
    keep = ln > 1e-9
    tri, n = tri[keep], n[keep] / ln[keep, None]
    lo = tri.min(axis=1)
    hi = tri.max(axis=1)
    x0, y0 = lo[:, 0].min() - 2, lo[:, 1].min() - 2
    w = int((hi[:, 0].max() + 2 - x0) / CELL) + 1
    h = int((hi[:, 1].max() + 2 - y0) / CELL) + 1
    # facing: the winding sign that makes the floor under the start position face up
    sign = 1.0
    start = dcb.start[:3] if len(dcb.start) >= 3 else None
    if start is not None:
        sx, sy, sz = (float(v) for v in start[:3])
        best = None
        for t, nn in zip(tri, n):
            if abs(nn[2]) < WALK_NZ:
                continue
            z = _bary_z(t, sx, sy)
            if z is not None and z <= sz + 0.2 and (best is None or z > best[0]):
                best = (z, nn[2])
        if best is not None and best[1] < 0:
            sign = -1.0
    n = n * sign
    fz_hi = np.full((h, w), -np.inf)   # top walkable floor
    fz_lo = np.full((h, w), np.inf)    # bottom walkable floor
    fnz = np.zeros((h, w))             # nz of the top floor
    any_hi = np.full((h, w), -np.inf)  # highest surface of any kind (for the roof test)
    floors = []
    for t, nn in zip(tri, n):
        i0 = max(int((t[:, 0].min() - x0) / CELL), 0)
        i1 = min(int((t[:, 0].max() - x0) / CELL) + 1, w)
        j0 = max(int((t[:, 1].min() - y0) / CELL), 0)
        j1 = min(int((t[:, 1].max() - y0) / CELL) + 1, h)
        if i1 <= i0 or j1 <= j0:
            continue
        xs = x0 + (np.arange(i0, i1) + 0.5) * CELL
        ys = y0 + (np.arange(j0, j1) + 0.5) * CELL
        X, Y = np.meshgrid(xs, ys)
        Z, inside = _bary_grid(t, X, Y)
        if not inside.any():
            continue
        sub = any_hi[j0:j1, i0:i1]
        np.maximum(sub, np.where(inside, Z, -np.inf), out=sub)
        if nn[2] >= WALK_NZ:
            floors.append((j0, j1, i0, i1, np.where(inside, Z, np.nan), nn[2]))
            zz = np.where(inside, Z, -np.inf)
            top = fz_hi[j0:j1, i0:i1]
            upd = zz > top
            top[upd] = zz[upd]
            fnz[j0:j1, i0:i1][upd] = nn[2]
            bot = fz_lo[j0:j1, i0:i1]
            zl = np.where(inside, Z, np.inf)
            np.minimum(bot, zl, out=bot)
    water = np.full((h, w), -np.inf)   # the highest flat blended sheet over a pixel: the water surface
    for t in sheets:
        nn = np.cross(t[1] - t[0], t[2] - t[0])
        ln = np.linalg.norm(nn)
        if ln < 1e-9 or abs(nn[2]) / ln < 0.95:
            continue
        i0 = max(int((t[:, 0].min() - x0) / CELL), 0)
        i1 = min(int((t[:, 0].max() - x0) / CELL) + 1, w)
        j0 = max(int((t[:, 1].min() - y0) / CELL), 0)
        j1 = min(int((t[:, 1].max() - y0) / CELL) + 1, h)
        if i1 <= i0 or j1 <= j0:
            continue
        X, Y = np.meshgrid(x0 + (np.arange(i0, i1) + 0.5) * CELL, y0 + (np.arange(j0, j1) + 0.5) * CELL)
        Z, inside = _bary_grid(t, X, Y)
        sub = water[j0:j1, i0:i1]
        np.maximum(sub, np.where(inside, Z, -np.inf), out=sub)
    under = np.isfinite(fz_hi) & (fz_hi < water - WADE)   # under water deeper than a wade: no ground for the arena
    fz_hi[under] = -np.inf
    walk = np.isfinite(fz_hi)
    layered = walk & (fz_hi - fz_lo > LAYER_GAP)
    roofed = walk & (any_hi > fz_hi + ROOF_GAP)
    return dict(x0=x0, y0=y0, w=w, h=h, top=fz_hi, bottom=fz_lo, nz=fnz, walk=walk, layered=layered, roofed=roofed)


def _bary_grid(t, X, Y):
    (ax, ay, az), (bx, by, bz), (cx, cy, cz) = t
    d = (by - cy) * (ax - cx) + (cx - bx) * (ay - cy)
    if abs(d) < 1e-12:
        return np.zeros_like(X), np.zeros(X.shape, bool)
    l1 = ((by - cy) * (X - cx) + (cx - bx) * (Y - cy)) / d
    l2 = ((cy - ay) * (X - cx) + (ax - cx) * (Y - cy)) / d
    l3 = 1 - l1 - l2
    inside = (l1 >= -1e-6) & (l2 >= -1e-6) & (l3 >= -1e-6)
    return l1 * az + l2 * bz + l3 * cz, inside


def _bary_z(t, x, y):
    Z, inside = _bary_grid(t, np.array([[x]]), np.array([[y]]))
    return float(Z[0, 0]) if inside[0, 0] else None


def largest_patch(mask, top):
    """Largest 4-connected patch of `mask` whose neighbours step at most 0.5 wu (no ledge the Warthog cannot climb back)."""
    h, w = mask.shape
    seen = np.zeros_like(mask)
    best = 0
    for j0 in range(h):
        for i0 in range(w):
            if not mask[j0, i0] or seen[j0, i0]:
                continue
            stack = [(j0, i0)]
            seen[j0, i0] = True
            size = 0
            while stack:
                j, i = stack.pop()
                size += 1
                for dj, di in ((1, 0), (-1, 0), (0, 1), (0, -1)):
                    jj, ii = j + dj, i + di
                    if 0 <= jj < h and 0 <= ii < w and mask[jj, ii] and not seen[jj, ii] and abs(top[jj, ii] - top[j, i]) <= 0.5:
                        seen[jj, ii] = True
                        stack.append((jj, ii))
            best = max(best, size)
    return best


def _conv(field, kernel):
    """Sum of `field` under `kernel` centred on every pixel (FFT, same size)."""
    h, w = field.shape
    kh, kw = kernel.shape
    H, W = h + kh, w + kw
    F = np.fft.rfft2(field.astype(np.float64), (H, W))
    K = np.fft.rfft2(kernel.astype(np.float64), (H, W))
    full = np.fft.irfft2(F * K, (H, W))
    return full[kh // 2:kh // 2 + h, kw // 2:kw // 2 + w]


def value(c):
    return (c["walk"] * 1.0 + c["open"] * 0.8 + min(c["z_range"], 4.0) / 4.0 * 0.6 + min(c["layered"], 0.2) / 0.2 * 0.5
            - c["edge_cut"] * 1.2 + min(c.get("hog_patch_wu2", c["hog_cells"] * CELL * CELL) / 625.0, 1.0) * 0.6)


def pick(r, k=4):
    """Per radius: score every centre with disk sums (walkable, open, Warthog ground, layered, the edge ring), keep the best
    non-overlapping k, then measure the expensive things (height range, the connected Warthog patch) for those only."""
    h, w = r["h"], r["w"]
    walk, top, nz = r["walk"], r["top"], r["nz"]
    open_ = walk & ~r["roofed"]
    hog = open_ & (nz >= HOG_NZ)
    cut_src = r["layered"] | (walk & (nz < HOG_NZ))
    chosen = []
    for rad in RADII:
        rp = rad / CELL
        n = int(rp) + 1
        yy, xx = np.mgrid[-n:n + 1, -n:n + 1]
        d2 = yy * yy + xx * xx
        disk = (d2 <= rp * rp).astype(np.float64)
        ring = ((d2 <= rp * rp) & (d2 >= (rp - 1.5) ** 2)).astype(np.float64)
        area = disk.sum()
        sw = _conv(walk, disk)
        so = _conv(open_, disk)
        sh = _conv(hog, disk)
        sl = _conv(r["layered"], disk)
        sc = _conv(cut_src, ring) / ring.sum()
        wshare = sw / area
        ok = wshare >= 0.55
        ok[:n, :] = ok[-n:, :] = False
        ok[:, :n] = ok[:, -n:] = False
        oshare = so / np.maximum(sw, 1)
        lshare = sl / np.maximum(sw, 1)
        quick = wshare + 0.8 * oshare + np.minimum(lshare, 0.2) / 0.2 * 0.5 - 1.2 * sc + np.minimum(sh * CELL * CELL / 625.0, 1.0) * 0.6
        quick[~ok] = -1e9
        order = np.argsort(quick, axis=None)[::-1]
        mine = []
        for flat in order[:20000]:
            if quick.flat[flat] < -1e8:
                break
            cj, ci = divmod(int(flat), w)
            x, y = r["x0"] + (ci + 0.5) * CELL, r["y0"] + (cj + 0.5) * CELL
            if all(math.hypot(x - o["x"], y - o["y"]) > rad for o in mine):
                mine.append(dict(radius=rad, ci=ci, cj=cj, x=x, y=y, walk=float(wshare[cj, ci]), open=float(oshare[cj, ci]),
                                 hog_cells=int(round(sh[cj, ci])), layered=float(lshare[cj, ci]), edge_cut=float(sc[cj, ci])))
            if len(mine) >= k:
                break
        chosen += mine
    for c in chosen:
        rp = c["radius"] / CELL
        j0, j1 = max(int(c["cj"] - rp), 0), min(int(c["cj"] + rp) + 1, h)
        i0, i1 = max(int(c["ci"] - rp), 0), min(int(c["ci"] + rp) + 1, w)
        yy, xx = np.mgrid[j0:j1, i0:i1]
        disk = (yy - c["cj"]) ** 2 + (xx - c["ci"]) ** 2 <= rp * rp
        wk = walk[j0:j1, i0:i1] & disk
        zs = top[j0:j1, i0:i1][wk]
        c["z_range"] = float(np.percentile(zs, 95) - np.percentile(zs, 5)) if zs.size else 0.0
        c["z_mid"] = float(np.median(zs)) if zs.size else 0.0
        mask = hog[j0:j1, i0:i1] & disk
        c["hog_patch_wu2"] = round(largest_patch(mask, top[j0:j1, i0:i1]) * CELL * CELL, 1)
        c["value"] = round(value(c), 3)
    return chosen


def draw(r, chosen, path):
    walk, top = r["walk"], r["top"]
    img = np.zeros((r["h"], r["w"], 3), np.uint8)
    if walk.any():
        zlo, zhi = np.percentile(top[walk], 2), np.percentile(top[walk], 98)
        t = np.clip((top - zlo) / max(zhi - zlo, 1e-3), 0, 1)
        img[..., 0] = np.where(walk, 40 + 200 * t, 0)
        img[..., 1] = np.where(walk, 200 - 120 * t, 0)
        img[..., 2] = np.where(walk, 60 + 60 * (1 - t), 0)
        img[r["roofed"]] = (img[r["roofed"]] * 0.45).astype(np.uint8)
        img[r["layered"]] = (230, 40, 230)
    steep = np.isfinite(r["bottom"]) & ~walk
    img[steep] = (90, 90, 90)
    im = Image.fromarray(img[::-1]).convert("RGB")   # +y up
    d = ImageDraw.Draw(im)
    for n, c in enumerate(chosen):
        rp = c["radius"] / CELL
        cx, cy = c["ci"], r["h"] - 1 - c["cj"]
        d.ellipse([cx - rp, cy - rp, cx + rp, cy + rp], outline=(255, 255, 255) if c["radius"] == 18 else (255, 220, 0), width=2)
        d.text((cx - 6, cy - 6), str(n), fill=(255, 255, 255))
    im.save(path)


def main(argv=None):
    ap = argparse.ArgumentParser()
    ap.add_argument("maps", nargs="+")
    ap.add_argument("--out", default=str(ROOT / "build" / "arena_census"))
    ap.add_argument("--bsp", default=None, help="only this BSP")
    a = ap.parse_args(argv)
    out = Path(a.out)
    out.mkdir(parents=True, exist_ok=True)
    report = {}
    for m in a.maps:
        for dcb_path in sorted((ROOT / "assets_build" / "disc" / m / "bsp").glob("*.dcb")):
            name = dcb_path.stem
            if a.bsp and name != a.bsp:
                continue
            dcb = read_dcb(dcb_path)
            if len(dcb.vertices) < 3:
                continue
            t0 = time.time()
            r = rasterise(dcb)
            t1 = time.time()
            chosen = pick(r)
            png = out / f"{m}_{name}.png"
            draw(r, chosen, png)
            print(f"  {name}: raster {t1 - t0:.1f} s, score {time.time() - t1:.1f} s, {r['w']}x{r['h']} px")
            files = {p.suffix: p.stat().st_size for p in dcb_path.parent.glob(name + ".*")}
            report[f"{m}/{name}"] = dict(png=str(png), bsp_bytes=sum(files.values()),
                                         walk_wu2=round(float(r["walk"].sum()) * CELL * CELL),
                                         open_wu2=round(float((r["walk"] & ~r["roofed"]).sum()) * CELL * CELL),
                                         circles=[{k: (round(v, 2) if isinstance(v, float) else v) for k, v in c.items() if k not in ("ci", "cj")}
                                                  for c in chosen])
            best = max(chosen, key=lambda c: c.get("value", 0), default=None)
            print(f"{m}/{name}: walk {report[f'{m}/{name}']['walk_wu2']} wu2, open {report[f'{m}/{name}']['open_wu2']} wu2, files {report[f'{m}/{name}']['bsp_bytes']:,} B"
                  + (f"; best r{best['radius']:.0f} at ({best['x']:.1f}, {best['y']:.1f}, {best['z_mid']:.1f}) open {best['open']:.2f} hog {best['hog_patch_wu2']} wu2 z {best['z_range']:.1f} layered {best['layered']:.2f} cut {best['edge_cut']:.2f}" if best else ""))
    (out / "census.json").write_text(json.dumps(report, indent=1), encoding="utf-8")


if __name__ == "__main__":
    main()
