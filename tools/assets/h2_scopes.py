#!/usr/bin/env python3
r"""Halo 2 gun zoom pictures (scope overlays) as flat shapes, no texture.

Builds the scope section that mp_h2_weapons.py appends to the multiplayer weapons.bin.

  python tools/assets/h2_scopes.py --map zanzibar [--sheet out.png]

prints each gun's layers and checks the drawn shapes against the bitmaps."""
import struct
import sys
from pathlib import Path

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parent))

BS = chr(92)
# mp_h2_guns keys of the zooming guns
GUNS = ("battle_rifle", "covenant_carbine", "sniper_rifle", "rocket_launcher", "beam_rifle")
HUD_OF = {"covenant_carbine": "carbine"}   # a gun whose HUD tag has another name

# Bitmap tag (bitm): bitmaps block, then one entry per bitmap.
BITM_BITMAPS = 0x44
BITM_ENTRY = 0x74
BITM_SIZE = 0x4          # i16 width, height
BITM_FORMAT = 0xC        # u16 format
BITM_LOCATOR = 0x1C      # u32 raw data locator
BITM_DATA_SIZE = 0x34    # u32 raw data size
ROW_ALIGN = 64           # a pixel row is padded to 64 bytes
# Bitmap tag sequences block: 0x3C bytes each, first bitmap index (i16) at +0x20.
BITM_SEQUENCES = 0x3C
SEQUENCE_SIZE = 0x3C
SEQUENCE_FIRST = 0x20

# HUD tag (nhdt): bitmap widgets block, 100 bytes each. Field meanings are this file's reading.
NHDT_WIDGETS = 0x08
WIDGET_SIZE = 0x64
WIDGET_NAME = 0x00       # string id
WIDGET_SHOWS = 0x08      # u16 zoom levels it shows at (ZOOM_1, ZOOM_2)
WIDGET_FLAGS = 0x1E      # u16 FLIP_X, FLIP_Y, MASK_FLAGS
WIDGET_BITMAP = 0x24     # tag datum
WIDGET_SHADER = 0x2C     # tag datum
WIDGET_SEQUENCE = 0x30   # u8 sequence of the bitmap
WIDGET_POS = 0x34        # i16 x, y: top left corner, px from the screen's centre at 640 x 480
ZOOM_1, ZOOM_2 = 0x80, 0x100
# 1 flip left to right, 2 flip top to bottom, 0x1C mirror across both centre lines and
# stretch to the screen (the scope mask: its bitmap is the screen's top left quarter)
FLIP_X, FLIP_Y, MASK_FLAGS = 1, 2, 0x1C
# ui\hud\default +0x318, the Halo 2 HUD blue (assumed: the colour the tinted shader draws)
HUD_BLUE = (117, 186, 255)
SHADER_TINTED = "widget_simple_flash_red"   # the bitmap's blue channel in the HUD colour
SHADER_PLAIN = "scope_masks"                # the bitmap as it is: black, its alpha

MASK_UNIT = 8192        # a mask vertex: x, y in 1 / MASK_UNIT of the screen's width, height
PIECE_UNIT = 4          # a piece vertex: quarter pixels from the screen's centre
AXIS_PAD = 3            # px past a centre line (contours)
SIMPLIFY = 0.6          # px of the source bitmap (about 1.5 px on screen once stretched)
# an alpha value is a level of the mask when at least this share of its pixels hold it
# (values within LEVEL_MERGE count as one)
LEVEL_SHARE = 0.005
LEVEL_MERGE = 24
MAX_LEVELS = 3
# a piece's alpha is drawn as the nearest of PIECE_LEVELS; under PIECE_MIN nothing
PIECE_LEVELS = (112, 255)
PIECE_MIN = 48
LAYER_MASK, LAYER_PIECE = 0, 1


# ---- reading the tags ----

def _u32(mp, offset):
    return struct.unpack_from("<I", mp.m, offset)[0]


