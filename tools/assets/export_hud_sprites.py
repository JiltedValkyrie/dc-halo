#!/usr/bin/env python3
"""Export the sprite sequence tables of the HUD bitmaps as a small runtime pak.

  python tools/assets/export_hud_sprites.py [--map a10]

Input:  assets_build/<map>/bitmaps.json (written by convert_bitmaps.py)
Output: assets_build/<map>/hud_sprites.pak

bitmaps.pak holds only the textures. OpenCE HUD tags pick a sprite by (bitmap tag, sequence_index) and a frame inside
that sequence (interface/hud_draw.c hud_draw_bitmap_internal), so the runtime needs the sequence -> sprite rectangle
table. Textures are resampled to side x side, so rectangles stay normalized; the pixel size of a sprite is
(right - left) * orig_w by (bottom - top) * orig_h with orig_w/orig_h from the bitmaps.pak entry.

Layout (little endian):
  'DCHS' | tag_count u32 | seq_count u32 | sprite_count u32
  tag_count x { tag_index u32, first_seq u32, seq_count u32 }
  seq_count x { first_sprite u32, sprite_count u32 }
  sprite_count x { data_index u16, pad u16, left, top, right, bottom, reg_x, reg_y f32 }   (28 bytes)
  meter_count u32, meter_count x { sprite_index u32, first_pip u32, pip_count u32 }, then pips x
      { xl0, xr0, y0, xl1, xr1, y1 f32, alpha u16, pad u16 }                                 (28 bytes)

Meter bitmaps (hud_unit_meters, hud_ammo_meters) carry the fill threshold in the texel alpha: OpenCE's meter pixel shader
(hud_draw_meter, interface/hud_draw.c:1863, rasterizer_xbox_dynavobgeom.c) lights a texel when its alpha is within the
alpha computed from the meter value (alpha_multiplier * value + alpha_bias).  The PVR cannot threshold per texel, so the
tool turns each threshold's texels (a pip, mostly a slanted stripe) into a few straight-edged bands. A pip is a quad
(xl0, xr0) at y0 and (xl1, xr1) at y1, all 0..1 of the sprite rectangle, with its threshold alpha. The runtime draws the
pips whose alpha is within the lit alpha as flat quads, those up to the flash alpha in the flash colour, and every pip in
the empty colour: exactly OpenCE's texel test, with the shape coming from geometry.

Cost: a pip is four vertices on the TA every frame. An over-MAX_QUADS sprite is refitted with a looser edge tolerance (x1.5 per try,
at most HARD_TOLERANCE px), never by merging thresholds. On a10 this does not lower the counts (the pieces of one alpha are
disconnected stripe profiles, not noisy edges); tests/test_hud.py bounds the tables. docs/HUD.md, Dreamcast adaptation 2.
"""
import json
import struct
import sys
from pathlib import Path

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parent))
import convert_bitmaps as cb  # noqa: E402
import halotags as ht  # noqa: E402

ROOT = Path(__file__).resolve().parents[2]
CLASS_REACH = 1         # texel alphas this close to a pip's commonest alpha belong to it (DXT / resampling noise)
EDGE_TOLERANCE = 1.2    # pixels a row edge may stray from the band's straight edge
MAX_QUADS = 500         # per sprite; over it the edge tolerance is loosened, step by step up to HARD_TOLERANCE
HARD_TOLERANCE = 4.0    # pixels: never coarser, whatever the count (docs/HUD.md, TA bandwidth adaptation)


def wanted(name):
    n = name.lower()
    return "\\hud" in n or n.startswith("ui\\") or "scope" in n


def alpha_classes(counts, reach):
    """{alpha: class alpha}. counts: {alpha: texel count}. The commonest alpha is a pip's threshold; values within `reach` of it
    (DXT / resampling noise) join it and the class takes their highest value. Repeat with the rest."""
    out = {}
    for v in sorted(counts, key=lambda a: (-counts[a], a)):
        if v in out:
            continue
        group = [u for u in counts if u not in out and abs(u - v) <= reach]
        top = max(group)
        for u in group:
            out[u] = top
    return out


