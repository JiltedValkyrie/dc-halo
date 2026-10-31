#!/usr/bin/env python3
"""SH4DER-DC energy sword storyboard (docs/archive/graphics/SH4DER_DC.md (b)).

  python tools/sh4der_storyboard.py [--pak assets_build/a50/models.pak] [--out docs/images/sh4der_sword_storyboard.png]

Draws the sword's real near mesh (parts 3..5 of model tag 2779, side view x-z of node 'frame blades') in 8 frames
across one period, each blade triangle filled with the effect intensity, plus TUBE A / TUBE B / BLOCKER / POINT LIGHT
and the curves underneath.  The maths here is the reference the library's host test pins (sh4der_ref below);
change both together.  Needs Pillow; reads the pak, writes only --out.
"""
import argparse
import math
import struct
import sys

SWORD_TAG = 2779  # a50 tag index of mode 'weapons\energy sword\energy sword'

# One period and its parts, in game ticks (30 per second).
PERIOD = 192        # 6.4 s: tube A goes round once (CE glw! rotational velocity 1: about one turn in 2 pi s)
PULSES = 2          # glow pulses per period: 96 ticks each, peaks when tube A crosses a prong (ticks 48, 144)
TUBE_B_TURNS = -2   # tube B goes round twice the other way
BLOCKER_PASSES = 2  # the blocker goes hilt -> tip twice per period: 96 ticks a pass
AXIS_Z = 0.008      # node 'frame blades' origin above node 'frame handle' (the blades' centre line)
TUBE_A = dict(rho=0.055, inner=0.012, outer=0.035, phase=0.0, weight=1.0)
TUBE_B = dict(rho=0.040, inner=0.010, outer=0.028, phase=0.25, weight=0.6)
BLOCKER = dict(x0=-0.10, x1=0.40, rho=0.030, inner=0.020, outer=0.055, depth=0.85)
GLOW = dict(base=0.55, amp=0.45, floor=0.40)
LIGHT_POS = (0.04, 0.0, AXIS_Z)  # just above the grip; OpenCE's 'flare' is (0.30, 0, 0.0006)
LIGHT_SWING = 0.15               # light intensity 1 - 0.15 * (1 - pulse01): her oscillation, see the doc (c)
FADE_X0, FADE_X1 = -0.065, 0.0  # the base fade (her gallery-2 boot: no hard edge where the blade's shape is cut): 0 at the base, full from x 0


def smooth(x):
    x = min(max(x, 0.0), 1.0)
    return x * x * (3.0 - 2.0 * x)


def falloff(d, inner, outer):
    """sh4dow-dc's radial column falloff: 1 inside inner, smoothstep out to 0 at outer."""
    if d <= inner:
        return 1.0
    return 1.0 - smooth((d - inner) / (outer - inner))


def state(tick):
    u = (tick % PERIOD) / PERIOD
    pulse01 = 0.5 * (1.0 - math.cos(2.0 * math.pi * PULSES * u))
    a = 2.0 * math.pi * (u + TUBE_A["phase"])
    b = 2.0 * math.pi * (TUBE_B_TURNS * u + TUBE_B["phase"])
    pu = (u * BLOCKER_PASSES) % 1.0
    bx = BLOCKER["x0"] + (BLOCKER["x1"] - BLOCKER["x0"]) * pu
    c = 2.0 * math.pi * BLOCKER_PASSES * u
    return dict(u=u, pulse01=pulse01, glow=GLOW["base"] + GLOW["amp"] * pulse01,
                ta=(TUBE_A["rho"] * math.cos(a), AXIS_Z + TUBE_A["rho"] * math.sin(a)),
                tb=(TUBE_B["rho"] * math.cos(b), AXIS_Z + TUBE_B["rho"] * math.sin(b)),
                blk=(bx, BLOCKER["rho"] * math.cos(c), AXIS_Z + BLOCKER["rho"] * math.sin(c)),
                light=1.0 - LIGHT_SWING * (1.0 - pulse01))


def sh4der_ref(s, x, y, z):
    """Intensity 0..1 of one blade vertex (node 'frame blades' space)."""
    da = math.hypot(y - s["ta"][0], z - s["ta"][1])
    db = math.hypot(y - s["tb"][0], z - s["tb"][1])
    tube = max(TUBE_A["weight"] * falloff(da, TUBE_A["inner"], TUBE_A["outer"]),
               TUBE_B["weight"] * falloff(db, TUBE_B["inner"], TUBE_B["outer"]))
    bx, by, bz = s["blk"]
    dk = math.sqrt((x - bx) ** 2 + (y - by) ** 2 + (z - bz) ** 2)
    mask = 1.0 - BLOCKER["depth"] * falloff(dk, BLOCKER["inner"], BLOCKER["outer"])
    return min(1.0, s["glow"] * (GLOW["floor"] + (1.0 - GLOW["floor"]) * tube) * mask) * smooth((x - FADE_X0) / (FADE_X1 - FADE_X0))