def bitmap_alpha(mp, name: str, index: int):
    """bitmap `index` of a linear a8r8g8b8 or a8 bitmap -> (h, w, 4) RGBA uint8"""
    o = mp.tag_offset("bitm", name)
    n, bo = mp.block(o, BITM_BITMAPS)
    if index >= n:
        raise ValueError(f"{name}: bitmap {index} of {n}")
    b = bo + BITM_ENTRY * index
    w, h = struct.unpack_from("<hh", mp.m, b + BITM_SIZE)
    fmt, = struct.unpack_from("<H", mp.m, b + BITM_FORMAT)
    locator = _u32(mp, b + BITM_LOCATOR)
    size = _u32(mp, b + BITM_DATA_SIZE)
    import h2map
    kind = h2map.BITMAP_FORMATS.get(fmt)
    bpp = {"a8r8g8b8": 4, "a8": 1}.get(kind)
    if not bpp:
        raise ValueError(f"{name}: bitmap format {kind}")
    pitch = (w * bpp + ROW_ALIGN - 1) // ROW_ALIGN * ROW_ALIGN
    raw = np.frombuffer(mp.raw(locator, size)[:pitch * h], np.uint8)
    a = raw.reshape(h, pitch)[:, :w * bpp]
    if bpp == 1:
        return np.stack([np.full_like(a, 255)] * 3 + [a], -1)
    a = a.reshape(h, w, 4)
    return np.stack([a[..., 2], a[..., 1], a[..., 0], a[..., 3]], -1)


def sequence_bitmap(mp, name: str, sequence: int) -> int:
    """the first bitmap of a bitmap tag's sequence"""
    n, so = mp.block(mp.tag_offset("bitm", name), BITM_SEQUENCES)
    if sequence >= n:
        raise ValueError(f"{name}: sequence {sequence} of {n}")
    return struct.unpack_from("<h", mp.m, so + SEQUENCE_SIZE * sequence + SEQUENCE_FIRST)[0]


def widgets(mp, gun: str):
    """the scope widgets of a gun's HUD: dicts name, bitmap, shader, sequence, x, y,
    zoom (bit 0 the first level, bit 1 the second), flags"""
    o = mp.tag_offset("nhdt", BS.join(["ui", "hud", HUD_OF.get(gun, gun)]))
    n, bo = mp.block(o, NHDT_WIDGETS)
    out = []
    for i in range(n):
        e = bo + WIDGET_SIZE * i
        bitmap = mp.ref_name(_u32(mp, e + WIDGET_BITMAP))
        if BS.join(["new_hud", "scope_masks"]) not in bitmap:
            continue
        shader = mp.ref_name(_u32(mp, e + WIDGET_SHADER)).split(BS)[-1]
        shows, = struct.unpack_from("<H", mp.m, e + WIDGET_SHOWS)
        flags, = struct.unpack_from("<H", mp.m, e + WIDGET_FLAGS)
        x, y = struct.unpack_from("<2h", mp.m, e + WIDGET_POS)
        zoom = (1 if shows & ZOOM_1 else 0) | (2 if shows & ZOOM_2 else 0)
        if not zoom or shader not in (SHADER_PLAIN, SHADER_TINTED):
            name = mp.sid(_u32(mp, e + WIDGET_NAME))
            raise ValueError(f"{gun}: widget {name} shows {shows:#x}, shader {shader}: not read")
        out.append(dict(name=mp.sid(_u32(mp, e + WIDGET_NAME)), bitmap=bitmap, shader=shader,
                        sequence=mp.m[e + WIDGET_SEQUENCE], x=x, y=y, zoom=zoom, flags=flags))
    return out


def _widget_image(mp, wd):
    return bitmap_alpha(mp, wd["bitmap"], sequence_bitmap(mp, wd["bitmap"], wd["sequence"]))


# ---- the mask: nested alpha regions as triangles ----
# The mask is traced into nested regions, one per alpha level, each drawn over the one before
# with the alpha that composes to its level, so no seam opens between two levels.
# Marching squares on the alpha, Douglas-Peucker, ear clipping with the holes bridged.

def alpha_levels(alpha):
    """the mask's alpha levels (0..255, ascending): the values held by at least LEVEL_SHARE
    of the pixels, near values merged, at most MAX_LEVELS (the largest shares)"""
    v, c = np.unique(alpha[alpha > 8], return_counts=True)
    picks = []
    for k in np.argsort(-c):
        if c[k] < LEVEL_SHARE * alpha.size:
            break
        if all(abs(int(v[k]) - p) > LEVEL_MERGE for p in picks):
            picks.append(int(v[k]))
    return sorted(picks[:MAX_LEVELS])


def nested_alpha(levels):
    """the alpha each nested region is drawn with: black at a over black at b
    composes to 1 - (1 - a)(1 - b)"""
    out = []
    prev = 0.0
    for lv in levels:
        a = lv / 255.0
        if prev < 1.0:
            out.append(1.0 - (1.0 - a) / (1.0 - prev))
        else:
            out.append(1.0)
        prev = a
    return out


