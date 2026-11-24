#!/usr/bin/env python3
"""holo_merge.py: the holo display shader's two stage combiner, rendered offline from its three source bitmaps (PC side only, numpy + PIL).

OpenCE shader `levels\\b30\\devices\\interior tech objects\\holo control\\shaders\\holo control` (shader_transparent_generic, framebuffer blend `add`, flags 4):
  map 0  `static blue band vert`   u scale = v scale 3.5, u slide, period 10 s, scale 1, source b out
  map 1  `holo control` (the face atlas, 512 x 512 DXT3, RGB glyph outlines, alpha the glyph fills), scale 1, still
  map 2  `holo readout`            scale 3.5, v slide, period 0.25 s, scale -1, source a out
  stage 0  a = map colour 2 (readout), b = map alpha 1 (face alpha): scratch colour 0 = a x b
  stage 1  a = scratch colour 0, b = constant colour 0 (animated by function A, 1 at rest), c = map colour 1 (face), d = map colour 0 (band):
           final colour = a x b + c x d
So the screen is the glyph fills filled with the scrolling readout, plus the glyph outlines seen through the sliding stripes, added to what is behind.
The PVR draws one texture per polygon and cannot multiply two, so the game draws the face only (level.c, her c10 report: the added band was the stripes). This script
renders the combiner for any time t so the look can be judged before it is baked in (docs/plans/DREAMCAST_MAGIC.md, "HOLO tab").

  python tools/assets/holo_merge.py --renders OUT_DIR      the contact sheets, strips and brightness rows for her to approve (README.txt lists the files)
  holo_merge.render(layers, t, ...) -> float RGB array in the face atlas space (512 x 512), for the game's bake later.

Slide: OpenCE animation offset = (t / period) x scale (x the source's value, 1 here: `b out` / `a out` at rest), added to the map's uv after its scale and wrapped; the
band slides along u (period 10 s: one tile in 10 s), the readout along v (period 0.25 s with scale -1: one tile in 0.25 s the other way)."""
import argparse
import sys
from pathlib import Path

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parent))

BS = chr(92)
SOURCE_MAP = "c10"   # a map whose tag set holds the three bitmaps (a30 / b30 / c10 carry the same b30 interior tech objects)
FACE_PATH = BS.join(["levels", "b30", "devices", "interior tech objects", "holo control", "bitmaps", "holo control"])
BAND_PATH = BS.join(["levels", "b30", "devices", "interior tech objects", "bitmaps", "static blue band vert"])
READ_PATH = BS.join(["levels", "b30", "devices", "interior tech objects", "holo control", "bitmaps", "holo readout"])
BAND_SCALE, READ_SCALE = 3.5, 3.5
BAND_PERIOD, READ_PERIOD = 10.0, 0.25
BAND_SIGN, READ_SIGN = 1.0, -1.0
DISPLAYS = ("holo control", "holo display square", "holo display tall", "holo display wide")


def load_layers(map_name=SOURCE_MAP, m=None):
    """-> dict face (H, W, 4), band (h, w, 3), readout (h, w, 3) as float 0..1. m: an open map (else map_name is loaded)."""
    import halotags as ht
    import convert_bitmaps as cb
    m = m or ht.load_map(map_name)
    want = {"face": FACE_PATH, "band": BAND_PATH, "readout": READ_PATH}
    out = {}
    for t in m.find("bitm"):
        for k, p in want.items():
            if t.path == p and k not in out:
                img = cb.decode_raw(m, t.node["bitmap data"][0])
                out[k] = np.asarray(img.convert("RGBA"), dtype=np.float32) / 255.0
    missing = sorted(set(want) - set(out))
    if missing:
        raise ValueError(f"holo_merge: bitmaps not found in {map_name}: {missing}")
    out["band"], out["readout"] = out["band"][..., :3], out["readout"][..., :3]
    return out


