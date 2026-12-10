#!/usr/bin/env python3
"""Halo 2 sky -> gallery_h2sky.bin, the DREAMCAST MAGIC viewer's backdrop behind the Halo 2 Master Chief.

  python tools/assets/export_h2_sky.py [--output assets_build/menu] [--sky <sky tag>] [--map 03a_oldmombasa.map] [--preview out.png]

Default: the New Mombasa city sky of Old Mombasa's third BSP (sky 'scenarios\\skies\\solo\\earthcity\\bsp3', render model
'scenarios\\skies\\solo\\earthcity\\earthcity'): the cloud dome, the low cloud layer, the space tether, the city core skyline and the
bridge. Maps come from the maintainer's own Halo 2 disc (h2map.require_maps names the extract commands): 03a_oldmombasa.map, plus shared.map /
single_player_shared.map for any raw that lives there.

Output (little endian), the layout of the port's title scene.bin parts:
  char[4] "DCSK", u32 version 1, u32 texture_count (<= 8), u32 part_count (<= 16)
  per texture: u32 w, u32 h, u32 format (0 ARGB4444, 1 RGB565), w*h u16 texels, row-major, NOT twiddled
  per part:    u32 texture, u32 blend (0 opaque, 1 additive ONE/ONE, 3 alpha), u32 vertex_count, u32 index_count,
               vertex_count x float {x, y, z, u, v}, index_count x u16 (triangle list)
Positions are the sky model's own (Halo 2 axes, z up) scaled so the farthest vertex is 1.0; the viewer draws them at the camera, rotation
only. Parts are in draw order: dome, ground cap, low clouds, then the far-to-near alpha cards.

Layouts (no change to h2map.py; the new readers are here):
  sky tag ('sky '): +0x00 render model reference (tag group 'mode', datum at +0x04). XboxChaos Assembly Plugins/Halo2/sky.xml; read off the
                    data: every 03a sky's +0x04 datum resolves to a 'mode' tag.
  shad postprocess definition (h2map.shader_bitmaps reads its +0x04 block): element 0x7C, +0x00 template datum ('stem'), +0x04 bitmaps
                    (element 0x0C, datum first), +0x0C pixel constants (u32 ARGB), +0x14 vertex constants (float x4). Read off the data:
                    the vertex constants are two rows per bitmap, u' = r0.x u + r0.y v + r0.w, v' = r1.x u + r1.y v + r1.w (clouds_low:
                    ec_clouds 5 x 5, its mask 1 x 1; ec_sky_tether_tile: the tether 1 x 4 against its gradient; lightning_c: u offset 0.863).
Shader templates (the cache keeps the template name, not its combiner; the bake below is a stated approximation, not the game's maths):
  sky_one_alpha_env     the one non-default bitmap, alpha blended (the default additive cube / multiplicative / additive maps add nothing).
  sky_two_alpha_clouds  bitmap 0 x bitmap 1 (rgb and alpha) at their own uv transforms, baked into one texture. Scale 1: the tether tile's
                        gradient is pure white rgb with the fade in alpha, so white must be neutral. Opaque when the product has no alpha
                        (the dome: y8 detail x colour map; the ground cap).
  sky_two_add_clouds    the lightning flashes: animated in game (scrolling offsets, script flashes); a still frame would show a bolt stuck in
                        the sky, so they are dropped.

OpenCE has no Halo 2 anything: an asset source for the user-requested DREAMCAST MAGIC gallery, never gameplay behaviour.
"""
from __future__ import annotations

import argparse
import os
import struct
import sys
from pathlib import Path

import numpy as np

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
sys.path.insert(0, str(HERE))
import h2map  # noqa: E402

MAP = "03a_oldmombasa.map"
SKY = "scenarios\\skies\\solo\\earthcity\\bsp3"
OUT_NAME = "gallery_h2sky.bin"
MAGIC, VERSION = b"DCSK", 1
FMT_ARGB4444, FMT_RGB565 = 0, 1
BLEND_OPAQUE, BLEND_ADD, BLEND_ALPHA = 0, 1, 3
MAX_TEXTURES, MAX_PARTS, MAX_VERTS, MAX_INDICES = 8, 16, 20000, 60000
TEXTURE_BUDGET = 1536 * 1024   # bytes of texels, all textures
MAX_SIZE, MIN_SIZE = 512, 8
DROP_TEMPLATES = ("sky_two_add_clouds",)   # animated lightning (file comment)