# Marching squares: per cell case (tl 8, tr 4, br 2, bl 1), segments with the inside on the left.
# 5 and 10 are saddles, decided by the cell's mean (_SADDLES: mean inside, mean outside).
_SEGMENTS = {1: [("l", "b")], 2: [("b", "r")], 3: [("l", "r")], 4: [("r", "t")], 5: None,
             6: [("b", "t")], 7: [("l", "t")], 8: [("t", "l")], 9: [("t", "b")], 10: None,
             11: [("t", "r")], 12: [("r", "l")], 13: [("r", "b")], 14: [("b", "l")]}
_SADDLES = {5: ([("l", "t"), ("r", "b")], [("l", "b"), ("r", "t")]),
            10: ([("t", "r"), ("b", "l")], [("t", "l"), ("b", "r")])}


def _cell_segments(f, inside, y, x, t):
    """the marching squares segments of cell (y, x) as (edge id, edge id) pairs"""
    tl, tr, br, bl = inside[y, x], inside[y, x + 1], inside[y + 1, x + 1], inside[y + 1, x]
    case = tl * 8 + tr * 4 + br * 2 + bl
    if case in (0, 15):
        return []
    edge = {"t": ("h", y, x), "r": ("v", y, x + 1), "b": ("h", y + 1, x), "l": ("v", y, x)}
    segs = _SEGMENTS[case]
    if segs is None:
        mid = (f[y, x] + f[y, x + 1] + f[y + 1, x] + f[y + 1, x + 1]) / 4 >= t
        on, off = _SADDLES[case]
        segs = on if mid else off
    return [(edge[a], edge[b]) for a, b in segs]


def _edge_point(f, t, e):
    """the point on edge e (between two samples) where the field crosses t, in field pixels"""
    kind, y0, x0 = e
    y1, x1 = (y0, x0 + 1) if kind == "h" else (y0 + 1, x0)
    a, b = f[y0, x0], f[y1, x1]
    s = 0.5 if a == b else (t - a) / (b - a)
    return (x0 + (x1 - x0) * s - 2 + 0.5, y0 + (y1 - y0) * s - 2 + 0.5)


def contours(field, t, axis=False):
    """closed loops (lists of (x, y), pixel centre i at i + 0.5) around the cells where
    field >= t: positive area an outer border, negative a hole.

    The field is padded with its edge, then with nothing, so every loop closes a little
    outside the screen. axis: the field is the top left quarter of a mirrored picture; a
    region that reaches its right or bottom side (the centre lines) is cut exactly there."""
    pad = ((1, AXIS_PAD), (1, AXIS_PAD)) if axis else 1
    padded = np.pad(field.astype(np.float64), pad, mode="edge")
    f = np.pad(padded, 1, mode="constant", constant_values=-1.0)
    h, w = f.shape
    inside = f >= t
    nxt = {}
    for y in range(h - 1):
        for x in range(w - 1):
            for a, b in _cell_segments(f, inside, y, x, t):
                nxt[a] = b
    loops = []
    seen = set()
    for start in nxt:
        if start in seen:
            continue
        loop = []
        e = start
        while e not in seen:
            seen.add(e)
            p = _edge_point(f, t, e)
            if axis:
                p = (min(p[0], float(field.shape[1])), min(p[1], float(field.shape[0])))
            if not loop or p != loop[-1]:
                loop.append(p)
            e = nxt[e]
        while len(loop) > 1 and loop[0] == loop[-1]:
            loop.pop()
        if len(loop) >= 3:
            loops.append(loop)
    return loops


def _douglas_peucker(a, tol):
    """indices (relative to a) kept from open polyline a"""
    if len(a) <= 2:
        return [0]
    d = a[-1] - a[0]
    n = np.hypot(*d)
    r = a - a[0]
    if n > 0:
        dist = np.abs(d[0] * r[:, 1] - d[1] * r[:, 0]) / n
    else:
        dist = np.hypot(r[:, 0], r[:, 1])
    k = int(np.argmax(dist))
    if dist[k] <= tol:
        return [0]
    return _douglas_peucker(a[:k + 1], tol) + [k + j for j in _douglas_peucker(a[k:], tol)]


def simplify(loop, tol):
    """Douglas-Peucker on a closed loop (split at its two farthest points)"""
    p = np.asarray(loop, np.float64)
    if len(p) <= 4:
        return [tuple(q) for q in p]
    i0 = 0
    i1 = int(np.argmax(np.sum((p - p[0]) ** 2, 1)))
    first = p[i0:i1 + 1]
    second = np.concatenate([p[i1:], p[:1]])
    keep = [i0 + j for j in _douglas_peucker(first, tol)]
    keep += [i1 + j for j in _douglas_peucker(second, tol)]
    return [tuple(p[k]) for k in keep]


