#!/usr/bin/env python3
"""SH4DER-CORE bloom + blade colour storyboard (docs/archive/graphics/SH4DER_BLOOM.md).

  python tools/sh4der_bloom_storyboard.py [--pak assets_build/a50/models.pak] [--out docs/images/sh4der_bloom_storyboard.png]

The energy sword's real near mesh with the blade effect and, on top, the bloom: a camera-facing ribbon along the blade (3 rows x 5 columns,
SH4DOW-DC's feather across) and a feathered disc at the tip, added (SRCALPHA / ONE). Before / after for NORMAL (one flat average colour ->
the two-stop ramp: saturated edge, white-hot core) and MAX WHITE (a flat white silhouette -> the same masks lifted, the blocker knot brightest,
the big bloom). The functions below are the reference maths the library's host tests pin (third_party/sh4der-core test/bloom_test.c,
tests/test_sh4der_core.py); change both together. Needs Pillow and numpy; reads the pak, writes only --out.
"""
import argparse
import colorsys
import math
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import sh4der_storyboard as sb  # noqa: E402  (the blade's shapes and tuning, the mesh loader)

ROWS, COLS, RIM = 3, 5, 8   # 8: the tip disc reads round (her gallery-3 screenshot)
AVG = (0.652, 0.889, 1.0)          # convert_models.py sh4der_colour of the a50 blade (the texture's average, brightest channel 1)
EDGE_SAT, CORE_SAT = 1.6, 0.25     # the ramp: CE's own texels at the blade's vertices run from saturation 0.55 (blue, the tips) to 0.09 (white)
# The blade: NORMAL is the shipped sword (sh4der_storyboard.py); WHITE is the gallery's MAX WHITE test: the same tubes, blocker and pulse, the base
# lifted (0.80..1.00, floor 0.75) and the blocker inverted (depth -0.6: its knot is the brightest part), white colours.
BLADE_NORMAL = dict(glow_base=sb.GLOW["base"], glow_amp=sb.GLOW["amp"], floor=sb.GLOW["floor"], depth=sb.BLOCKER["depth"])
BLADE_WHITE = dict(glow_base=0.80, glow_amp=0.20, floor=0.75, depth=-0.6)
GAME = dict(x0=-0.065, x1=0.35, tail=0.10, half_width=0.0875, inner=0.012, root=0.0, tip=0.90, tube_floor=0.5, boost=0.4, boost_reach=0.10,
            disc_radius=0.14, disc_peak=0.90, flare_floor=0.15, flare_cos=0.5, white=0.0)
MAX_WHITE = dict(x0=-0.065, x1=0.35, tail=0.14, half_width=0.11, inner=0.015, root=0.0, tip=0.80, tube_floor=0.5, boost=0.8, boost_reach=0.12,
                 disc_radius=0.24, disc_peak=1.8, flare_floor=0.5, flare_cos=0.5, white=1.0)


def feather(d2, inner, outer):
    """SH4DOW-DC's column feather (sh4der_falloff_): 1 within inner, smoothstep down to 0 at outer."""
    if d2 >= outer * outer:
        return 0.0
    if d2 <= inner * inner:
        return 1.0
    t = (math.sqrt(d2) - inner) / (outer - inner)
    return 1.0 - t * t * (3.0 - 2.0 * t)


def feather_smooth(t):
    t = min(1.0, max(0.0, t))
    return t * t * (3.0 - 2.0 * t)


def flare(p, eye):
    """The tip disc as a lens flare: the blade (+x) against the unit way from the tip to the eye."""
    v = norm([eye[0] - p["x1"], eye[1] - 0.0, eye[2] - sb.AXIS_Z])
    return p["flare_floor"] + (1.0 - p["flare_floor"]) * feather_smooth((v[0] - p["flare_cos"]) / (1.0 - p["flare_cos"]))


def state(tick, bp=BLADE_NORMAL):
    s = sb.state(tick)
    s["glow"] = bp["glow_base"] + bp["glow_amp"] * s["pulse01"]
    s["bp"] = bp
    return s


def tube_at(s, y, z):
    da = (y - s["ta"][0]) ** 2 + (z - s["ta"][1]) ** 2
    db = (y - s["tb"][0]) ** 2 + (z - s["tb"][1]) ** 2
    return max(sb.TUBE_A["weight"] * feather(da, sb.TUBE_A["inner"], sb.TUBE_A["outer"]),
               sb.TUBE_B["weight"] * feather(db, sb.TUBE_B["inner"], sb.TUBE_B["outer"]))