# ------------------------------------------------------------------------------------------------ tag readers
def sky_model(mp: h2map.H2Map, sky: str) -> str:
    """sky tag -> its render model name (+0x04 datum, file comment)."""
    name = mp.ref_name(mp.u32(mp.tag_offset("sky ", sky) + 4))
    if not name:
        raise h2map.H2Error(f"{sky}: no render model")
    return name


def shader_layers(mp: h2map.H2Map, shader: str) -> dict:
    """shad -> dict(template, layers=[(bitmap name, 2x4 uv transform)]) from its first postprocess definition (layout in the file comment)."""
    o = mp.tag_offset("shad", shader)
    n, e = mp.block(o, 0x20)
    if not n:
        raise h2map.H2Error(f"{shader}: no postprocess definition")
    template = mp.ref_name(mp.u32(e)).split("\\")[-1]
    bn, bo = mp.block(e, 0x04)
    vn, vo = mp.block(e, 0x14)
    rows = [struct.unpack_from("<4f", mp.m, vo + 16 * j) for j in range(vn)]
    layers = []
    for j in range(bn):
        name = mp.ref_name(mp.u32(bo + 0x0C * j))
        xf = np.array(rows[2 * j:2 * j + 2], np.float64) if 2 * j + 1 < len(rows) else np.array([[1, 0, 0, 0], [0, 1, 0, 0]], np.float64)
        layers.append((name, xf))
    return dict(template=template, layers=layers)


# ------------------------------------------------------------------------------------------------ baking
def sample(img: np.ndarray, u: np.ndarray, v: np.ndarray) -> np.ndarray:
    """Bilinear, wrapped. img (h, w, 4) float 0..1; u, v any shape -> (..., 4)."""
    h, w = img.shape[:2]
    x, y = u * w - 0.5, v * h - 0.5
    x0, y0 = np.floor(x).astype(np.int64), np.floor(y).astype(np.int64)
    fx, fy = (x - x0)[..., None], (y - y0)[..., None]
    x0, y0, x1, y1 = x0 % w, y0 % h, (x0 + 1) % w, (y0 + 1) % h
    return ((img[y0, x0] * (1 - fx) + img[y0, x1] * fx) * (1 - fy) + (img[y1, x0] * (1 - fx) + img[y1, x1] * fx) * fy)


def pow2_size(n: float) -> int:
    """Nearest power of two (log scale) to n texels, MIN_SIZE..MAX_SIZE."""
    return int(np.clip(2 ** np.round(np.log2(max(n, 1.0))), MIN_SIZE, MAX_SIZE))


class Bitmaps:
    def __init__(self, mp):
        self.mp, self.cache = mp, {}

    def get(self, name):
        if name not in self.cache:
            self.cache[name] = np.asarray(self.mp.bitmap(name).convert("RGBA"), np.float64) / 255.0
        return self.cache[name]


def plan_part(bm: Bitmaps, shader: dict, uv0, uv1):
    """-> (layers used, size w h) for a part whose mesh uvs span uv0..uv1. Size = the finest layer's texels over that span, pow2, <= 512."""
    tpl = shader["template"]
    if tpl.startswith("sky_one"):
        layers = [l for l in shader["layers"] if not l[0].startswith("shaders\\default_bitmaps")][:1]
    else:
        layers = shader["layers"][:2]
    span = np.maximum(np.asarray(uv1) - np.asarray(uv0), 1e-6)
    w = h = MIN_SIZE
    for name, xf in layers:
        img = bm.get(name)
        su = abs(xf[0, 0]) * span[0] + abs(xf[0, 1]) * span[1]
        sv = abs(xf[1, 0]) * span[0] + abs(xf[1, 1]) * span[1]
        w, h = max(w, pow2_size(img.shape[1] * su)), max(h, pow2_size(img.shape[0] * sv))
    return layers, w, h