def area(loop):
    p = np.asarray(loop)
    return 0.5 * float(np.sum(p[:, 0] * np.roll(p[:, 1], -1) - np.roll(p[:, 0], -1) * p[:, 1]))


def point_in(pt, loop):
    x, y = pt
    c = False
    n = len(loop)
    for i in range(n):
        x0, y0 = loop[i]
        x1, y1 = loop[(i + 1) % n]
        if (y0 > y) != (y1 > y) and x < x0 + (y - y0) * (x1 - x0) / (y1 - y0):
            c = not c
    return c


def _cross(o, a, b):
    return (a[0] - o[0]) * (b[1] - o[1]) - (a[1] - o[1]) * (b[0] - o[0])


def _seg_hit(a, b, c, d):
    """True when segments ab and cd cross at a point inside both (touching an end is no hit)"""
    d1 = _cross(c, d, a)
    d2 = _cross(c, d, b)
    d3 = _cross(a, b, c)
    d4 = _cross(a, b, d)
    return ((d1 > 0) != (d2 > 0)) and ((d3 > 0) != (d4 > 0)) and d1 and d2 and d3 and d4


def bridge(outer, hole, others=()):
    """the outer loop (positive area) with a hole (negative area) joined in: a cut from the
    hole's rightmost point to the nearest outer vertex it sees (crossing no edge of the outer
    loop, the hole, or the holes still to join: others)"""
    hi = max(range(len(hole)), key=lambda i: (hole[i][0], -hole[i][1]))
    h = hole[hi]
    order = sorted(range(len(outer)),
                   key=lambda i: (outer[i][0] - h[0]) ** 2 + (outer[i][1] - h[1]) ** 2)
    loops = (outer, hole, *others)
    edges = [(lp[i], lp[(i + 1) % len(lp)]) for lp in loops for i in range(len(lp))]
    for oi in order:
        o = outer[oi]
        if not any(_seg_hit(h, o, a, b) for a, b in edges):
            hole_walk = hole[hi:] + hole[:hi] + [h]
            return outer[:oi + 1] + hole_walk + outer[oi:]
    raise ValueError("no bridge for a hole")


def _ear_blocked(poly, idx, a, b, c, strict):
    """True when a reflex corner of the polygon lies inside (or, not strict, on) ear a, b, c"""
    n = len(idx)
    pa, pb, pc = poly[a], poly[b], poly[c]
    e = 1e-9 if strict else 0.0
    for j in idx:
        if j in (a, b, c):
            continue
        q = poly[j]
        if q in (pa, pb, pc):
            continue
        k = idx.index(j)
        # only a reflex corner can be inside an ear
        if _cross(poly[idx[k - 1]], poly[j], poly[idx[(k + 1) % n]]) > 1e-12:
            continue
        if _cross(pa, pb, q) >= e and _cross(pb, pc, q) >= e and _cross(pc, pa, q) >= e:
            return True
    return False


def _cut_one_ear(poly, idx, tris, strict):
    """remove one straight point or ear from idx (an ear goes to tris);
    returns "straight", "ear" or None when nothing could be cut"""
    n = len(idx)
    for k in range(n):
        a, b, c = idx[k - 1], idx[k], idx[(k + 1) % n]
        if _cross(poly[a], poly[b], poly[c]) == 0 and poly[a] != poly[c]:
            idx.pop(k)
            return "straight"
        if not _cross(poly[a], poly[b], poly[c]) > 1e-12:
            continue
        if _ear_blocked(poly, idx, a, b, c, strict):
            continue
        tris.append((a, b, c))
        idx.pop(k)
        return "ear"
    return None


def ear_clip(poly):
    """a simple polygon (positive area, y down) -> triangles (index triples into poly)"""
    idx = list(range(len(poly)))
    tris = []
    guard = 0
    # A corner ON an ear's edge blocks it until no ear is left that way; then only one
    # strictly inside does (a hole's bridge doubles points on edges).
    strict = False
    while len(idx) > 3 and guard < 10 * len(poly) ** 2:
        guard += 1
        cut = _cut_one_ear(poly, idx, tris, strict)
        if cut == "ear":
            strict = False
        if cut is None:
            if strict:
                err = ValueError(f"ear clipping stuck with {len(idx)} points left")
                err.points = [poly[i] for i in idx]
                raise err
            strict = True
    if len(idx) == 3 and _cross(poly[idx[0]], poly[idx[1]], poly[idx[2]]) > 1e-12:
        tris.append(tuple(idx))
    return tris


