#!/usr/bin/env python3
"""Export a BSP's OBJECT LIGHT GRID (bsp/<name>.dcl): the OpenCE per object lightmap sample, precomputed on a regular XY grid.

  python tools/assets/export_object_lights.py [--map a10] [--bsp a10a] [--cell 0.5] [--budget-kb 256] [--out DIR]

Why (docs/CAMPAIGN_PRESENTATION.md "Object lighting grid"): OpenCE lights every object from the lightmap UNDER it, not from a constant.
  objects/object_lights.c lights_prepare_for_object_static (:2574-2693) calls lights_distant_lighting_at_point (:2388-2572) for the object's bounding
  sphere centre and for 4 more points (centre +- 0.7071 radius on x and y, same z), and averages the five results (:2660-2691).
  lights_distant_lighting_at_point casts the ray (0, 0, -10) world units (lightmap_sample_raycast_down, :486) onto the structure
  (structures.c structure_test_vector :838-896: collision_test_vector, FRONT facing structure surfaces, then structure_render_surface_from_point_and_leaf
  :517-607 finds the render triangle and the barycentric s, t), and on a hit with a lightmap and an environment shader that has a base map it samples:
    lightmap colour    sample_lightmap (:591-627): the 3 lightmap vertex uvs shaded by (s, t), bitmap_2d_get_pixel(lightmap bitmap, uv, lod 1.0)
                        = mip 0, the NEAREST texel: x = rint(width * u - 0.5) & (width - 1) (bitmaps.c:1069-1230)
    diffuse colour     sample_diffuse_texture (:629-665): the base map at lod 0.3 = mip rint(0.7 * mipmap count) (a heavily averaged mip)
    surface normal     the 3 compressed vertex normals shaded by (s, t), normalized
    radiosity normal   the 3 lightmap vertex 'incident radiosity' vectors, each normalized (its length kept), shaded by (s, t), normalized
  build_distant_lights (:2323-2386) turns those into the render_lighting: ambient = lightmap * 0.4 + 0.03, distant light 0 = lightmap colour along
  -radiosity normal, distant light 1 = diffuse * brightness along the surface normal, reflection tint alpha = clamp(1.5 brightness + 0.25), rgb =
  clamp(3 diffuse + 0.5) * clamp(2 lightmap + 0.25).  A ray that misses (more than 10 wu above any floor) leaves the BSP's default lighting
  (structure_bsp->default_lighting when its ambient red is nonzero, else default_object_lighting, :469-482).

Dreamcast: the BSP vertices carry baked colour only (lightmap x LM_GAIN into r, g, b; no radiosity normal, no diffuse), so the sample cannot be taken
from them.  This tool does what OpenCE does per object ONCE per grid point: for every point of a regular XY grid it intersects the vertical line with
the BSP's front facing (upward) render triangles and stores, for every hit layer (floor, catwalk, deck above deck), the three inputs of
build_distant_lights in 12 bytes.  The runtime (src/objlight.c) picks the layer below the object, blends the 4 neighbouring columns and runs
build_distant_lights itself, then the same 5 point average as OpenCE.

File 'DCOL' version 1, little endian, byte addressed (no alignment needs):
  header 144 B   magic 'DCOL', version u32 = 1, flags u32 (bit 0: default lighting block valid), nx u16, ny u16, cell f32 (world units),
                 x0 f32, y0 f32 (world position of column 0, 0), z0 f32 (layer z base), layers u32, cells u32 (= nx * ny), 6 f32 bounds (x, y, z min / max),
                 then the BSP default lighting: ambient rgb, tint argb, light 0 rgb + dir, light 1 rgb + dir (19 f32, from the sbsp 'default ...'
                 fields; ambient red 0: the block is invalid and the runtime uses default_object_lighting, as OpenCE)
  row index      (ny + 1) x u32: the layer index at the start of every row (the last entry is the layer count)
  column index   nx * ny x u16: the column's first layer, relative to its row's start (row layers < 65536); a column ends where the next one
                 starts (the last of a row at the next row's start)
  layers         12 B each, highest z first inside a column (the ray goes down from the object):
                   z u16 (z0 + z / 64 world units), lightmap rgb u8 x3, diffuse rgb u8 x3, radiosity normal oct u8 x2, surface normal oct u8 x2
                 octahedral unit vectors (x, y signed bytes / 127, about 1 degree); a zero vector (no direction) is (-128, -128)
"""
import argparse
import json
import math
import struct
import sys
import time
from pathlib import Path

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parent))
import convert_bitmaps as cbm  # noqa: E402
import convert_bsp as cb  # noqa: E402
import halotags as ht  # noqa: E402

# ---- OpenCE constants (objects/object_lights.c) ----
AMBIENT_BASE = 0.03          # object_light_ambient_base :497
AMBIENT_SCALE = 0.4          # object_light_ambient_scale :498
SECONDARY_SCALE = 1.0        # object_light_secondary_scale :499
RAY_DOWN = 10.0              # lightmap_sample_raycast_down (0, 0, -10) :486
DIFFUSE_LOD = 0.3            # sample_diffuse_texture :661
CORNER = 0.70710678          # lights_prepare_for_object_static :2616-2626
# object_lights.c:471-484 default_object_lighting
DEFAULT_OBJECT_LIGHTING = dict(ambient=(0.2, 0.2, 0.2), tint=(0.5, 1.0, 1.0, 1.0),   # tint = alpha, red, green, blue
                               l0col=(1.0, 1.0, 1.0), l0dir=(-0.577, -0.577, -0.577), l1col=(0.4, 0.4, 0.5), l1dir=(0.0, 0.0, 1.0))