def bake(bm: Bitmaps, layers, w, h, uv0, uv1) -> np.ndarray:
    """The product of the layers over the mesh uv span uv0..uv1 -> (h, w, 4) float. Row 0 = v at uv0 (the bitmap's own top row)."""
    u = uv0[0] + (np.arange(w) + 0.5) / w * (uv1[0] - uv0[0])
    v = uv0[1] + (np.arange(h) + 0.5) / h * (uv1[1] - uv0[1])
    U, V = np.meshgrid(u, v)
    out = np.ones((h, w, 4))
    for name, xf in layers:
        lu = xf[0, 0] * U + xf[0, 1] * V + xf[0, 3]
        lv = xf[1, 0] * U + xf[1, 1] * V + xf[1, 3]
        out *= sample(bm.get(name), lu, lv)
    return np.clip(out, 0.0, 1.0)


def resize(img: np.ndarray, w: int, h: int) -> np.ndarray:
    from PIL import Image
    if img.shape[1] == w and img.shape[0] == h:
        return img
    chans = [np.asarray(Image.fromarray(img[..., c].astype(np.float32), "F").resize((w, h), Image.BOX), np.float64) for c in range(4)]
    return np.stack(chans, -1)


def pack(img: np.ndarray, fmt: int) -> bytes:
    """(h, w, 4) float -> u16 texels LE: ARGB4444 truncated as tools/extract-menu-graphics.py argb4444(); RGB565 (r>>3)<<11 | (g>>2)<<5 | b>>3."""
    c = np.clip(np.rint(img * 255.0), 0, 255).astype(np.uint16)
    r, g, b, a = c[..., 0], c[..., 1], c[..., 2], c[..., 3]
    if fmt == FMT_ARGB4444:
        t = ((a >> 4) << 12) | ((r >> 4) << 8) | ((g >> 4) << 4) | (b >> 4)
    else:
        t = ((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3)
    return t.astype("<u2").tobytes()


# ------------------------------------------------------------------------------------------------ export
def collect(mp: h2map.H2Map, sky: str, log=print) -> list:
    """-> parts in draw order: dict(name, blend, positions (n,3), uvs (n,2) in 0..1 of the baked texture, indices, image (h,w,4), fmt)."""
    model = sky_model(mp, sky)
    rm = mp.render_model(model)
    log(f"sky {sky} -> mode {model}: {len(rm['sections'])} sections, {len(rm['materials'])} shaders")
    bm = Bitmaps(mp)
    parts = []
    for k, shader_name in enumerate(rm["materials"]):
        short = shader_name.split("\\")[-1]
        shader = shader_layers(mp, shader_name)
        tris = [(si, sec["triangles"][sec["materials"] == k]) for si, sec in enumerate(rm["sections"]) if (sec["materials"] == k).any()]
        if not tris:
            continue
        if shader["template"] in DROP_TEMPLATES:
            log(f"  drop {short} [{shader['template']}]: {sum(len(t) for _, t in tris)} tris (animated lightning)")
            continue
        pos, uvs, idx = [], [], []
        for si, t in tris:
            sec = rm["sections"][si]
            used, remap = np.unique(t, return_inverse=True)
            idx.append(remap.reshape(-1, 3) + sum(len(p) for p in pos))
            pos.append(sec["positions"][used])
            uvs.append(sec["uvs"][used])
        pos, uvs, idx = np.concatenate(pos), np.concatenate(uvs), np.concatenate(idx)
        uv0, uv1 = uvs.min(0), uvs.max(0)
        uv0, uv1 = np.where(uv1 - uv0 < 1e-6, uv0 - 0.5, uv0), np.where(uv1 - uv0 < 1e-6, uv0 + 0.5, uv1)
        layers, w, h = plan_part(bm, shader, uv0, uv1)
        img = bake(bm, layers, w, h, uv0, uv1)
        opaque = img[..., 3].min() >= 250 / 255.0
        blend = BLEND_OPAQUE if opaque else (BLEND_ADD if "_add_" in shader["template"] else BLEND_ALPHA)
        parts.append(dict(name=short, template=shader["template"], layers=[l[0].split("\\")[-1] for l in layers], blend=blend,
                          positions=pos, uvs=(uvs - uv0) / (uv1 - uv0), indices=idx.reshape(-1).astype(np.int64), image=img,
                          fmt=FMT_RGB565 if opaque else FMT_ARGB4444, radius=float(np.linalg.norm(pos, axis=1).mean()), section=tris[0][0]))
    # Draw order: opaque first (dome, ground), then the section order of the model, far before near inside one section.
    parts.sort(key=lambda p: (p["blend"] != BLEND_OPAQUE, -len(p["indices"]) if p["blend"] == BLEND_OPAQUE else 0, p["section"], -p["radius"]))
    return parts


def fit_budget(parts, log=print):
    """Halve the largest texture (the longer side) until all texels fit TEXTURE_BUDGET."""
    def total():
        return sum(p["image"].shape[0] * p["image"].shape[1] * 2 for p in parts)
    while total() > TEXTURE_BUDGET:
        p = max(parts, key=lambda q: q["image"].shape[0] * q["image"].shape[1])
        h, w = p["image"].shape[:2]
        nw, nh = (w // 2, h) if w >= h else (w, h // 2)
        log(f"  budget: {p['name']} {w}x{h} -> {nw}x{nh}")
        p["image"] = resize(p["image"], nw, nh)
    return total()


def write(parts, path: Path):
    scale = 1.0 / max(float(np.linalg.norm(p["positions"], axis=1).max()) for p in parts)
    if len(parts) > MAX_PARTS or len(parts) > MAX_TEXTURES:
        raise SystemExit(f"{len(parts)} parts: over the format limits")
    out = bytearray(MAGIC + struct.pack("<3I", VERSION, len(parts), len(parts)))
    for p in parts:
        h, w = p["image"].shape[:2]
        out += struct.pack("<3I", w, h, p["fmt"]) + pack(p["image"], p["fmt"])
    for i, p in enumerate(parts):
        nv, ni = len(p["positions"]), len(p["indices"])
        if nv > MAX_VERTS or ni > MAX_INDICES or ni % 3:
            raise SystemExit(f"{p['name']}: {nv} verts / {ni} indices over the format limits")
        out += struct.pack("<4I", i, p["blend"], nv, ni)
        vert = np.concatenate([p["positions"] * scale, p["uvs"]], 1).astype("<f4")
        out += vert.tobytes() + p["indices"].astype("<u2").tobytes()
    tmp = path.with_name(path.name + ".tmp")
    tmp.write_bytes(bytes(out))
    os.replace(tmp, path)
    return len(out), scale


# ------------------------------------------------------------------------------------------------ preview
def preview(parts, path: Path, yaw_deg=0.0, pitch_deg=8.0, width=640, height=480, hfov_deg=90.0):
    """Rough software render from the origin (the viewer's camera), packed-texel colours, painter's order = draw order."""
    from PIL import Image
    yaw, pitch = np.radians(yaw_deg), np.radians(pitch_deg)
    fwd = np.array([np.cos(pitch) * np.cos(yaw), np.cos(pitch) * np.sin(yaw), np.sin(pitch)])
    left = np.array([-np.sin(yaw), np.cos(yaw), 0.0])
    up = np.cross(fwd, left)
    f = (width / 2) / np.tan(np.radians(hfov_deg) / 2)
    frame = np.zeros((height, width, 3))
    py, px = np.mgrid[0:height, 0:width] + 0.5
    for p in parts:
        tex = unpack(pack(p["image"], p["fmt"]), p["image"].shape[1], p["image"].shape[0], p["fmt"])
        P = p["positions"]
        cam = np.stack([P @ fwd, P @ left, P @ up], 1)
        for tri in p["indices"].reshape(-1, 3):
            for (va, ta), (vb, tb), (vc, tc) in clip_near(cam[tri], p["uvs"][tri]):
                raster(frame, tex, p["blend"], np.array([va, vb, vc]), np.array([ta, tb, tc]), f, px, py, width, height)
    Image.fromarray(np.clip(np.rint(frame * 255), 0, 255).astype(np.uint8), "RGB").save(path)


def clip_near(v, t, near=1e-3):
    """Triangle (camera space x forward) clipped against x > near (Sutherland-Hodgman) -> fan of triangles [(pos, uv) x 3]."""
    poly = []
    for i in range(3):
        a, b, ta, tb = v[i], v[(i + 1) % 3], t[i], t[(i + 1) % 3]
        if a[0] > near:
            poly.append((a, ta))
        if (a[0] > near) != (b[0] > near):
            s = (near - a[0]) / (b[0] - a[0])
            poly.append((a + s * (b - a), ta + s * (tb - ta)))
    return [(poly[0], poly[k], poly[k + 1]) for k in range(1, len(poly) - 1)]


def raster(frame, tex, blend, cam, uvs, f, px, py, width, height):
    """One camera-space triangle (cam: 3 x [forward, left, up]; uvs 3 x 2) into frame, perspective-correct uv, nearest texel."""
    z = cam[:, 0]
    sx = width / 2 - f * cam[:, 1] / z
    sy = height / 2 - f * cam[:, 2] / z
    x0, x1 = int(max(0, np.floor(sx.min()))), int(min(width, np.ceil(sx.max())))
    y0, y1 = int(max(0, np.floor(sy.min()))), int(min(height, np.ceil(sy.max())))
    if x0 >= x1 or y0 >= y1:
        return
    X, Y = px[y0:y1, x0:x1], py[y0:y1, x0:x1]
    d = (sx[1] - sx[0]) * (sy[2] - sy[0]) - (sx[2] - sx[0]) * (sy[1] - sy[0])
    if abs(d) < 1e-9:
        return
    w1 = ((X - sx[0]) * (sy[2] - sy[0]) - (sx[2] - sx[0]) * (Y - sy[0])) / d
    w2 = ((sx[1] - sx[0]) * (Y - sy[0]) - (X - sx[0]) * (sy[1] - sy[0])) / d
    w0 = 1 - w1 - w2
    inside = (w0 >= 0) & (w1 >= 0) & (w2 >= 0)
    if not inside.any():
        return
    iz = w0 / z[0] + w1 / z[1] + w2 / z[2]
    uv = (w0[..., None] * uvs[0] / z[0] + w1[..., None] * uvs[1] / z[1] + w2[..., None] * uvs[2] / z[2]) / iz[..., None]
    th, tw = tex.shape[:2]
    col = tex[(np.floor(uv[..., 1] * th).astype(int)) % th, (np.floor(uv[..., 0] * tw).astype(int)) % tw]
    dst = frame[y0:y1, x0:x1]
    if blend == BLEND_OPAQUE:
        new = col[..., :3]
    elif blend == BLEND_ADD:
        new = np.minimum(dst + col[..., :3], 1.0)
    else:
        al = col[..., 3:4]
        new = dst * (1 - al) + col[..., :3] * al
    dst[inside] = new[inside]


def unpack(data: bytes, w: int, h: int, fmt: int) -> np.ndarray:
    t = np.frombuffer(data, "<u2").reshape(h, w).astype(np.int64)
    if fmt == FMT_ARGB4444:
        c = np.stack([(t >> 8) & 15, (t >> 4) & 15, t & 15, (t >> 12) & 15], -1) / 15.0
    else:
        c = np.stack([((t >> 11) & 31) / 31.0, ((t >> 5) & 63) / 63.0, (t & 31) / 31.0, np.ones_like(t, np.float64)], -1)
    return c


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--output", default=str(ROOT / "assets_build" / "menu"))
    ap.add_argument("--map", default=MAP)
    ap.add_argument("--sky", default=SKY)
    ap.add_argument("--preview", help="also write a rough software render (png)")
    ap.add_argument("--yaw", type=float, default=0.0, help="preview yaw, degrees from +x toward +y")
    ap.add_argument("--pitch", type=float, default=8.0, help="preview pitch, degrees up")
    a = ap.parse_args(argv)
    maps = h2map.require_maps(a.map)
    mp = h2map.H2Map(maps[a.map])
    parts = collect(mp, a.sky)
    total_tex = fit_budget(parts)
    out_dir = Path(a.output)
    out_dir.mkdir(parents=True, exist_ok=True)
    size, scale = write(parts, out_dir / OUT_NAME)
    for i, p in enumerate(parts):
        h, w = p["image"].shape[:2]
        print(f"  part {i} {p['name']:24s} [{p['template']}] {'+'.join(p['layers'])}: tex {w}x{h} "
              f"{'ARGB4444' if p['fmt'] == FMT_ARGB4444 else 'RGB565'} blend {p['blend']} verts {len(p['positions'])} tris {len(p['indices']) // 3}")
    print(f"{out_dir / OUT_NAME}: {size} bytes ({total_tex} texture bytes), position scale {scale:.6f}")
    if a.preview:
        preview(parts, Path(a.preview), a.yaw, a.pitch)
        print(f"preview {a.preview}")


if __name__ == "__main__":
    main()