def _simplified_loops(raw, tol):
    """the loops simplified, halving tol until no two borders cross (Douglas-Peucker keeps no
    topology: a thin band's two borders can cross)"""
    while True:
        loops = [simplify(lp, tol) for lp in raw]
        loops = [lp for lp in loops if len(lp) >= 3 and abs(area(lp)) > 0.05]
        if tol <= 0.1 or not _crossing(loops):
            return loops
        tol *= 0.5


def _holes_of(o, outers, holes):
    """the holes directly inside outer loop o, the rightmost first"""
    mine = []
    for h in holes:
        if not point_in(h[0], o):
            continue
        deeper = any(point_in(h[0], o2) and point_in(o2[0], o) for o2 in outers if o2 is not o)
        if not deeper:
            mine.append(h)
    mine.sort(key=lambda h: -max(p[0] for p in h))
    return mine


def region_triangles(field, t, tol=SIMPLIFY, axis=False):
    """the region field >= t as triangles [(x, y) x 3] in pixel units of the field
    (axis: as in contours)"""
    loops = _simplified_loops(contours(field, t, axis), tol)
    outers = [lp for lp in loops if area(lp) > 0]
    holes = [lp for lp in loops if area(lp) < 0]
    out = []
    for o in outers:
        poly = list(o)
        mine = _holes_of(o, outers, holes)
        for k, hole in enumerate(mine):
            poly = bridge(poly, hole, mine[k + 1:])
        out += [(poly[a], poly[b], poly[c]) for a, b, c in ear_clip(poly)]
    return out


def _crossing(loops):
    """True when two edges of the loops (one loop's or two loops') cross"""
    segs = [(lp[i], lp[(i + 1) % len(lp)]) for lp in loops for i in range(len(lp))]
    box = [(min(a[0], b[0]), max(a[0], b[0]), min(a[1], b[1]), max(a[1], b[1])) for a, b in segs]
    order = sorted(range(len(segs)), key=lambda i: box[i][0])
    for n, i in enumerate(order):
        for j in order[n + 1:]:
            if box[j][0] > box[i][1]:
                break
            if box[j][2] > box[i][3] or box[j][3] < box[i][2]:
                continue
            if _seg_hit(*segs[i], *segs[j]):
                return True
    return False


def mask_layers(img):
    """the mask (the top left quarter of the screen) -> ([(alpha 0..1, triangles in screen
    fractions, level)], the mirrored picture). Only the quarter is traced; the runtime mirrors
    it to the other three, so the copies meet exactly on the centre lines."""
    q = img[..., 3].astype(np.float64)
    full = np.block([[q, q[:, ::-1]], [q[::-1], q[::-1, ::-1]]])
    h, w = q.shape
    levels = alpha_levels(q)
    out = []
    prev = 0
    for lv, a in zip(levels, nested_alpha(levels)):
        t = (prev + lv) / 2.0
        tris = region_triangles(q, t, axis=True)
        quarter = [tuple((x / (2 * w), y / (2 * h)) for x, y in tri) for tri in tris]
        out.append((a, quarter, lv))
        prev = lv
    return out, full


# the four copies of the quarter: x = sx + fx u, y = sy + fy v (screen fractions)
MIRRORS = ((0, 1, 0, 1), (1, -1, 0, 1), (0, 1, 1, -1), (1, -1, 1, -1))


# ---- the pieces: pixel rectangles ----

def rectangles(mask):
    """greedy maximal rectangles covering the True cells of a 2D bool array exactly once
    -> [(x0, y0, x1, y1)]"""
    m = mask.copy()
    h, w = m.shape
    out = []
    for y in range(h):
        x = 0
        while x < w:
            if not m[y, x]:
                x += 1
                continue
            x1 = x
            while x1 < w and m[y, x1]:
                x1 += 1
            y1 = y + 1
            while y1 < h and m[y1, x:x1].all():
                y1 += 1
            m[y:y1, x:x1] = False
            out.append((x, y, x1, y1))
            x = x1
    return out


def piece_layers(img, tinted, x, y, flags):
    """one widget's piece -> [(alpha 0..1, rectangles in pixels from the screen's centre)]:
    each alpha step its own layer"""
    a = img[..., 3].astype(np.float64)
    if tinted:
        a = a * img[..., 2] / 255.0
    if flags & FLIP_X:
        a = a[:, ::-1]
    if flags & FLIP_Y:
        a = a[::-1]
    steps = np.array(PIECE_LEVELS, np.float64)
    q = np.where(a >= PIECE_MIN, np.argmin(np.abs(a[..., None] - steps), -1), -1)
    out = []
    for k, lv in enumerate(PIECE_LEVELS):
        rs = rectangles(q == k)
        if rs:
            out.append((lv / 255.0, [(x + r[0], y + r[1], x + r[2], y + r[3]) for r in rs]))
    return out


