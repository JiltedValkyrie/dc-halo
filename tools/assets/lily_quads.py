#!/usr/bin/env python3
"""Lily quads: a flat c10 lily pad cluster drawn as ONE horizontal quad over its own baked top-down texture (Halo: DCE DEPARTURE on looks only, her approval
2026-10-30, docs/archive/graphics/PROP_REDUCTIONS.md "Lily pad quads").  Same family as xfar.py (cross-quads), but one quad, because the pads are flat.

  python tools/assets/lily_quads.py --map c10 [--preview DIR]     # dry run: footprint, quad height, texture size per lily model (PNG previews with --preview)

Which models: LILY_MODELS, an explicit allow list of tag paths (never a heuristic), and only where her hand cut file is wired: the model's import/3d OBJ
(<map>/scenery/<name>/<name>.obj, the 2-triangle quad she approved) exists, its manifest entry is on and the key is not held (import_3d.HELD_CUTS).  The OBJ is the
switch; the quad itself is made here from the tag's own mesh, so the texture and the quad always share one frame.

Bake (PC only, numpy + PIL, no Blender):
  frame  the XY bounding box of every drawn vertex of the tag's best geometry; image right = +X, image row 0 = max Y; the box fills the whole square (non-square texels).
  render orthographic, looking down -Z, unlit (texel = the shader's base bitmap, as the game lights the quad like the pads), z-buffered (the upper pad wins),
         SUPER x the side, then a premultiplied box shrink with 1-bit alpha at 0.5 (xfar.shrink), colour bled into the transparent texels (bake_impostors.bleed).
  size   square, 256 when the footprint's long side is over SIZE_SPLIT wu, else 128.  ARGB1555, twiddled, VQ, mips (convert_bitmaps), about 24 KB at 256.
  quad   4 vertices, 2 triangles at z = the area-weighted mean z of the original faces, corners = the frame, normal +Z, UVs on the texel centres of the edge
         texels (no wrap bleed); the model's own shader (c10_lilypad: alpha tested, two sided), every other drawn part dropped, same nodes and placements.
The texture is a bitmaps.pak entry of its own under the LILY MODEL's tag index, data index 0 (bitmap_tag: a mode tag has no bitmap entry of its own, so the
key is free, and it is a tag the map's tagindex names: the steps that prune bitmaps.pak rows by tagindex, ff_terminal_model.py, keep it; the runtime's
find_entry takes any u32 and asset_tag_name gives the model's path in a log line).  The quad's shader record names it as its base bitmap (convert_models.py
cut_base), so the shared c10_lilypad bitmap, the bunches and the single pad are untouched.
"""
import sys
from pathlib import Path

import numpy as np
from PIL import Image

sys.path.insert(0, str(Path(__file__).resolve().parent))
import import_3d as i3  # noqa: E402

BS = chr(92)
LILY_MODELS = frozenset({   # tag paths, an explicit allow list
    BS.join(["levels", "c10", "scenery", "c10_lilypadcluster", "c10_lilypadcluster"]),
    BS.join(["levels", "c10", "scenery", "c10_lilypadclusterb", "c10_lilypadclusterb"]),
})
SIZE_SPLIT = 0.75          # wu: the footprint's long side above it -> 256 px, else 128 (lily/SPEC.md "Size rule")
SUPER = 2                  # render at SUPER x the side, then the box shrink
VERSION = 1                # bump when the bake's look changes


def bitmap_tag(tag):
    """The bitmaps.pak key of a lily model's baked bitmap: the model's own tag index (data index 0)."""
    return int(tag.index)


def model_key(tag, names):
    return names[tag.index]


def wanted(map_id, tag, names):
    """True when this model is a lily quad on this map: on the allow list and her hand cut OBJ is wired (exists, enabled, not held)."""
    if tag.path not in LILY_MODELS:
        return False
    key = model_key(tag, names)
    return (not i3.cut_held(map_id, key) and i3.model_file(map_id, key).exists()
            and i3.override_enabled(map_id, "model", key, True))


