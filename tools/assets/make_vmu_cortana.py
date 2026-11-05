#!/usr/bin/env python3
"""Chibi Cortana for the controller VMU LCD (SETTINGS / VMU SCREENS, VMU_SCREEN_CORTANA): 48x32, 1 bit.

Hand-pixelled sprites below (# = dark, . = light, space = see-through), in the look of the Dreamcast-era VMU chibis (Soulcalibur): solid masses,
white detail cut into the black, no outlines. One HEAD and one BODY per view, small patches for the eyes, mouth, arms and legs; every frame is pasted
together from those. Writes src/vmu_cortana_frames.h (1bpp, top-left first, MSB first, 1 = dark: the layout of vmu_icon.h) and, with --preview DIR,
PNG sheets and an ASCII sheet of every frame for review.   Usage: make_vmu_cortana.py [--check] [--preview DIR]
"""
import argparse
import sys
from pathlib import Path

W, H = 48, 32
ROOT = Path(__file__).resolve().parents[2]
OUT = ROOT / "src" / "vmu_cortana_frames.h"


class Pix:
    def __init__(self):
        self.p = [[0] * W for _ in range(H)]

    def paste(self, rows, x0, y0):
        for dy, r in enumerate(rows):
            for dx, ch in enumerate(r):
                x, y = x0 + dx, y0 + dy
                if ch == " " or not (0 <= x < W and 0 <= y < H):
                    continue
                self.p[y][x] = 1 if ch == "#" else 0

    def art(self):
        return ["".join("#" if v else "." for v in r) for r in self.p]


# ---- the head, front view, 20 x 15: the Halo 2 bob, fringe swept to her right (viewer's right), curtains past the chin, white face, big eyes ----
HEAD = [
    "......########......",
    "....############....",
    "...##############...",
    "..################..",
    "..#####.....######..",
    "..###........#####..",
    "..###.........####..",
    "..##..##...##..###..",
    "..##..##...##..###..",
    "..##...#...#...###..",
    "..##...........###..",
    "..##....#..#...###..",
    "..##.....##....###..",
    "...##.#......#.##...",
    "....#..######....#..",
]
EYES_BLINK = ["..........", ".##...##..", ".........."]          # rows 7..9, cols 5..14 of the head
EYES_HAPPY = [".##...##..", "#..#.#..#.", ".........."]
MOUTH_GRIN = [".#....#...", "..####...."]                        # rows 11..12, cols 5..14

# three-quarter view (she turns to her left, viewer's right): the face narrows, the far eye thins, the hair swings out on the far side
HEAD_3Q = [
    "......########......",
    "....############....",
    "...##############...",
    "..################..",
    "..########....####..",
    "..######.......###..",
    "..######........##..",
    "..#####..##..##.##..",
    "..#####..##..##.##..",
    "..#####...#..#..##..",
    "..######........##..",
    "..######...#.#..##..",
    "..######....#...##..",
    "...#####........#...",
    "....###...####...#..",
]
HEAD_3Q_L = [r[::-1] for r in HEAD_3Q]   # mirrored: turning back the other way
# side view: profile to the right, the hair mass behind her, one eye, the nose a notch
HEAD_SIDE = [
    "......########......",
    "....###########.....",
    "...#############....",
    "..##############....",
    "..############..#...",
    "..###########.......",
    "..###########.......",
    "..##########.##.....",
    "..##########.##.....",
    "..##########..#.....",
    "..#########.....#...",
    "..#########.........",
    "..#########...#.....",
    "...#######...##.....",
    ".....####..###......",
]
# back view: all hair, two white strands and the parting
HEAD_BACK = [
    "......########......",
    "....############....",
    "...#####.########...",
    "..######.#########..",
    "..######.#########..",
    "..######.#########..",
    "..######.#####.###..",
    "..######.#####.###..",
    "..######.#####.###..",
    "..######.#####.###..",
    "..######.#####.###..",
    "..################..",
    "..################..",
    "...##############...",
    "....###......###....",
]