def display_uv_boxes(map_name=SOURCE_MAP, m=None):
    """display name -> (u0, v0, u1, v1) of its mesh in the face atlas (the part's uv bounding box; int16 uv / 32768), for the display types the map holds."""
    import halotags as ht
    import convert_models as cm
    m = m or ht.load_map(map_name)
    boxes = {}
    for name in DISPLAYS:
        path = BS.join(["levels", "b30", "devices", "interior tech objects", name, name])
        tags = [t for t in m.find("mode") if t.path == path]
        if not tags:
            continue
        lo, hi = np.full(2, 1e9), np.full(2, -1e9)
        for g in tags[0].node["geometries"][:1]:
            for p in g["parts"]:
                if p["vertex count"] and p["triangle count"]:
                    v, _ = cm.read_part(m, p)
                    uv = v["uv"].astype(np.float64) / 32768.0
                    lo, hi = np.minimum(lo, uv.min(0)), np.maximum(hi, uv.max(0))
        boxes[name] = (float(lo[0]), float(lo[1]), float(hi[0]), float(hi[1]))
    return boxes


def sample_wrapped(tex, u, v):
    """Bilinear sample of a tiled texture at uv in [0, 1) units (wrapping), u and v arrays of the output grid."""
    h, w = tex.shape[:2]
    x, y = (u % 1.0) * w - 0.5, (v % 1.0) * h - 0.5
    x0, y0 = np.floor(x).astype(int), np.floor(y).astype(int)
    fx, fy = (x - x0)[..., None], (y - y0)[..., None]
    x0, x1, y0, y1 = x0 % w, (x0 + 1) % w, y0 % h, (y0 + 1) % h
    top = tex[y0, x0] * (1 - fx) + tex[y0, x1] * fx
    bot = tex[y1, x0] * (1 - fx) + tex[y1, x1] * fx
    return top * (1 - fy) + bot * fy


def render(layers, t, readout=True, band=True, brightness=1.0, const=1.0, band_t=None, read_t=None):
    """The combiner at time t (seconds) in face atlas space: float RGB, clipped to 0..1 (the framebuffer). readout / band: include that term (False: the pass is left out,
    for the 'face + band only' and 'face only' variants: band False means the face alone)."""
    face = layers["face"]
    h, w = face.shape[:2]
    gu, gv = np.meshgrid((np.arange(w) + 0.5) / w, (np.arange(h) + 0.5) / h)
    bt = t if band_t is None else band_t
    rt = t if read_t is None else read_t
    fill = np.zeros((h, w, 3), np.float32)
    if readout:   # stage 0: readout x face alpha, then x constant colour 0
        r = sample_wrapped(layers["readout"], gu * READ_SCALE, gv * READ_SCALE + READ_SIGN * rt / READ_PERIOD)
        fill = r * face[..., 3:4] * const
    outline = face[..., :3]
    if band:      # stage 1: face x band
        b = sample_wrapped(layers["band"], gu * BAND_SCALE + BAND_SIGN * bt / BAND_PERIOD, gv * BAND_SCALE)
        outline = outline * b
    return np.clip((fill + outline) * brightness, 0.0, 1.0)


def crop(img, box, grow=0.01):
    h, w = img.shape[:2]
    u0, v0, u1, v1 = box
    x0, x1 = int(max(0, (u0 - grow) * w)), int(min(w, np.ceil((u1 + grow) * w)))
    y0, y1 = int(max(0, (v0 - grow) * h)), int(min(h, np.ceil((v1 + grow) * h)))
    return img[y0:y1, x0:x1]


def to_pil(arr, scale=1):
    from PIL import Image
    im = Image.fromarray((np.clip(arr, 0, 1) * 255 + 0.5).astype(np.uint8), "RGB")
    return im.resize((im.width * scale, im.height * scale), Image.NEAREST) if scale != 1 else im


def labelled(arr, text, scale, pad=18):
    from PIL import Image, ImageDraw
    im = to_pil(arr, scale)
    out = Image.new("RGB", (im.width, im.height + pad), (24, 24, 24))
    out.paste(im, (0, pad))
    ImageDraw.Draw(out).text((3, 3), text, fill=(235, 235, 235))
    return out