BRIGHT = np.array([0.299, 0.587, 0.114], np.float32)   # real_rgb_color_brightness (bitmap_utilities.c:2265)

MAGIC = b"DCOL"
VERSION = 1
HEADER = 144
LAYER = 12
Z_SCALE = 64.0
DEFAULT_CELL = 0.5
MERGE_Z = 0.15      # layers of a column closer than this below the layer above are dropped (build_grid)


def f32(x):
    return np.asarray(x, np.float32)


# ---------------------------------------------------------------- OpenCE decoding
def uncompress_vec(packed):
    """rasterizer_geometry.c:516-531 uncompress_int32_to_real_vector3d: 11 / 11 / 10 bit signed, component = (2 s + 1) / (2^bits - 1)."""
    p = np.asarray(packed).astype(np.int64)

    def sx(v, bits):
        m = 1 << (bits - 1)
        return (v ^ m) - m
    x, y, z = sx(p & 0x7FF, 11), sx((p >> 11) & 0x7FF, 11), sx((p >> 22) & 0x3FF, 10)
    return np.stack([(2 * x + 1) / 2047.0, (2 * y + 1) / 2047.0, (2 * z + 1) / 1023.0], -1).astype(np.float32)


def normalize_rows(v):
    """normalize3d on rows: (unit vectors, lengths); a zero row stays zero (real_math.c fast_normalize3d)."""
    length = np.sqrt((v.astype(np.float64) ** 2).sum(-1))
    safe = np.where(length > 0, length, 1.0)
    return (v / safe[..., None]).astype(np.float32), length.astype(np.float32)


def texel(img, u, v):
    """bitmaps.c:1069-1230 bitmap_2d_get_pixel, mip already chosen: x = rint(w u - 0.5) wrapped (power of two: & (w - 1))."""
    h, w = img.shape[:2]
    x = np.rint(f32(w) * f32(u) - f32(0.5)).astype(np.int64)
    y = np.rint(f32(h) * f32(v) - f32(0.5)).astype(np.int64)
    x = (x & (w - 1)) if w & (w - 1) == 0 else ((x % w) + w) % w
    y = (y & (h - 1)) if h & (h - 1) == 0 else ((y % h) + h) % h
    return img[y, x].astype(np.float32) / 255.0


def decode_lightmap(m, bd):
    """(h, w, 3) uint8 of a lightmap bitmap's base mip.  r5g6b5 as bitmaps.c:801-810 (v << 3 | v >> 2), anything else through convert_bitmaps.decode."""
    w, h, fmt, flags = bd["width"], bd["height"], bd["format"], bd["flags"]
    if fmt == "r5g6b5":
        data = m.bitmap_bytes(bd) if hasattr(m, "bitmap_bytes") else m.data[bd["pixel data offset"]:bd["pixel data offset"] + bd["pixel data size"]]
        px = cbm.morton_unswizzle(data, w, h, 2) if flags & 8 else np.frombuffer(data[:w * h * 2], np.uint8).reshape(h, w, 2)
        v = px[..., 0].astype(np.uint16) | (px[..., 1].astype(np.uint16) << 8)
        r, g, b = (v >> 11) & 31, (v >> 5) & 63, v & 31
        return np.stack([(r << 3) | (r >> 2), (g << 2) | (g >> 4), (b << 3) | (b >> 2)], -1).astype(np.uint8)
    img = cbm.decode(m, bd)
    return None if img is None else np.asarray(img.convert("RGB"), np.uint8)