def blade_k(s, x, y, z):
    """The blade intensity with the blade params of s (sh4der_blade_intensity; a negative depth brightens, the result clamped to 1)."""
    bp = s["bp"]
    bx, by, bz = s["blk"]
    mask = 1.0 - bp["depth"] * feather((x - bx) ** 2 + (y - by) ** 2 + (z - bz) ** 2, sb.BLOCKER["inner"], sb.BLOCKER["outer"])
    base = feather_smooth((x - sb.FADE_X0) / (sb.FADE_X1 - sb.FADE_X0))   # the base fade (no hard edge at the cut)
    return min(1.0, s["glow"] * (bp["floor"] + (1.0 - bp["floor"]) * tube_at(s, y, z)) * mask) * base


def ramp_colours(avg, white=0.0):
    """(edge, core) from the texture's average: the same hue, saturation x EDGE_SAT and x CORE_SAT, value 1; `white` mixes both to white."""
    h, s, _ = colorsys.rgb_to_hsv(*avg)
    edge = colorsys.hsv_to_rgb(h, min(1.0, s * EDGE_SAT), 1.0)
    core = colorsys.hsv_to_rgb(h, s * CORE_SAT, 1.0)
    return [c + (1.0 - c) * white for c in edge], [c + (1.0 - c) * white for c in core]


def ramp(edge, core, k):
    """A vertex's colour: mix(edge, core, min(k,1)^2) x k, each channel clamped to 1 (the white-hot centre, the saturated edge)."""
    m = min(1.0, max(0.0, k))
    m *= m
    return [min(1.0, max(0.0, (e + (c - e) * m) * k)) for e, c in zip(edge, core)]


def norm(v):
    m = math.sqrt(sum(c * c for c in v))
    return [c / m for c in v] if m > 1e-12 else [0.0, 0.0, 0.0]


def cross(a, b):
    return [a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]]


def disc_ref(centre, radius, eye, peak):
    """The general feathered disc (the tip bloom, a chest bloom later): centre + RIM rim vertices facing `eye`, levels peak / 0."""
    vc = norm([eye[k] - centre[k] for k in range(3)])
    w = norm([0.0, -vc[2], vc[1]]) if abs(vc[0]) < 0.999 else [0.0, 1.0, 0.0]
    u = norm(cross(w, vc))
    xyz, level = [list(centre)], [peak]
    for k in range(RIM):
        a = 2.0 * math.pi * (k + 0.5) / RIM   # no rim vertex and no flat side on the blade's axis
        xyz.append([centre[j] + radius * (math.cos(a) * w[j] + math.sin(a) * u[j]) for j in range(3)])
        level.append(0.0)
    return xyz, level


def bloom_ref(s, p, eye, fade=1.0):
    """-> (xyz list, level list, tri list). Vertices 0..14 the ribbon (3 rows: root, blade tip, tail; 5 columns edge..edge), 15 the disc centre, 16..21 its
    rim. level is before the colour (unclamped; the colour clamps per channel)."""
    axis_y, axis_z = 0.0, sb.AXIS_Z
    mid = [0.5 * (p["x0"] + p["x1"]), axis_y, axis_z]
    v = [eye[k] - mid[k] for k in range(3)]
    w = norm([0.0, -v[2], v[1]])          # x^ x (eye - axis): across the blade, facing the eye
    xyz, level = [], []
    bx = s["blk"][0]
    for r in range(ROWS):   # the root (x0), the blade tip (x1) and a tail past the tip at 0, so the ribbon ends in the tip disc, not on an edge
        x = (p["x0"], p["x1"], p["x1"] + p["tail"])[r]
        along = (p["root"], p["tip"], 0.0)[r]
        kb = feather((x - bx) ** 2, 0.0, p["boost_reach"]) * (along / p["tip"] if p["tip"] > 0 else 0.0)   # the knot rides the along level
        for c in range(COLS):
            off = (c - (COLS - 1) / 2) / ((COLS - 1) / 2) * p["half_width"]   # -W, -W/2, 0, W/2, W
            y, z = axis_y + w[1] * off, axis_z + w[2] * off
            prof = feather(off * off, p["inner"], p["half_width"])
            lv = prof * fade * (s["glow"] * along * (p["tube_floor"] + (1.0 - p["tube_floor"]) * tube_at(s, y, z)) + p["boost"] * kb)
            xyz.append([x, y, z])
            level.append(lv)
    kb = feather((p["x1"] - bx) ** 2, 0.0, p["boost_reach"])
    dx, dl = disc_ref([p["x1"], axis_y, axis_z], p["disc_radius"], eye, fade * flare(p, eye) * (s["glow"] * p["disc_peak"] + p["boost"] * kb))
    xyz += dx
    level += dl
    tris = []
    for r in range(ROWS - 1):
        for c in range(COLS - 1):
            i = r * COLS + c
            tris += [(i, i + 1, i + COLS), (i + 1, i + COLS + 1, i + COLS)]
    for k in range(RIM):
        tris.append((ROWS * COLS, ROWS * COLS + 1 + k, ROWS * COLS + 1 + (k + 1) % RIM))
    return xyz, level, tris


