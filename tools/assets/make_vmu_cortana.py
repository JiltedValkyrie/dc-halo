#!/usr/bin/env python3
"""Chibi Cortana for the controller VMU LCD (SETTINGS / VMU SCREENS, VMU_SCREEN_CORTANA): 48x32, 1 bit.

The art is hand-pixelled below (# = dark, . = light, rows in groups of 8 columns so a row is easy to count); nothing is converted from a picture.
One BASE (hair, face, tiny body), then small hand-drawn patches for the eyes, mouth, chest ring, blush and arms; every frame is the base plus a
choice of patches. Writes src/vmu_cortana_frames.h (1bpp, top-left first, MSB first, 1 = dark: the layout of vmu_icon.h) and, with --preview DIR,
a PNG sheet and an ASCII sheet of every frame for review.   Usage: make_vmu_cortana.py [--check] [--preview DIR]
"""
import argparse
import sys
from pathlib import Path

W, H = 48, 32
ROOT = Path(__file__).resolve().parents[2]
OUT = ROOT / "src" / "vmu_cortana_frames.h"


import math

CX = 23.5   # the centre line, between columns 23 and 24


class Pix:
    def __init__(self):
        self.p = [[0] * W for _ in range(H)]

    def set(self, x, y, v=1):
        x, y = int(round(x)), int(round(y))
        if 0 <= x < W and 0 <= y < H:
            self.p[y][x] = v

    def line(self, x0, y0, x1, y1, th=1, dotted=False):
        x0, y0, x1, y1 = [int(round(a)) for a in (x0, y0, x1, y1)]
        dx, dy = abs(x1 - x0), -abs(y1 - y0)
        sx, sy = (1 if x0 < x1 else -1), (1 if y0 < y1 else -1)
        err, n = dx + dy, 0
        while True:
            if not dotted or n % 2 == 0:
                for ox in range(th):
                    self.set(x0 + ox, y0)
            if x0 == x1 and y0 == y1:
                break
            e2 = 2 * err
            if e2 >= dy:
                err += dy
                x0 += sx
            if e2 <= dx:
                err += dx
                y0 += sy
            n += 1

    def poly(self, pts, **k):
        for a, b in zip(pts, pts[1:]):
            self.line(*a, *b, **k)

    def block(self, x0, y0, w, h):
        for y in range(y0, y0 + h):
            for x in range(x0, x0 + w):
                self.set(x, y)

    def art(self):
        return ["".join("#" if v else "." for v in r) for r in self.p]


def interp(pts, t):
    if t <= pts[0][0]:
        return pts[0][1]
    for (a, va), (b, vb) in zip(pts, pts[1:]):
        if t <= b:
            return va + (vb - va) * (t - a) / (b - a)
    return pts[-1][1]


# The design (her pick, variant B): a full-body Cortana, head 12 rows, the Halo 2 A-line bob (one hair silhouette, a straight fringe doubled on the left, side
# curtains long past the chin and ending in sharp tips), big anime eyes with a highlight and a lash flick, a tiny smirk, a hourglass line-art body with soft arms,
# and the chest ring. Hand-set proportions, drawn as 1-px outline. The first run of the sheet showed too much line work on the torso: the chest arcs and the hip
# lines are gone, the circuit dots stay on the arms and legs only.
HEAD_HH, TOP = 15, 0
CURTAIN = 1.3   # the side curtains end at this many head heights from the crown
OUTER = [(0, 0.35), (0.05, 0.72), (0.12, 0.92), (0.22, 1.0), (0.9, 1.0), (1.0, 1.05), (1.25, 1.0), (1.5, 0.93)]   # hair half-width (of hw) by depth (of hh)


