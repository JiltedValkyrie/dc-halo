"""The Halo 2 Chief's baked armour light (#chief-wiring, 2026-12-10): the relief gain and the sheen layer that tools/assets/outpost_mark_vi_f.py
armour_diffuse multiplies and adds into his one armour map. Plain numpy, no Blender, deterministic (a fixed sample set, no random numbers).

Both are rendered in the 512 px picture of his top level, without the emblem (material 3) and the visor (material 2):
  relief_gain   I = 1 + 1.25 min(D, 0) + 0.5 max(D, 0), D = n_bump . L - n_smooth . L, one float a texel (1 outside the islands)
  sheen_layer   GGX glossy at roughness 0.32 seen along the smooth normal: the sun along L (energy 4, shadowed by one ray a texel against every
                triangle) and a sky gradient (0.02 to (0.35, 0.37, 0.40) by -R.z, 64 fixed Hammersley samples), times the diffuse alpha (his
                reflection mask), linear, a 4 px margin round the islands; uint8 RGB
L = normalize(0.55, -0.45, 0.70). The normal map is Halo 2's masterchief_bump as decoded (h2map p8_bump_image: green up the picture), read in the
v-up uv frame with no flip. The mesh goes through the same rounding as the approved bake's OBJ file (positions and uvs 6 decimals, normals 5), so the
output is byte for byte the approved one. The sheen takes about 45 s (brute force shadow rays); callers cache it (sheen_cached)."""
from __future__ import annotations

import hashlib
from pathlib import Path

import numpy as np

SIDE = 512
ROUGH = 0.32
SUN_ENERGY = 4.0
SKY0, SKY1 = np.array([0.02, 0.02, 0.02]), np.array([0.35, 0.37, 0.40])
SAMPLES = 64
SHADOW_EPS = 0.0005
MARGIN = 4
VISOR_MATERIAL = 2


def light() -> np.ndarray:
    L = np.array([0.55, -0.45, 0.70])
    return L / np.linalg.norm(L)


def _mesh(top: dict, emblem: int):
    """The top level without the emblem and the visor, per corner, as the OBJ round trip gives it: positions (t, 3, 3), uvs v up (t, 3, 2), unit normals."""
    mats = np.asarray(top["materials"])
    tris = np.asarray(top["triangles"])[(mats != emblem) & (mats != VISOR_MATERIAL)]
    pos = np.round(np.asarray(top["positions"], np.float64), 6)
    uv = np.asarray(top["uvs"], np.float64)
    uv = np.round(np.stack([uv[:, 0], 1.0 - uv[:, 1]], 1), 6)
    nrm = np.round(np.asarray(top["normals"], np.float64), 5)
    P, UV, N = pos[tris], uv[tris], nrm[tris]
    N = N / np.linalg.norm(N, axis=2, keepdims=True)
    return P, UV, N