def diffuse_mip(m, bd):
    """The base map at lod 0.3: mip index rint((1 - 0.3f) * mipmap count) (float32 as the C), RGB uint8.  The mip is a box filtered reduction of
    the base mip (HYPOTHESIS: the Xbox tool's mips are box filtered; the stored DXT mip is not decoded)."""
    img = cbm.decode(m, bd)
    if img is None:
        return None
    arr = np.asarray(img.convert("RGB"), np.uint8)
    count = int(bd["mipmap count"])
    k = int(np.rint((f32(1.0) - f32(DIFFUSE_LOD)) * f32(count))) if count > 0 else 0
    k = max(0, min(k, count))
    h, w = arr.shape[:2]
    for _ in range(k):
        nh, nw = max(1, h // 2), max(1, w // 2)
        a = arr[:nh * 2, :nw * 2].astype(np.float32) if h > 1 and w > 1 else arr.astype(np.float32)
        if h > 1 and w > 1:
            a = a.reshape(nh, 2, nw, 2, 3).mean((1, 3))
        elif h > 1:
            a = arr[:nh * 2].astype(np.float32).reshape(nh, 2, w, 3).mean(1)
        else:
            a = arr[:, :nw * 2].astype(np.float32).reshape(h, nw, 2, 3).mean(2)
        arr = np.clip(np.rint(a), 0, 255).astype(np.uint8)
        h, w = arr.shape[:2]
    return arr


# ---------------------------------------------------------------- geometry
class Geometry:
    """The render triangles OpenCE's lighting ray can hit: environment shader materials with a lightmap and a base map."""

    def __init__(self):
        self.p = np.zeros((0, 3, 3), np.float32)
        self.n = np.zeros((0, 3, 3), np.float32)       # compressed vertex normals (OpenCE decode)
        self.uvb = np.zeros((0, 3, 2), np.float32)     # base map uv
        self.uvl = np.zeros((0, 3, 2), np.float32)     # lightmap uv
        self.rad = np.zeros((0, 3, 3), np.float32)     # incident radiosity vectors (OpenCE decode, NOT normalized)
        self.lm_id = np.zeros(0, np.int32)
        self.diff_id = np.zeros(0, np.int32)
        self.up = np.zeros(0, np.float32)              # z of the unit geometric normal oriented along the vertex normals
        self.lm_images, self.diff_images = [], []
        self.default = None
        self.name = ""


def load_geometry(m, entry, name=""):
    n = cb.bsp_node(m, entry)
    surf = n["surfaces"]
    geo = Geometry()
    geo.name = name
    if not len(surf):
        return geo
    tri = np.frombuffer(m.data, dtype="<u2", count=len(surf) * 3, offset=surf[0].off).reshape(-1, 3).astype(np.int64)
    lm_bitmap = n["lightmaps bitmap"]
    lm_bds = lm_bitmap.tag.node["bitmap data"] if lm_bitmap and lm_bitmap.tag else []
    lm_cache, diff_cache = {}, {}
    parts = []
    for lm in n["lightmaps"]:
        bitmap_index = lm["bitmap"]
        if bitmap_index < 0 or bitmap_index >= len(lm_bds):
            continue   # lightmap->bitmap_index NONE: structure_test_vector reports no hit (structures.c:889-895)
        for mat in lm["materials"]:
            shader = mat["shader"]
            if not shader or not shader.tag or shader.cls != "senv":
                continue   # shader->base.type != _shader_type_environment: lights_distant_lighting_at_point returns FALSE (:2447-2449)
            base = shader.tag.node["base map"]
            cnt = mat["rendered vertices count"]
            raw = mat["compressed vertices"].bytes()
            if not (base and base.tag and cnt and len(raw) >= cnt * 40 and mat["surface count"]):
                continue
            if bitmap_index not in lm_cache:
                lm_cache[bitmap_index] = decode_lightmap(m, lm_bds[bitmap_index])
            bds = base.tag.node["bitmap data"]
            if not bds:
                continue
            perm = mat["shader permutation"] % len(bds)   # material->permutation_index % bitmap count (:2476-2478)
            key = (base.tag.index, perm)
            if key not in diff_cache:
                diff_cache[key] = diffuse_mip(m, bds[perm])
            if lm_cache[bitmap_index] is None or diff_cache[key] is None:
                continue
            rv = np.frombuffer(raw, dtype=np.dtype([("p", "<f4", 3), ("n", "<u4"), ("b", "<u4"), ("t", "<u4"), ("uv", "<f4", 2)]), count=cnt)
            lv = np.frombuffer(raw, dtype=np.dtype([("r", "<u4"), ("u", "<i2"), ("v", "<i2")]), count=cnt, offset=cnt * 32)
            vn = uncompress_vec(rv["n"])
            vr = uncompress_vec(lv["r"])
            vl = np.stack([(lv["u"].astype(np.float32) * 2.0 + 1.0) * (1.0 / 65535.0),     # rasterizer_geometry.c:486-492 lightmap texcoord
                           (lv["v"].astype(np.float32) * 2.0 + 1.0) * (1.0 / 65535.0)], -1)
            first, count = mat["surfaces"], mat["surface count"]
            t = tri[first:first + count]
            t = t[(t < cnt).all(1)]
            if not len(t):
                continue
            geo_n = vn[t]
            geo_p = rv["p"][t]
            gn = np.cross(geo_p[:, 1].astype(np.float64) - geo_p[:, 0], geo_p[:, 2].astype(np.float64) - geo_p[:, 0])
            along = (gn * geo_n.astype(np.float64).sum(1)).sum(1)
            gn = np.where((along < 0)[:, None], -gn, gn)
            length = np.sqrt((gn ** 2).sum(1))
            up = np.where(length > 0, gn[:, 2] / np.where(length > 0, length, 1.0), 0.0)
            lm_slot = list(lm_cache).index(bitmap_index)
            diff_slot = list(diff_cache).index(key)
            parts.append((geo_p, geo_n, rv["uv"][t], vl[t], vr[t], np.full(len(t), lm_slot, np.int32), np.full(len(t), diff_slot, np.int32), up.astype(np.float32)))
    geo.lm_images = [lm_cache[k] for k in lm_cache]
    geo.diff_images = [diff_cache[k] for k in diff_cache]
    if parts:
        geo.p, geo.n, geo.uvb, geo.uvl, geo.rad, geo.lm_id, geo.diff_id, geo.up = [np.concatenate(x) for x in zip(*parts)]
    amb = n["default ambient color"]
    geo.default = dict(
        valid=bool(amb[0] != 0.0),
        ambient=tuple(amb), tint=tuple(n["default reflection tint"]),
        l0col=tuple(n["default distant light 0 color"]), l0dir=tuple(n["default distant light 0 direction"]),
        l1col=tuple(n["default distant light 1 color"]), l1dir=tuple(n["default distant light 1 direction"]))
    return geo


# ---------------------------------------------------------------- sampling a hit (vectorized)
def shade_rows(a, s, t):
    """shade_scalar / shade_vector3d (object_lights.c:554-589): (v1 - v0) s + (v2 - v0) t + v0 on (N, 3, k) vertex data."""
    s = f32(s)[:, None]
    t = f32(t)[:, None]
    return ((a[:, 1] - a[:, 0]) * s + (a[:, 2] - a[:, 0]) * t + a[:, 0]).astype(np.float32)


def sample_hits(geo, tri, s, t):
    """The inputs of build_distant_lights at triangle `tri` barycentric (s, t) (weights of vertices 1 and 2): lightmap colour, diffuse colour, surface
    normal, radiosity normal (all float32, rows)."""
    tri = np.asarray(tri, np.int64)
    k = len(tri)
    lm = np.zeros((k, 3), np.float32)
    diff = np.zeros((k, 3), np.float32)
    uvl = shade_rows(geo.uvl[tri], s, t)
    uvb = shade_rows(geo.uvb[tri], s, t)
    for slot in np.unique(geo.lm_id[tri]) if k else []:
        sel = geo.lm_id[tri] == slot
        lm[sel] = texel(geo.lm_images[slot], uvl[sel, 0], uvl[sel, 1])
    for slot in np.unique(geo.diff_id[tri]) if k else []:
        sel = geo.diff_id[tri] == slot
        diff[sel] = texel(geo.diff_images[slot], uvb[sel, 0], uvb[sel, 1])
    snorm, _ = normalize_rows(shade_rows(geo.n[tri], s, t))
    rn, _ = normalize_rows(geo.rad[tri])                      # each vertex vector normalized (lengths: the shadow accuracy, unused here)
    rnorm, _ = normalize_rows(shade_rows(rn, s, t))
    return lm, diff, snorm, rnorm


def derive(lm, diff, rnorm, snorm, brighten=False):
    """build_distant_lights (object_lights.c:2361-2424) minus the shadow vector and colour (the port draws no object shadow from them).
    Returns dict of (N, k) float32 arrays."""
    lm = f32(lm)
    diff = f32(diff)
    brightness = lm[:, 0] * BRIGHT[0] + lm[:, 1] * BRIGHT[1] + lm[:, 2] * BRIGHT[2]
    out = dict(
        ambient=lm * f32(AMBIENT_SCALE) + f32(AMBIENT_BASE),
        l0col=lm.copy(), l0dir=-f32(rnorm),
        l1col=diff * f32(SECONDARY_SCALE) * brightness[:, None], l1dir=f32(snorm).copy())
    alpha = np.clip(brightness * f32(1.5) + f32(0.25), 0.0, 1.0)
    rgb = np.clip(diff * f32(3.0) + f32(0.5), 0.0, 1.0) * np.clip(lm * f32(2.0) + f32(0.25), 0.0, 1.0)
    if brighten:   # :2376-2383, _distant_lighting_brighten_bit
        out["ambient"] = brighten_rows(out["ambient"], 0.2)
        out["l0col"] = brighten_rows(out["l0col"], 0.3)
        out["l1col"] = brighten_rows(out["l1col"], 0.2)
        rgb = brighten_rows(rgb, 0.5)
        alpha = np.ones_like(alpha)
    out["tint"] = np.concatenate([alpha[:, None], rgb], 1).astype(np.float32)   # alpha, red, green, blue
    return out


def brighten_rows(c, fraction):
    """object_lights.c:1704-1726 brighten_real_rgb_color."""
    c = f32(c).copy()
    mx = c.max(1)
    scale = np.full(len(c), fraction + 1.0, np.float32)
    scaled = scale * mx
    with np.errstate(divide="ignore", invalid="ignore"):
        over = scaled > 1.0
        under = (~over) & (scaled < fraction)
        scale = np.where(over, 1.0 / mx, np.where(under, fraction / mx, scale))
    scale = np.where(np.isfinite(scale), scale, 1.0).astype(np.float32)
    return c * scale[:, None]


# ---------------------------------------------------------------- the ray (reference: brute force, scalar per point)
def ray_down_reference(geo, x, y, z):
    """structure_test_vector for (0, 0, -10) at (x, y, z) against the front facing render triangles: (tri, s, t, hit z) of the highest hit at or
    below z within RAY_DOWN, else None.  Brute force over every triangle, float64: the oracle the grid rasterizer is tested against."""
    p = geo.p.astype(np.float64)
    x0, y0 = p[:, 0, 0], p[:, 0, 1]
    d1x, d1y = p[:, 1, 0] - x0, p[:, 1, 1] - y0
    d2x, d2y = p[:, 2, 0] - x0, p[:, 2, 1] - y0
    det = d1x * d2y - d2x * d1y
    ok = (geo.up > 1e-4) & (np.abs(det) > 1e-12)
    safe = np.where(ok, det, 1.0)
    qx, qy = x - x0, y - y0
    s = (qx * d2y - d2x * qy) / safe
    t = (d1x * qy - qx * d1y) / safe
    eps = 1e-9
    inside = ok & (s >= -eps) & (t >= -eps) & (s + t <= 1 + eps)
    hz = p[:, 0, 2] + (p[:, 1, 2] - p[:, 0, 2]) * s + (p[:, 2, 2] - p[:, 0, 2]) * t
    inside &= (hz <= z + 1e-9) & (hz >= z - RAY_DOWN)
    if not inside.any():
        return None
    idx = np.nonzero(inside)[0]
    best = idx[np.argmax(hz[idx])]
    return int(best), float(np.clip(s[best], 0, 1)), float(np.clip(t[best], 0, 1)), float(hz[best])


def default_lighting(geo):
    d = geo.default
    if d and d["valid"]:
        return dict(ambient=d["ambient"], tint=d["tint"], l0col=d["l0col"], l0dir=d["l0dir"], l1col=d["l1col"], l1dir=d["l1dir"])
    return dict(DEFAULT_OBJECT_LIGHTING)


def lighting_at_point_reference(geo, p, brighten=False):
    """lights_distant_lighting_at_point (down ray only): (found, lighting dict of python floats)."""
    hit = ray_down_reference(geo, *p)
    if hit is None:
        return False, default_lighting(geo)
    tri, s, t, _ = hit
    lm, diff, snorm, rnorm = sample_hits(geo, [tri], [s], [t])
    d = derive(lm, diff, rnorm, snorm, brighten)
    return True, {k: tuple(float(v) for v in d[k][0]) for k in d}


def blend_rows(rows):
    """lights_prepare_for_object_static :2631-2691 average of the successful samples: colours / tint / ambient by the mean, directions by the mean
    renormalized (count > 1 only)."""
    count = len(rows)
    out = {}
    for key in ("ambient", "tint", "l0col", "l1col"):
        out[key] = tuple(float(sum(r[key][i] for r in rows) / count) for i in range(len(rows[0][key])))
    for key in ("l0dir", "l1dir"):
        v = np.array([sum(r[key][i] for r in rows) for i in range(3)], np.float64)
        if count > 1:
            length = np.linalg.norm(v)
            v = v / count
            v = v / np.linalg.norm(v) if np.linalg.norm(v) > 0 else v
        out[key] = tuple(float(c) for c in v)
    return out


def object_lighting_reference(geo, center, radius, brighten=False):
    """lights_prepare_for_object_static (:2574-2693) for an object whose bounding sphere is (center, radius): centre + 4 corner points, down rays."""
    pts = [center] + [(center[0] + (CORNER if c & 1 else -CORNER) * radius, center[1] + (CORNER if c & 2 else -CORNER) * radius, center[2]) for c in range(4)]
    rows = []
    last = None
    for pt in pts:
        ok, lt = lighting_at_point_reference(geo, pt, brighten)
        last = lt
        if ok:
            rows.append(lt)
    if not rows:
        return default_lighting(geo)
    return blend_rows(rows)


# ---------------------------------------------------------------- the grid (fast: rasterize the triangles onto the columns)
def floor_triangles(geo):
    return np.nonzero(geo.up > 1e-4)[0]


def empty_grid():
    """No layers: a one cell grid.  The file then carries only the BSP's default lighting block (objects get what OpenCE gives a ray that misses)."""
    z = np.zeros(0, np.float64)
    return dict(x0=0.0, y0=0.0, nx=1, ny=1, cell=1.0, col=np.zeros(0, np.int64), z=z, tri=np.zeros(0, np.int64), s=z, t=z)


def build_grid(geo, cell=DEFAULT_CELL):
    """Every (column, hit z, triangle, s, t) of the vertical lines through the grid points, as sorted arrays plus the grid frame."""
    tris = floor_triangles(geo)
    if not len(tris):
        return None
    p = geo.p[tris].astype(np.float64)
    lo = p[..., :2].reshape(-1, 2).min(0)
    hi = p[..., :2].reshape(-1, 2).max(0)
    x0 = math.floor(lo[0] / cell) * cell
    y0 = math.floor(lo[1] / cell) * cell
    nx = int(math.floor((hi[0] - x0) / cell)) + 2
    ny = int(math.floor((hi[1] - y0) / cell)) + 2
    if nx > 65535 or ny > 65535:
        raise ValueError("grid too large for u16 dimensions; use a coarser cell")
    cols, zs, tri_ids, ss, tt = [], [], [], [], []
    bmin = np.floor((p[..., :2].min(1) - [x0, y0]) / cell).astype(np.int64)
    bmax = np.ceil((p[..., :2].max(1) - [x0, y0]) / cell).astype(np.int64)
    bmin = np.maximum(bmin, 0)
    bmax = np.minimum(bmax, [nx - 1, ny - 1])
    for j, ti in enumerate(tris):
        ix = np.arange(bmin[j, 0], bmax[j, 0] + 1)
        iy = np.arange(bmin[j, 1], bmax[j, 1] + 1)
        if not len(ix) or not len(iy):
            continue
        gx = x0 + ix * cell
        gy = y0 + iy * cell
        px, py = np.meshgrid(gx, gy, indexing="xy")
        a = p[j]
        d1x, d1y = a[1, 0] - a[0, 0], a[1, 1] - a[0, 1]
        d2x, d2y = a[2, 0] - a[0, 0], a[2, 1] - a[0, 1]
        det = d1x * d2y - d2x * d1y
        if abs(det) < 1e-12:
            continue
        qx, qy = px - a[0, 0], py - a[0, 1]
        s = (qx * d2y - d2x * qy) / det
        t = (d1x * qy - qx * d1y) / det
        eps = 1e-9
        inside = (s >= -eps) & (t >= -eps) & (s + t <= 1 + eps)
        if not inside.any():
            continue
        gi, gj = np.nonzero(inside)
        s, t = np.clip(s[gi, gj], 0, 1), np.clip(t[gi, gj], 0, 1)
        cols.append((iy[gi] * nx + ix[gj]).astype(np.int64))
        zs.append(a[0, 2] + (a[1, 2] - a[0, 2]) * s + (a[2, 2] - a[0, 2]) * t)
        tri_ids.append(np.full(len(gi), ti, np.int64))
        ss.append(s)
        tt.append(t)
    if not cols:
        return None
    cols, zs, tri_ids, ss, tt = [np.concatenate(a) for a in (cols, zs, tri_ids, ss, tt)]
    order = np.lexsort((-zs, cols))     # by column, highest z first
    cols, zs, tri_ids, ss, tt = cols[order], zs[order], tri_ids[order], ss[order], tt[order]
    # Layers of one column closer than MERGE_Z below the layer above are dropped (shared edges, decals, rails on a floor): an object's centre is
    # never that close to a floor it stands on, so the upper layer is the one OpenCE's ray would find.  Greedy from the top of each column.
    keep = np.ones(len(cols), bool)
    last_col, last_z = -1, 0.0
    for i in range(len(cols)):
        if cols[i] == last_col and last_z - zs[i] < MERGE_Z:
            keep[i] = False
        else:
            last_col, last_z = cols[i], zs[i]
    return dict(x0=x0, y0=y0, nx=nx, ny=ny, cell=cell, col=cols[keep], z=zs[keep], tri=tri_ids[keep], s=ss[keep], t=tt[keep])


# ---------------------------------------------------------------- packing
def oct_encode(v):
    """Unit vectors (N, 3) -> (N, 2) int8 octahedral; a zero vector becomes (-128, -128), the sentinel for 'none'."""
    v = np.asarray(v, np.float64)
    length = np.abs(v).sum(1)
    zero = length < 1e-9
    p = v / np.where(zero, 1.0, length)[:, None]
    neg = p[:, 2] < 0
    px = np.where(neg, (1 - np.abs(p[:, 1])) * np.where(p[:, 0] >= 0, 1.0, -1.0), p[:, 0])
    py = np.where(neg, (1 - np.abs(p[:, 0])) * np.where(p[:, 1] >= 0, 1.0, -1.0), p[:, 1])
    out = np.stack([np.rint(px * 127), np.rint(py * 127)], 1).astype(np.int64)
    out = np.clip(out, -127, 127)
    out[zero] = -128
    return out.astype(np.int8)


def oct_decode(b):
    b = np.asarray(b, np.int8).astype(np.float64)
    zero = (b[:, 0] == -128) & (b[:, 1] == -128)
    x, y = b[:, 0] / 127.0, b[:, 1] / 127.0
    z = 1 - np.abs(x) - np.abs(y)
    neg = z < 0
    nx = np.where(neg, (1 - np.abs(y)) * np.where(x >= 0, 1.0, -1.0), x)
    ny = np.where(neg, (1 - np.abs(x)) * np.where(y >= 0, 1.0, -1.0), y)
    v = np.stack([nx, ny, z], 1)
    length = np.linalg.norm(v, axis=1)
    v = v / np.where(length > 0, length, 1.0)[:, None]
    v[zero] = 0
    return v


def pack_dcl(geo, grid):
    """The DCOL file bytes of a grid from build_grid."""
    cell_count = grid["nx"] * grid["ny"]
    tri = grid["tri"]
    lm, diff, snorm, rnorm = sample_hits(geo, tri, grid["s"], grid["t"])
    z0 = float(geo.p[floor_triangles(geo)][..., 2].min()) if len(tri) else 0.0
    zq = np.rint((grid["z"] - z0) * Z_SCALE)
    if len(zq) and (zq.min() < 0 or zq.max() > 65535):
        raise ValueError("layer z range does not fit u16 at 1/64 wu")
    records = np.zeros((len(tri), LAYER), np.uint8)
    records[:, 0] = zq.astype(np.uint32) & 0xFF
    records[:, 1] = zq.astype(np.uint32) >> 8
    records[:, 2:5] = np.clip(np.rint(lm * 255), 0, 255)
    records[:, 5:8] = np.clip(np.rint(diff * 255), 0, 255)
    records[:, 8:10] = oct_encode(rnorm).view(np.uint8)
    records[:, 10:12] = oct_encode(snorm).view(np.uint8)
    counts = np.bincount(grid["col"], minlength=cell_count)
    first = np.zeros(cell_count + 1, np.int64)
    np.cumsum(counts, out=first[1:])
    row_base = first[::grid["nx"]]                       # layer index at the start of every row (and the total at index ny)
    if (np.diff(row_base) > 0xFFFF).any():
        raise ValueError("a row holds more than 65535 layers: use a coarser cell")
    cell_off = (first[:-1] - np.repeat(row_base[:-1], grid["nx"])).astype("<u2")   # first layer of each cell, relative to its row
    d = geo.default
    block = list(d["ambient"]) + list(d["tint"]) + list(d["l0col"]) + list(d["l0dir"]) + list(d["l1col"]) + list(d["l1dir"])
    pts = geo.p[floor_triangles(geo)]
    bounds = [float(pts[..., 0].min()), float(pts[..., 0].max()), float(pts[..., 1].min()), float(pts[..., 1].max()),
              float(pts[..., 2].min()), float(pts[..., 2].max())] if len(pts) and len(tri) else [0.0] * 6
    head = bytearray(MAGIC)
    head += struct.pack("<IIHHf", VERSION, 1 if d["valid"] else 0, grid["nx"], grid["ny"], grid["cell"])
    head += struct.pack("<3fII6f", grid["x0"], grid["y0"], z0, len(tri), cell_count, *bounds)
    head += struct.pack("<19f", *block)
    if len(head) > HEADER:
        raise AssertionError("header overflow")
    head += bytes(HEADER - len(head))
    return bytes(head) + row_base.astype("<u4").tobytes() + cell_off.tobytes() + records.tobytes()


def parse_dcl(data):
    """Read a DCOL file (the oracle for src/objlight.c).  Raises ValueError on any inconsistency."""
    if len(data) < HEADER or data[:4] != MAGIC:
        raise ValueError("bad DCOL header")
    version, flags, nx, ny, cell = struct.unpack_from("<IIHHf", data, 4)
    x0, y0, z0, layers, cells = struct.unpack_from("<3fII", data, 20)
    bounds = struct.unpack_from("<6f", data, 40)
    block = struct.unpack_from("<19f", data, 64)
    if version != VERSION or not nx or not ny or cells != nx * ny or not (cell > 0) or not math.isfinite(cell):
        raise ValueError("bad DCOL grid")
    if len(data) != HEADER + (ny + 1) * 4 + cells * 2 + layers * LAYER:
        raise ValueError("bad DCOL size")
    row_base = np.frombuffer(data, "<u4", ny + 1, HEADER).astype(np.int64)
    if row_base[0] != 0 or row_base[-1] != layers or (np.diff(row_base) < 0).any():
        raise ValueError("bad DCOL row index")
    off = np.frombuffer(data, "<u2", cells, HEADER + (ny + 1) * 4).astype(np.int64).reshape(ny, nx)
    row_total = np.diff(row_base)
    ends = np.concatenate([off[:, 1:], row_total[:, None]], 1)
    if (off[:, 0] != 0).any() or (ends < off).any() or (ends > row_total[:, None]).any():
        raise ValueError("bad DCOL column index")
    rec = np.frombuffer(data, np.uint8, layers * LAYER, HEADER + (ny + 1) * 4 + cells * 2).reshape(layers, LAYER)
    first = (row_base[:-1, None] + off).reshape(-1)      # first layer of every cell
    last = (row_base[:-1, None] + ends).reshape(-1)
    return dict(flags=flags, nx=nx, ny=ny, cell=cell, x0=x0, y0=y0, z0=z0, layers=layers, bounds=bounds, block=block, first=first, last=last, rec=rec)


def unpack_layers(g, idx):
    """Layer records -> (z, lm, diff, rnorm, snorm) of the given layer indices."""
    r = g["rec"][idx]
    z = g["z0"] + (r[:, 0].astype(np.uint32) | (r[:, 1].astype(np.uint32) << 8)) / Z_SCALE
    return (z, r[:, 2:5].astype(np.float32) / 255.0, r[:, 5:8].astype(np.float32) / 255.0,
            oct_decode(r[:, 8:10].copy().view(np.int8)), oct_decode(r[:, 10:12].copy().view(np.int8)))


# ---------------------------------------------------------------- the runtime query, in python (the oracle for objlight.c)
STEP_Z = 0.5          # a neighbouring column joins the blend only when its layer is within this of the reference layer (stairs, not floors above floors)
Z_EPS = 1.0 / 64.0    # a layer within this above the object's z still counts as under it (the 1/64 wu quantisation of z)


def grid_default(g):
    if g["flags"] & 1:
        b = g["block"]
        return dict(ambient=tuple(b[0:3]), tint=tuple(b[3:7]), l0col=tuple(b[7:10]), l0dir=tuple(b[10:13]), l1col=tuple(b[13:16]), l1dir=tuple(b[16:19]))
    return dict(DEFAULT_OBJECT_LIGHTING)


def grid_point(g, p, brighten=False):
    """The python twin of objlight_point: (found, lighting) for a world point; bilinear over the 4 neighbouring columns' layer below p."""
    fx, fy = (p[0] - g["x0"]) / g["cell"], (p[1] - g["y0"]) / g["cell"]
    ix, iy = math.floor(fx), math.floor(fy)
    ax, ay = fx - ix, fy - iy
    cands = []   # (weight, layer z, layer index)
    for dy in (0, 1):
        for dx in (0, 1):
            cx, cy = ix + dx, iy + dy
            if not (0 <= cx < g["nx"] and 0 <= cy < g["ny"]):
                continue
            w = (ax if dx else 1 - ax) * (ay if dy else 1 - ay)
            col = cy * g["nx"] + cx
            lo, hi = int(g["first"][col]), int(g["last"][col])
            if lo == hi:
                continue
            zs, *_ = unpack_layers(g, np.arange(lo, hi))
            ok = np.nonzero((zs <= p[2] + Z_EPS) & (zs >= p[2] - RAY_DOWN - Z_EPS))[0]
            if len(ok):
                cands.append((w, float(zs[ok[0]]), lo + int(ok[0])))   # layers are stored highest first
    if not cands:
        return False, grid_default(g)
    ref = max(cands, key=lambda c: c[0])
    use = [c for c in cands if abs(c[1] - ref[1]) <= STEP_Z]
    total = sum(c[0] for c in use)
    idx = np.array([c[2] for c in use])
    _, lm, diff, rnorm, snorm = unpack_layers(g, idx)
    d = derive(lm, diff, rnorm, snorm, brighten)
    w = np.array([c[0] for c in use]) / total if total > 0 else np.full(len(use), 1.0 / len(use))
    out = {}
    for key in ("ambient", "tint", "l0col", "l1col"):
        out[key] = tuple(float(v) for v in (d[key] * w[:, None]).sum(0))
    for key in ("l0dir", "l1dir"):
        v = (d[key].astype(np.float64) * w[:, None]).sum(0)
        n = np.linalg.norm(v)
        out[key] = tuple(float(c) for c in (v / n if n > 0 else v))
    return True, out


def grid_object(g, center, radius, brighten=False):
    """The python twin of objlight_object: lights_prepare_for_object_static on the grid."""
    pts = [center] + [(center[0] + (CORNER if c & 1 else -CORNER) * radius, center[1] + (CORNER if c & 2 else -CORNER) * radius, center[2]) for c in range(4)]
    rows = []
    for pt in pts:
        ok, lt = grid_point(g, pt, brighten)
        if ok:
            rows.append(lt)
    return blend_rows(rows) if rows else grid_default(g)


# ---------------------------------------------------------------- driver
CELL_LADDER = (0.5, 0.75, 1.0, 1.5, 2.0, 3.0, 4.0, 6.0)   # world units; the finest that fits the byte budget is used (--budget-kb), 0.5 wu = 5 ft
DEFAULT_BUDGET = 256 * 1024
# BSPs that get the default lighting block only: a10_space is the Pillar of Autumn's hull seen from open space (objects hundreds of world units off
# any floor, no actor with a visor; 183 KB of grid at 2 wu would buy nothing).  OpenCE would light a ship near the hull from its lightmap: not kept.
NO_GRID = {"a10_space"}


def file_size(grid):
    """pack_dcl's byte count for a grid, without packing it."""
    return HEADER + (grid["ny"] + 1) * 4 + grid["nx"] * grid["ny"] * 2 + len(grid["col"]) * LAYER


def export_bsp(m, entry, name, cell=None, budget=DEFAULT_BUDGET, geo=None):
    """(dcl bytes or None, stats dict) of one BSP.  cell None: the finest of CELL_LADDER whose file fits `budget` bytes (a row of 65536+ layers also
    steps to a coarser cell); a BSP that fits at no cell (a landscape kilometres across) or is in NO_GRID gets the default lighting block only
    (stats['over_budget'] = the smallest size seen); a given cell is used as is."""
    t0 = time.time()
    geo = geo or load_geometry(m, entry, name)
    tris = int(len(floor_triangles(geo)))

    def header_only(**extra):
        blob = pack_dcl(geo, empty_grid())
        return blob, dict(name=name, cell=0.0, nx=1, ny=1, cells=1, occupied=0, layers=0, bytes=len(blob), seconds=round(time.time() - t0, 1), triangles=tris, **extra)

    if not tris:   # no lightmapped floor (an unlit BSP): OpenCE's ray finds nothing and the BSP's default lighting (when it has one) is what objects get
        return header_only() if geo.default and geo.default["valid"] else (None, dict(name=name, layers=0, bytes=0))
    if name in NO_GRID:
        return header_only()
    smallest = None
    for cell_try in ([cell] if cell else CELL_LADDER):
        grid = build_grid(geo, cell_try)
        if grid is None:
            return None, dict(name=name, layers=0, bytes=0)
        size = file_size(grid)
        smallest = size if smallest is None else min(smallest, size)
        if cell is None and budget and size > budget:
            continue
        try:
            blob = pack_dcl(geo, grid)
        except ValueError:
            if cell:
                raise
            continue
        occupied = int(len(np.unique(grid["col"])))
        return blob, dict(name=name, cell=cell_try, nx=grid["nx"], ny=grid["ny"], cells=grid["nx"] * grid["ny"], occupied=occupied, layers=len(grid["col"]),
                          bytes=len(blob), seconds=round(time.time() - t0, 1), triangles=tris)
    return header_only(over_budget=smallest)


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--map", default="a10")
    ap.add_argument("--bsp", help="one BSP (short name); default all of the map")
    ap.add_argument("--cell", type=float, help="grid cell size in world units (default: the finest of 0.5 .. 6 that fits --budget-kb per BSP)")
    ap.add_argument("--budget-kb", type=float, default=DEFAULT_BUDGET / 1024, help="largest .dcl per BSP when --cell is not given")
    ap.add_argument("--out", help="output folder (default assets_build/<map>/bsp)")
    args = ap.parse_args(argv)
    out = Path(args.out) if args.out else ht.ROOT / "assets_build" / args.map / "bsp"
    out.mkdir(parents=True, exist_ok=True)
    m = ht.load_map(args.map)
    scn = m.find("scnr")[0].node
    report = {}
    total = 0
    for entry in scn["structure bsps"]:
        short = entry["structure bsp"].path.split("\\")[-1]
        if args.bsp and short != args.bsp:
            continue
        if not cb.bsp_node(m, entry)["surfaces"]:
            print(f"{short:12} no surfaces: skipped")
            continue
        blob, stats = export_bsp(m, entry, short, args.cell, int(args.budget_kb * 1024))
        path = out / f"{short}.dcl"
        if blob is None:
            path.unlink(missing_ok=True)
            print(f"{short:12} no lit floor: no object light grid")
            continue
        path.write_bytes(blob)
        if stats.get("over_budget"):
            print(f"{short:12} no grid fits {args.budget_kb:g} KB (the coarsest, {CELL_LADDER[-1]:g} wu, needs {stats['over_budget'] / 1024:.0f} KB): default lighting block only")
            report[short] = stats
            total += len(blob)
            continue
        report[short] = stats
        total += len(blob)
        print(f"{short:12} grid {stats['nx']}x{stats['ny']} cell {stats['cell']:g}  columns {stats['occupied']:6} layers {stats['layers']:6}  "
              f"{len(blob) / 1024:7.1f} KB  {stats['seconds']}s")
    print(f"total {total / 1024:.1f} KB")
    (out / "object_lights.json").write_text(json.dumps(report, indent=1))


if __name__ == "__main__":
    main()