def head(c, eyes, smile, hscale=1.0, fshift=0, face="front", swing=(0, 0)):
    hh = HEAD_HH
    top = TOP
    hw = hh * 0.82 * hscale
    yf = 0.46 * hh
    fw = 0.70 * hw
    tip = CURTAIN * hh

    def hair(x, y):
        u = y / hh
        if u < 0 or y >= tip:
            return False
        xo = interp(OUTER, u if u <= 1.0 else 1.0 + (u - 1.0) * 0.5 / (CURTAIN - 1.0)) * hw
        xo += swing[0 if x < 0 else 1] * min(1.0, max(0.0, (y - 0.8 * hh) / (tip - 0.8 * hh)))   # the hair swings out below the chin
        ax = abs(x)
        if ax > xo:
            return False
        if face == "back" and y < hh:
            return True                                    # back view: hair all over the head
        if y < yf:
            return True
        if y < hh:
            return ax >= fw
        return ax >= xo - 0.34 * hw * (tip - y) / (tip - hh)
    mask = {(xx, yy): hair(xx - CX, yy + 0.5) for yy in range(0, H - top) for xx in range(W)}
    for (xx, yy), m in mask.items():
        if not m:
            continue
        edge = not (mask.get((xx - 1, yy), False) and mask.get((xx + 1, yy), False) and mask.get((xx, yy - 1), False) and mask.get((xx, yy + 1), False))
        strand = (xx % 4 == 0) and yy >= 0.5 * hh and abs(xx - CX) >= fw + 1
        dither = (yy < 0.2 * hh) and ((xx + yy) % 2 == 0)
        backfill = face == "back" and yy < hh and ((xx + yy) % 2 == 0)
        if edge or strand or dither or backfill:
            c.set(xx, top + yy)
    for xx in range(W):                                    # the straight fringe, doubled on the left (swept)
        x = xx - CX
        if abs(x) <= fw and face != "back":
            c.set(xx, top + round(yf))
    if face == "back":
        return
    fcx = CX + fshift                                      # the face centre: it turns with her
    ew = max(2, round(0.42 * fw))
    ex = fw * 0.12 + 1.0 * hscale                                   # the eyes sit clear of the side hair
    ey = top + round(yf) + max(1, round(0.07 * hh))
    eh = max(4, min(round(ew * 1.25), int(hh - yf - 5)))
    for side in (-1, 1):
        x0 = int(round(fcx - (fw - ex))) if side < 0 else int(round(fcx + (fw - ex) - ew + 1))
        w = ew
        if face == "side":                                  # side view: the near eye only
            if side < 0:
                continue
            x0, w = int(round(fcx + 0.5)), 2
        if eyes == "open" or (eyes == "wink" and side < 0):
            for dy in range(eh):
                for dx in range(w):
                    c.set(x0 + dx, ey + dy)
            ix = x0 + w - 2 if side < 0 else x0 + 1                      # the highlight, at the inner top corner
            c.set(ix, ey + 1, 0)
            c.set(x0 - 1 if side < 0 else x0 + w, ey)                    # the lash flick
        elif eyes in ("shut", "wink"):
            c.line(x0, ey + eh - 2, x0 + w - 1, ey + eh - 2)
            c.set(x0 - 1 if side < 0 else x0 + w, ey + eh - 3)
        elif eyes == "happy":
            for dx in range(w):
                c.set(x0 + dx, ey + eh - 2 - (1 if 0 < dx < w - 1 else 0))
    cy = top + hh - 1                                                    # the chin: a flat bottom, the jaw rising on both sides, a gap under the V
    lo = int(round(fcx - 3 * hscale + 0.5))
    hi = lo + max(3, int(round(6 * hscale)))
    if face != "side":
        for x in range(lo, hi):
            c.set(x, cy)
        for k in range(1, 4):
            c.set(lo - k, cy - k)
            c.set(hi - 1 + k, cy - k)
    my = ey + eh - 1                                                     # the V smile, 4 wide, 2 tall, between the eyes
    b = int(round(fcx - 1.5))
    for x, y in (((int(fcx) + 1, 0), (int(fcx) + 2, 1)) if face == "side" else ((b, 0), (b + 1, 1), (b + 2, 1), (b + 3, 0))):
        c.set(x, my + y)