# ---- a gun ----

def gun_layers(mp, gun):
    """the layers of a gun's scope: dicts kind (LAYER_MASK / LAYER_PIECE), zoom bits, argb,
    triangles or rectangles; and a report row per widget"""
    layers = []
    report = []
    for wd in widgets(mp, gun):
        img = _widget_image(mp, wd)
        tinted = wd["shader"] == SHADER_TINTED
        rgb = HUD_BLUE if tinted else (0, 0, 0)
        if wd["flags"] & MASK_FLAGS == MASK_FLAGS:
            mask, _ = mask_layers(img)
            for a, tris, lv in mask:
                layers.append(dict(kind=LAYER_MASK, zoom=wd["zoom"], argb=_argb(a, rgb), tris=tris))
            levels = [lv for _, _, lv in mask]
            report.append((wd["name"], "mask", levels, sum(len(t) for _, t, _ in mask)))
        else:
            for a, rects in piece_layers(img, tinted, wd["x"], wd["y"], wd["flags"]):
                layers.append(dict(kind=LAYER_PIECE, zoom=wd["zoom"], argb=_argb(a, rgb),
                                   rects=rects))
            recent = [L for L in layers[-4:] if L["kind"] == LAYER_PIECE]
            n_rects = sum(len(L.get("rects", ())) for L in recent)
            report.append((wd["name"], "piece", (wd["x"], wd["y"], wd["flags"]), n_rects))
    return layers, report


def _argb(a, rgb):
    return (int(round(a * 255)) << 24) | (rgb[0] << 16) | (rgb[1] << 8) | rgb[2]


def _point_key(p):
    return (round(p[0], 9), round(p[1], 9))


def stripify(tris):
    """triangles [(p, p, p)] -> strips [[p, ...]]: strip triangle i is points i, i + 1, i + 2.

    Greedy: start at the triangle with the fewest free neighbours, grow across the edge of
    the last two points while a free triangle holds it. No strip repeats a point, so none
    draws a zero-area triangle (the HUD header culls nothing)."""
    key = _point_key
    tris = [tuple(t) for t in tris]
    by_edge = {}
    for i, t in enumerate(tris):
        for a in range(3):
            e = frozenset((key(t[a]), key(t[(a + 1) % 3])))
            by_edge.setdefault(e, []).append(i)
    free = set(range(len(tris)))

    def neighbours(i):
        t = tris[i]
        out = []
        for a in range(3):
            for j in by_edge[frozenset((key(t[a]), key(t[(a + 1) % 3])))]:
                if j != i and j in free:
                    out.append(j)
        return out

    def across(p, q):
        for j in by_edge.get(frozenset((key(p), key(q))), ()):
            if j in free:
                return j
        return None

    strips = []
    while free:
        i = min(free, key=lambda k: (len(neighbours(k)), k))
        free.discard(i)
        t = tris[i]
        strip = list(t)
        for r in range(3):   # the rotation whose last edge leads on
            s = [t[(r + k) % 3] for k in range(3)]
            if across(s[1], s[2]) is not None:
                strip = s
                break
        while True:
            j = across(strip[-2], strip[-1])
            if j is None:
                break
            ends = (key(strip[-2]), key(strip[-1]))
            third = next(p for p in tris[j] if key(p) not in ends)
            if key(third) in {key(p) for p in strip}:
                break   # a point the strip already holds would close it on itself
            free.discard(j)
            strip.append(third)
        strips.append(strip)
    return strips


def quarter_strips(L):
    """a mask layer's stored strips: the top left quarter, (x, y) in 1 / MASK_UNIT of the
    screen (0..MASK_UNIT / 2)"""
    return [[(int(round(x * MASK_UNIT)), int(round(y * MASK_UNIT))) for x, y in s]
            for s in stripify(L["tris"])]


def _rect_strip(x0, y0, x1, y1):
    """a rectangle as a strip of four: top left, bottom left, top right, bottom right"""
    u = PIECE_UNIT
    return [(x0 * u, y0 * u), (x0 * u, y1 * u), (x1 * u, y0 * u), (x1 * u, y1 * u)]


def layer_strips(L):
    """a layer as the runtime draws it: strips of (x, y) in its units (a mask: 1 / MASK_UNIT
    of the screen, the quarter's strips four times, MIRRORS; a piece: 1 / PIECE_UNIT px from
    the centre)"""
    if L["kind"] == LAYER_MASK:
        quarter = quarter_strips(L)
        return [[(sx * MASK_UNIT + fx * x, sy * MASK_UNIT + fy * y) for x, y in s]
                for sx, fx, sy, fy in MIRRORS for s in quarter]
    return [_rect_strip(x0, y0, x1, y1) for x0, y0, x1, y1 in L["rects"]]