# ---- the body, 48 x 17 (rows 15..31): neck, shoulders, arms hanging with a white gap, hourglass, two legs, feet ----
BODY = [
    "......................##........................",
    "................################................",
    "................###.########.###................",
    "................###.########.###................",
    ".................##..######..##.................",
    ".................##...##.#...##.................",
    ".................##...####...##.................",
    "................##...######...##................",
    "....................########....................",
    "...................##########...................",
    "...................###....###...................",
    "....................#.#..#.#....................",
    "....................###..###....................",
    "....................###..###....................",
    "....................###..###....................",
    "...................####..####...................",
    "...................####..####...................",
]
BODY_SWAY = BODY[:8] + ["." + r[:-1] for r in BODY[8:]]   # the hips and legs 1 px to her left: the idle sway
# the step: her left foot lifted toward the glass (the foot grows as it comes near), the other leg planted
BODY_STEP = BODY[:10] + [
    "...................###....###...................",
    "...................#.#...#.#....................",
    "...................###....###...................",
    "..................####....###...................",
    "..................####....###...................",
    "..........................###...................",
    ".........................####...................",
]
# the back view body: no circuit dot
BODY_BACK = [r.replace("##.#", "####").replace("#.#..#.#", "###..###") for r in BODY]
# side view body (narrow): one leg, the arm pasted in front
BODY_SIDE = [
    ".......................##.......................",
    ".....................######.....................",
    ".....................######.....................",
    "....................##.###......................",
    "....................##.###......................",
    "....................##..##......................",
    "....................##.###......................",
    ".....................#####......................",
    "......................####......................",
    "......................####......................",
    ".......................##.......................",
    ".......................##.......................",
    ".......................##.......................",
    ".......................##.......................",
    ".......................##.......................",
    "......................###.......................",
    ".....................#####......................",
]


# ---- arm patches: pasted over the body; space = see-through, '.' clears the hanging arm ----
def knock_arm(fx):   # her right arm (viewer's left) out to the glass, the fist at column fx, rows 19..22
    rows = [[" "] * W for _ in range(9)]   # rows 16..24
    def put(y, x0, x1, ch="#"):
        for x in range(x0, x1 + 1):
            rows[y - 16][x] = ch
    for y in range(17, 23):   # clear the hanging arm
        put(y, 16, 18, ".")
    put(16, 15, 18)        # out of the shoulder, two rows thick, then down to the fist
    put(17, 13, 20)
    put(18, 11, 17)
    put(19, 9, 13)
    put(20, fx + 4, 11)
    for y in range(19, 23):
        put(y, fx, fx + 3)   # the fist
    return ["".join(r) for r in rows], 0, 16


def wave_arm(up):   # her left arm (viewer's right) up beside the head, the hand open; up = 1 tilts it
    rows = [[" "] * W for _ in range(13)]   # rows 10..22
    def put(y, x0, x1, ch="#"):
        for x in range(x0, x1 + 1):
            rows[y - 10][x] = ch
    for y in range(17, 23):   # clear the hanging arm
        put(y, 29, 31, ".")
    put(17, 27, 31)
    put(16, 28, 33)   # solid from the shoulder up: no one-pixel join
    put(15, 33, 35)
    put(14, 34 + up, 36 + up)
    hx = 36 + up
    for y in range(10 + up, 14 + up):
        put(y, hx, hx + 2)
    put(10 + up, hx + 1, hx + 1, ".")   # the fingers: a notch
    put(11 + up, hx - 1, hx - 1)
    return ["".join(r) for r in rows], 0, 10


def chest(dy=0, back=False):   # the chest, two bumps over the torso; dy = -1 up, +1 down (the bounce after a spin)
    rows = ["###..###", "########"] if not back else ["########", "########"]
    return rows, 20, 17 + dy