def best_geometry(n):
    """The geometry convert_models.py draws near for the first permutation: the first of super high .. super low that exists."""
    geoms = n["geometries"]
    for r in n["regions"]:
        for p in r["permutations"]:
            for slot in ("super high", "high", "medium", "low", "super low"):
                if 0 <= p[slot] < len(geoms):
                    return p[slot]
    return 0


def source(m, tag):
    """The tag's drawn mesh: dict(p (N,3) float, uv (N,2) texture space, v 0 = image row 0, tris (T,3), base (bitmap tag index or None), parts [(g, p)])."""
    import convert_bsp as cb
    import convert_models as cm
    n = tag.node
    us, vs = n["base map u scale"] or 1.0, n["base map v scale"] or 1.0
    gi = best_geometry(n)
    P, UV, T, parts, base = [], [], [], [], None
    off = 0
    for pi, part in enumerate(n["geometries"][gi]["parts"]):
        if not (part["vertex count"] and part["triangle count"]):
            continue
        v, tris = cm.read_part(m, part)
        si = part["shader index"]
        sh = n["shaders"][si]["shader"] if 0 <= si < len(n["shaders"]) else None
        b = cb.base_map(sh)[0] if sh else None
        if base is None:
            base = b
        elif b is not None and b != base:
            raise ValueError(f"{tag.path}: parts use two base bitmaps ({base}, {b}); a lily quad bakes one")
        P.append(v["p"].astype(np.float64))
        UV.append(np.stack([v["uv"][:, 0] / 32767.0 * us, v["uv"][:, 1] / 32767.0 * vs], -1))
        T.append(np.asarray(tris, np.int64).reshape(-1, 3) + off)
        off += len(v)
        parts.append((gi, pi))
    if not P:
        raise ValueError(f"{tag.path}: no drawn part")
    return dict(p=np.concatenate(P), uv=np.concatenate(UV), tris=np.concatenate(T), base=base, parts=parts, geometry=gi)


def footprint(src):
    """-> (lo (3,), hi (3,), zq): the drawn vertices' box and the area-weighted mean z of the faces."""
    p, t = src["p"], src["tris"]
    used = p[np.unique(t)]
    lo, hi = used.min(0), used.max(0)
    a = p[t]
    area = 0.5 * np.linalg.norm(np.cross(a[:, 1] - a[:, 0], a[:, 2] - a[:, 0]), axis=1)
    zc = a[:, :, 2].mean(1)
    zq = float((area * zc).sum() / area.sum()) if area.sum() > 0 else float(zc.mean())
    return lo, hi, zq


def side_for(lo, hi):
    return 256 if max(hi[0] - lo[0], hi[1] - lo[1]) > SIZE_SPLIT else 128


def sample(img, uv):
    """Bilinear, wrapped (the PVR repeats): img (H, W, 4) float, uv (N, 2) with u along x, v along rows -> (N, 4)."""
    h, w = img.shape[:2]
    x = uv[:, 0] * w - 0.5
    y = uv[:, 1] * h - 0.5
    x0, y0 = np.floor(x).astype(np.int64), np.floor(y).astype(np.int64)
    fx, fy = (x - x0)[:, None], (y - y0)[:, None]
    x0, x1, y0, y1 = x0 % w, (x0 + 1) % w, y0 % h, (y0 + 1) % h
    top = img[y0, x0] * (1 - fx) + img[y0, x1] * fx
    bot = img[y1, x0] * (1 - fx) + img[y1, x1] * fx
    return top * (1 - fy) + bot * fy


