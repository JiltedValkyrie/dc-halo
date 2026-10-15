#!/usr/bin/env python3
"""Software preview of a converted BSP (painter's algorithm, per-material average colour) -> PNG.
  python tools/assets/preview_bsp.py a10a [x y z yaw pitch]   (defaults to the BSP's start position)"""
import math
import struct
import sys
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw

sys.path.insert(0, str(Path(__file__).resolve().parent))
from convert_bsp import strip_triangles  # noqa: E402

ROOT = Path(__file__).resolve().parents[2]
A = ROOT / "assets_build" / "a10"


def main(argv):
    name = argv[0]
    d = (A / "bsp" / f"{name}.dcb").read_bytes()
    assert d[:4] == b"DCBS"
    counts = struct.unpack_from("<7I", d, 8)
    offs = struct.unpack_from("<7I", d, 64)
    sx, sy, sz, yaw = struct.unpack_from("<4f", d, 92)
    cam = [float(v) for v in argv[1:6]] if len(argv) > 3 else [sx, sy, sz, yaw, 0.0]
    cam = (cam + [0.0] * 5)[:5]
    nm, nc, nch, nv, ni = counts[:5]
    mats = [struct.unpack_from("<IhHIHxx", d, offs[0] + i * 16) for i in range(nm)]
    chunks = [struct.unpack_from("<HHIIII6f", d, offs[2] + i * 48) for i in range(nch)]
    V = np.frombuffer(d, dtype="<f4", count=nv * 8, offset=offs[3]).reshape(-1, 8)
    I = np.frombuffer(d, dtype="<u2", count=ni, offset=offs[4])
    colors = {}
    import json
    infos = {i["tag"]: i for i in json.loads((A / "bitmaps.json").read_text()) if "data" in i}
    def avg(tag):
        if tag in colors:
            return colors[tag]
        c = (110, 110, 120)
        for f in (A / "preview").glob(f"{tag:04d}_0_*.png"):
            im = Image.open(f).convert("RGB").resize((1, 1), Image.BOX)
            c = im.getpixel((0, 0))
        colors[tag] = c
        return c
    x, y, z, yw, pt = cam
    cy, sy_, cp, sp = math.cos(yw), math.sin(yw), math.cos(pt), math.sin(pt)
    fwd = np.array([cp * cy, cp * sy_, sp]); right = np.array([sy_, -cy, 0.0]); up = np.cross(right, fwd) * -1
    up = np.array([-sp * cy, -sp * sy_, cp])
    W, H = 640, 480
    focal = 320 / math.tan(math.radians(70) / 2)
    tris = []
    for c in chunks:
        cl, mi, fi, ic, fv, vc = c[:6]
        col = avg(mats[mi][3]) if mats[mi][3] != 0xFFFFFFFF else (90, 90, 90)
        P = V[fv:fv + vc, :3] - np.array([x, y, z])
        cx, cyy, cz = P @ right, P @ up, P @ fwd
        idx = strip_triangles(I[fi:fi + ic]) if struct.unpack_from("<I", d, 4)[0] >= 4 else I[fi:fi + ic].reshape(-1, 3).astype(int)
        vcol = V[fv:fv + vc, 7].view(np.uint32)
        for a, b, c_ in idx:
            zs = (cz[a], cz[b], cz[c_])
            if min(zs) < 0.1:
                continue
            pts = [(320 + cx[k] / cz[k] * focal, 240 - cyy[k] / cz[k] * focal) for k in (a, b, c_)]
            lc = [((int(vcol[k]) >> 16) & 255, (int(vcol[k]) >> 8) & 255, int(vcol[k]) & 255) for k in (a, b, c_)]
            lit = tuple(sum(x[i] for x in lc) / 3 / 255 for i in range(3))
            tris.append((sum(zs) / 3, pts, tuple(int(col[i] * lit[i]) for i in range(3))))
    img = np.zeros((H, W, 3), np.uint8)
    img[:] = (10, 10, 30)
    zb = np.full((H, W), 1e9, np.float32)
    for depth, pts, col in tris:
        (x0, y0), (x1, y1), (x2, y2) = pts
        minx, maxx = int(max(0, min(x0, x1, x2))), int(min(W - 1, max(x0, x1, x2)))
        miny, maxy = int(max(0, min(y0, y1, y2))), int(min(H - 1, max(y0, y1, y2)))
        if minx > maxx or miny > maxy:
            continue
        den = (y1 - y2) * (x0 - x2) + (x2 - x1) * (y0 - y2)
        if abs(den) < 1e-9:
            continue
        xs, ys = np.meshgrid(np.arange(minx, maxx + 1) + 0.5, np.arange(miny, maxy + 1) + 0.5)
        l0 = ((y1 - y2) * (xs - x2) + (x2 - x1) * (ys - y2)) / den
        l1 = ((y2 - y0) * (xs - x2) + (x0 - x2) * (ys - y2)) / den
        inside = (l0 >= 0) & (l1 >= 0) & (l0 + l1 <= 1)
        sub = zb[miny:maxy + 1, minx:maxx + 1]
        m = inside & (depth < sub)
        sub[m] = depth
        img[miny:maxy + 1, minx:maxx + 1][m] = col
    img = Image.fromarray(img)
    out = A / f"preview_{name}.png"
    img.save(out)
    print(out, len(tris), "tris drawn")


if __name__ == "__main__":
    main(sys.argv[1:])
