#!/usr/bin/env python3
"""Chief visor reflection: the OpenCE shader_model cube map reflection, baked for the PowerVR (docs/CAMPAIGN_PRESENTATION.md "Chief visor reflection").

  python tools/assets/env_reflect.py report [--map a10] [--side 128]     face convention evidence + oracle error numbers (read only)
  python tools/assets/env_reflect.py upgrade [--map a10] [--quick]       tessellation / pole / map size / minification / armor numbers (read only, minutes)

What OpenCE does (the model pass of a soso shader with a reflection cube map):
  vertex program 9 (rasterizer_xbox_vertex_shaders_data.inc table offset 0x0918, 45 instructions, decoded with port/linux/src/nv2a_vsh.c):
      r10 = world position, r11 = world normal, r2 = E = c[-92].xyz (camera position, w = 2.0) - r10, r0 = r11 * c[12].w
      oT3 = R = 2 (N.E) N - E            (WORLD space, not normalised: the cube lookup does not care about the length)
      oD1 = clamp(cos * (perpendicular - parallel) + parallel)   with cos = dot(N, E / |E|)   (c[15] = perp - parallel, c[16] = parallel)
  pixel shader (rasterizer_xbox_models.c set_environment_shader_pixel_shader, texture modes 2D 2D 2D CUBEMAP):
      T3 = cube(oT3) * V1.rgb;  R1.a = multipurpose.RED * V1.alpha;  colour = base * detail * V0 + T3 * R1.a
  rasterizer_xbox_models.c:1748-1800: V1 rgb = tint colour * lighting.reflection_tint.rgb, V1 alpha = reflection_fraction * brightness *
      lighting.reflection_tint.alpha (the same lerp by cos for both).
  The cube data is native Xbox texture memory (xbox_texture_cache.c; port/linux/src/xbox_textures.c:760-766): face-major in D3D face order
  +X -X +Y -Y +Z -Z, every face padded to D3DTEXTURE_CUBEFACE_ALIGNMENT 128 bytes, mip chain per face, and the port samples it with the raw
  oT3 through the standard cube map table (nv2a_psh.c:391 _mode_cubemap -> texture(samplerCube, xT3.xyz)).

Dreamcast: the PVR has no cube map, so the 6 faces are baked into ONE 2D sphere map of the WORLD direction (the cube is looked up by the
world R). Mapping (pole -Z, Halo's world is z up): for a direction d of length L,
      u = 0.5 + 0.5 x / sqrt(2 L (L + z)),   v = 0.5 + 0.5 y / sqrt(2 L (L + z))      (OpenGL GL_SPHERE_MAP with the axes turned so +Z is the centre)
  inverse (unit s = 2 (uv - 0.5), |s| <= 1):  d = (2 s.x sqrt(1 - |s|^2), 2 s.y sqrt(1 - |s|^2), 1 - 2 |s|^2)
Why this one: it is one square texture (the bitmap pipeline already handles those), seamless everywhere except the single direction -Z
(straight down, the rarest reflection of a visor), needs no wrap-around fix up of a triangle's uv (a lat-long map does), no per triangle
split (dual paraboloid / octahedral do), and costs one inverse square root per vertex. |R| = |E| for a unit normal, so L is the eye distance
that the fresnel term needs anyway."""
import math
import os
import struct
import sys
from collections import namedtuple
from pathlib import Path

import numpy as np
from PIL import Image

sys.path.insert(0, str(Path(__file__).resolve().parent))

SPHERE_SIDE = 128
FACE_NAMES = ("+X", "-X", "+Y", "-Y", "+Z", "-Z")   # D3DCUBEMAP_FACE_* order = the order of the faces in Xbox texture memory
CUBEFACE_ALIGNMENT = 128                              # D3DTEXTURE_CUBEFACE_ALIGNMENT (port/include/xdk/xdk_d3d8.h:201)

# Shaders that get the reflection pass. Visor: the maintainer's first request. Armor (upgrade 2026-10-19, FIDELITY and cutscenes only, ENV_LEVEL_FULL): the same
# soso recipe, cube(R) x tint x brightness x the multipurpose RED mask, a per vertex mask over the 1134 triangle torso (rms against the texture in the docs).
# min_level: the lowest quality level that draws it (src/env_levels.h); tess: the part also gets the tessellated alternatives; full_detail: the part is exempt
# from the model's triangle budget (convert_models.py FULL_DETAIL_MODELS); models: only these model paths get the pass (None: any model that uses the shader).
# The armor shader is also on the a10 cryotube's baked Chief (a cinematic-only part of 1105 vertices in each of the eight tubes of the cryo room): a second
# pass over 8 x 1105 vertices would spend the list for a figure behind glass, so only the hero model reflects (Dreamcast vertex budget, docs).
EnvSpec = namedtuple("EnvSpec", "min_level tess full_detail models")
VISOR = "characters\\cyborg\\shaders\\visor"
ARMOR = "characters\\cyborg\\shaders\\armor"
ENV_SPECS = {VISOR: EnvSpec(1, True, True, None), ARMOR: EnvSpec(3, False, False, ("characters\\cyborg\\cyborg",))}
ENV_SHADERS = tuple(ENV_SPECS)
VEHICLE_ENV_SPEC = EnvSpec(3, False, False, None)   # FULL only: vehicles use their stored mesh, no hero tessellation
# Enemies (2026-10-19): OpenCE gives the Covenant soso shaders a cube reflection too (elite: brightness 1, falloff 10 / cutoff 12 wu;
# grunt 0.5-1; jackal 0.2-0.4; each masked per pixel by the multipurpose map RED). Dreamcast: never the reflection pass; min level 4 (src/env_levels.h
# ENV_LEVEL_SHEEN) marks a record the runtime only uses for the chrome matcap pass (level.c draw_matcap_part, src/matcap.h: the record's tints, Fresnel
# and cutoff, the per vertex mask, times the sphere map's mean colour), on the near mesh only (the mask is baked on the near mesh only, as for every record).
SHEEN_MODELS = ("characters\\elite\\elite", "characters\\grunt\\grunt", "characters\\jackal\\jackal", "characters\\hunter\\hunter")
SHEEN_ENV_SPEC = EnvSpec(4, False, False, SHEEN_MODELS)


def sheen_env_source(shader, model_path):
    """An enemy model's soso cube reflection for the sheen (SHEEN_MODELS), or None (no readable cube, or no brightness)."""
    if model_path not in SHEEN_MODELS:
        return None
    src = reflection_cube_source(shader, "soso")
    if not src:
        return None
    n = src[0]
    if float(n["perpendicular brightness"]) <= 0.0 and float(n["parallel brightness"]) <= 0.0:
        return None
    return src
TESS_LEVELS = (1,)   # midpoint subdivisions of the visor part stored as alternatives: 4x triangles, level 2 of env_levels.h. The 16x one (subdivision 2, level 3) is
# no longer baked (2026-12-07, F-VISOR-4X-CAP: the visor caps at 4x everywhere, cutscenes too): its slot (part bytes 34..35) is written 0


class EnvError(ValueError):
    pass


# ---- cube map data ----