def main(argv):
    import numpy as np
    from PIL import Image, ImageDraw, ImageFont
    ap = argparse.ArgumentParser()
    ap.add_argument("--pak", default="assets_build/a50/models.pak")
    ap.add_argument("--out", default="docs/images/sh4der_bloom_storyboard.png")
    args = ap.parse_args(argv)
    parts = sb.load_sword(args.pak)
    EYE = [0.15, -2.0, 0.008]   # a side view: the viewer on -y, so the ribbon spans z
    edge, core = ramp_colours(AVG)
    wedge, wcore = ramp_colours(AVG, 1.0)

    def font(sz, bold=False):
        for name in (("arialbd.ttf" if bold else "arial.ttf"), "DejaVuSans.ttf"):
            try:
                return ImageFont.truetype(name, sz)
            except OSError:
                pass
        return ImageFont.load_default()
    f_s, f_m, f_b = font(12), font(14), font(18, True)

    PW, PH, SC = 420, 250, 620.0
    W, H = 4 * PW + 20, 64 + 3 * PH + 20
    img = np.zeros((H, W, 3), np.float32)
    img[:] = (18 / 255, 20 / 255, 26 / 255)

    def raster(ox, oy, cx, cz, tris, add):
        """Gouraud triangles ((x, z, rgb) x 3) into img, added or painted, clipped to the panel."""
        for (p0, p1, p2) in tris:
            xs = [ox + cx + q[0] * SC for q in (p0, p1, p2)]
            ys = [oy + cz - q[1] * SC for q in (p0, p1, p2)]
            x_lo, x_hi = int(max(ox + 1, math.floor(min(xs)))), int(min(ox + PW - 10, math.ceil(max(xs))))
            y_lo, y_hi = int(max(oy + 1, math.floor(min(ys)))), int(min(oy + PH - 10, math.ceil(max(ys))))
            if x_hi < x_lo or y_hi < y_lo:
                continue
            gx, gy = np.meshgrid(np.arange(x_lo, x_hi + 1) + 0.5, np.arange(y_lo, y_hi + 1) + 0.5)
            d = (ys[1] - ys[2]) * (xs[0] - xs[2]) + (xs[2] - xs[1]) * (ys[0] - ys[2])
            if abs(d) < 1e-9:
                continue
            l0 = ((ys[1] - ys[2]) * (gx - xs[2]) + (xs[2] - xs[1]) * (gy - ys[2])) / d
            l1 = ((ys[2] - ys[0]) * (gx - xs[2]) + (xs[0] - xs[2]) * (gy - ys[2])) / d
            l2 = 1.0 - l0 - l1
            inside = (l0 >= 0) & (l1 >= 0) & (l2 >= 0)
            col = l0[..., None] * np.array(p0[2]) + l1[..., None] * np.array(p1[2]) + l2[..., None] * np.array(p2[2])
            sub = img[y_lo:y_hi + 1, x_lo:x_hi + 1]
            if add:
                sub[inside] = np.minimum(1.0, sub[inside] + col[inside])
            else:
                sub[inside] = col[inside]

    def blade_tris(s, mode):
        out = []
        for sh, tris in parts:
            for tri in tris:
                if sh == 0:
                    out.append(tuple((v[0], v[2], (0.37, 0.37, 0.41)) for v in tri))
                elif mode == "flat_avg":       # before, NORMAL: one colour x k
                    out.append(tuple((v[0], v[2], [min(1.0, c * blade_k(s, *v)) for c in AVG]) for v in tri))
                elif mode == "flat_white":     # before, MAX WHITE: every vertex 1.0
                    out.append(tuple((v[0], v[2], (1.0, 1.0, 1.0)) for v in tri))
                elif mode == "white":
                    out.append(tuple((v[0], v[2], ramp(wedge, wcore, blade_k(s, *v))) for v in tri))
                else:
                    out.append(tuple((v[0], v[2], ramp(edge, core, blade_k(s, *v))) for v in tri))
        return out

    def bloom_tris(s, p, e, c):
        xyz, lv, tris = bloom_ref(s, p, EYE)
        return [tuple((xyz[i][0], xyz[i][2], ramp(e, c, lv[i])) for i in t) for t in tris]

    cx, cz = 60, 130
    panels = []
    for k, tick in enumerate((0, 48, 96, 144)):
        panels.append((k, 0, tick, "ramp", GAME, (edge, core), BLADE_NORMAL, "NORMAL + bloom  FRAME %d  tick %d" % (k + 1, tick)))
    panels += [(0, 1, 48, "flat_avg", None, None, BLADE_NORMAL, "NORMAL before: one flat colour, no bloom"),
               (1, 1, 48, "ramp", GAME, (edge, core), BLADE_NORMAL, "NORMAL after: blue edge, white core + bloom"),
               (2, 1, 48, "flat_white", None, None, BLADE_WHITE, "MAX WHITE before: a flat white silhouette"),
               (3, 1, 48, "white", MAX_WHITE, (wedge, wcore), BLADE_WHITE, "MAX WHITE after: white-hot, structure kept")]
    meta = []
    for col, row, tick, mode, pre, cols, bp, title in panels:
        s = state(tick, bp)
        ox, oy = 10 + col * PW, 60 + row * PH
        raster(ox, oy, cx, cz, blade_tris(s, mode), add=False)
        if pre:
            raster(ox, oy, cx, cz, bloom_tris(s, pre, *cols), add=True)
        meta.append((ox, oy, title, s, pre))

    pil = Image.fromarray((np.clip(img, 0, 1) * 255).astype(np.uint8), "RGB")
    dr = ImageDraw.Draw(pil, "RGBA")
    dr.text((14, 10), "SH4DER-CORE: the energy sword brighter, with bloom (24 extra triangles a sword, untextured, added: no VRAM)", font=f_b,
            fill=(235, 235, 235))
    dr.text((14, 34), "side view, real near mesh. RIBBON = 3 rows (root, mid, tip) x 5 columns facing the camera, SH4DOW-DC's feather across; "
            "TIP BLOOM = feathered disc (centre + 6 rim). Colour = mix(blue EDGE, white CORE, k^2) x k", font=f_s, fill=(170, 170, 170))
    for ox, oy, title, s, pre in meta:
        dr.rectangle([ox, oy, ox + PW - 9, oy + PH - 9], outline=(60, 64, 76))
        dr.text((ox + 6, oy + 4), title, font=f_m, fill=(240, 240, 240))
        dr.text((ox + 6, oy + 22), "glow %.2f  blocker x %.2f" % (s["glow"], s["blk"][0]), font=f_s, fill=(160, 220, 255))
        if pre:
            xyz, lv, _ = bloom_ref(s, pre, EYE)
            dr.text((ox + 6, oy + PH - 30), "bloom: tip disc %.2f  ribbon centre at the root %.2f, at the blade tip %.2f" % (lv[15], lv[2], lv[7]),
                    font=f_s, fill=(200, 230, 255))
            dr.text((ox + cx + pre["x1"] * SC - 24, max(oy + 40, oy + cz - pre["disc_radius"] * SC - 2)), "TIP BLOOM", font=f_s, fill=(255, 255, 255))
            dr.text((ox + cx + 0.10 * SC, oy + cz + pre["half_width"] * SC + 2), "RIBBON edge", font=f_s, fill=(255, 200, 60))

    # row 3: profiles, the colour ramp, the levels over a period
    oy = 60 + 2 * PH
    ox = 10
    dr.rectangle([ox, oy, ox + PW - 9, oy + PH - 9], outline=(60, 64, 76))
    dr.text((ox + 6, oy + 4), "RIBBON PROFILES (NORMAL)", font=f_m, fill=(240, 240, 240))
    gx0, gx1, gy0, gy1 = ox + 30, ox + PW - 40, oy + 30, oy + PH - 40
    Wd = GAME["half_width"]
    prev = None
    for k in range(101):
        off = -Wd + 2 * Wd * k / 100
        v = feather(off * off, GAME["inner"], Wd)
        pt = (gx0 + (gx1 - gx0) * k / 100, gy1 - v * 90)
        if prev:
            dr.line([prev, pt], fill=(255, 200, 60), width=2)
        prev = pt
    for c in range(COLS):
        off = (c - 2) / 2 * Wd
        v = feather(off * off, GAME["inner"], Wd)
        pt = (gx0 + (gx1 - gx0) * c / 4, gy1 - v * 90)
        dr.ellipse([pt[0] - 4, pt[1] - 4, pt[0] + 4, pt[1] + 4], fill=(255, 200, 60))
        dr.text((pt[0] - 12, pt[1] - 18), "%.2f" % v, font=f_s, fill=(255, 220, 150))
    dr.text((gx0, gy1 + 4), "ACROSS: SH4DOW-DC feather at the 5 columns", font=f_s, fill=(255, 200, 60))
    prev = None
    span = GAME["x1"] + GAME["tail"] - GAME["x0"]
    for k in range(101):
        x = GAME["x0"] + span * k / 100
        a = GAME["root"] + (GAME["tip"] - GAME["root"]) * (x - GAME["x0"]) / (GAME["x1"] - GAME["x0"]) if x <= GAME["x1"] else             GAME["tip"] * (1.0 - (x - GAME["x1"]) / GAME["tail"])
        pt = (gx0 + (gx1 - gx0) * k / 100, gy0 + 70 - a * 60)
        if prev:
            dr.line([prev, pt], fill=(90, 210, 255), width=2)
        prev = pt
    dr.text((gx0, gy0 + 74), "ALONG: root %.2f -> blade tip %.2f -> 0 past the tip (into the disc)" % (GAME["root"], GAME["tip"]), font=f_s, fill=(90, 210, 255))

    ox = 10 + PW
    dr.rectangle([ox, oy, ox + PW - 9, oy + PH - 9], outline=(60, 64, 76))
    dr.text((ox + 6, oy + 4), "COLOUR RAMP (from the texture)", font=f_m, fill=(240, 240, 240))
    for yy, (e, c, name) in enumerate(((edge, core, "NORMAL"), (wedge, wcore, "MAX WHITE"))):
        y0 = oy + 40 + yy * 70
        for k in range(300):
            kk = k / 299
            col = tuple(int(255 * v) for v in ramp(e, c, kk))
            dr.line([(ox + 20 + k, y0), (ox + 20 + k, y0 + 34)], fill=col)
        dr.text((ox + 330, y0 + 10), name, font=f_s, fill=(220, 220, 220))
        dr.text((ox + 20, y0 + 36), "k 0 .. 1", font=f_s, fill=(150, 150, 150))
    dr.text((ox + 10, oy + 180), "EDGE (%.2f %.2f %.2f): CE's blue texels (sat 0.55)" % tuple(edge), font=f_s, fill=tuple(int(255 * v) for v in edge))
    dr.text((ox + 10, oy + 198), "CORE (%.2f %.2f %.2f): CE's white-hot texels (sat 0.09)" % tuple(core), font=f_s, fill=(240, 250, 255))
    dr.text((ox + 10, oy + 216), "texture average (%.2f %.2f %.2f) in the middle" % AVG, font=f_s, fill=(170, 170, 170))

    ox = 10 + 2 * PW
    pw2 = 2 * PW - 10
    dr.rectangle([ox, oy, ox + pw2 - 9, oy + PH - 9], outline=(60, 64, 76))
    dr.text((ox + 6, oy + 4), "BLOOM LEVELS over one period (NORMAL, x = tick 0..%d)" % sb.PERIOD, font=f_m, fill=(240, 240, 240))
    cx0, cx1, gy, gh = ox + 20, ox + pw2 - 30, oy + 30, PH - 90
    series = ((15, "TIP DISC", (255, 255, 255)), (7, "RIBBON AT THE BLADE TIP", (90, 210, 255)),
              (2, "RIBBON ROOT", (255, 110, 200)))
    for n, (vi, name, rgb) in enumerate(series):
        prev = None
        for t in range(sb.PERIOD + 1):
            _, lv, _ = bloom_ref(state(t), GAME, EYE)
            pt = (cx0 + (cx1 - cx0) * t / sb.PERIOD, gy + gh - min(lv[vi], 1.4) / 1.4 * gh)
            if prev:
                dr.line([prev, pt], fill=rgb, width=2)
            prev = pt
        dr.text((cx0 + n * 190, gy + gh + 8), name, font=f_s, fill=rgb)
    dr.text((cx0, gy + gh + 28), "the blocker brightens the bloom where it passes (energy knot); the tubes swirling past brighten that side", font=f_s,
            fill=(170, 170, 170))
    pil.save(args.out)
    print("wrote", args.out, pil.size)


if __name__ == "__main__":
    main(sys.argv[1:])