def line_fit(rows, i, k, col):
    """Least-squares line through column `col` of rows[i..k] against the row index: (value at i, slope per row, worst error)."""
    n = k - i + 1
    ts = np.arange(n, dtype=float)
    vs = np.array([rows[t][col] for t in range(i, k + 1)], dtype=float)
    if n == 1:
        return vs[0], 0.0, 0.0
    slope, base = np.polyfit(ts, vs, 1)
    return base, slope, float(np.abs(base + slope * ts - vs).max())


def fit_bands(rows, tolerance):
    """rows: [(y, left, right_exclusive)] of consecutive rows -> [(y0, y1, xl0, xr0, xl1, xr1)] straight-edged bands."""
    bands, i = [], 0
    while i < len(rows):
        j = i
        while j + 1 < len(rows):
            bl, sl, el = line_fit(rows, i, j + 1, 1)
            br, sr, er = line_fit(rows, i, j + 1, 2)
            n = j + 1 - i
            top = (br - sr * 0.5) - (bl - sl * 0.5)
            bottom = (br + sr * (n + 0.5)) - (bl + sl * (n + 0.5))
            if el <= tolerance and er <= tolerance and top >= 0.5 and bottom >= 0.5:   # the edges must not cross
                j += 1
            else:
                break
        bl, sl, _ = line_fit(rows, i, j, 1)
        br, sr, _ = line_fit(rows, i, j, 2)
        n = j - i
        # the edge lines pass through the row centres; the band spans the row tops and bottoms
        bands.append((rows[i][0], rows[j][0] + 1, bl - sl * 0.5, br - sr * 0.5, bl + sl * (n + 0.5), br + sr * (n + 0.5)))
        i = j + 1
    return bands


def pips_of(a, tolerance=EDGE_TOLERANCE, reach=CLASS_REACH):
    """a: 2D int array of texel alphas -> [(alpha, xl0, xr0, y0, xl1, xr1, y1)] ascending alpha, coordinates 0..1."""
    sh, sw = a.shape
    values, counts = np.unique(a[a > 0], return_counts=True)
    klass = alpha_classes({int(v): int(c) for v, c in zip(values, counts)}, reach)
    runs = []   # (row, left, right_exclusive, class)
    for y in range(sh):
        x = 0
        while x < sw:
            if a[y, x] <= 0:
                x += 1
                continue
            c = klass[int(a[y, x])]
            e = x
            while e < sw and a[y, e] > 0 and klass[int(a[y, e])] == c:
                e += 1
            runs.append((y, x, e, c))
            x = e
    parent = list(range(len(runs)))

    def find(i):
        while parent[i] != i:
            parent[i] = parent[parent[i]]
            i = parent[i]
        return i
    by_row = {}
    for i, r in enumerate(runs):
        by_row.setdefault(r[0], []).append(i)
    for i, r in enumerate(runs):   # runs of one class in adjacent rows that overlap are one pip
        for j in by_row.get(r[0] + 1, []):
            s = runs[j]
            if s[3] == r[3] and s[1] < r[2] and r[1] < s[2]:
                parent[find(j)] = find(i)
    comps = {}
    for i in range(len(runs)):
        comps.setdefault(find(i), []).append(runs[i])
    out = []
    for comp in comps.values():
        rows = sorted(comp)
        ys = [r[0] for r in rows]
        if ys == list(range(ys[0], ys[0] + len(ys))):
            chains = [[(r[0], r[1], r[2]) for r in rows]]
        else:   # a row holds two runs (a fork): each run is a one-row band of its own
            chains = [[(r[0], r[1], r[2])] for r in rows]
        for chain in chains:
            for y0, y1, xl0, xr0, xl1, xr1 in fit_bands(chain, tolerance):
                xl0, xr0, xl1, xr1 = (min(max(v, 0.0), float(sw)) for v in (xl0, xr0, xl1, xr1))   # extrapolated edges stay in the sprite
                if xr0 - xl0 < 0.5:   # and a band never pinches shut
                    xl0, xr0 = max(xl0 - 0.25, 0.0), min(xr0 + 0.25, float(sw))
                if xr1 - xl1 < 0.5:
                    xl1, xr1 = max(xl1 - 0.25, 0.0), min(xr1 + 0.25, float(sw))
                out.append((rows[0][3], xl0 / sw, xr0 / sw, y0 / sh, xl1 / sw, xr1 / sw, y1 / sh))
    if len(out) > MAX_QUADS and tolerance < HARD_TOLERANCE:   # coarser edges, never merged thresholds
        return pips_of(a, min(tolerance * 1.5, HARD_TOLERANCE), reach)
    out.sort()
    return out