class _Raster:
    """The mesh rasterised into the 512 picture (rows top down: v_pic = 1 - v), with the smooth normal and the uv tangent frame at each texel."""

    def __init__(self, P, UV, N):
        self.P, self.UV, self.N = P, UV, N
        e1, e2 = P[:, 1] - P[:, 0], P[:, 2] - P[:, 0]
        self.e1, self.e2 = e1, e2
        d1, d2 = UV[:, 1] - UV[:, 0], UV[:, 2] - UV[:, 0]
        r = d1[:, 0] * d2[:, 1] - d2[:, 0] * d1[:, 1]
        r = np.where(np.abs(r) < 1e-12, 1e-12, r)
        Tt = (e1 * d2[:, 1:2] - e2 * d1[:, 1:2]) / r[:, None]
        Bt = (e2 * d1[:, 0:1] - e1 * d2[:, 0:1]) / r[:, None]
        key = np.round(np.concatenate([P, UV, N], 2).reshape(-1, 8), 5)   # the tangents averaged per (position, uv, normal) corner
        _, grp = np.unique(key, axis=0, return_inverse=True)
        grp = grp.reshape(-1)
        Tc = np.zeros((grp.max() + 1, 3)); np.add.at(Tc, grp, np.repeat(Tt, 3, 0))
        Bc = np.zeros((grp.max() + 1, 3)); np.add.at(Bc, grp, np.repeat(Bt, 3, 0))
        T, B = Tc[grp].reshape(-1, 3, 3), Bc[grp].reshape(-1, 3, 3)
        tri = np.full((SIDE, SIDE), -1, np.int64)
        bary = np.zeros((SIDE, SIDE, 3))
        pix = UV.copy()
        pix[..., 1] = 1.0 - pix[..., 1]
        pix *= SIDE
        for t in range(len(P)):
            q = pix[t]
            x0, x1 = int(np.floor(q[:, 0].min())), int(np.ceil(q[:, 0].max()))
            y0, y1 = int(np.floor(q[:, 1].min())), int(np.ceil(q[:, 1].max()))
            x0, y0, x1, y1 = max(x0, 0), max(y0, 0), min(x1, SIDE - 1), min(y1, SIDE - 1)
            if x1 < x0 or y1 < y0:
                continue
            xs, ys = np.meshgrid(np.arange(x0, x1 + 1) + 0.5, np.arange(y0, y1 + 1) + 0.5)
            a, b, c = q
            den = (b[1] - c[1]) * (a[0] - c[0]) + (c[0] - b[0]) * (a[1] - c[1])
            if abs(den) < 1e-12:
                continue
            w0 = ((b[1] - c[1]) * (xs - c[0]) + (c[0] - b[0]) * (ys - c[1])) / den
            w1 = ((c[1] - a[1]) * (xs - c[0]) + (a[0] - c[0]) * (ys - c[1])) / den
            w2 = 1 - w0 - w1
            m = (w0 >= -1e-6) & (w1 >= -1e-6) & (w2 >= -1e-6)
            yy, xx = (ys[m] - 0.5).astype(int), (xs[m] - 0.5).astype(int)
            tri[yy, xx] = t
            bary[yy, xx] = np.stack([w0[m], w1[m], w2[m]], 1)
        self.fill = tri >= 0
        self.ti, self.bw = tri[self.fill], bary[self.fill]
        self.ys, self.xs = np.nonzero(self.fill)
        n_s = self.interp(N)
        self.n_s = n_s / np.linalg.norm(n_s, axis=1, keepdims=True)
        tg, bt = self.interp(T), self.interp(B)
        tg -= self.n_s * (tg * self.n_s).sum(1, keepdims=True)
        tg /= np.linalg.norm(tg, axis=1, keepdims=True) + 1e-20
        sign = np.sign((np.cross(self.n_s, tg) * bt).sum(1, keepdims=True))
        sign[sign == 0] = 1
        self.tg, self.bn = tg, np.cross(self.n_s, tg) * sign

    def interp(self, A):
        return (A[self.ti] * self.bw[..., None]).sum(1)

    def bumped(self, normal_rgb: np.ndarray) -> np.ndarray:
        """The normal map's normal at each texel (x = 2r - 1, y = 2g - 1, z = 2b - 1 in the v-up frame, no flip)."""
        ts = normal_rgb[self.ys, self.xs] * 2 - 1
        n = self.tg * ts[:, 0:1] + self.bn * ts[:, 1:2] + self.n_s * ts[:, 2:3]
        return n / np.linalg.norm(n, axis=1, keepdims=True)


def _inputs(mp, hc):
    top = hc.model_levels(mp, hc.CHIEF)["levels"][-1]
    normal = np.asarray(mp.bitmap(hc.BUMP).convert("RGB")).astype(np.float64) / 255.0
    mask = np.asarray(mp.bitmap(hc.DIFFUSE).convert("RGBA"))[..., 3].astype(np.float64) / 255.0
    return _mesh(top, hc.EMBLEM_MATERIAL), normal, mask


def relief_gain(mp=None) -> np.ndarray:
    """The relief gain, float32 (512, 512)."""
    import h2_chief as hc
    mp = mp or hc.open_maps()
    (P, UV, N), normal, _mask = _inputs(mp, hc)
    r = _Raster(P, UV, N)
    L = light()
    n = r.bumped(normal)
    D = (n * L).sum(1) - (r.n_s * L).sum(1)
    out = np.ones((SIDE, SIDE), np.float32)
    out[r.fill] = 1 + 1.25 * np.minimum(D, 0) + 0.5 * np.maximum(D, 0)
    return out


