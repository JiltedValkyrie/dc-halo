#!/usr/bin/env python3
"""Skin a models.pak model with an antr animation frame and draw a point-cloud preview (PNG), to check the math.

  python tools/assets/preview_anim.py <model tag index> <antr tag index> "<animation name>" [frame] [--conj] [out.png]
"""
import json
import struct
import sys
from pathlib import Path

import numpy as np
from PIL import Image

sys.path.insert(0, str(Path(__file__).resolve().parent))
import anim_lib as al  # noqa: E402
from convert_collision import read_pak  # noqa: E402

A = Path(__file__).resolve().parents[2] / "assets_build" / "a10"


def load_model(tag):
    b = (A / "models.pak").read_bytes()
    n = struct.unpack_from("<I", b, 4)[0]
    for i in range(n):
        t, o, s = struct.unpack_from("<III", b, 8 + 12 * i)
        if t == tag:
            m = b[o:o + s]
            h = struct.unpack_from("<8H", m, 4)
            vc = struct.unpack_from("<I", m, 20)[0]
            off = struct.unpack_from("<9I", m, 36)
            nodes = [struct.unpack_from("<4h3f4ff", m, off[0] + 44 * k) for k in range(h[0])]
            vd = np.dtype([("p", "<f4", 3), ("n", "i1", 3), ("pad", "u1"), ("uv", "<i2", 2), ("n0", "u1"), ("n1", "u1"), ("w", "<u2")])
            return nodes, np.frombuffer(m, vd, vc, off[7])
    raise KeyError(tag)


def world(parents, rot, pos, conj):
    out = []
    for n, p in enumerate(parents):
        q = rot[n].copy()
        if conj:
            q[:3] = -q[:3]
        M = np.eye(4)
        M[:3, :3] = al.quat_matrix(q)
        M[:3, 3] = pos[n]
        out.append(out[p] @ M if p >= 0 else M)
    return out


def skin(nodes, verts, rot, pos, conj):
    parents = [n[0] for n in nodes]
    brot = np.array([n[7:11] for n in nodes], np.float32)
    bpos = np.array([n[4:7] for n in nodes], np.float32)
    bind = world(parents, brot, bpos, conj)
    cur = world(parents, rot, pos, conj)
    skm = [c @ np.linalg.inv(b) for c, b in zip(cur, bind)]
    P = np.c_[verts["p"], np.ones(len(verts))]
    w0 = verts["w"] / 32767.0
    out = np.zeros((len(verts), 3))
    for i, v in enumerate(P):
        a = (skm[verts["n0"][i]] @ v)[:3]
        b = (skm[min(verts["n1"][i], len(nodes) - 1)] @ v)[:3]
        out[i] = a * w0[i] + b * (1 - w0[i])
    return out


def main(argv):
    conj = "--conj" in argv
    argv = [a for a in argv if a != "--conj"]
    mt, at, name = int(argv[0]), int(argv[1]), argv[2]
    frame = int(argv[3]) if len(argv) > 3 and argv[3].isdigit() else 0
    out = argv[-1] if argv[-1].endswith(".png") else "preview_anim.png"
    nodes, verts = load_model(mt)
    _, anims = al.load_antr(read_pak(A)[at][1])
    a = next(x for x in anims if x.name == name)
    bind = np.array(verts["p"])
    panels = [("bind", bind), ("std", skin(nodes, verts, a.rot[frame], a.pos[frame], False)), ("conj", skin(nodes, verts, a.rot[frame], a.pos[frame], True))]
    H, Wp = 480, 480
    im = Image.new("RGB", (Wp * 3, H * 2), "black")
    px = im.load()
    allp = np.vstack([p for _, p in panels])
    sc = 0.9 * min(Wp, H) / max(np.ptp(allp[:, 0]), np.ptp(allp[:, 1]), np.ptp(allp[:, 2]))
    mid = (allp.min(0) + allp.max(0)) / 2
    for k, (_, P) in enumerate(panels):
        for row, ax in enumerate((0, 1)):   # side view (x) and front view (y)
            xs = ((P[:, ax] - mid[ax]) * sc + Wp / 2 + k * Wp).astype(int)
            ys = (H / 2 - (P[:, 2] - mid[2]) * sc + row * H).astype(int)
            ok = (xs >= 0) & (xs < Wp * 3) & (ys >= 0) & (ys < H * 2)
            for x, y in zip(xs[ok], ys[ok]):
                px[x, y] = (255, 255, 255)
    im.save(out)
    print("wrote", out)


if __name__ == "__main__":
    main(sys.argv[1:])