def meter_pips(m, sprite, bd):
    """The pips of one metered sprite (sprite = (bitmap, left, top, right, bottom, ...)); [] when it cannot be decoded."""
    img = cb.decode(m, bd)
    if img is None:
        return []
    a = np.asarray(img)[..., 3].astype(int)
    h, w = a.shape
    x0, x1 = int(round(sprite[1] * w)), int(round(sprite[3] * w))
    y0, y1 = int(round(sprite[2] * h)), int(round(sprite[4] * h))
    if x1 <= x0 or y1 <= y0:
        return []
    return pips_of(a[y0:y1, x0:x1])


def build(infos, m=None):
    tags, seqs, sprites = [], [], []
    meters = []   # (sprite_index, [pip])
    nodes = {}
    if m is not None:
        nodes = {t.index: t.node for t in m.find("bitm")}
    for info in sorted(infos, key=lambda i: i.get("tag", 0)):
        if "error" in info or not wanted(info["name"]):
            continue
        first_seq = len(seqs)
        for seq in info["sequences"]:
            first = len(sprites)
            for sp in seq["sprites"]:
                sprites.append((sp["bitmap"], sp["left"], sp["top"], sp["right"], sp["bottom"], sp["reg"][0], sp["reg"][1]))
                if "meter" in info["name"].lower() and info["tag"] in nodes:
                    bds = nodes[info["tag"]]["bitmap data"]
                    if sp["bitmap"] < len(bds):
                        pips = meter_pips(m, sprites[-1], bds[sp["bitmap"]])
                        if pips:
                            meters.append((len(sprites) - 1, pips))
            if not seq["sprites"]:   # a plain bitmap sequence (bitmap_group_get_bitmap_from_sequence): whole bitmaps first .. first+count
                for i in range(max(seq["count"], 1)):
                    sprites.append((seq["first"] + i, 0.0, 0.0, 1.0, 1.0, 0.0, 0.0))
            seqs.append((first, len(sprites) - first))
        tags.append((info["tag"], first_seq, len(seqs) - first_seq))
    out = bytearray(b"DCHS" + struct.pack("<III", len(tags), len(seqs), len(sprites)))
    for t in tags:
        out += struct.pack("<III", *t)
    for s in seqs:
        out += struct.pack("<II", *s)
    for s in sprites:
        out += struct.pack("<HHffffff", s[0], 0, *s[1:])
    out += struct.pack("<I", len(meters))
    first = 0
    for idx, pips in meters:
        out += struct.pack("<III", idx, first, len(pips))
        first += len(pips)
    for _, pips in meters:
        for alpha, xl0, xr0, y0, xl1, xr1, y1 in pips:
            out += struct.pack("<ffffffHH", xl0, xr0, y0, xl1, xr1, y1, alpha, 0)
    return bytes(out), len(tags), len(seqs), len(sprites), len(meters)


def main(argv):
    name = "a10"
    if "--map" in argv:
        name = argv[argv.index("--map") + 1]
    base = ROOT / "assets_build" / name
    infos = json.loads((base / "bitmaps.json").read_text())
    data, nt, ns, nsp, nm = build(infos, ht.load_map(name))
    (base / "hud_sprites.pak").write_bytes(data)
    print(f"hud_sprites.pak: {nt} bitmaps, {ns} sequences, {nsp} sprites, {nm} metered, {len(data)} bytes")


if __name__ == "__main__":
    main(sys.argv[1:])