def vertex_count(layers):
    """the vertices drawn per frame"""
    return sum(len(s) for L in layers for s in layer_strips(L))


# ---- the weapons.bin section ----
# u32 'SCP1', u32 bytes, u16 kinds (the Halo 2 kinds in mp_h2_guns order), u16 pad, then per
# kind u32 offset of its layer list (0: none).
# A layer list: u16 layers, u16 pad, then per layer the u32 offset of the layer (identical
# layers of two guns are stored once).
# A layer: u8 kind, u8 zoom bits (1 the first level, 2 the second), u16 count, u32 argb, then
#   LAYER_MASK:  u16 strips, u16 pad, the strips' lengths (u16 each, padded to 4 bytes),
#                then count vertices i16 x, y (the quarter: quarter_strips);
#   LAYER_PIECE: count rectangles i16 x0, y0, x1, y1 (quarter pixels from the screen's centre).
# Offsets from the section's start; every offset and size a multiple of 4.
MAGIC = b"SCP1"
SECTION_HEAD = 12   # magic, size, kinds, pad


def layer_bytes(L):
    if L["kind"] == LAYER_MASK:
        strips = quarter_strips(L)
        vs = [p for s in strips for p in s]
        lens = b"".join(struct.pack("<H", len(s)) for s in strips)
        head = struct.pack("<2BHI2H", L["kind"], L["zoom"], len(vs), L["argb"], len(strips), 0)
        verts = b"".join(struct.pack("<2h", *v) for v in vs)
        return head + lens + bytes(-len(lens) % 4) + verts
    head = struct.pack("<2BHI", L["kind"], L["zoom"], len(L["rects"]), L["argb"])
    rects = b"".join(struct.pack("<4h", *(c * PIECE_UNIT for c in r)) for r in L["rects"])
    return head + rects


def _u32s(values):
    return b"".join(struct.pack("<I", v) for v in values)


def section(per_kind):
    """per_kind: a list (one entry per Halo 2 kind) of layer lists or None -> bytes"""
    head = SECTION_HEAD + 4 * len(per_kind)
    body = bytearray()
    stored = {}   # layer bytes -> offset
    lists = []
    for layers in per_kind:
        if not layers:
            lists.append(None)
            continue
        offs = []
        for L in layers:
            b = layer_bytes(L)
            if b not in stored:
                stored[b] = head + len(body)
                body += b
            offs.append(stored[b])
        lists.append(offs)
    kind_offs = []
    for offs in lists:
        if offs is None:
            kind_offs.append(0)
            continue
        kind_offs.append(head + len(body))
        body += struct.pack("<2H", len(offs), 0) + _u32s(offs)
    top = MAGIC + struct.pack("<I2H", head + len(body), len(per_kind), 0)
    out = top + _u32s(kind_offs) + bytes(body)
    assert len(out) % 4 == 0
    return out


def empty_section(kinds):
    return section([None] * kinds)


def build(mp, keys):
    """keys: the mp_h2_guns keys in kind order -> (section bytes, report per gun)"""
    per = []
    rep = {}
    for k in keys:
        if k in GUNS:
            layers, r = gun_layers(mp, k)
            per.append(layers)
            rep[k] = dict(widgets=r, vertices=vertex_count(layers), layers=len(layers))
        else:
            per.append(None)
    return section(per), rep


# ---- the check: draw it back and compare ----

def _to_px(kind, gun_w, gun_h):
    """a function from a layer's units to screen pixels at gun_w x gun_h"""
    if kind == LAYER_MASK:
        return lambda p: (p[0] / MASK_UNIT * gun_w, p[1] / MASK_UNIT * gun_h)
    return lambda p: (p[0] / PIECE_UNIT + gun_w / 2, p[1] / PIECE_UNIT + gun_h / 2)