def _mip_bytes(w, h, fmt):
    if fmt == "dxt1":
        return max(1, (max(w, 1) + 3) // 4) * max(1, (max(h, 1) + 3) // 4) * 8
    if fmt in ("x8r8g8b8", "a8r8g8b8"):
        return max(w, 1) * max(h, 1) * 4
    if fmt == "r5g6b5":   # glass only (glass_env_source): b30's `cube map forerunner interiors`
        return max(w, 1) * max(h, 1) * 2
    raise EnvError(f"cube format {fmt} is not supported")


def face_stride(width, mipmap_count, fmt="dxt1"):
    """Bytes of one cube face with its mip chain, padded to the cube face alignment (xgpu_texture_face_size, xbox_textures.c:205-210)."""
    size = sum(_mip_bytes(max(1, width >> k), max(1, width >> k), fmt) for k in range(mipmap_count + 1))
    return (size + CUBEFACE_ALIGNMENT - 1) & ~(CUBEFACE_ALIGNMENT - 1)


def read_cube(m, bd):
    """bitmap data element of a cube map tag -> float32 (6, h, w, 3) base mip faces in D3D face order, 0..1."""
    if bd["type"] != "cube map":
        raise EnvError("not a cube map")
    w, h, fmt = bd["width"], bd["height"], bd["format"]
    if w != h:
        raise EnvError("non square cube faces")
    stride = face_stride(w, bd["mipmap count"], fmt)
    data = m.bitmap_bytes(bd) if hasattr(m, "bitmap_bytes") else m.data[bd["pixel data offset"]:bd["pixel data offset"] + bd["pixel data size"]]
    if getattr(m, "is_pc", False) and stride * 6 != bd["pixel data size"]:
        # Halo PC stores cubemap faces without Xbox 128 B alignment padding (either packed per-face or mip-major).
        base_sz = _mip_bytes(w, h, fmt)
        if base_sz * 6 <= len(data) and bd["pixel data size"] % 6 == 0:
            raw_stride = bd["pixel data size"] // 6
            # Check mip-major vs face-major: compute tight mip chain sum.
            tight = sum(_mip_bytes(max(1, w >> ml), max(1, h >> ml), fmt) for ml in range(max(1, bd["mipmap count"])))
            if tight == raw_stride:
                stride = raw_stride
            else:
                stride = base_sz
        else:
            raise EnvError(f"cube data {bd['pixel data size']} B is not 6 faces of {stride} B")
    elif stride * 6 != bd["pixel data size"]:
        raise EnvError(f"cube data {bd['pixel data size']} B is not 6 faces of {stride} B")
    faces = []
    for f in range(6):
        raw = data[f * stride:f * stride + _mip_bytes(w, h, fmt)]
        if fmt == "dxt1":
            img = Image.frombytes("RGBA", (w, h), raw, "bcn", (1, "DXT1"))
            rgb = np.asarray(img)[..., :3]
        elif fmt == "r5g6b5":
            from convert_bitmaps import morton_unswizzle
            px = morton_unswizzle(raw, w, h, 2) if bd["flags"] & 8 else np.frombuffer(raw, np.uint8).reshape(h, w, 2)
            v = px[..., 0].astype(np.uint32) | px[..., 1].astype(np.uint32) << 8
            rgb = np.stack([(v >> 11 & 31) * 255 // 31, (v >> 5 & 63) * 255 // 63, (v & 31) * 255 // 31], -1).astype(np.uint8)
        else:
            # Xbox stores this cube's base face in swizzled BGRA. Reuse the bitmap decoder's Morton routine lazily: importing
            # it at module load would cycle because convert_bitmaps imports this sphere baker.
            from convert_bitmaps import morton_unswizzle
            px = morton_unswizzle(raw, w, h, 4) if bd["flags"] & 8 else np.frombuffer(raw, np.uint8).reshape(h, w, 4)
            rgb = px[..., [2, 1, 0]]
        faces.append(rgb.astype(np.float32) / 255.0)
    return np.stack(faces)


# ---- the cube map lookup (OpenGL / Direct3D face selection table, the one the NV2A implements) ----

def face_select(d):
    """d (N,3) -> face index (N), s (N), t (N) in 0..1 (t runs down the stored rows).  OpenGL 4.6 table 8.19 / D3D8 cube map."""
    d = np.asarray(d, np.float64)
    x, y, z = d[:, 0], d[:, 1], d[:, 2]
    ax, ay, az = np.abs(x), np.abs(y), np.abs(z)
    face = np.empty(len(d), np.int64)
    sc = np.empty(len(d))
    tc = np.empty(len(d))
    ma = np.empty(len(d))
    xm = (ax >= ay) & (ax >= az)
    ym = ~xm & (ay >= az)
    zm = ~xm & ~ym
    for sel, pos_face, pos_sc, pos_tc, neg_sc, neg_tc, comp, major in (
            (xm, 0, -z, -y, z, -y, x, 0), (ym, 2, x, z, x, -z, y, 1), (zm, 4, x, -y, -x, -y, z, 2)):
        pos = sel & (comp >= 0)
        neg = sel & (comp < 0)
        face[pos] = pos_face
        face[neg] = pos_face + 1
        sc[pos], tc[pos] = pos_sc[pos], pos_tc[pos]
        sc[neg], tc[neg] = neg_sc[neg], neg_tc[neg]
        ma[sel] = np.abs(comp[sel])
    ma = np.maximum(ma, 1e-30)
    return face, 0.5 * (sc / ma + 1.0), 0.5 * (tc / ma + 1.0)


def sample_faces(faces, face, s, t):
    """Bilinear inside one face (the lookup does not filter across edges, like Direct3D 8 hardware)."""
    n = faces.shape[1]
    fx = np.clip(s * n - 0.5, 0.0, n - 1.0)
    fy = np.clip(t * n - 0.5, 0.0, n - 1.0)
    x0, y0 = np.floor(fx).astype(int), np.floor(fy).astype(int)
    x1, y1 = np.minimum(x0 + 1, n - 1), np.minimum(y0 + 1, n - 1)
    ax, ay = (fx - x0)[:, None], (fy - y0)[:, None]
    c = lambda xx, yy: faces[face, yy, xx]  # noqa: E731
    return (c(x0, y0) * (1 - ax) * (1 - ay) + c(x1, y0) * ax * (1 - ay) + c(x0, y1) * (1 - ax) * ay + c(x1, y1) * ax * ay)


def cube_sample(faces, d):
    face, s, t = face_select(d)
    return sample_faces(faces, face, s, t)


# ---- the sphere map ----

def sphere_uv(d):
    """world direction(s) (N,3), any length -> (u, v) (N,2).  Mirrors src/env_reflect.h env_sphere_uv."""
    d = np.asarray(d, np.float64)
    length = np.linalg.norm(d, axis=1)
    k = 0.5 / np.sqrt(np.maximum(2.0 * length * (length + d[:, 2]), 1e-12))
    return np.stack([0.5 + d[:, 0] * k, 0.5 + d[:, 1] * k], -1)


POLE_START, POLE_RANGE = 0.97, 0.17   # src/env_reflect.h ENV_POLE_START / ENV_POLE_SLOPE: port departure, the reflection fades out over the -Z cap
# the fade of each mesh (env_reflect.h ENV_POLE_START_TESS1/2, env_shade_pole): index 0 the part itself (base visor, armor), 1 / 2 the tessellated alternatives
POLE_PARAMS = ((0.97, 0.17), (0.99, 0.05), (0.995, 0.03))


def pole_fade(d):
    """world direction(s) (N,3), any length -> (N,) weight: 0 at d.z/|d| = -0.97, 1 from -0.80 (env_reflect.h env_vertex).  The per vertex sphere uv
    of two vertices on opposite sides of the -Z rim interpolates through the bright +Z centre; the cap is the cube's dark -Z face."""
    d = np.asarray(d, np.float64)
    return np.clip((d[:, 2] / np.linalg.norm(d, axis=1) + POLE_START) / POLE_RANGE, 0.0, 1.0)


def sphere_dir(uv):
    """(u, v) (N,2) -> unit direction (N,3); outside the unit circle the rim (the -Z pole) is used."""
    s = 2.0 * (np.asarray(uv, np.float64) - 0.5)
    r2 = np.minimum((s ** 2).sum(1), 1.0)
    k = 2.0 * np.sqrt(1.0 - r2)
    return np.stack([s[:, 0] * k, s[:, 1] * k, 1.0 - 2.0 * r2], -1)


def bake_sphere(faces, side=SPHERE_SIDE):
    """6 cube faces -> uint8 (side, side, 3) sphere map, texel centres.  The corners outside the circle repeat the rim (bilinear taps)."""
    ij = (np.arange(side) + 0.5) / side
    uu, vv = np.meshgrid(ij, ij)
    uv = np.stack([uu.reshape(-1), vv.reshape(-1)], -1)
    rgb = cube_sample(faces, sphere_dir(uv))
    return np.clip(np.rint(rgb * 255.0), 0, 255).astype(np.uint8).reshape(side, side, 3)


def sphere_sample(tex, uv):
    """Bilinear lookup of a sphere map with clamped edges, float 0..1 rgb (what the PVR does with bilinear filter and uv clamp)."""
    n = tex.shape[0]
    uv = np.clip(np.asarray(uv, np.float64), 0.0, 1.0)
    fx = np.clip(uv[:, 0] * n - 0.5, 0.0, n - 1.0)
    fy = np.clip(uv[:, 1] * n - 0.5, 0.0, n - 1.0)
    x0, y0 = np.floor(fx).astype(int), np.floor(fy).astype(int)
    x1, y1 = np.minimum(x0 + 1, n - 1), np.minimum(y0 + 1, n - 1)
    ax, ay = (fx - x0)[:, None], (fy - y0)[:, None]
    f = tex.astype(np.float64) / 255.0
    return f[y0, x0] * (1 - ax) * (1 - ay) + f[y0, x1] * ax * (1 - ay) + f[y1, x0] * (1 - ax) * ay + f[y1, x1] * ax * ay


# ---- vertex program 9 ----

def vertex_program_9(pos, normal, world_rows, camera, c12w, perp, para):
    """The reflection vertex program (instructions 10-23 and 34-44 of the decoded program 9), for N vertices.
    pos, normal (N,3) model space; world_rows (3,4) the world matrix (c[a0+60..62]: rows x y z + translation); camera (3,) world position
    (c[-92].xyz; w = 2.0); c12w the normal scale (c[12].w, 1 for a unit normal and unscaled object); perp, para (4,) rgba after the
    shader's brightness / tint / lighting multiplication (c[15] = perp - para, c[16] = para).  -> oT3 (N,3), oD1 (N,4) clamped like xD1."""
    pos = np.asarray(pos, np.float64)
    r10 = pos @ world_rows[:, :3].T + world_rows[:, 3]                     # instructions 10-12: world position
    r11 = np.asarray(normal, np.float64) @ world_rows[:, :3].T             # 13-15: world normal (rotation rows only)
    r2 = np.asarray(camera, np.float64) - r10                              # 16: E
    r0 = r11 * c12w                                                        # 17
    r3x = (r2 * r0).sum(1)                                                 # 18: N.E
    oT3 = (r3x[:, None] * r0) * 2.0 - r2                                   # 20, 21 (c[4].w = 2.0), 23: R = 2 (N.E) N - E
    inv = 1.0 / np.sqrt(np.maximum((r2 * r2).sum(1), 1e-30))               # 37, 39
    cos = ((r2 * inv[:, None]) * r0).sum(1)                                # 41, 42
    perp, para = np.asarray(perp, np.float64), np.asarray(para, np.float64)
    oD1 = np.clip(cos[:, None] * (perp - para) + para, 0.0, 1.0)           # 43, 44, then xD1 = clamp(oD1)
    return oT3, oD1, cos


# ---- evidence: which face convention fits the data ----

# the 12 edges of the cube as pairs of (axis, sign): sample points on the edge, nudged one texel into each of the two faces
def _edge_pairs():
    pairs = []
    for a in range(3):
        for b in range(a + 1, 3):
            for sa in (1, -1):
                for sb in (1, -1):
                    pairs.append((a, sa, b, sb))
    return pairs


def seam_error(faces, convention=None, samples=64):
    """Mean |colour difference| across the 12 cube edges: points one texel to each side of an edge, looked up through `convention`
    (a function (faces, d) -> rgb; default cube_sample).  Continuous environment -> small; a wrong face order or orientation -> large."""
    lookup = convention or cube_sample
    n = faces.shape[1]
    eps = 1.0 / n
    errs = []
    t = np.linspace(-0.9, 0.9, samples)
    for a, sa, b, sb in _edge_pairs():
        c = 3 - a - b
        pa, pb = np.zeros((samples, 3)), np.zeros((samples, 3))
        for p in (pa, pb):
            p[:, c] = t
        pa[:, a], pa[:, b] = sa, sb * (1 - eps)     # inside the face of axis a (its component is the larger one)
        pb[:, a], pb[:, b] = sa * (1 - eps), sb     # inside the face of axis b
        errs.append(np.abs(lookup(faces, pa) - lookup(faces, pb)).mean())
    return float(np.mean(errs)), float(np.max(errs))


def variant_lookup(order=None, flip_s=False, flip_t=False, swap=False, mirror_z=False):
    """A hypothetical convention: faces stored in a different order (order[k] = the logical face stored at data index k), per face
    flips / transpose of the image, or a left handed z."""
    def lookup(faces, d):
        d = np.asarray(d, np.float64).copy()
        if mirror_z:
            d[:, 2] = -d[:, 2]
        face, s, t = face_select(d)
        if swap:
            s, t = t, s
        if flip_s:
            s = 1.0 - s
        if flip_t:
            t = 1.0 - t
        if order is not None:
            inv = np.empty(6, np.int64)
            inv[list(order)] = np.arange(6)
            face = inv[face]
        return sample_faces(faces, face, s, t)
    return lookup


def convention_report(faces):
    """seam error of the D3D convention against the alternatives a careless reading could pick (and a shuffled face baseline)."""
    rng = np.random.default_rng(7)
    rows = [("D3D order +X -X +Y -Y +Z -Z, GL table (the port, used here)", variant_lookup()),
            ("Halo bitmap order +X +Y -X -Y +Z -Z (face_mapping_table index)", variant_lookup(order=(0, 2, 1, 3, 4, 5))),
            ("D3D order, t flipped", variant_lookup(flip_t=True)),
            ("D3D order, s flipped", variant_lookup(flip_s=True)),
            ("D3D order, s and t transposed", variant_lookup(swap=True)),
            ("D3D order, z mirrored (left handed)", variant_lookup(mirror_z=True))]
    out = [(name, *seam_error(faces, fn)) for name, fn in rows]
    shuffled = [seam_error(faces, variant_lookup(order=tuple(rng.permutation(6))))[0] for _ in range(24)]
    out.append(("24 random face orders (mean / min)", float(np.mean(shuffled)), float(np.min(shuffled))))
    return out


def sphere_oracle_error(faces, side=SPHERE_SIDE, n=20000, seed=3):
    """The sphere map against the direct cube lookup at random directions: (rms, p99, max) of the rgb error in 0..255 units,
    over every direction and over the directions with z > -0.9 (all but the pole cap)."""
    rng = np.random.default_rng(seed)
    d = rng.normal(size=(n, 3))
    d /= np.linalg.norm(d, axis=1)[:, None]
    tex = bake_sphere(faces, side)
    ref = cube_sample(faces, d) * 255.0
    got = sphere_sample(tex, sphere_uv(d)) * 255.0
    err = np.abs(got - ref).max(1)
    cap = d[:, 2] > -0.9
    return {"rms": float(np.sqrt((err ** 2).mean())), "p99": float(np.percentile(err, 99)), "max": float(err.max()),
            "rms_no_pole": float(np.sqrt((err[cap] ** 2).mean())), "p99_no_pole": float(np.percentile(err[cap], 99)),
            "max_no_pole": float(err[cap].max()), "mean_signal": float((ref.mean()))}


# ---- the per vertex mask ----

def blur(img, sigma):
    if sigma <= 0:
        return img.astype(np.float64)
    radius = int(math.ceil(sigma * 3))
    k = np.exp(-0.5 * (np.arange(-radius, radius + 1) / sigma) ** 2)
    k /= k.sum()
    f = img.astype(np.float64)
    f = np.apply_along_axis(lambda row: np.convolve(np.pad(row, radius, mode="wrap"), k, "valid"), 1, f)
    return np.apply_along_axis(lambda col: np.convolve(np.pad(col, radius, mode="wrap"), k, "valid"), 0, f)


def sample_wrap(img, u, v):
    """bilinear, wrap addressing, texel centres; u, v in texture units"""
    h, w = img.shape
    fx, fy = u * w - 0.5, v * h - 0.5
    x0, y0 = np.floor(fx).astype(int), np.floor(fy).astype(int)
    ax, ay = fx - x0, fy - y0
    g = lambda x, y: img[y % h, x % w]  # noqa: E731
    return g(x0, y0) * (1 - ax) * (1 - ay) + g(x0 + 1, y0) * ax * (1 - ay) + g(x0, y0 + 1) * (1 - ax) * ay + g(x0 + 1, y0 + 1) * ax * ay


def vertex_mask_bytes(red, uv, sigma):
    """The reflection mask (multipurpose RED, uint8 image) at vertex uv (N,2) in texture units, low passed, -> uint8 (N): the model vertex pad byte.
    The PowerVR has no second texture, so the mask a pixel has in OpenCE (R1.a = RED * V1.alpha) is interpolated from its vertices."""
    m = sample_wrap(blur(red, sigma), uv[:, 0], uv[:, 1])
    return np.clip(np.rint(m), 0, 255).astype(np.uint8)


def triangle_texels(uv, tris, red, size=512):
    """Every (triangle, texel) pair the triangles cover in uv space: (corner indices (K,3), barycentric weights (K,3), the RED value (K)).
    A texel under two triangles (the visor folds over itself in uv space) counts twice, as both are drawn."""
    yy, xx = np.mgrid[0:size, 0:size]
    px, py = (xx + 0.5) / size, (yy + 0.5) / size
    truth = red.astype(np.float64)
    if truth.shape != (size, size):   # not size x size (a 512 x 256 mask indexed its width past 256): resampled to the grid
        truth = np.asarray(Image.fromarray(red).resize((size, size), Image.BILINEAR)).astype(np.float64)
    corners, weights, values = [], [], []
    uv = np.asarray(uv, np.float64)
    for a, b, c in np.asarray(tris).reshape(-1, 3):
        (ax, ay), (bx, by), (cx, cy) = uv[a], uv[b], uv[c]
        det = (by - cy) * (ax - cx) + (cx - bx) * (ay - cy)
        if abs(det) < 1e-14:
            continue
        x0, x1 = int(max(0, math.floor(min(ax, bx, cx) * size))), int(min(size - 1, math.ceil(max(ax, bx, cx) * size)))
        y0, y1 = int(max(0, math.floor(min(ay, by, cy) * size))), int(min(size - 1, math.ceil(max(ay, by, cy) * size)))
        sx, sy = px[y0:y1 + 1, x0:x1 + 1], py[y0:y1 + 1, x0:x1 + 1]
        l1 = ((by - cy) * (sx - cx) + (cx - bx) * (sy - cy)) / det
        l2 = ((cy - ay) * (sx - cx) + (ax - cx) * (sy - cy)) / det
        l3 = 1 - l1 - l2
        ys, xs = np.nonzero((l1 >= -1e-9) & (l2 >= -1e-9) & (l3 >= -1e-9))
        if not len(ys):
            continue
        corners.append(np.tile([a, b, c], (len(ys), 1)))
        weights.append(np.stack([l1[ys, xs], l2[ys, xs], l3[ys, xs]], 1))
        values.append(truth[y0 + ys, x0 + xs])
    if not corners:
        return np.zeros((0, 3), np.int64), np.zeros((0, 3)), np.zeros(0)
    return np.concatenate(corners).astype(np.int64), np.concatenate(weights), np.concatenate(values)


_NB = None   # None: not tried; False: no numba; else the jitted normal operator


def _nb_kernel():
    """Optional numba (no fastmath: no FMA contraction, IEEE order kept) adjoint(forward(x) - rhs); None without numba or with DC_BAKE_NUMBA=0."""
    global _NB
    if _NB is None:
        _NB = False
        import os
        if os.environ.get("DC_BAKE_NUMBA", "1") != "0":
            try:
                import numba
            except ImportError:
                numba = None
            if numba is not None:
                @numba.njit(cache=True, fastmath=False)
                def normal_op(c0, c1, c2, w0, w1, w2, x, rhs, n):
                    b0 = np.zeros(n)
                    b1 = np.zeros(n)
                    b2 = np.zeros(n)
                    for i in range(len(c0)):
                        r = ((w0[i] * x[c0[i]] + w1[i] * x[c1[i]]) + w2[i] * x[c2[i]]) - rhs[i]
                        b0[c0[i]] += w0[i] * r
                        b1[c1[i]] += w1[i] * r
                        b2[c2[i]] += w2[i] * r
                    for j in range(n):
                        b0[j] = (b0[j] + b1[j]) + b2[j]
                    return b0
                _NB = normal_op
    return _NB or None


_FIT_MEMO = {}   # input digest -> result: a model step fits the same part many times over (tiers, low tier, cc copies; a30: 114 of 263 calls)


def fit_vertex_mask(red, uv, tris, iterations=600, ridge=0.05, size=512):
    """Memoised _fit_vertex_mask (a pure function of its inputs: the same bytes in give the same bytes out)."""
    import hashlib
    h = hashlib.sha256(repr((iterations, ridge, size)).encode())
    for a in (np.asarray(red), np.asarray(uv, np.float64), np.asarray(tris)):
        a = np.ascontiguousarray(a)
        h.update(repr((a.dtype.str, a.shape)).encode())
        h.update(a.tobytes())
    key = h.digest()
    if key not in _FIT_MEMO:
        _FIT_MEMO[key] = _fit_vertex_mask(red, uv, tris, iterations, ridge, size)
    return _FIT_MEMO[key].copy()


def _fit_vertex_mask(red, uv, tris, iterations=600, ridge=0.05, size=512):
    """The vertex bytes that make the interpolated mask closest (least squares) to the texture's RED over the triangles, bounded to 0..255
    (accelerated projected gradient on the sparse system, so a 1700 triangle part and a 1200 triangle torso solve alike).  Better than sampling the
    texture at the vertex: the mask has sharp bands the mesh cannot follow.  A tiny ridge toward the sampled value keeps a vertex that few texels
    see (a sliver) from running away."""
    uv = np.asarray(uv, np.float64)
    n = len(uv)
    sampled = sample_wrap(red.astype(np.float64), uv[:, 0], uv[:, 1])
    corners, weights, values = triangle_texels(uv, tris, red, size)
    if not len(values):
        return np.clip(np.rint(sampled), 0, 255).astype(np.uint8)

    # forward / adjoint with the same float64 operations in the same order as (weights * x[corners]).sum(1) (left to right over the three
    # corners) and sum(bincount(corner k, weight k * r) for k) (each bin in row order, then 0 + b0 + b1 + b2), on contiguous columns: bit for bit
    # the old results, without the (K, 3) gathers and the small-axis reduce that took most of the models step
    cols = [np.ascontiguousarray(corners[:, k]) for k in range(3)]
    wcols = [np.ascontiguousarray(weights[:, k]) for k in range(3)]

    def forward(x):
        f = wcols[0] * x[cols[0]]
        f += wcols[1] * x[cols[1]]
        f += wcols[2] * x[cols[2]]
        return f

    def adjoint(r):
        out = np.bincount(cols[0], wcols[0] * r, minlength=n)
        out += np.bincount(cols[1], wcols[1] * r, minlength=n)
        out += np.bincount(cols[2], wcols[2] * r, minlength=n)
        return out

    if _nb_kernel() is not None:
        kern = _nb_kernel()
        zero = np.zeros(len(values))

        def normal_op(x, rhs):   # adjoint(forward(x) - rhs) in one pass, same operations
            return kern(cols[0], cols[1], cols[2], wcols[0], wcols[1], wcols[2], x, rhs, n)
    else:
        zero = 0.0

        def normal_op(x, rhs):
            return adjoint(forward(x) - rhs) if rhs is not zero else adjoint(forward(x))

    coverage = adjoint(np.ones(len(values)))
    x = np.where(coverage > 1e-9, adjoint(values) / np.maximum(coverage, 1e-9), sampled)
    vec = np.random.default_rng(1).random(n) + 0.5      # power iteration for the largest eigenvalue of A^T A
    for _ in range(40):
        vec = normal_op(vec, zero)
        vec /= np.linalg.norm(vec)
    lipschitz = 1.05 * float(vec @ normal_op(vec, zero)) + ridge
    x = np.clip(x, 0.0, 255.0)
    y, t = x.copy(), 1.0
    for _ in range(iterations):
        grad = normal_op(y, values) + ridge * (y - sampled)
        x_next = np.clip(y - grad / lipschitz, 0.0, 255.0)
        t_next = 0.5 * (1.0 + math.sqrt(1.0 + 4.0 * t * t))
        y = x_next + ((t - 1.0) / t_next) * (x_next - x)
        x, t = x_next, t_next
    return np.clip(np.rint(x), 0, 255).astype(np.uint8)


# ---- tessellation of the visor (Balanced and Fidelity) ----

def subdivide(v, tris, level):
    """Midpoint subdivision of a part: every triangle becomes four, `level` times (4^level).  v: a convert_models.VOUT array, tris: triangle list.
    The new vertex of an edge takes the mean position (the surface is the same flat triangles, so the pass stays coplanar with the base pass it
    is drawn over), the mean normal renormalised to the int8 unit vector (this is where the per vertex reflection vector gains accuracy), the mean uv,
    and the skin of its endpoints: the mean weight when both ends have the same nodes, else the first endpoint's (the visor is one node, so this
    is not exercised; a part with different nodes keeps a valid skin).  A vertex shared by two triangles keeps ONE midpoint per edge, so the
    result is watertight in the index sense.  Winding is preserved (the converter's orient() already ran).  -> (v2, tris2 list)."""
    tris = np.asarray(tris, np.int64).reshape(-1, 3)
    for _ in range(level):
        edges = np.stack([tris[:, [0, 1]], tris[:, [1, 2]], tris[:, [2, 0]]], 1)          # (T, 3, 2)
        key = np.sort(edges, axis=2).reshape(-1, 2)
        uniq, inverse = np.unique(key, axis=0, return_inverse=True)
        inverse = inverse.reshape(len(tris), 3)
        ia, ib = uniq[:, 0], uniq[:, 1]
        new = np.zeros(len(uniq), dtype=v.dtype)
        new["p"] = (v["p"][ia].astype(np.float64) + v["p"][ib]) * 0.5
        n = v["n"][ia].astype(np.float64) + v["n"][ib]
        length = np.linalg.norm(n, axis=1)
        unit = np.where((length > 1e-6)[:, None], n / np.maximum(length, 1e-9)[:, None] * 127.0, v["n"][ia].astype(np.float64))
        new["n"] = np.clip(np.rint(unit), -127, 127).astype(np.int8)
        new["uv"] = np.rint((v["uv"][ia].astype(np.float64) + v["uv"][ib]) * 0.5).astype(np.int16)
        same = (v["n0"][ia] == v["n0"][ib]) & (v["n1"][ia] == v["n1"][ib])
        new["n0"], new["n1"] = v["n0"][ia], v["n1"][ia]
        new["w"] = np.where(same, (v["w"][ia].astype(np.int32) + v["w"][ib]) // 2, v["w"][ia]).astype(np.uint16)
        base = len(v)
        a, b, c = tris[:, 0], tris[:, 1], tris[:, 2]
        ab, bc, ca = base + inverse[:, 0], base + inverse[:, 1], base + inverse[:, 2]
        tris = np.concatenate([np.stack([a, ab, ca], 1), np.stack([ab, b, bc], 1), np.stack([ca, bc, c], 1), np.stack([ab, bc, ca], 1)])
        v = np.concatenate([v, new])
    return v, tris.reshape(-1).tolist()


def mask_fit_error(red, uv, tris, vmask, size=512):
    """Rasterise the triangles in uv space and compare the mask interpolated from the vertex bytes with the texture's RED: (rms, mean abs,
    rms of the best constant, coverage texels), all in 0..255 units."""
    yy, xx = np.mgrid[0:size, 0:size]
    px = (xx + 0.5) / size
    py = (yy + 0.5) / size
    got = np.full((size, size), np.nan)
    uv = np.asarray(uv, np.float64)
    for a, b, c in np.asarray(tris).reshape(-1, 3):
        (ax, ay), (bx, by), (cx, cy) = uv[a], uv[b], uv[c]
        det = (by - cy) * (ax - cx) + (cx - bx) * (ay - cy)
        if abs(det) < 1e-14:
            continue
        x0, x1 = int(max(0, math.floor(min(ax, bx, cx) * size))), int(min(size - 1, math.ceil(max(ax, bx, cx) * size)))
        y0, y1 = int(max(0, math.floor(min(ay, by, cy) * size))), int(min(size - 1, math.ceil(max(ay, by, cy) * size)))
        sx, sy = px[y0:y1 + 1, x0:x1 + 1], py[y0:y1 + 1, x0:x1 + 1]
        l1 = ((by - cy) * (sx - cx) + (cx - bx) * (sy - cy)) / det
        l2 = ((cy - ay) * (sx - cx) + (ax - cx) * (sy - cy)) / det
        l3 = 1 - l1 - l2
        inside = (l1 >= -1e-9) & (l2 >= -1e-9) & (l3 >= -1e-9)
        val = l1 * vmask[a] + l2 * vmask[b] + l3 * vmask[c]
        sub = got[y0:y1 + 1, x0:x1 + 1]
        sub[inside] = val[inside]
    sel = ~np.isnan(got)
    truth = red.astype(np.float64)
    if truth.shape != (size, size):   # not size x size (a 512 x 256 mask indexed its width past 256): resampled to the grid
        truth = np.asarray(Image.fromarray(red).resize((size, size), Image.BILINEAR)).astype(np.float64)
    d = got[sel] - truth[sel]
    const = truth[sel] - truth[sel].mean()
    return (float(np.sqrt((d ** 2).mean())), float(np.abs(d).mean()), float(np.sqrt((const ** 2).mean())), int(sel.sum()))


# ---- whole pass oracle: OpenCE's pixels against this port's pixels on the real visor mesh ----

def quantise_565(tex):
    """What the PVR reads from an RGB565 texture (bit replication)."""
    r, g, b = tex[..., 0] >> 3, tex[..., 1] >> 2, tex[..., 2] >> 3
    return np.stack([(r << 3) | (r >> 2), (g << 2) | (g >> 4), (b << 3) | (b >> 2)], -1).astype(np.uint8)


def render_pass(pos, normal, uv, tris, camera, target, focal, size, vertex_pass, pixel_shade, tri_attr=None):
    """Software raster of the visor triangles (front faces, z buffer), perspective-correct interpolation of the per vertex attributes
    `vertex_pass(pos, normal, uv) -> attribute array (N,k)`; `pixel_shade(attr (M,k), uv (M,2)) -> rgb (M,3)`; `tri_attr(a, b, c) -> (j,)`: constants of
    one triangle appended to every pixel's attributes (a per triangle choice, e.g. which sphere map).  -> (rgb image, covered mask)."""
    w, h = size
    fwd = np.asarray(target, np.float64) - camera
    fwd /= np.linalg.norm(fwd)
    right = np.cross(fwd, [0, 0, 1.0])
    right /= np.linalg.norm(right)
    up = np.cross(right, fwd)
    rel = pos - camera
    view = np.stack([rel @ right, rel @ up, rel @ fwd], -1)
    sx = w / 2 + focal * view[:, 0] / view[:, 2]
    sy = h / 2 - focal * view[:, 1] / view[:, 2]
    attr = vertex_pass(pos, normal, uv)
    img = np.zeros((h, w, 3))
    zbuf = np.full((h, w), np.inf)
    cover = np.zeros((h, w), bool)
    for a, b, c in np.asarray(tris).reshape(-1, 3):
        if np.dot(np.cross(pos[b] - pos[a], pos[c] - pos[a]), camera - pos[a]) <= 0 or min(view[a, 2], view[b, 2], view[c, 2]) <= 0.01:
            continue   # back facing (the runtime culls these) or behind the near plane
        x0, x1 = int(max(0, math.floor(min(sx[[a, b, c]])))), int(min(w - 1, math.ceil(max(sx[[a, b, c]]))))
        y0, y1 = int(max(0, math.floor(min(sy[[a, b, c]])))), int(min(h - 1, math.ceil(max(sy[[a, b, c]]))))
        if x1 < x0 or y1 < y0:
            continue
        yy, xx = np.mgrid[y0:y1 + 1, x0:x1 + 1]
        px, py = xx + 0.5, yy + 0.5
        det = (sy[b] - sy[c]) * (sx[a] - sx[c]) + (sx[c] - sx[b]) * (sy[a] - sy[c])
        if abs(det) < 1e-9:
            continue
        l1 = ((sy[b] - sy[c]) * (px - sx[c]) + (sx[c] - sx[b]) * (py - sy[c])) / det
        l2 = ((sy[c] - sy[a]) * (px - sx[c]) + (sx[a] - sx[c]) * (py - sy[c])) / det
        l3 = 1 - l1 - l2
        inside = (l1 >= 0) & (l2 >= 0) & (l3 >= 0)
        if not inside.any():
            continue
        iz = l1 / view[a, 2] + l2 / view[b, 2] + l3 / view[c, 2]          # 1/z
        z = 1.0 / iz
        pc = [l1 / view[a, 2] * z, l2 / view[b, 2] * z, l3 / view[c, 2] * z]   # perspective correct weights
        sel = inside & (z < zbuf[y0:y1 + 1, x0:x1 + 1] + 1e-9)
        if not sel.any():
            continue
        att = pc[0][sel][:, None] * attr[a] + pc[1][sel][:, None] * attr[b] + pc[2][sel][:, None] * attr[c]
        if tri_attr is not None:
            att = np.hstack([att, np.tile(np.asarray(tri_attr(a, b, c), np.float64), (len(att), 1))])
        tuv = pc[0][sel][:, None] * uv[a] + pc[1][sel][:, None] * uv[b] + pc[2][sel][:, None] * uv[c]
        rgb = pixel_shade(att, tuv)
        sub = img[y0:y1 + 1, x0:x1 + 1]
        sub[sel] = rgb
        zbuf[y0:y1 + 1, x0:x1 + 1][sel] = z[sel]
        cover[y0:y1 + 1, x0:x1 + 1][sel] = True
    return img, cover


# reflection constants of the visor (soso tag) after OpenCE's multiplications (rasterizer_xbox_models.c:1748-1800); light = default_object_lighting
# reflection tint (object_lights.c:471-484) { alpha 0.5, 1, 1, 1 }: HYPOTHESIS for the port, the lightmap is not exported for objects
LIGHT_TINT = (0.5, 1.0, 1.0, 1.0)   # alpha, r, g, b


def reflection_vectors(soso, fraction=1.0, light=LIGHT_TINT):
    """-> (perp rgba, para rgba): the c[15] + c[16] and c[16] vectors of the vertex program (alpha last)."""
    la, lr, lg, lb = light
    perp = [soso["perpendicular tint color"][0] * lr, soso["perpendicular tint color"][1] * lg, soso["perpendicular tint color"][2] * lb,
            fraction * soso["perpendicular brightness"] * la]
    para = [soso["parallel tint color"][0] * lr, soso["parallel tint color"][1] * lg, soso["parallel tint color"][2] * lb,
            fraction * soso["parallel brightness"] * la]
    return np.array(perp), np.array(para)


def compare_render(faces, tex, soso, v, tris, red, vmask, const_mask, uscale, vscale, cameras, size=(320, 240), focal=260.0):
    """OpenCE's per pixel result against the port's: the same vertex program 9 outputs, then
         reference: oT3 interpolated, the cube looked up per pixel, x oD1.rgb x oD1.a x RED(texture, per pixel)
         port:      sphere uv of oT3 computed per vertex and interpolated, the RGB565 sphere map x per vertex colour (oD1.rgb x oD1.a x vertex mask)
    plus a third variant: the port's sphere mapping with the exact per pixel mask (what the mapping alone costs).
    -> list of (camera, (rms, p99, max) of the port, the same with a constant mask (const_mask), the same with the exact mask, mean reference level, covered pixels), 0..255."""
    pos = v["p"].astype(np.float64)
    nrm = v["n"].astype(np.float64)
    nrm /= np.maximum(np.linalg.norm(nrm, axis=1), 1e-9)[:, None]
    uv = v["uv"].astype(np.float64) / 32767.0 * np.array([uscale * soso["map u scale"], vscale * soso["map v scale"]])
    perp, para = reflection_vectors(soso)
    world = np.hstack([np.eye(3), np.zeros((3, 1))])   # the Chief at the origin, bind pose
    tex565 = quantise_565(tex)
    out = []
    for camera, target in cameras:
        cam = np.asarray(camera, np.float64)

        def vp(p, n, u):
            t3, d1, _ = vertex_program_9(p, n, world, cam, 1.0, perp, para)
            return np.hstack([t3, d1])

        def ref_shader(att, tuv):
            rgb = cube_sample(faces, att[:, :3])
            mask = sample_wrap(red.astype(np.float64), tuv[:, 0], tuv[:, 1]) / 255.0
            return rgb * att[:, 3:6] * (att[:, 6] * mask)[:, None] * 255.0

        ref, cover = render_pass(pos, nrm, uv, tris, cam, target, focal, size, vp, ref_shader)

        def vp_dc(p, n, u):
            t3, d1, _ = vertex_program_9(p, n, world, cam, 1.0, perp, para)
            suv = sphere_uv(t3)
            col = d1[:, :3] * d1[:, 3:4] * (vmask.astype(np.float64) / 255.0)[:, None] * pole_fade(t3)[:, None]
            col = np.rint(np.clip(col, 0, 1) * 255.0) / 255.0   # the vertex ARGB bytes
            return np.hstack([suv, col])

        def dc_shader(att, tuv):
            return sphere_sample(tex565, att[:, :2]) * att[:, 2:5] * 255.0

        dc, _ = render_pass(pos, nrm, uv, tris, cam, target, focal, size, vp_dc, dc_shader)

        def vp_const(p, n, u):
            t3, d1, _ = vertex_program_9(p, n, world, cam, 1.0, perp, para)
            col = d1[:, :3] * d1[:, 3:4] * const_mask * pole_fade(t3)[:, None]
            return np.hstack([sphere_uv(t3), np.rint(np.clip(col, 0, 1) * 255.0) / 255.0])

        const, _ = render_pass(pos, nrm, uv, tris, cam, target, focal, size, vp_const, dc_shader)

        def vp_nomask(p, n, u):   # the mapping alone: per vertex sphere uv and colour, but the exact per pixel mask
            t3, d1, _ = vertex_program_9(p, n, world, cam, 1.0, perp, para)
            col = d1[:, :3] * d1[:, 3:4] * pole_fade(t3)[:, None]
            return np.hstack([sphere_uv(t3), np.rint(np.clip(col, 0, 1) * 255.0) / 255.0])

        def nomask_shader(att, tuv):
            return sphere_sample(tex565, att[:, :2]) * att[:, 2:5] * 255.0 * (sample_wrap(red.astype(np.float64), tuv[:, 0], tuv[:, 1]) / 255.0)[:, None]

        exact_mask, _ = render_pass(pos, nrm, uv, tris, cam, target, focal, size, vp_nomask, nomask_shader)
        row = []
        for img in (dc, const, exact_mask):
            err = np.abs(img - ref).max(2)[cover]
            row.append((float(np.sqrt((err ** 2).mean())), float(np.percentile(err, 99)), float(err.max())))
        out.append((camera, row[0], row[1], row[2], float(ref[cover].mean()), int(cover.sum())))
    return out


# ---- whole pass oracle, generalised: any mesh pair, any pole treatment (upgrade 2026-10-19: tessellation, armor, two sphere maps) ----

def pole_fade_with(d, start=POLE_START, width=POLE_RANGE):
    """pole_fade with the fade ends as parameters: 0 at d.z/|d| = -start, 1 from -start + width."""
    d = np.asarray(d, np.float64)
    return np.clip((d[:, 2] / np.linalg.norm(d, axis=1) + start) / width, 0.0, 1.0)


def flip_z(d):
    """The second sphere map (pole +Z) is the first one looked up with the direction mirrored in z: its texel (u, v) holds cube(flip_z(sphere_dir(u, v)))."""
    d = np.asarray(d, np.float64).copy()
    d[:, 2] = -d[:, 2]
    return d


def bake_sphere_flipped(faces, side=SPHERE_SIDE):
    ij = (np.arange(side) + 0.5) / side
    uu, vv = np.meshgrid(ij, ij)
    uv = np.stack([uu.reshape(-1), vv.reshape(-1)], -1)
    rgb = cube_sample(faces, flip_z(sphere_dir(uv)))
    return np.clip(np.rint(rgb * 255.0), 0, 255).astype(np.uint8).reshape(side, side, 3)


def mesh_arrays(v, uscale, vscale, soso):
    """VOUT vertices -> (positions, unit normals, base uv as the runtime has it times the shader's map scale), float64."""
    pos = v["p"].astype(np.float64)
    nrm = v["n"].astype(np.float64)
    nrm /= np.maximum(np.linalg.norm(nrm, axis=1), 1e-9)[:, None]
    uv = v["uv"].astype(np.float64) / 32767.0 * np.array([uscale * soso["map u scale"], vscale * soso["map v scale"]])
    return pos, nrm, uv


def reference_image(faces, soso, mesh, tris, red, camera, target, size=(320, 240), focal=260.0, light=LIGHT_TINT):
    """OpenCE's pixels (the per pixel result): vertex program 9 per vertex, oT3 and oD1 interpolated, the cube looked up per pixel, x oD1.rgb x
    oD1.a x RED(texture at the pixel).  -> (image 0..255, covered mask)."""
    pos, nrm, uv = mesh
    perp, para = reflection_vectors(soso, light=light)
    world = np.hstack([np.eye(3), np.zeros((3, 1))])
    cam = np.asarray(camera, np.float64)

    def vp(p, n, u):
        t3, d1, _ = vertex_program_9(p, n, world, cam, 1.0, perp, para)
        return np.hstack([t3, d1])

    def shade(att, tuv):
        mask = sample_wrap(red.astype(np.float64), tuv[:, 0], tuv[:, 1]) / 255.0
        return cube_sample(faces, att[:, :3]) * att[:, 3:6] * (att[:, 6] * mask)[:, None] * 255.0

    return render_pass(pos, nrm, uv, tris, cam, target, focal, size, vp, shade)


def port_image(tex, soso, mesh, tris, vmask, camera, target, size=(320, 240), focal=260.0, light=LIGHT_TINT, pole="fade",
               fade=(POLE_START, POLE_RANGE), tex_b=None, exact_red=None):
    """This port's pixels: sphere uv and colour per vertex (the vertex ARGB bytes), the RGB565 sphere map x the interpolated colour.
    pole: "fade" (the -Z cap fade of env_reflect.h), "none", or "twomap" (the second map, pole +Z, chosen per triangle by the worse of its vertices'
    distances to the pole: attribute `tex_b`).  exact_red: a RED image to use per pixel instead of the vertex mask (the mapping error alone)."""
    pos, nrm, uv = mesh
    perp, para = reflection_vectors(soso, light=light)
    world = np.hstack([np.eye(3), np.zeros((3, 1))])
    cam = np.asarray(camera, np.float64)
    t3, d1, _ = vertex_program_9(pos, nrm, world, cam, 1.0, perp, para)
    mask = (vmask.astype(np.float64) / 255.0) if exact_red is None else np.ones(len(pos))
    weight = d1[:, 3] * mask
    if pole == "fade":
        weight = weight * pole_fade_with(t3, *fade)
    col = np.rint(np.clip(d1[:, :3] * weight[:, None], 0, 1) * 255.0) / 255.0
    ua = sphere_uv(t3)
    q565, qb565 = quantise_565(tex), (quantise_565(tex_b) if tex_b is not None else None)
    zl = t3[:, 2] / np.linalg.norm(t3, axis=1)

    def shade(att, tuv):
        if pole == "twomap":
            out = np.where((att[:, 7] > 0.5)[:, None], sphere_sample(qb565, att[:, 2:4]), sphere_sample(q565, att[:, 0:2])) * att[:, 4:7] * 255.0
        else:
            out = sphere_sample(q565, att[:, :2]) * att[:, 2:5] * 255.0
        if exact_red is not None:
            out = out * (sample_wrap(exact_red.astype(np.float64), tuv[:, 0], tuv[:, 1]) / 255.0)[:, None]
        return out

    if pole == "twomap":
        ub = sphere_uv(flip_z(t3))

        def vp(p, n, u):
            return np.hstack([ua, ub, col])

        def pick(a, b, c):   # map B (pole +Z) when A's pole is nearer to the triangle than B's
            return [1.0 if max(-zl[a], -zl[b], -zl[c]) > max(zl[a], zl[b], zl[c]) else 0.0]

        return render_pass(pos, nrm, uv, tris, cam, target, focal, size, vp, shade, pick)

    def vp(p, n, u):
        return np.hstack([ua, col])

    return render_pass(pos, nrm, uv, tris, cam, target, focal, size, vp, shade)


def camera_sweep(centre, distances, elevations, azimuths):
    """Cameras on spheres around `centre`, all looking at it (the pole sweep: elevations up to 80 degrees)."""
    centre = np.asarray(centre, np.float64)
    out = []
    for dist in distances:
        for el in elevations:
            for az in azimuths:
                a, e = math.radians(az), math.radians(el)
                out.append((tuple(centre + dist * np.array([math.cos(e) * math.cos(a), math.cos(e) * math.sin(a), math.sin(e)])), tuple(centre)))
    return out


def error_summary(pairs, min_pixels=40):
    """pairs: [(reference image, port image, covered)] -> (rms, p99, max, mean reference level, cameras used, pixels) of max-channel |difference| in 0..255."""
    errs, ref_levels = [], []
    used = 0
    for ref, got, cover in pairs:
        if cover.sum() < min_pixels:
            continue
        used += 1
        errs.append(np.abs(got - ref).max(2)[cover])
        ref_levels.append(ref[cover].mean())
    if not errs:
        return None
    e = np.concatenate(errs)
    return {"rms": float(np.sqrt((e ** 2).mean())), "p99": float(np.percentile(e, 99)), "max": float(e.max()),
            "ref_mean": float(np.mean(ref_levels)), "cameras": used, "pixels": int(len(e))}


# ---- table of what the converters need ----

# Wall reflection on the r5g6b5 cube of the Forerunner interiors (#454: c20 copper walls, a30 / b30 / b40 / c10 / c40 metal): the sphere baker reads r5g6b5 already (glass,
# read_cube) and the same cube ships as a sphere map in those maps for their glass, so the rows cost no new asset. DCE_SENV_R565=1 turns it on; unset = the bake as before.
SENV_R565_CUBES = ("cube map forerunner interiors",)


def senv_r565_on():
    return os.environ.get("DCE_SENV_R565") == "1"


def _shader_is_pc(shader):
    tag = getattr(shader, "tag", None) or shader
    return bool(getattr(getattr(tag, "m", None), "is_pc", False))


def reflection_cube_source(shader, cls=None, r565=False):
    """A shader's readable reflection cube. `shader` may be a tag dependency or a tag itself. r565: the Forerunner interiors cube (SENV_R565_CUBES) is readable too."""
    if not shader or (cls is not None and getattr(shader, "cls", None) != cls):
        return None
    tag = getattr(shader, "tag", None) or shader
    n = getattr(tag, "node", None)
    if n is None:
        return None
    try:
        cube = n["reflection cube map"]
    except (KeyError, TypeError):
        return None
    if not cube or not cube.tag:
        return None
    node = getattr(cube.tag, "node", None)   # a cube the baker can read: square DXT1 or Xbox x8r8g8b8
    if node is not None:
        bds = node["bitmap data"]
        formats = ("dxt1", "x8r8g8b8", "a8r8g8b8") + (("r5g6b5",) if r565 and cube.tag.path.split("\\")[-1] in SENV_R565_CUBES else ())
        if not bds or bds[0]["type"] != "cube map" or bds[0]["format"] not in formats or bds[0]["width"] != bds[0]["height"]:
            return None
    return n, cube.tag


def shader_env_source(shader):
    """The selected model shader's reflection cube source, or None."""
    if not shader or getattr(shader, "path", None) not in ENV_SHADERS:
        return None
    return reflection_cube_source(shader, "soso")


def vehicle_env_source(shader):
    """Any readable model cube map. convert_models admits this only for a scenario vehicle model."""
    return reflection_cube_source(shader, "soso")


def world_env_source(shader):
    """An senv bumped-cube shader source. OpenCE environment reflection is only this shader family."""
    src = reflection_cube_source(shader, "senv", senv_r565_on() or _shader_is_pc(shader))
    if not src:
        return None
    n, cube = src
    if n["reflection type"] != "bumped cube map":
        return None
    return n, cube


# ---- glass (CE fidelity plan Phase D1, docs/CAMPAIGN_PRESENTATION.md "Glass", src/env_reflect.h glass_colour) ----
# OpenCE rasterizer_xbox_transparent_geometry.c:2846-3165 draws a shader_transparent_glass in up to three passes: the TINT (:2868-2944: frame x
# background tint colour x tint map, SRCBLEND ZERO / DESTBLEND SRCCOLOR, gated on a tint map or a non-black colour), the REFLECTION (:2958-3156:
# additive, the cube times lerp(parallel, perpendicular, max(N . -forward, 0)^2), gated on either brightness > 0 and a reflection map) and the
# DIFFUSE (:3158-3290: diffuse x detail x lightmap, alpha blended). A dynamic mirror (:2848-2853) draws nothing without a mirror this frame: the port
# has none, so such a shader keeps its converter kind and no glass record. The second family is a transparent generic whose first map is a cube
# (a10 `cryo glass`: cryotube lids, doors, bridge windows): its stage 0 multiplies the cube (map 0) by a constant, which is the reflection's tint here
# (no view angle term in that shader). Dreamcast: a tint map, the bump map (b30 `glass floor`) and the cube^8 highlight term are not drawn.
GlassEnv = namedtuple("GlassEnv", "cube perp para tint")   # cube: the cube bitmap tag or None; perp / para: (r, g, b, alpha); tint: (r, g, b) or None
GLASS_ENV_SPEC = EnvSpec(7, False, False, None)            # src/env_levels.h ENV_LEVEL_GLASS: its own passes at every quality level
ENV_FLAG_GLASS_TINT = 2                                    # ENV_ENTRY flags bit 1 (src/env_levels.h): the tint pass, its rgb888 in ext bits 8..31
GLASS_CUBE_FORMATS = ("dxt1", "x8r8g8b8", "a8r8g8b8", "r5g6b5")   # read_cube; r5g6b5 = b30's `cube map forerunner interiors` (glass only)
SOTR_GLASS_CONSTANTS = ("constant color 1", "constant alpha 1")   # stage 0's multiplier of map 0 (the cube) that names the reflection tint


def _glass_cube(dep):
    """The cube bitmap tag of a glass reflection the sphere baker can read, else None."""
    tag = getattr(dep, "tag", None) if dep else None
    if tag is None:
        return None
    node = getattr(tag, "node", None)
    if node is not None:
        bds = node["bitmap data"]
        if not bds or bds[0]["type"] != "cube map" or bds[0]["format"] not in GLASS_CUBE_FORMATS or bds[0]["width"] != bds[0]["height"]:
            return None
    return tag


def glass_env_source(shader):
    """A glass shader's GlassEnv (sgla, or sotr with a reflection cube first map), else None. `shader` may be a tag dependency or a tag."""
    if not shader:
        return None
    tag = getattr(shader, "tag", None) or shader
    n = getattr(tag, "node", None)
    cls = getattr(shader, "cls", None) or getattr(tag, "cls", None)
    path = getattr(shader, "path", None) or getattr(tag, "path", None) or ""
    if n is None:
        return None
    if cls == "sgla":
        if n["reflection type"] == "dynamic mirror":
            return None
        perp = (*(float(c) for c in n["perpendicular tint color"]), float(n["perpendicular brightness"]))
        para = (*(float(c) for c in n["parallel tint color"]), float(n["parallel brightness"]))
        tint = tuple(float(c) for c in n["background tint color"])
        tint_map = n["background tint map"]
        if not any(tint) and not (tint_map and tint_map.tag):
            tint = None
        elif min(tint) >= 1.0 and not (tint_map and tint_map.tag):   # frame x white: OpenCE's pass changes no pixel (the Warthog windshield), not drawn
            tint = None
        refl = (perp[3] > 0.0 or para[3] > 0.0) and bool(n["reflection map"] and n["reflection map"].tag)
        if not refl:
            if tint is None:
                return None
            perp = para = (0.0, 0.0, 0.0, 0.0)
        return GlassEnv(_glass_cube(n["reflection map"]) if refl else None, perp, para, tint)
    if cls == "sotr":
        if n["first map type"] == "2d map" or path.startswith("sky\\"):   # a sky's cube layer is the sky's (gsky), not glass
            return None
        maps, stages = n["maps"], n["stages"]
        if not maps or not stages:
            return None
        st, k = stages[0], None
        c1 = st["color1"]   # argb
        for a, b in (("input a", "input b"), ("input c", "input d")):
            if st[a] == "map color 0" and st[b] in SOTR_GLASS_CONSTANTS:
                k = tuple(float(x) for x in c1[1:4]) if st[b] == "constant color 1" else (float(c1[0]),) * 3
                break
        if k is None or not any(k):
            return None
        return GlassEnv(_glass_cube(maps[0]["map"]), (*k, 1.0), (*k, 1.0), None)
    return None


def glass_env_entry(g):
    """The ENV_ENTRY row of a glass shader (ENV_LEVEL_GLASS): tints as the soso row (perpendicular, parallel, their alphas), falloff / cutoff 0,
    mask scale 1, the tint pass flag and rgb888 in ext bits 8..31."""
    rgb = [max(0, min(255, int(round(c * 255.0)))) for c in (g.tint or (0.0, 0.0, 0.0))]
    return (0xFFFFFFFF if g.cube is None else g.cube.index, ENV_ELIGIBLE | (ENV_FLAG_GLASS_TINT if g.tint else 0), ENV_MAPPING_SPHERE_NEG_Z,
            g.perp[0], g.perp[1], g.perp[2], g.perp[3], g.para[0], g.para[1], g.para[2], g.para[3], 0.0, 0.0, 1.0,
            GLASS_ENV_SPEC.min_level | rgb[0] << 8 | rgb[1] << 16 | rgb[2] << 24)


def glass_reflection_colour(perp, para, cos_back):
    """The numpy oracle of src/env_reflect.h glass_colour: OpenCE's combiner stages 1 and 3 (f = max(N . -forward, 0)^2, lerp(para, perp, f) rgb and
    alpha) and the final R0.rgb x R0.a (the cube^8 term left out, as the port). cos_back (N,) -> (N, 3)."""
    c = np.maximum(np.asarray(cos_back, np.float64), 0.0)
    f = (c * c)[:, None]
    perp, para = np.asarray(perp, np.float64), np.asarray(para, np.float64)
    tint = np.clip(para[:3] + f * (perp[:3] - para[:3]), 0.0, 1.0)
    alpha = np.clip(para[3] + f * (perp[3] - para[3]), 0.0, 1.0)
    return tint * alpha


def env_cube_tags(m):
    """cube bitmap tag index -> tag, over eligible model and environment reflections (convert_bitmaps bakes these as sphere maps)."""
    out = {}
    for t in m.find("mode"):
        for s in t.node["shaders"]:
            # Include vehicle candidates here too. The model converter decides which get a pass; baking a reusable sphere map
            # once is cheaper and keeps VIDEO MORE's vehicle target valid on every campaign map.
            src = shader_env_source(s["shader"]) or vehicle_env_source(s["shader"])
            if src:
                out[src[1].index] = src[1]
    for t in m.find("senv"):
        src = world_env_source(t)
        if src:
            out[src[1].index] = src[1]
    for cls in ("sgla", "sotr"):   # glass (glass_env_source), models and BSP alike
        for t in m.find(cls):
            g = glass_env_source(t)
            if g and g.cube is not None:
                out[g.cube.index] = g.cube
    return out


def sphere_for_tag(m, tag, side=SPHERE_SIDE):
    """convert_bitmaps hook: the baked sphere map of a cube bitmap tag as a PIL RGBA image (alpha opaque)."""
    faces = read_cube(m, tag.node["bitmap data"][0])
    rgb = bake_sphere(faces, side)
    return Image.fromarray(np.dstack([rgb, np.full(rgb.shape[:2], 255, np.uint8)]), "RGBA")


# ---- report ----

def _load_visor(m):
    import convert_models as cm
    model = [t for t in m.find("mode") if t.path == "characters\\cyborg\\cyborg"][0]
    shader = [s["shader"] for s in model.node["shaders"] if s["shader"] and s["shader"].path == VISOR][0]
    src = shader_env_source(shader)
    geoms = model.node["geometries"]
    perm = model.node["regions"][0]["permutations"][0]
    best = [perm[k] for k in ("super high", "high", "medium", "low", "super low") if perm[k] >= 0][0]
    sh_index = [i for i, s in enumerate(model.node["shaders"]) if s["shader"] and s["shader"].path == VISOR][0]
    part = [p for p in geoms[best]["parts"] if p["shader index"] == sh_index][0]
    v, tris = cm.read_part(m, part)
    tris, _ = cm.orient(v, tris, True)   # as the converter stores them: front = (b-a)x(c-a) along the normals
    return model, src, v, tris


def report(m, side):
    import convert_bitmaps as cbm
    model, (soso, cube_tag), v, tris = _load_visor(m)
    bd = cube_tag.node["bitmap data"][0]
    faces = read_cube(m, bd)
    print(f"cube {cube_tag.path}: {bd['width']}x{bd['height']} {bd['format']} mips {bd['mipmap count']}, face stride "
          f"{face_stride(bd['width'], bd['mipmap count'])} B, 6 faces = {bd['pixel data size']} B, mean colour {faces.reshape(-1, 3).mean(0).round(3).tolist()}")
    print("face convention evidence (mean / max |colour difference| across the 12 cube edges, 0..1):")
    for name, mean, mx in convention_report(faces):
        print(f"  {name:66s} {mean:.4f} {mx:.4f}")
    for s in (64, 96, 128, 256):
        if s & (s - 1):
            continue
        e = sphere_oracle_error(faces, s)
        print(f"sphere map {s}x{s} vs cube lookup, 20000 random directions (0..255): rms {e['rms']:.2f} p99 {e['p99']:.1f} max {e['max']:.1f}; "
              f"without the pole cap z>-0.9: rms {e['rms_no_pole']:.2f} p99 {e['p99_no_pole']:.1f} max {e['max_no_pole']:.1f} (mean signal {e['mean_signal']:.1f})")
    mp = cbm.decode(m, soso["multipurpose map"].tag.node["bitmap data"][0])
    red = np.asarray(mp)[..., 0]
    us, vs = model.node["base map u scale"] or 1.0, model.node["base map v scale"] or 1.0
    uv = v["uv"].astype(np.float64) / 32767.0 * np.array([us * soso["map u scale"], vs * soso["map v scale"]])
    print("per vertex reflection mask (multipurpose RED at the vertex uv) against the texture over the visor triangles:")
    for sigma in (0, 2, 4):
        vm = vertex_mask_bytes(red, uv, sigma)
        rms, mad, const_rms, texels = mask_fit_error(red, uv, tris, vm)
        print(f"  sampled, sigma {sigma:2d}: rms {rms:5.1f} mean abs {mad:5.1f} (best constant mask: rms {const_rms:5.1f}) over {texels} texels")
    vm = fit_vertex_mask(red, uv, tris)
    rms, mad, const_rms, texels = mask_fit_error(red, uv, tris, vm)
    print(f"  least squares fit (used): rms {rms:5.1f} mean abs {mad:5.1f} (best constant mask: rms {const_rms:5.1f}) over {texels} texels")
    _, _, values = triangle_texels(uv, tris, red)
    const_mask = float(values.mean()) / 255.0
    tex = bake_sphere(faces, side)
    cams = [((1.0, 0.0, 0.70), (0.025, 0, 0.654)), ((0.6, 0.35, 0.75), (0.025, 0, 0.654)), ((0.5, -0.3, 0.55), (0.025, 0, 0.654)),
            ((1.5, 0.9, 0.9), (0.025, 0, 0.654)), ((0.4, 0.0, 0.95), (0.025, 0, 0.654)), ((0.25, -0.2, 0.62), (0.025, 0, 0.654))]
    print(f"whole pass on the real visor mesh ({len(tris) // 3} triangles), 320x240, focal 260, OpenCE per pixel result vs this port, 0..255 (constant mask {const_mask:.2f}):")
    for cam, port, const, exact, level, count in compare_render(faces, tex, soso, v, tris, red, vm, const_mask, us, vs, cams):
        print(f"  camera {cam}: {count:5d} px, reference mean {level:5.1f}; port rms {port[0]:5.1f} p99 {port[1]:5.1f} max {port[2]:5.1f}; "
              f"constant mask rms {const[0]:5.1f} p99 {const[1]:5.1f} max {const[2]:5.1f}; mapping alone (exact mask) rms {exact[0]:5.1f} p99 {exact[1]:5.1f} max {exact[2]:5.1f}")


def visor_study(m, quick=False):
    """Upgrade 2026-10-19 numbers (printed by `upgrade`, quoted in docs/CAMPAIGN_PRESENTATION.md): the whole pass oracle over a camera sweep (3 distances x 5 elevations
    x 6 azimuths around the visor, the elevations up to 80 degrees = the pole sweep) for the base mesh and the two tessellations, the pole treatments, the sphere map
    size, and how many texels of the map fall on one screen pixel."""
    model, (soso, cube_tag), v, tris = _load_visor(m)
    faces = read_cube(m, cube_tag.node["bitmap data"][0])
    red = reflection_mask(m, soso)
    us, vs = model.node["base map u scale"] or 1.0, model.node["base map v scale"] or 1.0
    centre = v["p"].astype(np.float64).mean(0)
    cams = camera_sweep(centre, (0.4, 0.8, 1.6), (-30, 0, 30, 60, 80), range(0, 360, 60 if not quick else 120))
    base_mesh = mesh_arrays(v, us, vs, soso)
    refs = [reference_image(faces, soso, base_mesh, tris, red, c, t) for c, t in cams]
    tex128, tex256 = bake_sphere(faces, 128), bake_sphere(faces, 256)
    tex128b = bake_sphere_flipped(faces, 128)
    meshes = [(0, v, tris)] + [(lvl, *subdivide(v, tris, lvl)) for lvl in TESS_LEVELS]
    print(f"visor tessellation ({len(cams)} cameras, {sum(1 for r in refs if r[1].sum() >= 40)} see the visor, 320x240, max channel error 0..255, reference = OpenCE per pixel on the base mesh):")
    fits = {}

    def run(lvl, tex, **kw):
        vl, tl, vm = fits[lvl]
        mesh = mesh_arrays(vl, us, vs, soso)
        return error_summary([(ref, port_image(tex, soso, mesh, tl, vm, c, t, **kw)[0], cover) for (c, t), (ref, cover) in zip(cams, refs)])

    for lvl, vl, tl in meshes:
        uv = vl["uv"].astype(np.float64) / 32767.0 * np.array([us * soso["map u scale"], vs * soso["map v scale"]])
        vm = fit_vertex_mask(red, uv, tl)
        rms, mad, const_rms, texels = mask_fit_error(red, uv, tl, vm)
        fits[lvl] = (vl, tl, vm)
        fade = POLE_PARAMS[lvl]
        res = run(lvl, tex128, pole="fade", fade=fade)
        exact = run(lvl, tex128, pole="fade", fade=fade, exact_red=red)
        print(f"  tessellation {lvl}: {len(vl):4d} vertices {len(tl) // 3:5d} triangles, mask fit rms {rms:5.1f} (constant {const_rms:.1f}); whole pass rms {res['rms']:5.2f} "
              f"p99 {res['p99']:5.1f} max {res['max']:5.1f} (fade {fade[0]}/{fade[1]}); mapping alone (exact mask) rms {exact['rms']:5.2f}; reference mean {res['ref_mean']:.1f}", flush=True)
    if quick:
        return
    print("pole treatments, whole pass rms / max (128 px map):")
    for lvl in fits:
        row = []
        for label, kw in (("no fade", dict(pole="none")), ("fade .97/.17", dict(pole="fade", fade=(0.97, 0.17))), ("fade .99/.05", dict(pole="fade", fade=(0.99, 0.05))),
                          ("fade .995/.03", dict(pole="fade", fade=(0.995, 0.03))), ("two maps", dict(pole="twomap", tex_b=tex128b))):
            r = run(lvl, tex128, **kw)
            row.append(f"{label} {r['rms']:.2f}/{r['max']:.0f}")
        print(f"  tessellation {lvl}: " + "; ".join(row), flush=True)
    for lvl in (0, 2):
        r256, r128 = run(lvl, tex256, pole="fade", fade=POLE_PARAMS[lvl]), run(lvl, tex128, pole="fade", fade=POLE_PARAMS[lvl])
        print(f"  sphere map size, tessellation {lvl}: 128 px rms {r128['rms']:.2f}, 256 px rms {r256['rms']:.2f}")
    # texels of the sphere map per screen pixel: the visor is convex, so a few pixels reflect a wide solid angle
    pos, nrm, uv = mesh_arrays(fits[2][0], us, vs, soso)
    perp, para = reflection_vectors(soso)
    world = np.hstack([np.eye(3), np.zeros((3, 1))])
    T = np.array(fits[2][1]).reshape(-1, 3)
    print("texels of the 128 px sphere map per screen pixel (median / p90 over front facing triangles, 320x240 focal 260; 640x480 halves them):")
    for dist in (0.4, 1.0, 2.0, 3.0, 5.0, 8.0):
        lam = []
        for el in (0, 30, 60):
            for az in range(0, 360, 60):
                a, e = math.radians(az), math.radians(el)
                cam = centre + dist * np.array([math.cos(e) * math.cos(a), math.cos(e) * math.sin(a), math.sin(e)])
                t3, _, _ = vertex_program_9(pos, nrm, world, cam, 1.0, perp, para)
                suv = sphere_uv(t3) * 128.0
                fwd = centre - cam
                fwd /= np.linalg.norm(fwd)
                right = np.cross(fwd, [0, 0, 1.0])
                right /= np.linalg.norm(right)
                up = np.cross(right, fwd)
                rel = pos - cam
                view = np.stack([rel @ right, rel @ up, rel @ fwd], -1)
                sx, sy = 260.0 * view[:, 0] / view[:, 2], -260.0 * view[:, 1] / view[:, 2]
                zl = t3[:, 2] / np.linalg.norm(t3, axis=1)
                for a_, b_, c_ in T:
                    if np.dot(np.cross(pos[b_] - pos[a_], pos[c_] - pos[a_]), cam - pos[a_]) <= 0 or zl[[a_, b_, c_]].min() < -0.8:
                        continue
                    sa = 0.5 * abs((sx[b_] - sx[a_]) * (sy[c_] - sy[a_]) - (sx[c_] - sx[a_]) * (sy[b_] - sy[a_]))
                    ta = 0.5 * abs((suv[b_, 0] - suv[a_, 0]) * (suv[c_, 1] - suv[a_, 1]) - (suv[c_, 0] - suv[a_, 0]) * (suv[b_, 1] - suv[a_, 1]))
                    if sa > 1e-6:
                        lam.append(math.sqrt(ta / sa))
        print(f"  distance {dist:4.1f} world units: median {np.median(lam):5.2f}, p90 {np.percentile(lam, 90):5.2f} texels per pixel")


def armor_study(m):
    """The armor reflection on the budgeted Chief's armor part (1134 triangles): the per vertex mask against the texture and the whole pass oracle."""
    import convert_models as cm
    from unittest import mock
    tag = [t for t in m.find("mode") if t.path == "characters\\cyborg\\cyborg"][0]
    with mock.patch.dict(cm.BUDGETS, {tag.index: 1200, -1: 0}, clear=True):
        _, stats, (Va, Ia, parts) = cm.convert(m, tag)
    node = tag.node
    sh = [i for i, s in enumerate(node["shaders"]) if s["shader"] and s["shader"].path == ARMOR][0]
    soso = node["shaders"][sh]["shader"].tag.node
    cube = soso["reflection cube map"].tag
    faces = read_cube(m, cube.node["bitmap data"][0])
    red = reflection_mask(m, soso)
    us, vs = node["base map u scale"] or 1.0, node["base map v scale"] or 1.0
    part = [p for p in parts if p[0] == sh][0]
    v = Va[part[2]:part[2] + part[3]].copy()
    tris = Ia[part[4]:part[4] + part[5]].astype(np.int64).tolist()
    uv = v["uv"].astype(np.float64) / 32767.0 * np.array([us * soso["map u scale"], vs * soso["map v scale"]])
    vm = fit_vertex_mask(red, uv, tris)
    rms, mad, const_rms, texels = mask_fit_error(red, uv, tris, vm)
    sampled = mask_fit_error(red, uv, tris, vertex_mask_bytes(red, uv, 0))[0]
    print(f"armor (cube {cube.path}, perpendicular/parallel brightness {soso['perpendicular brightness']}/{soso['parallel brightness']}, tints "
          f"{tuple(round(x, 2) for x in soso['perpendicular tint color'])}/{tuple(round(x, 2) for x in soso['parallel tint color'])}): {len(v)} vertices {len(tris) // 3} triangles;")
    print(f"  mask fit rms {rms:.1f} (sampled at the vertex {sampled:.1f}, best constant {const_rms:.1f}) over {texels} texels; RED mean {red.mean():.1f}, "
          f"{100 * (red < 30).mean():.0f}% under 30, {100 * (red > 200).mean():.1f}% over 200")
    e = sphere_oracle_error(faces, 128)
    print(f"  sphere map 128 vs the cube lookup: rms {e['rms']:.2f} p99 {e['p99']:.1f} (256 px: rms {sphere_oracle_error(faces, 256)['rms']:.2f})")
    centre = (v["p"].min(0) + v["p"].max(0)) / 2
    cams = camera_sweep(centre, (0.8, 1.6), (-20, 10, 40, 70), range(0, 360, 60))
    mesh = mesh_arrays(v, us, vs, soso)
    tex = bake_sphere(faces, 128)
    const_value = int(round(triangle_texels(uv, tris, red)[2].mean()))
    rows = {"fitted mask": [], "exact mask (mapping alone)": [], "constant mask": []}
    for c, t in cams:
        ref, cover = reference_image(faces, soso, mesh, tris, red, c, t)
        rows["fitted mask"].append((ref, port_image(tex, soso, mesh, tris, vm, c, t)[0], cover))
        rows["exact mask (mapping alone)"].append((ref, port_image(tex, soso, mesh, tris, vm, c, t, exact_red=red)[0], cover))
        rows["constant mask"].append((ref, port_image(tex, soso, mesh, tris, np.full(len(vm), const_value, np.uint8), c, t)[0], cover))
    for label, pairs in rows.items():
        r = error_summary(pairs, 200)
        print(f"  whole pass, {label}: rms {r['rms']:.2f} p99 {r['p99']:.1f} max {r['max']:.1f} (reference mean {r['ref_mean']:.1f}, {r['cameras']} cameras, {r['pixels']} px)")
    return stats


def main(argv):
    import halotags as ht
    if not argv or argv[0] not in ("report", "upgrade"):
        print(__doc__)
        return
    name = argv[argv.index("--map") + 1] if "--map" in argv else "a10"
    side = int(argv[argv.index("--side") + 1]) if "--side" in argv else SPHERE_SIDE
    m = ht.load_map(name)
    if argv[0] == "upgrade":   # the 2026-10-19 upgrade numbers: tessellation, pole treatments, sphere map size, minification, armor
        visor_study(m, quick="--quick" in argv)
        armor_study(m)
        return
    report(m, side)


# ---- the model record (convert_models.py, DCMD @80 env_off / @84 env_count) ----

# one per shader after the detail table (32 B aligned); only written when some shader is eligible, so a model without one is byte identical to before.
#   0 cube bitmap tag u32 (0xFFFFFFFF none: bitmaps.pak holds its SPHERE MAP at data index 0), 4 flags u16 (bit 0 eligible), 6 mapping u16 (1: sphere map, pole -Z),
#   8 perpendicular tint rgb f32 x3, 20 perpendicular brightness f32, 24 parallel tint rgb f32 x3, 36 parallel brightness f32,
#   40 reflection falloff distance f32, 44 reflection cutoff distance f32 (rasterizer_xbox_models.c:1748-1761), 48 mask scale f32 (a vertex pad byte of 255 = this),
#   52 ext u32 (bits 0..7: the lowest quality level that draws this shader, src/env_levels.h env_record_min_level; 0 in every older pak = level 1, the visor)
# Part record bytes 32..35 (the old pad): u16 index + 1 of the first tessellated alternative of the part (level 2), u16 index + 1 of the second (level 3).
ENV_ENTRY = struct.Struct("<IHH3ff3fffffI")   # 56 B
ENV_ELIGIBLE = 1
ENV_MAPPING_SPHERE_NEG_Z = 1
ENV_EMPTY = (0xFFFFFFFF, 0, 0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0)
_MASKS = {}


def reflection_mask(m, soso):
    """The shader's multipurpose map RED channel (the reflection mask: pixel shader constant 0x00FF0000 -> R1, rasterizer_xbox_models.c:936-945) as a
    uint8 image, or None when the shader has no multipurpose map (mask 1 everywhere)."""
    mp = soso["multipurpose map"]
    if not mp or not mp.tag:
        return None
    key = (id(m), mp.tag.index)
    if key not in _MASKS:
        import convert_bitmaps as cbm
        img = cbm.decode(m, mp.tag.node["bitmap data"][0])
        if img is None:
            _MASKS[key] = None
        else:
            arr = np.asarray(img)
            # Halo CE PC fp_plasmacannon_multipurpose[0] (a4r4g4b4) stores its reflection mask in alpha with RGB=0.
            if getattr(m, "is_pc", False) and arr.ndim == 3 and arr.shape[2] == 4 and arr[..., :3].max() == 0:
                _MASKS[key] = arr[..., 3].copy()
            else:
                _MASKS[key] = arr[..., 0].copy()
    return _MASKS[key]


def spec_for(shader):
    """The EnvSpec of a shader path, or None."""
    return ENV_SPECS.get(getattr(shader, "path", None))


def env_entry(soso, cube_tag, spec=None, mask_tag=None):
    """The record row of an eligible shader (spec: its EnvSpec, default the visor's). mask_tag: a ring sheen's mask bitmap (ring_sheen.py), in ext
    bits 8..31; cube_tag None: no cube (a sky ring's invented sheen). A GlassEnv `soso` is a glass record (glass_env_entry)."""
    if isinstance(soso, GlassEnv):
        return glass_env_entry(soso)
    spec = spec or ENV_SPECS[VISOR]
    perp, para = soso["perpendicular tint color"], soso["parallel tint color"]
    return (0xFFFFFFFF if cube_tag is None else cube_tag.index, ENV_ELIGIBLE, ENV_MAPPING_SPHERE_NEG_Z, float(perp[0]), float(perp[1]), float(perp[2]),
            float(soso["perpendicular brightness"]), float(para[0]), float(para[1]), float(para[2]), float(soso["parallel brightness"]),
            float(soso["reflection falloff distance"]), float(soso["reflection cutoff distance"]), 1.0,
            spec.min_level | (0 if mask_tag is None else mask_tag << 8))


def part_vertex_mask(m, soso, v, tris, uscale, vscale):
    """The pad bytes of one part's vertices (VOUT after decimation and reordering): the mask the runtime interpolates."""
    red = reflection_mask(m, soso)
    if red is None:
        return np.full(len(v), 255, np.uint8)
    uv = v["uv"].astype(np.float64) / 32767.0 * np.array([uscale * soso["map u scale"], vscale * soso["map v scale"]])
    if len(uv) and (uv.min() < -1e-6 or uv.max() > 1.0 + 1e-6):
        # Tiled uv (a weapon's or a scenery model's repeating map): the least squares fit walks one copy of the mask, so past 1 it would index off the picture.
        # The mask repeats as the PVR tiles it: sample it at each vertex with wrap addressing.
        return np.clip(np.rint(sample_wrap(red.astype(np.float64), uv[:, 0], uv[:, 1])), 0, 255).astype(np.uint8)
    return fit_vertex_mask(red, uv, tris)


if __name__ == "__main__":
    main(sys.argv[1:])