def load_sword(path):
    d = open(path, "rb").read()
    n = struct.unpack_from("<I", d, 4)[0]
    for i in range(n):
        tag, off, size = struct.unpack_from("<III", d, 8 + 12 * i)
        if tag == SWORD_TAG:
            b = d[off:off + size]
            break
    else:
        sys.exit("tag %d not in %s" % (SWORD_TAG, path))
    h = struct.unpack_from("<4s8H2I2f9I", b, 0)
    parts_n = h[7]
    _, _, _, _, _, _, po, vo, io = h[13:22]
    out = []
    for i in range(3, 6):  # the near geometry: hilt, blade top, blade bottom
        assert i < parts_n
        sh, _, fv, vc, fi, ic = struct.unpack_from("<hHIIII", b, po + 40 * i)
        vs = [struct.unpack_from("<3f", b, vo + 24 * (fv + k)) for k in range(vc)]
        tris = [struct.unpack_from("<3H", b, io + 2 * (fi + 3 * k)) for k in range(ic // 3)]
        out.append((sh, [(vs[a], vs[c], vs[e]) for a, c, e in tris]))
    return out


def main(argv):
    from PIL import Image, ImageDraw, ImageFont
    ap = argparse.ArgumentParser()
    ap.add_argument("--pak", default="assets_build/a50/models.pak")
    ap.add_argument("--out", default="docs/images/sh4der_sword_storyboard.png")
    args = ap.parse_args(argv)
    parts = load_sword(args.pak)

    def font(sz, bold=False):
        for name in (("arialbd.ttf" if bold else "arial.ttf"), "DejaVuSans.ttf"):
            try:
                return ImageFont.truetype(name, sz)
            except OSError:
                pass
        return ImageFont.load_default()
    f_s, f_m, f_b = font(12), font(14), font(18, True)

    BLADE = (90, 210, 255)  # placeholder for the build-time blade texture average
    PW, PH, SC = 420, 250, 780.0
    COLS, ROWS = 4, 2
    TOP, CURVES = 60, 300
    W, H = COLS * PW + 20, TOP + ROWS * PH + CURVES
    img = Image.new("RGB", (W, H), (18, 20, 26))
    dr = ImageDraw.Draw(img, "RGBA")
    dr.text((14, 12), "SH4DER-DC energy sword: one period = %d ticks (%.1f s), 8 frames every %d ticks"
            % (PERIOD, PERIOD / 30.0, PERIOD // 8), font=f_b, fill=(235, 235, 235))
    dr.text((14, 36), "side view of node 'frame blades' (x along the blade, z across the prongs), real near mesh "
            "(hilt 32 + top 50 + bottom 46 tris); brightness = sh4der intensity x blade colour", font=f_s, fill=(170, 170, 170))

    for fr in range(8):
        tick = fr * PERIOD // 8
        s = state(tick)
        px, py = 10 + (fr % COLS) * PW, TOP + (fr // COLS) * PH
        pimg = Image.new("RGB", (PW - 8, PH - 8), (18, 20, 26))
        dp = ImageDraw.Draw(pimg, "RGBA")
        ox = oy = 0
        cx, cz = 70, 135   # model x=0, z=0 on screen

        def P(x, z):
            return (cx + x * SC, cz - z * SC)
        dp.rectangle([0, 0, PW - 9, PH - 9], outline=(60, 64, 76))
        dp.text((ox + 6, oy + 4), "FRAME %d  tick %d" % (fr + 1, tick), font=f_m, fill=(240, 240, 240))
        dp.text((ox + 6, oy + 22), "GLOW %.2f  POINT LIGHT %.2f" % (s["glow"], s["light"]), font=f_s, fill=(160, 220, 255))
        # point light glow above the hilt
        lx, lz = P(LIGHT_POS[0], LIGHT_POS[2])
        r = 26 + 34 * s["light"]
        for k in range(6, 0, -1):
            rr = r * k / 6
            dp.ellipse([lx - rr, lz - rr, lx + rr, lz + rr], fill=(0, 255, 255, int(14 * s["light"])))
        # mesh
        for sh, tris in parts:
            for tri in tris:
                pts = [P(v[0], v[2]) for v in tri]
                if sh == 0:
                    dp.polygon(pts, fill=(95, 95, 105, 255), outline=(130, 130, 140))
                    continue
                it = sum(sh4der_ref(s, *v) for v in tri) / 3.0
                col = tuple(int(c * it) for c in BLADE)
                dp.polygon(pts, fill=col + (255,), outline=(min(255, col[0] + 30), min(255, col[1] + 30), min(255, col[2] + 30)))
        # tubes: bands along x at their z, solid when in front (y < 0 towards the viewer), dashed behind
        for name, (ty, tz), p, colr in (("TUBE A", s["ta"], TUBE_A, (255, 200, 60)), ("TUBE B", s["tb"], TUBE_B, (255, 110, 200))):
            front = ty <= 0
            a = 150 if front else 60
            y0, y1 = P(0, tz + p["inner"])[1], P(0, tz - p["inner"])[1]
            x0, x1 = P(-0.08, 0)[0], P(0.36, 0)[0]
            dp.rectangle([x0, y0, x1, y1], outline=colr + (a,), width=2 if front else 1)
            dp.text((x1 - 70, (y0 + y1) / 2 - 7), name + ("" if front else " behind"), font=f_s, fill=colr + (255,))
        # blocker
        bx, by, bz = s["blk"]
        if -0.12 < bx < 0.42:
            q = P(bx, bz)
            rr = BLOCKER["outer"] * SC
            dp.ellipse([q[0] - rr, q[1] - rr, q[0] + rr, q[1] + rr], outline=(255, 80, 80, 230), width=2)
            dp.line([q[0] - 5, q[1] - 5, q[0] + 5, q[1] + 5], fill=(255, 80, 80), width=2)
            dp.line([q[0] - 5, q[1] + 5, q[0] + 5, q[1] - 5], fill=(255, 80, 80), width=2)
            dp.text((q[0] - 28, q[1] + rr + 2), "BLOCKER", font=f_s, fill=(255, 120, 120))
        # end-on inset (y right, z up): where the tubes and blocker are around the blade axis
        ix, iz = ox + PW - 62, oy + 52
        dp.ellipse([ix - 40, iz - 40, ix + 40, iz + 40], outline=(80, 84, 96))
        dp.line([ix, iz - 0.085 * 450, ix, iz + 0.069 * 450], fill=BLADE, width=3)
        for (ty, tz), colr in ((s["ta"], (255, 200, 60)), (s["tb"], (255, 110, 200)), ((s["blk"][1], s["blk"][2]), (255, 80, 80))):
            q = (ix + ty * 600, iz - (tz - AXIS_Z) * 600)
            dp.ellipse([q[0] - 5, q[1] - 5, q[0] + 5, q[1] + 5], fill=colr)
        dp.text((ix - 34, iz + 42), "end-on (y,z)", font=f_s, fill=(140, 140, 150))
        if fr == 0:
            dp.text(P(0.10, 0.125), "BLADE (top part)", font=f_s, fill=(200, 240, 255))
            dp.text(P(0.10, -0.095), "BLADE (bottom part)", font=f_s, fill=(200, 240, 255))
            dp.text(P(-0.07, -0.11), "HILT (grip)", font=f_s, fill=(200, 200, 210))
            dp.text((lx - 30, lz - r - 2), "POINT LIGHT", font=f_s, fill=(0, 255, 255))
            pass
        img.paste(pimg, (px, py))

    # curves
    gy = TOP + ROWS * PH + 20
    gx0, gx1, gh = 70, W - 30, 200
    dr.rectangle([gx0, gy, gx1, gy + gh], outline=(70, 74, 86))
    dr.text((14, gy - 2), "curves over one period (x = tick 0..%d)" % PERIOD, font=f_m, fill=(235, 235, 235))

    def gxp(t):
        return gx0 + (gx1 - gx0) * t / PERIOD
    series = (("GLOW pulse %.2f..%.2f, %d per period (%d ticks)" % (GLOW["base"], GLOW["base"] + GLOW["amp"], PULSES, PERIOD // PULSES),
               lambda s: s["glow"], (90, 210, 255)),
              ("POINT LIGHT 1-%.2f(1-pulse)" % LIGHT_SWING, lambda s: s["light"], (0, 255, 200)),
              ("TUBE A angle / 360 (1 turn)", lambda s: (math.atan2(s["ta"][1] - AXIS_Z, s["ta"][0]) / (2 * math.pi)) % 1.0, (255, 200, 60)),
              ("TUBE B angle / 360 (2 turns back)", lambda s: (math.atan2(s["tb"][1] - AXIS_Z, s["tb"][0]) / (2 * math.pi)) % 1.0, (255, 110, 200)),
              ("BLOCKER x hilt->tip (%d passes)" % BLOCKER_PASSES,
               lambda s: (s["blk"][0] - BLOCKER["x0"]) / (BLOCKER["x1"] - BLOCKER["x0"]), (255, 80, 80)))
    for k, (label, fn, colr) in enumerate(series):
        prev = None
        for t in range(PERIOD + 1):
            v = fn(state(t))
            p = (gxp(t), gy + gh - 10 - v * (gh - 20))
            if prev and abs(p[1] - prev[1]) < gh / 2:
                dr.line([prev, p], fill=colr, width=2)
            prev = p
        dr.text((gx0 + 10 + (k % 3) * 520, gy + gh + 10 + (k // 3) * 18), label, font=f_s, fill=colr)
    for fr in range(8):
        x = gxp(fr * PERIOD // 8)
        dr.line([x, gy, x, gy + gh], fill=(255, 255, 255, 50))
        dr.text((x + 3, gy + 3), str(fr + 1), font=f_s, fill=(200, 200, 200))
    img.save(args.out)
    print("wrote", args.out, img.size)


if __name__ == "__main__":
    main(sys.argv[1:])