def _cover_triangle(cover, px, py, tri, ss):
    """add 1 to each sample of cover strictly inside triangle tri (screen pixels)"""
    H, W = cover.shape
    (x0, y0), (x1, y1), (x2, y2) = tri
    if abs((x1 - x0) * (y2 - y0) - (y1 - y0) * (x2 - x0)) < 1e-6:
        raise ValueError("a zero-area triangle in a strip")
    bx0 = int(max(0, np.floor(min(x0, x1, x2) * ss)))
    bx1 = int(min(W, np.ceil(max(x0, x1, x2) * ss) + 1))
    by0 = int(max(0, np.floor(min(y0, y1, y2) * ss)))
    by1 = int(min(H, np.ceil(max(y0, y1, y2) * ss) + 1))
    if bx0 >= bx1 or by0 >= by1:
        return
    X = px[by0:by1, bx0:bx1]
    Y = py[by0:by1, bx0:bx1]
    d0 = (x1 - x0) * (Y - y0) - (y1 - y0) * (X - x0)
    d1 = (x2 - x1) * (Y - y1) - (y2 - y1) * (X - x1)
    d2 = (x0 - x2) * (Y - y2) - (y0 - y2) * (X - x2)
    inside = ((d0 > 0) & (d1 > 0) & (d2 > 0)) | ((d0 < 0) & (d1 < 0) & (d2 < 0))
    cover[by0:by1, bx0:bx1] += inside


def raster(layers, gun_w=640, gun_h=480, ss=2):
    """compose the layers over white at ss x 640 x 480 -> (h, w) darkness 0..1 (alpha only,
    the tint is ignored), and the most any sample is covered by one layer"""
    H, W = gun_h * ss, gun_w * ss
    keep = np.ones((H, W))
    worst = 0
    ys, xs = np.mgrid[0:H, 0:W]
    px = (xs + 0.5) / ss
    py = (ys + 0.5) / ss
    for L in layers:
        cover = np.zeros((H, W), np.int32)
        to_px = _to_px(L["kind"], gun_w, gun_h)   # the strips as the runtime draws them
        for tri in [s[i:i + 3] for s in layer_strips(L) for i in range(len(s) - 2)]:
            _cover_triangle(cover, px, py, [to_px(p) for p in tri], ss)
        worst = max(worst, int(cover.max()))
        a = (L["argb"] >> 24) / 255.0
        keep *= np.where(cover > 0, 1.0 - a, 1.0)
    return 1.0 - keep, worst


def check(mp, gun, layers):
    """the drawn mask against the bitmap stretched the same way: mean and 99th percentile
    difference of the darkness, the most one layer covers a sample"""
    from PIL import Image
    wd = next(w for w in widgets(mp, gun) if w["flags"] & MASK_FLAGS == MASK_FLAGS)
    _, full = mask_layers(_widget_image(mp, wd))
    stretched = Image.fromarray(full.astype(np.uint8)).resize((1280, 960), Image.BILINEAR)
    want = np.asarray(stretched).astype(np.float64) / 255.0
    got, worst = raster([L for L in layers if L["kind"] == LAYER_MASK])
    d = np.abs(got - want)
    return dict(mean=round(float(d.mean()), 4), p99=round(float(np.percentile(d, 99)), 3),
                overlap=worst)


def _save_sheet(sheet, path):
    """the drawn scopes two to a row, dark on a grey-blue ground, as a PNG"""
    from PIL import Image
    rows = []
    for i in range(0, len(sheet), 2):
        pair = sheet[i:i + 2]
        if len(pair) < 2:
            pair = pair + [np.zeros_like(sheet[0])]
        rows.append(np.concatenate(pair, 1))
    bg = np.concatenate(rows, 0)
    img = np.stack([150 - 60 * bg, 170 - 70 * bg, 190 - 80 * bg], -1)
    Image.fromarray(img.clip(0, 255).astype(np.uint8)).save(path)


def main(argv):
    import os
    import h2_maps
    import h2bsp
    dirs = [p for p in os.environ.get("DCE_H2_MAPS", "").split(os.pathsep) if p]
    os.environ["DCE_H2_MAPS"] = os.pathsep.join(dirs + [str(h2_maps.MAPS)])
    arena = argv[argv.index("--map") + 1] if "--map" in argv else "zanzibar"
    mp = h2bsp.open_map(arena + ".map")
    import mp_h2_guns
    keys = [g["key"] for g in mp_h2_guns.GUNS]
    data, rep = build(mp, keys)
    print(f"h2_scopes {arena}: section {len(data)} B")
    sheet = []
    for k in GUNS:
        layers, _ = gun_layers(mp, k)
        c = check(mp, k, layers)
        print(f"  {k}: {rep[k]['layers']} layers, {rep[k]['vertices']} vertices; "
              f"mask against the bitmap {c}")
        for r in rep[k]["widgets"]:
            print("     ", r)
        if "--sheet" in argv:
            got, _ = raster(layers, ss=1)
            sheet.append(got)
    if "--sheet" in argv:
        _save_sheet(sheet, argv[argv.index("--sheet") + 1])
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