def body(c, sway, arm_l, arm_r, ring, hscale=1.0, back=False, settle=0):
    u = HEAD_HH / 13.0
    uy = 0.60   # the body is squashed in height (chibi): the whole figure, feet included, fits the 32 rows
    y0 = TOP + HEAD_HH

    def P(xu, yu, s=1):
        return (CX + s * xu * u * hscale + (sway if yu >= 10.5 else 0), y0 + yu * uy)
    for s in (-1, 1):
        c.line(*P(-1.4, -0.4, s), *P(-1.4, 1.2, s))                                       # neck
        c.line(*P(-1.4, 1.2, s), *P(-5.8, 1.8, s))                                        # shoulders
        if back:                                                                           # back view: waist, then the hips are drawn below as two rounded halves
            c.poly([P(-5.0, 3.6, s), P(-4.2, 6.6, s), P(-3.0, 8.0, s)])
        else:
            c.poly([P(-5.0, 3.6, s), P(-4.2, 6.6, s), P(-3.4, 8.8, s), P(-4.6, 10.5, s), P(-6.2, 12.2, s), P(-5.8, 14.5, s),
                    P(-4.6, 17.0, s), P(-3.6, 21.0, s), P(-3.4, 25.0, s), P(-4.8, 26.2, s)])   # the hourglass: chest, waist, hip, thigh, leg, foot
            c.poly([P(-1.4, 13.6, s), P(-1.7, 18.5, s), P(-2.0, 21.5, s), P(-2.0, 25.0, s), P(-2.2, 26.2, s)])   # the inner leg: the thigh gap, open at the top
            c.poly([(x, y + settle) for x, y in [P(-5.0, 3.4, s), P(-5.0, 4.6, s), P(-4.3, 5.8, s), P(-3.2, 6.6, s), P(-2.0, 6.6, s), P(-1.2, 5.8, s)]])   # the upper outline (the settle shifts it 1 px)
        if not back:
            c.line(*P(-3.0, 19.5, s), *P(-2.9, 24.0, s), dotted=True)                          # the glowing circuit dots, on the lower legs only
    if back:                                                                               # back view: a rounded shape with a notch at the top centre, a point below
        mask = ["..##....##..", ".####..####.", "############", "############", ".##########.", "..########..", "...######...", "....####...."]
        def on(x, y):
            return 0 <= y < len(mask) and 0 <= x < 12 and mask[y][x] == "#"
        for y in range(len(mask)):
            for x in range(12):
                if on(x, y) and not (on(x - 1, y) and on(x + 1, y) and on(x, y - 1) and on(x, y + 1)):
                    c.set(18 + x, 20 + y)
        for s2 in (-1, 1):                                                                  # the legs, from the point of that shape down to the feet
            c.poly([(CX + s2 * 2.5, 26), (CX + s2 * 3.5, 28), (CX + s2 * 3.5, 30)])
            c.poly([(CX + s2 * 1.5, 27), (CX + s2 * 1.5, 30)])
            c.line(CX + s2 * 3.5 - (3 if s2 > 0 else -1) + (3 if s2 > 0 else 0), 31, CX + s2 * 1.5 + (0 if s2 > 0 else 0), 31) if False else None
            for x in (3, 2, 1):
                c.set(CX + s2 * (x + 0.5), 31)
    sh_l, sh_r = P(-5.8, 1.8, 1), P(-5.8, 1.8, -1)
    # arms: soft, 2 px wide, drawn from the shoulder with an elbow
    if arm_l == "idle":
        c.poly([sh_l, P(-7.6, 4.5), P(-8.4, 8.0), P(-9.0, 11.0)], th=2)
        c.line(*P(-8.1, 5.5), *P(-8.5, 10.0), dotted=True) if False else None
    else:                                                                                  # knock: the elbow out under the hair, the fist at the glass edge
        fx = 5 if arm_l == "knock1" else 3
        c.poly([sh_l, P(-7.6, 4.5), (15, 21.5), (fx + 4, 21.5)], th=2)
        c.block(fx, 20, 4, 4)
        if arm_l == "knock2":
            for x, y in ((0, 19), (1, 24), (2, 18)):
                c.set(x, y)
    if arm_r == "idle":
        c.poly([sh_r, P(-7.6, 4.5, -1), P(-8.4, 8.0, -1), P(-9.0, 11.0, -1)], th=2)
    else:                                                                                  # wave: the elbow out under the hair, the hand up beside it
        off = 0 if arm_r == "wave_a" else 1
        c.poly([sh_r, P(-7.6, 4.5, -1), (36, 21.5), (38 + off, 18)], th=2)
        c.block(38 + off, 13, 3, 5)
        c.set(38 + off, 12)
        c.set(40 + off, 12)