def sheen_layer(mp=None) -> np.ndarray:
    """The sheen, uint8 RGB (512, 512, 3), linear."""
    import h2_chief as hc
    mp = mp or hc.open_maps()
    (P, UV, N), normal, mask_img = _inputs(mp, hc)
    r = _Raster(P, UV, N)
    L = light()
    n = r.bumped(normal)
    v = r.n_s
    mask = mask_img[r.ys, r.xs]
    a2 = (ROUGH * ROUGH) ** 2

    def G1(c):
        c = np.clip(c, 1e-6, 1)
        return 2 * c / (c + np.sqrt(a2 + (1 - a2) * c * c))

    def D(c):
        return a2 / (np.pi * ((c * c) * (a2 - 1) + 1) ** 2)
    nv = np.clip((n * v).sum(1), 1e-4, 1)
    h = L + v
    h /= np.linalg.norm(h, axis=1, keepdims=True)
    nl, nh = (n * L).sum(1), (n * h).sum(1)
    sun = np.where(nl > 0, D(np.clip(nh, 0, 1)) * G1(nl) * G1(nv) / (4 * np.clip(nl, 1e-4, 1) * nv) * SUN_ENERGY * np.clip(nl, 0, 1), 0)
    sun = np.where((v * L).sum(1) > -1, sun, 0)
    k = np.arange(SAMPLES)
    u1 = (k + 0.5) / SAMPLES
    u2 = np.array([int(f"{i:032b}"[::-1], 2) / 2 ** 32 for i in k])
    cos_t = np.sqrt((1 - u1) / (1 + (a2 - 1) * u1))
    sin_t = np.sqrt(1 - cos_t ** 2)
    phi = 2 * np.pi * u2
    hl = np.stack([sin_t * np.cos(phi), sin_t * np.sin(phi), cos_t], 1)
    ax = np.where(np.abs(n[:, 2:3]) < 0.999, np.array([[0, 0, 1.0]]), np.array([[1.0, 0, 0]]))
    tx = np.cross(ax, n)
    tx /= np.linalg.norm(tx, axis=1, keepdims=True)
    ty = np.cross(n, tx)
    sky = np.zeros((len(n), 3))
    for j in range(SAMPLES):
        hh = tx * hl[j, 0] + ty * hl[j, 1] + n * hl[j, 2]
        vh = (v * hh).sum(1, keepdims=True)
        l = 2 * vh * hh - v
        nl_, nh_ = (n * l).sum(1), hl[j, 2]
        fac = np.clip(-l[:, 2], 0, 1)[:, None]   # the sky by -R.z
        env = SKY0 + (SKY1 - SKY0) * fac
        w = np.where(nl_ > 0, G1(nl_) * G1(nv) * vh[:, 0] / (nh_ * nv), 0)
        sky += env * w[:, None]
    sky /= SAMPLES
    # the sun's shadow: one ray a texel towards L against every triangle (Moller-Trumbore), in chunks
    pos = r.interp(r.P) + r.n_s * SHADOW_EPS
    A0, E1, E2 = r.P[:, 0], r.e1, r.e2
    pv = np.cross(L, E2)
    det = (E1 * pv).sum(1)
    ok = np.abs(det) > 1e-12
    inv = np.where(ok, 1 / np.where(ok, det, 1), 0)
    lit = np.ones(len(pos), bool)
    for s0 in range(0, len(pos), 2048):
        o = pos[s0:s0 + 2048][:, None, :]
        tv = o - A0[None]
        u = (tv * pv[None]).sum(2) * inv[None]
        qv = np.cross(tv, E1[None])
        vv = (qv * L).sum(2) * inv[None]
        tt = (qv * E2[None]).sum(2) * inv[None]
        lit[s0:s0 + 2048] = ~(ok[None] & (u >= 0) & (vv >= 0) & (u + vv <= 1) & (tt > 1e-5)).any(1)
    rad = (sun * lit)[:, None] + sky
    rad *= mask[:, None]
    out = np.zeros((SIDE, SIDE, 3))
    out[r.fill] = rad
    f = r.fill.copy()
    for _ in range(MARGIN):   # grow the islands by the mean of their filled neighbours
        acc, cnt = np.zeros_like(out), np.zeros((SIDE, SIDE))
        for dy, dx in ((0, 1), (0, -1), (1, 0), (-1, 0), (1, 1), (1, -1), (-1, 1), (-1, -1)):
            sh, sf = np.roll(np.roll(out, dy, 0), dx, 1), np.roll(np.roll(f, dy, 0), dx, 1)
            acc += sh * sf[..., None]
            cnt += sf
        grow = (~f) & (cnt > 0)
        out[grow] = acc[grow] / cnt[grow][:, None]
        f |= grow
    return np.rint(np.clip(out, 0, 1) * 255).astype(np.uint8)


def _source_key(mp, hc) -> str:
    """A hash of everything the two layers read (the mesh, both maps, this file), for the cache."""
    (P, UV, N), normal, mask = _inputs(mp, hc)
    h = hashlib.sha256()
    for a in (P, UV, N, normal, mask):
        h.update(np.ascontiguousarray(a).tobytes())
    h.update(Path(__file__).read_bytes())
    return h.hexdigest()[:16]


def cached(mp=None, cache_dir: Path | None = None):
    """(relief_gain, sheen_layer), from cache_dir when its key matches, else rendered and stored there (assets_build/chief_sheen by default)."""
    import h2_chief as hc
    mp = mp or hc.open_maps()
    if id(mp) in _MEMO:   # one build asks for every colour copy: the key and the arrays once per open map set
        return _MEMO[id(mp)]
    cache_dir = Path(cache_dir) if cache_dir else Path(__file__).resolve().parents[2] / "assets_build" / "chief_sheen"
    key = _source_key(mp, hc)
    path = cache_dir / f"chief_sheen_{key}.npz"
    if path.is_file():
        with np.load(path) as z:
            relief, sheen = z["relief"], z["sheen"]
    else:
        relief, sheen = relief_gain(mp), sheen_layer(mp)
        cache_dir.mkdir(parents=True, exist_ok=True)
        tmp = path.with_suffix(".tmp.npz")
        np.savez(tmp, relief=relief, sheen=sheen)
        tmp.replace(path)
    _MEMO[id(mp)] = (relief, sheen)
    return relief, sheen


_MEMO: dict = {}