def side_chest(dy=0):   # the side view: the bust stands out in front
    return ["##", "##"], 25, 17 + dy


def side_arm():   # the side view: the arm hangs in front
    return ["##", "##", "##", "##", "##", "##", "#."], 22, 17


# ---- the walk-up: a bust (head 22 wide), then the face at the glass (eyes 6 wide), then a wink ----
BUST = [
    "..................############..................",
    "................################................",
    "...............##################...............",
    "..............####################..............",
    ".............#######.......########.............",
    ".............####.............#####.............",
    ".............###...............####.............",
    ".............###...............####.............",
    ".............###..###.....###..####.............",
    ".............###..#.#.....#.#..####.............",
    ".............###..###.....###..####.............",
    ".............###...##.....##...####.............",
    ".............###...............####.............",
    ".............###...............####.............",
    ".............###......#..#.....####.............",
    ".............###.......##......####.............",
    "..............##...............###..............",
    "...............#.#...........#..#...............",
    "...............#..#.........#...................",
    "....................#######.....................",
    "......................####......................",
    "......................####......................",
    "................################................",
    "..............####.##########.####..............",
    ".............####..##########..####.............",
    ".............####..###.##.###..####.............",
    ".............####..####..####..####.............",
    ".............####..####..####..####.............",
    ".............####..##########..####.............",
    ".............####..##########..####.............",
    ".............####..##########..####.............",
    ".............####..##########..####.............",
]

CLOSE = [
    "################################################",
    "################################################",
    "################################################",
    "################################################",
    "################################################",
    "####################.........###################",
    "################..............##################",
    "##############..................################",
    "############......................##############",
    "###########........................#############",
    "##########..........................############",
    "#########....######........######....###########",
    "#########....######........######....###########",
    "#########....#.####........####.#....###########",
    "#########....######........######....###########",
    "#########....######........######....###########",
    "#########.....####..........####.....###########",
    "#########............................###########",
    "#########............................###########",
    "##########..........................############",
    "##########..........................############",
    "###########.............#...........############",
    "###########..........#######.......#############",
    "############..........#####.......##############",
    "#############....................###############",
    "##############..................################",
    "################..............##################",
    "##################..........####################",
    "#####################......#####################",
    "################################################",
    "################################################",
    "################################################",
]
CLOSE_WINK = CLOSE[:11] + [
    "#########....######..................###########",
    "#########....######..................###########",
    "#########....#.####..................###########",
    "#########....######.........#####....###########",
    "#########....######........##...##...###########",
    "#########.....####...................###########",
] + CLOSE[17:]


def frame_front(eyes=None, mouth=None, body=BODY, patches=(), dy=0):
    c = Pix()
    c.paste(body, 0, 15)
    c.paste(chest(dy), *chest(dy)[1:]) if False else c.paste(*chest(dy))
    c.paste(HEAD, 14, 0)
    if eyes:
        c.paste(eyes, 19, 7)
    if mouth:
        c.paste(mouth, 19, 11)
    for rows, x, y in patches:
        c.paste(rows, x, y)
    return c.art()


def frame_view(head, body, patches=(), dy=0, back=False, side=False):
    c = Pix()
    c.paste(body, 0, 15)
    c.paste(*(side_chest(dy) if side else chest(dy, back)))
    c.paste(head, 14, 0)
    for rows, x, y in patches:
        c.paste(rows, x, y)
    return c.art()


def frame_full(rows):
    c = Pix()
    c.paste(rows, 0, 0)
    return c.art()


