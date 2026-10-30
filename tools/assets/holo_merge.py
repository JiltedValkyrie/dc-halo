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


def load_layers(map_name=SOURCE_MAP):
    """-> dict face (H, W, 4), band (h, w, 3), readout (h, w, 3) as float 0..1."""
    import halotags as ht
    import convert_bitmaps as cb
    m = ht.load_map(map_name)
    want = {"face": FACE_PATH, "band": BAND_PATH, "readout": READ_PATH}
    out = {}
    for t in m.find("bitm"):
        for k, p in want.items():
            if t.path == p and k not in out:
                img = cb.decode_raw(m, t.node["bitmap data"][0])
                out[k] = np.asarray(img.convert("RGBA"), dtype=np.float32) / 255.0
    missing = sorted(set(want) - set(out))
    if missing:
        raise SystemExit(f"holo_merge: bitmaps not found in {map_name}: {missing}")
    out["band"], out["readout"] = out["band"][..., :3], out["readout"][..., :3]
    return out


def display_uv_boxes(map_name=SOURCE_MAP):
    """display name -> (u0, v0, u1, v1) of its mesh in the face atlas (the part's uv bounding box; int16 uv / 32768)."""
    import halotags as ht
    import convert_models as cm
    m = ht.load_map(map_name)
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


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--renders", metavar="DIR", required=True, help="write the contact sheets, strips and brightness rows (and README.txt) here")
    ap.add_argument("--map", default=SOURCE_MAP)
    ap.add_argument("--scale", type=int, default=2)
    args = ap.parse_args(argv)
    for p in make_renders(args.renders, args.map, args.scale):
        print(p)


if __name__ == "__main__":
    main()