def render(src, texture, lo, hi, side):
    """Top-down orthographic, z-buffered (largest z wins), unlit -> (side, side, 4) uint8 RGBA (alpha = coverage x bitmap alpha, 1-bit)."""
    import xfar
    S = side * SUPER
    w, h = max(hi[0] - lo[0], 1e-6), max(hi[1] - lo[1], 1e-6)
    img = np.asarray(texture.convert("RGBA")).astype(np.float64) / 255.0
    px = (src["p"][:, 0] - lo[0]) / w * S
    py = (hi[1] - src["p"][:, 1]) / h * S
    pz = src["p"][:, 2]
    colour = np.zeros((S, S, 4))
    depth = np.full((S, S), -np.inf)
    for a, b, c in src["tris"]:
        xs, ys = px[[a, b, c]], py[[a, b, c]]
        x0, x1 = max(int(np.floor(xs.min())), 0), min(int(np.ceil(xs.max())), S - 1)
        y0, y1 = max(int(np.floor(ys.min())), 0), min(int(np.ceil(ys.max())), S - 1)
        if x0 > x1 or y0 > y1:
            continue
        gx, gy = np.meshgrid(np.arange(x0, x1 + 1) + 0.5, np.arange(y0, y1 + 1) + 0.5)
        den = (ys[1] - ys[2]) * (xs[0] - xs[2]) + (xs[2] - xs[1]) * (ys[0] - ys[2])
        if abs(den) < 1e-12:
            continue
        l0 = ((ys[1] - ys[2]) * (gx - xs[2]) + (xs[2] - xs[1]) * (gy - ys[2])) / den
        l1 = ((ys[2] - ys[0]) * (gx - xs[2]) + (xs[0] - xs[2]) * (gy - ys[2])) / den
        l2 = 1 - l0 - l1
        inside = (l0 >= -1e-9) & (l1 >= -1e-9) & (l2 >= -1e-9)
        if not inside.any():
            continue
        z = l0 * pz[a] + l1 * pz[b] + l2 * pz[c]
        rows, cols = np.nonzero(inside)
        rr, cc = rows + y0, cols + x0
        zz = z[rows, cols]
        uv = (l0[rows, cols, None] * src["uv"][a] + l1[rows, cols, None] * src["uv"][b] + l2[rows, cols, None] * src["uv"][c])
        texel = sample(img, uv)
        # the upper pad wins; an alpha-tested hole lets the one below through (the game's alpha test)
        win = (zz > depth[rr, cc]) & (texel[:, 3] >= 0.5)
        rr, cc = rr[win], cc[win]
        depth[rr, cc] = zz[win]
        colour[rr, cc] = texel[win]
    colour[..., 3] = np.where(np.isfinite(depth), colour[..., 3], 0.0)
    big = Image.fromarray((colour.clip(0, 1) * 255).round().astype(np.uint8), "RGBA")
    return xfar.shrink(big, side, side)


def quad_vertices(lo, hi, zq, side, n0=0, n1=255, w=32767, us=1.0, vs=1.0):
    """The quad as convert_models VOUT vertices + triangle list.  Corner order (minx, miny), (maxx, miny), (maxx, maxy), (minx, maxy); stored v 0 = image row 0 = max Y;
    UVs on the edge texels' centres."""
    import convert_models as cm
    e = 0.5 / side
    corners = [(lo[0], lo[1], e, 1 - e), (hi[0], lo[1], 1 - e, 1 - e), (hi[0], hi[1], 1 - e, e), (lo[0], hi[1], e, e)]
    v = np.zeros(4, cm.VOUT)
    for k, (x, y, u, t) in enumerate(corners):
        v["p"][k] = (x, y, zq)
        v["uv"][k] = (int(round(u / us * 32767)), int(round(t / vs * 32767)))
    v["n"] = (0, 0, 127)
    v["n0"], v["n1"], v["w"] = n0, n1, w
    return v, [0, 1, 2, 0, 2, 3]