def sheet(panels, cols, gap=6, bg=(24, 24, 24)):
    from PIL import Image
    w = max(p.width for p in panels)
    h = max(p.height for p in panels)
    rows = (len(panels) + cols - 1) // cols
    out = Image.new("RGB", (cols * (w + gap) + gap, rows * (h + gap) + gap), bg)
    for i, p in enumerate(panels):
        out.paste(p, (gap + (i % cols) * (w + gap), gap + (i // cols) * (h + gap)))
    return out


README = """Holo display renders (holo_merge.py, PC side). Each image is the display's own area of the face atlas, the combiner of OpenCE's `holo control` shader added to black.
OpenCE: final = readout x face alpha (glyph fills, the readout scrolls in v every 0.25 s) + face x band (outlines through stripes, the band slides in u every 10 s).
The game now draws the FACE ONLY (option F). Pick the look and the form (see the numbers in the lead's message / docs/plans/DREAMCAST_MAGIC.md "HOLO tab").

<name>_options.png   six options, labelled: A exact combiner t=0, B t=2.5 s, C t=5 s, D t=7.5 s (band offsets; the readout phase also differs), E face x band only (no fills), F face only (what the game draws now)
<name>_strip_readout.png   the exact combiner at 8 steps across the readout's 0.25 s cycle (band fixed at t=0)
<name>_strip_band.png      the exact combiner at 8 steps across the band's 10 s cycle (readout fixed at its phase 0)
<name>_brightness.png      exact combiner at brightness 0.6 / 0.8 / 1.0, top row with the readout fill, bottom row without it (face x band only)
"""


def make_renders(out_dir, map_name=SOURCE_MAP, scale=2):
    out = Path(out_dir)
    out.mkdir(parents=True, exist_ok=True)
    layers = load_layers(map_name)
    boxes = display_uv_boxes(map_name)
    written = []
    for name, box in boxes.items():
        stem = name.replace(" ", "_")
        def view(arr):
            return crop(arr, box)
        opts = [("A exact t=0", render(layers, 0.0)), ("B exact t=2.5s", render(layers, 2.5)), ("C exact t=5s", render(layers, 5.0)),
                ("D exact t=7.5s", render(layers, 7.5)), ("E face x band only", render(layers, 0.0, readout=False)),
                ("F face only (game now)", render(layers, 0.0, readout=False, band=False))]
        p = out / f"{stem}_options.png"
        sheet([labelled(view(a), t, scale) for t, a in opts], 3).save(p)
        written.append(p)
        steps = [("t=%.4f" % (k * READ_PERIOD / 8), render(layers, 0.0, read_t=k * READ_PERIOD / 8)) for k in range(8)]
        p = out / f"{stem}_strip_readout.png"
        sheet([labelled(view(a), t, scale) for t, a in steps], 4).save(p)
        written.append(p)
        steps = [("t=%.2fs" % (k * BAND_PERIOD / 8), render(layers, 0.0, band_t=k * BAND_PERIOD / 8)) for k in range(8)]
        p = out / f"{stem}_strip_band.png"
        sheet([labelled(view(a), t, scale) for t, a in steps], 4).save(p)
        written.append(p)
        panels = [(f"read fill, bright {b:.1f}", render(layers, 0.0, brightness=b)) for b in (0.6, 0.8, 1.0)]
        panels += [(f"no fill, bright {b:.1f}", render(layers, 0.0, readout=False, brightness=b)) for b in (0.6, 0.8, 1.0)]
        p = out / f"{stem}_brightness.png"
        sheet([labelled(view(a), t, scale) for t, a in panels], 3).save(p)
        written.append(p)
    (out / "README.txt").write_text(README, encoding="utf-8")
    return written



# ---- the game's flipbooks (her pick 2026-10-30 from comparison_chart.png): look A (band frozen at t = 0, the readout cycling), half size, square (the PVR mips only square
# textures), 8 frames of the readout's 0.25 s cycle; the game shows 4 of them (every second) or all 8 by its VRAM headroom (src/level.c holo_flip). ----
FLIP_TYPES = DISPLAYS                    # type index = position: 0 holo control, 1 display square, 2 display tall, 3 display wide (src/level.c HOLO_FLIP_TYPES)
FLIP_FRAMES = 8
FLIP_DATA_INDEX = 0x60                   # bitmaps.pak data index of type t frame f under the face atlas tag: 0x60 + t * 8 + f (src/level.c HOLO_FLIP_DATA_INDEX)
FLIP_GROW = 0.01                         # the crop margin round the display's uv box (crop)


def flip_box_px(box, w=512, h=512):
    """The display's area of the face atlas in pixels (x0, y0, x1, y1), exactly as crop() takes it; src/level.c holo_flip_box holds the same numbers (test_holo_flip)."""
    u0, v0, u1, v1 = box
    x0, x1 = int(max(0, (u0 - FLIP_GROW) * w)), int(min(w, np.ceil((u1 + FLIP_GROW) * w)))
    y0, y1 = int(max(0, (v0 - FLIP_GROW) * h)), int(min(h, np.ceil((v1 + FLIP_GROW) * h)))
    return x0, y0, x1, y1


def flip_side(box_px, cap=None):
    """Half of the power of two that holds the area's longer side, square; `cap` (tools/assets/holo_flip_side/<map>.json, her pick 2026-11-24: b40's plates 128) lowers it, never raises it."""
    x0, y0, x1, y1 = box_px
    side = max(8, pow2(max(x1 - x0, y1 - y0)) // 2)
    return min(side, cap) if cap else side


def flip_frames(layers, box, frames=FLIP_FRAMES, cap=None):
    """[PIL RGBA side x side] of one display type: the exact combiner (band at t = 0, readout at k / frames of its period), its atlas area stretched to the square (flip_side's cap)."""
    from PIL import Image
    side = flip_side(flip_box_px(box), cap)
    out = []
    for k in range(frames):
        arr = crop(render(layers, 0.0, read_t=k * READ_PERIOD / frames), box, FLIP_GROW)
        im = Image.fromarray((np.clip(arr, 0, 1) * 255 + 0.5).astype(np.uint8), "RGB").resize((side, side), Image.BILINEAR)
        out.append(im.convert("RGBA"))
    return out


# VQ bytes of one texture (2 bits a pixel of index data, 1/3 more for the mips, a 2 KB codebook): the VRAM a merged display texture would take
def vq_kb(w, h):
    return (w * h // 4 * 4 // 3 + 2048) / 1024.0


def pow2(x):
    n = 8
    while n < x:
        n *= 2
    return n


def text_block(lines, width, pad=4, line_h=13, bg=(32, 32, 32)):
    from PIL import Image, ImageDraw
    im = Image.new("RGB", (width, pad * 2 + line_h * len(lines)), bg)
    d = ImageDraw.Draw(im)
    for i, l in enumerate(lines):
        d.text((pad, pad + i * line_h), l, fill=(235, 235, 235))
    return im


def panel(arr, caption, scale, width=None):
    """the picture (scaled) over a caption block of several lines"""
    from PIL import Image
    im = to_pil(arr, scale)
    w = width or im.width
    cap = text_block(caption, max(w, 200))
    out = Image.new("RGB", (max(im.width, cap.width), im.height + cap.height), (24, 24, 24))
    out.paste(im, (0, 0))
    out.paste(cap, (0, im.height))
    return out


def hstack(images, gap=8, bg=(24, 24, 24)):
    from PIL import Image
    w = sum(i.width for i in images) + gap * (len(images) + 1)
    h = max(i.height for i in images) + 2 * gap
    out = Image.new("RGB", (w, h), bg)
    x = gap
    for i in images:
        out.paste(i, (x, gap)); x += i.width + gap
    return out


def vstack(images, gap=8, bg=(24, 24, 24)):
    from PIL import Image
    w = max(i.width for i in images) + 2 * gap
    h = sum(i.height for i in images) + gap * (len(images) + 1)
    out = Image.new("RGB", (w, h), bg)
    y = gap
    for i in images:
        out.paste(i, (gap, y)); y += i.height + gap
    return out


def resize_arr(arr, w, h):
    from PIL import Image
    im = to_pil(arr).resize((max(1, w), max(1, h)), Image.BILINEAR)
    return np.asarray(im, dtype=np.float32) / 255.0


VERDICTS = {
    "holo control": "4-frame half: the readout moves, 23 KB a frame; still half if VRAM is tight",
    "holo display square": "small on screen: still half (3.4 KB) looks the same as any animated form",
    "holo display tall": "4-frame half (52 KB) or still half (13 KB): the fill scroll reads at close range only",
    "holo display wide": "4-frame half (52 KB) or still half (13 KB): the fill scroll reads at close range only",
}


def make_chart(out_dir, map_name=SOURCE_MAP):
    """comparison_chart.png (one row per display type: FACE ONLY (now) | STILL full | STILL half | 4-FRAME readout cycle | 8-FRAME readout cycle, each captioned with its VRAM and what moves, a verdict per
    row) and wall_sizes.png (each form at three on-screen sizes, game-like: the texture drawn at that many pixels and blown up so the pixels show)."""
    out = Path(out_dir)
    out.mkdir(parents=True, exist_ok=True)
    layers = load_layers(map_name)
    boxes = display_uv_boxes(map_name)
    rows, wall_rows = [], []
    for name, box in boxes.items():
        face = crop(render(layers, 0.0, readout=False, band=False), box)
        h, w = face.shape[:2]
        W, H = pow2(w), pow2(h)
        if name == "holo display wide":
            H = min(H, 256)   # the 6 % squash of the wide display's 272 px
        full_kb, half_kb = vq_kb(W, H), vq_kb(max(8, W // 2), max(8, H // 2))
        still = crop(render(layers, 0.0), box)
        still_half = resize_arr(resize_arr(still, max(1, w // 2), max(1, h // 2)), w, h)
        f4 = [crop(render(layers, 0.0, read_t=k * READ_PERIOD / 4), box) for k in range(4)]
        f8 = [crop(render(layers, 0.0, read_t=k * READ_PERIOD / 8), box) for k in range(8)]
        scale = 1 if w > 200 else 2
        small = lambda a: resize_arr(a, max(1, a.shape[1] // 2), max(1, a.shape[0] // 2))
        cells = [
            panel(face, ["FACE ONLY (the game now)", f"VRAM: the shared face atlas", "moves: nothing", "no band, no readout fill"], scale),
            panel(still, ["STILL, full size (OpenCE t = 0)", f"VRAM {full_kb:.1f} KB ({W}x{H} VQ)", "moves: nothing (frozen frame)", "band stripes + readout fill in the glyphs"], scale),
            panel(still_half, ["STILL, half size", f"VRAM {half_kb:.1f} KB ({W // 2}x{H // 2} VQ)", "moves: nothing", "same picture, softer"], scale),
            panel(np.concatenate([small(a) for a in f4], axis=1), ["4-FRAME readout cycle (half size)", f"VRAM {4 * half_kb:.1f} KB (4 x {half_kb:.1f})", "moves: the readout fill, 15 Hz", "band frozen at t = 0"], scale),
            panel(np.concatenate([small(a) for a in f8], axis=1), ["8-FRAME readout cycle (half size)", f"VRAM {8 * half_kb:.1f} KB (8 x {half_kb:.1f})", "moves: the readout fill, 30 Hz (6 % slow)", "band frozen at t = 0"], scale),
        ]
        title = text_block([f"{name.upper()}   (area {w} x {h} px of the face atlas)   VERDICT: {VERDICTS.get(name, '')}"], 900, bg=(50, 50, 70))
        rows.append(vstack([title, hstack(cells)], gap=2))
        # the wall view: each form drawn at 3 on-screen widths (close ~ 3/4 screen, medium ~ 1/4, far ~ 1/16 of 640 px), shown 2x so the pixels read
        sizes = [("close", 320), ("medium", 120), ("far", 40)]
        forms = [("FACE ONLY", face), ("STILL full", still), ("STILL half", still_half), ("4-FRAME (frame 0)", f4[0]), ("8-FRAME (frame 0)", f8[0])]
        wcells = []
        for label, arr in forms:
            col = []
            for sname, px in sizes:
                hh = max(1, round(px * h / w))
                shown = resize_arr(arr, px, hh)
                col.append(panel(shown, [f"{label}: {sname} ({px} px wide)"], 2 if px <= 120 else 1))
            wcells.append(vstack(col, gap=2))
        wall_rows.append(vstack([text_block([f"{name.upper()} on a wall at three viewing sizes"], 900, bg=(50, 50, 70)), hstack(wcells)], gap=2))
    chart, wall = vstack(rows), vstack(wall_rows)
    p1, p2 = out / "comparison_chart.png", out / "wall_sizes.png"
    chart.save(p1)
    wall.save(p2)
    return [p1, p2]

def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--renders", metavar="DIR", required=True, help="write the contact sheets, strips and brightness rows (and README.txt) here")
    ap.add_argument("--chart", action="store_true", help="only the comparison chart and the wall view (comparison_chart.png, wall_sizes.png)")
    ap.add_argument("--map", default=SOURCE_MAP)
    ap.add_argument("--scale", type=int, default=2)
    args = ap.parse_args(argv)
    for p in (make_chart(args.renders, args.map) if args.chart else make_renders(args.renders, args.map, args.scale)):
        print(p)


if __name__ == "__main__":
    main()