FRAMES = [
    ("idle_a",     lambda: frame_front()),
    ("idle_b",     lambda: frame_front(body=BODY_SWAY)),
    ("blink",      lambda: frame_front(eyes=EYES_BLINK)),
    ("smile",      lambda: frame_front(eyes=EYES_HAPPY, mouth=MOUTH_GRIN)),
    ("knock1",     lambda: frame_front(patches=[knock_arm(5)])),
    ("knock2",     lambda: frame_front(patches=[knock_arm(2), (["#", " ", " ", " ", " ", "#"], 0, 18)])),
    ("wave_a",     lambda: frame_front(patches=[wave_arm(0)])),
    ("wave_b",     lambda: frame_front(eyes=EYES_HAPPY, mouth=MOUTH_GRIN, patches=[wave_arm(1)])),
    ("swirl_a",    lambda: frame_view(HEAD_3Q, BODY, dy=-1)),
    ("swirl_b",    lambda: frame_view(HEAD_SIDE, BODY_SIDE, [side_arm()], dy=-1, side=True)),
    ("swirl_c",    lambda: frame_view(HEAD_BACK, BODY_BACK, back=True)),
    ("swirl_d",    lambda: frame_view(HEAD_3Q_L, BODY_SWAY, dy=1)),
    ("bounce_up",  lambda: frame_front(dy=-1)),
    ("bounce_down", lambda: frame_front(dy=1)),
    ("step",       lambda: frame_front(body=BODY_STEP)),
    ("bust",       lambda: frame_full(BUST)),
    ("close",      lambda: frame_full(CLOSE)),
    ("close_wink", lambda: frame_full(CLOSE_WINK)),
]


def validate():
    for name, rows in (("HEAD", HEAD), ("HEAD_3Q", HEAD_3Q), ("HEAD_SIDE", HEAD_SIDE), ("HEAD_BACK", HEAD_BACK)):
        assert len(rows) == 15 and all(len(r) == 20 for r in rows), name
    for name, rows in (("BODY", BODY), ("BODY_SWAY", BODY_SWAY), ("BODY_STEP", BODY_STEP), ("BODY_BACK", BODY_BACK), ("BODY_SIDE", BODY_SIDE)):
        assert len(rows) == 17 and all(len(r) == W for r in rows), name
    for name, rows in (("BUST", BUST), ("CLOSE", CLOSE), ("CLOSE_WINK", CLOSE_WINK)):
        assert len(rows) == H and all(len(r) == W for r in rows), (name, [len(r) for r in rows])
    for n, f in FRAMES:
        art = f()
        assert len(art) == H and all(len(r) == W for r in art), n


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
    s, cols, pad = 8, 4, 24
    rws = (len(frames) + cols - 1) // cols
    cw, ch = W * s + 16, H * s + pad + 16
    for tag, bg, fg in (("lcd", (176, 190, 168), (24, 30, 28)), ("inverted", (20, 28, 26), (150, 235, 200))):
        sheet = Image.new("RGB", (cols * cw + 16, rws * ch + 16), (60, 60, 70))
        dr = ImageDraw.Draw(sheet)
        for i, (n, art) in enumerate(frames):
            ox, oy = 16 + (i % cols) * cw, 16 + (i // cols) * ch + pad
            dr.text((ox, oy - pad + 4), "%d %s" % (i, n), fill=(240, 240, 240))
            dr.rectangle([ox, oy, ox + W * s - 1, oy + H * s - 1], fill=bg)
            for y, r in enumerate(art):
                for x, c2 in enumerate(r):
                    if c2 == "#":
                        dr.rectangle([ox + x * s, oy + y * s, ox + x * s + s - 1, oy + y * s + s - 1], fill=fg)
        sheet.save(d / ("vmu_cortana_frames_%s.png" % tag))
    strip = Image.new("RGB", (len(frames) * (W + 2) + 2, H + 4), (176, 190, 168))   # the real size, one strip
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
    frames = [(n, f()) for n, f in FRAMES]
    text = header(frames)
    if a.preview:
        preview(frames, a.preview)
    if a.check:
        return 0 if OUT.exists() and OUT.read_text(encoding="utf-8") == text else 1
    OUT.write_text(text, encoding="utf-8", newline="\n")
    return 0


if __name__ == "__main__":
    sys.exit(main())