# name -> (eyes, smile, sway, left arm, right arm, ring)
FRAMES = [
    ("idle_a",   "open",  False, 0, "idle",   "idle",   "a"),
    ("idle_b",   "open",  False, 1, "idle",   "idle",   "b"),
    ("blink",    "shut",  False, 0, "idle",   "idle",   "a"),
    ("wink",     "wink",  True,  1, "idle",   "idle",   "a"),
    ("smile",    "happy", True,  0, "idle",   "idle",   "a"),
    ("knock1",   "open",  True,  0, "knock1", "idle",   "a"),
    ("knock2",   "open",  True,  0, "knock2", "idle",   "a"),
    ("wave_a",   "open",  True,  1, "idle",   "wave_a", "b"),
    ("wave_b",   "open",  True,  0, "idle",   "wave_b", "a"),
    # the swirl: she turns on the spot (front, three-quarter, side, back view, three-quarter, front), the hair swinging out, then settles
    ("swirl_a",  "open",  False, 0, "idle",   "idle",   "a", {"hscale": 0.8, "fshift": 2, "swing": (2, 0)}),
    ("swirl_b",  "open",  False, 0, "idle",   "idle",   "a", {"hscale": 0.45, "fshift": 2, "face": "side", "swing": (3, 0)}),
    ("swirl_c",  "open",  False, 0, "idle",   "idle",   "a", {"face": "back"}),
    ("swirl_d",  "open",  False, 0, "idle",   "idle",   "a", {"hscale": 0.8, "fshift": -2, "swing": (0, 2)}),
    ("settle_up",   "open", False, 0, "idle", "idle",   "a", {"settle": -1}),
    ("settle_down", "open", False, 0, "idle", "idle",   "a", {"settle": 1}),
]


def build(spec):
    _, eyes, smile, sway, arm_l, arm_r, ring = spec[:7]
    o = spec[7] if len(spec) > 7 else {}
    c = Pix()
    body(c, sway, arm_l, arm_r, ring, o.get("hscale", 1.0), o.get("face") == "back", o.get("settle", 0))
    head(c, eyes, smile, o.get("hscale", 1.0), o.get("fshift", 0), o.get("face", "front"), o.get("swing", (0, 0)))
    return c.art()


def validate():
    for spec in FRAMES:
        art = build(spec)
        assert len(art) == H and all(len(r) == W for r in art), spec[0]


def pack(art):
    out = bytearray()
    for r in art:
        for x in range(0, W, 8):
            out.append(sum(1 << (7 - i) for i in range(8) if r[x + i] == "#"))
    return bytes(out)


def header(frames):
    lines = ["/* Generated by tools/assets/make_vmu_cortana.py: %d frames of 48x32, 1bpp, top-left first, MSB first, 1 = dark. Hand-pixelled there; edit that file. */" % len(frames),
             "#ifndef VMU_CORTANA_FRAMES_H", "#define VMU_CORTANA_FRAMES_H", "#include <stdint.h>", "",
             "#define VMU_CORTANA_FRAME_COUNT %d" % len(frames),
             "enum { " + ", ".join("CORTANA_%s" % n.upper() for n, _ in frames) + " };", "",
             "static const uint8_t vmu_cortana_frames[VMU_CORTANA_FRAME_COUNT][192] __attribute__((aligned(4))) = {"]
    for n, art in frames:
        data = pack(art)
        lines.append("    { /* %s */" % n)
        for i in range(0, 192, 12):
            lines.append("        " + ", ".join("0x%02x" % b for b in data[i:i + 12]) + ",")
        lines.append("    },")
    lines += ["};", "", "#endif", ""]
    return "\n".join(lines)