class Bake:
    """One lily model's bake: frame, quad height, texture (PIL RGBA), bitmap tag."""

    def __init__(self, m, tag):
        import convert_bitmaps as cbm
        self.tag = tag
        self.bitmap = bitmap_tag(tag)
        self.src = source(m, tag)
        self.lo, self.hi, self.zq = footprint(self.src)
        self.side = side_for(self.lo, self.hi)
        bt = m.tags[self.src["base"]] if self.src["base"] is not None else None
        if bt is None or bt.cls != "bitm" or not bt.node["bitmap data"]:
            raise ValueError(f"{tag.path}: no base bitmap to bake")
        tex = cbm.decode(m, bt.node["bitmap data"][0])
        if tex is None:
            raise ValueError(f"{tag.path}: base bitmap {bt.path} cannot be decoded")
        self.source_bitmap = bt.path
        import bake_impostors as bi
        self.image = Image.fromarray(bi.bleed(render(self.src, tex, self.lo, self.hi, self.side)), "RGBA")

    def info(self):
        return dict(tag=self.tag.index, name=self.tag.path, bitmap_tag=self.bitmap, side=self.side, source_bitmap=self.source_bitmap,
                    footprint=[round(float(x), 4) for x in (self.lo[0], self.lo[1], self.hi[0], self.hi[1])], z=round(self.zq, 4),
                    source_tris=int(len(self.src["tris"])), coverage=round(float((np.asarray(self.image)[..., 3] > 0).mean()), 3), version=VERSION)


def overrides(m, tag):
    """convert_models.py OVERRIDE for a lily model: {(g, p): callable}: the first drawn part of every geometry becomes the quad (with base_bitmap), the others are dropped."""
    src = source(m, tag)   # geometry only: the model step renders nothing
    lo, hi, zq = footprint(src)
    side = side_for(lo, hi)
    n = tag.node
    us, vs = n["base map u scale"] or 1.0, n["base map v scale"] or 1.0
    res = {}
    for gi, g in enumerate(n["geometries"]):
        drawn = [pi for pi, p in enumerate(g["parts"]) if p["vertex count"] and p["triangle count"]]
        for k, pi in enumerate(drawn):
            if k:
                res[(gi, pi)] = i3.drop_part
                continue

            def build(v, old_tris):
                q, t = quad_vertices(lo, hi, zq, side, int(v["n0"][0]), int(v["n1"][0]), 32767, us, vs)
                return q, t
            build.base_bitmap = bitmap_tag(tag)
            build.lily = dict(footprint=[float(lo[0]), float(lo[1]), float(hi[0]), float(hi[1])], z=zq, side=side)
            res[(gi, pi)] = build
    return res


def bitmap_entries(m, map_id):
    """[(bitmap tag, (ow, oh, side, height, fmt, flags, mips, blob), info)] for the lily models wired on this map (convert_bitmaps.py appends them)."""
    import convert_bitmaps as cbm
    tags = m.find("mode")
    names = i3.model_names(tags)
    out = []
    for t in tags:
        if not wanted(map_id, t, names):
            continue
        b = Bake(m, t)
        levels = cbm.mip_chain(b.image, b.side)
        blob = cbm.vq_encode([cbm.pack_pixels(np.asarray(lv), cbm.FMT_1555) for lv in levels], cbm.FMT_1555, None, cbm.VQ_KMEANS_ITERS)
        info = b.info()
        info["bytes"] = len(blob)
        out.append((b.bitmap, (b.side, b.side, b.side, 0, cbm.FMT_1555, cbm.F_TWIDDLE | cbm.F_VQ | cbm.F_MIPS, len(levels), blob), info, b.image))
    return out


def main(argv):
    import halotags as ht
    name = argv[argv.index("--map") + 1] if "--map" in argv else "c10"
    prev = Path(argv[argv.index("--preview") + 1]) if "--preview" in argv else None
    m = ht.load_map(name)
    tags = m.find("mode")
    names = i3.model_names(tags)
    for t in tags:
        if t.path not in LILY_MODELS:
            continue
        if not wanted(name, t, names):
            print(f"  {t.path}: not wired on {name} (no OBJ, disabled or held)")
            continue
        b = Bake(m, t)
        print(f"  {t.path}: {b.info()}")
        if prev:
            prev.mkdir(parents=True, exist_ok=True)
            b.image.save(prev / f"lily_{t.index:04d}_{b.side}.png")


if __name__ == "__main__":
    main(sys.argv[1:])