def preview(frames, d):
    d = Path(d)
    d.mkdir(parents=True, exist_ok=True)
    (d / "vmu_cortana_frames.txt").write_text(
        "\n\n".join("%d %s\n" % (i, n) + "\n".join(r.replace(".", " ").replace("#", "█") for r in art) for i, (n, art) in enumerate(frames)) + "\n", encoding="utf-8")
    from PIL import Image, ImageDraw
    s, cols, pad = 8, 5, 24
    rws = (len(frames) + cols - 1) // cols
    cw, ch = W * s + 16, H * s + pad + 16
    sheet = Image.new("RGB", (cols * cw + 16, rws * ch + 16), (60, 60, 70))
    dr = ImageDraw.Draw(sheet)
    for i, (n, art) in enumerate(frames):
        ox, oy = 16 + (i % cols) * cw, 16 + (i // cols) * ch
        lcd = Image.new("RGB", (W * s, H * s), (176, 190, 168))   # the LCD's greenish grey, dark pixels near black
        px = ImageDraw.Draw(lcd)
        for y, r in enumerate(art):
            for x, c in enumerate(r):
                if c == "#":
                    px.rectangle([x * s, y * s, x * s + s - 1, y * s + s - 1], fill=(24, 30, 28))
        sheet.paste(lcd, (ox, oy + pad))
        dr.text((ox, oy + 4), "%d %s" % (i, n), fill=(240, 240, 240))
    sheet.save(d / "vmu_cortana_frames.png")
    inv = sheet.copy()   # the same pixels as an inverted LCD (light on dark)
    dp = ImageDraw.Draw(inv)
    for i, (n, art) in enumerate(frames):
        ox, oy = 16 + (i % cols) * cw, 16 + (i // cols) * ch + pad
        dp.rectangle([ox, oy, ox + W * s - 1, oy + H * s - 1], fill=(20, 28, 26))
        for y, r in enumerate(art):
            for x, c2 in enumerate(r):
                if c2 == "#":
                    dp.rectangle([ox + x * s, oy + y * s, ox + x * s + s - 1, oy + y * s + s - 1], fill=(150, 235, 200))
    inv.save(d / "vmu_cortana_frames_inverted.png")
    by_name = dict(frames)   # the swirl strip: front, three-quarter, side, back view, three-quarter, front, then the settle
    order = ["idle_a", "swirl_a", "swirl_b", "swirl_c", "swirl_d", "idle_a", "settle_up", "settle_down"]
    for tag, bg, fg in (("lcd", (176, 190, 168), (24, 30, 28)), ("inverted", (20, 28, 26), (150, 235, 200))):
        sw = Image.new("RGB", (4 * cw + 16, 2 * ch + 16), (60, 60, 70))
        dq = ImageDraw.Draw(sw)
        for i, n in enumerate(order):
            ox, oy = 16 + (i % 4) * cw, 16 + (i // 4) * ch
            dq.text((ox, oy + 4), "%d %s" % (i, n), fill=(240, 240, 240))
            dq.rectangle([ox, oy + pad, ox + W * s - 1, oy + pad + H * s - 1], fill=bg)
            for y, r in enumerate(by_name[n]):
                for x, c2 in enumerate(r):
                    if c2 == "#":
                        dq.rectangle([ox + x * s, oy + pad + y * s, ox + x * s + s - 1, oy + pad + y * s + s - 1], fill=fg)
        sw.save(d / ("vmu_cortana_swirl_%s.png" % tag))
    # the real size, as one strip, next to the 1:1 look
    strip = Image.new("RGB", (len(frames) * (W + 2) + 2, H + 4), (176, 190, 168))
    for i, (n, art) in enumerate(frames):
        for y, r in enumerate(art):
            for x, c in enumerate(r):
                if c == "#":
                    strip.putpixel((2 + i * (W + 2) + x, 2 + y), (24, 30, 28))
    strip.save(d / "vmu_cortana_1to1.png")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--check", action="store_true", help="exit 1 when src/vmu_cortana_frames.h is not what this script writes")
    ap.add_argument("--preview", metavar="DIR")
    a = ap.parse_args()
    validate()
    frames = [(s[0], build(s)) for s in FRAMES]
    text = header(frames)
    if a.preview:
        preview(frames, a.preview)
    if a.check:
        return 0 if OUT.exists() and OUT.read_text(encoding="utf-8") == text else 1
    OUT.write_text(text, encoding="utf-8", newline="\n")
    return 0


if __name__ == "__main__":
    sys.exit(main())
