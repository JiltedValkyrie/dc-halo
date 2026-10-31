#!/usr/bin/env python3
"""OUTPOST story pictures (docs/archive/outpost/OUTPOST_STORY_ART.md; Halo: DCE DEPARTURE, not OpenCE: OpenCE has no OUTPOST layer) -> story_art.pak.

  python tools/assets/story_art.py [--src docs/images/outpost] [--out assets_build/story_art.pak] [--preview DIR]

Her pictures are in --src, named by their code: OPEN-1 .. OPEN-8 (the opening, document 0), C01 .. C27 (contract n: its briefing and its report, document n),
END-1 .. END-8 (the ending THE LONG WATCH, document 29); .png, .jpg or .jpeg, the PNG when a code has both. Any subset: the pack lists only the pictures that
exist, the game shows the drawn page where one is missing. The pictures are hers and are not committed; the pack is build output (assets_build is ignored)
and goes to the ROOT of both discs (build_map.stage_story_art, then tools/stage_discs.py).

The texture (the doc: "16:9 landscape ... downscaled in game to at most 512 x 512 (compressed), and a 4:3 window pans across it"):
  - a picture that is not 16:9 is first centre-cropped to 16:9 (her tool may add a few pixels);
  - the 16:9 picture is resampled to ONE 512 x 512 texture: squeezed horizontally (anisotropic), not letterboxed and not cut. Every texel holds picture
    (no padding), and the screen's 4:3 window of a 16:9 picture is 0.75 of its width at its full height: 384 x 512 texels drawn over 640 x 480 pixels, so
    the vertical detail is better than the screen's. The squeeze is undone at draw time: the window is a 4:3 shape in the PICTURE's own pixels, as a
    fraction of the texture (build_credits_art.windows), so the quad's texture coordinates stretch it back;
  - RGB565 VQ, twiddled, no mipmaps (a screen-filling pan never minifies): 2048 byte codebook + one byte per 2 x 2 texels = 67,584 bytes, the project's
    VQ encoder (convert_bitmaps.vq_encode, as build_credits_art.encode). Always VQ: the doc fixes the format (no raw 565 fallback: 512 KB a picture).
The motion is the doc's own "Pan:" line of each picture (MOTION below): a pan left to right / right to left over the full height, or a slow zoom in / out
centred on the side the doc puts the subject on; the game eases from the start window to the end window and back (src/outpost_story_art.h).

Pack (little endian), the credits pack's rows with its own magic and a larger table (src/outpost_story_art.h osa_parse):
  'DCSA' | version u32 (1) | count u32 | data_offset u32, then count x 40 byte rows (src/credits_art.h credits_art_row_t):
  offset u32 | length u32 | width u16 | height u16 | format u8 (0 VQ) | flags u8 | start window x y w h u16 x 4 | end window u16 x 4 | name[10] (the code)
then the textures, each 32 byte aligned.
"""
import argparse
import struct
import sys
from pathlib import Path

import numpy as np
from PIL import Image

sys.path.insert(0, str(Path(__file__).resolve().parent))
import build_credits_art as cba  # noqa: E402

ROOT = Path(__file__).resolve().parents[2]
SRC = ROOT / "docs" / "images" / "outpost"
OUT = ROOT / "assets_build" / "story_art.pak"
MAGIC = b"DCSA"
VERSION = 1
MAX_ROWS = 48            # src/outpost_story_art.h OSA_MAX
TEX = (512, 512)
SOURCE_ASPECT = (16, 9)  # the doc: every scene is 16:9 landscape
EXTS = (".png", ".jpg", ".jpeg")   # the PNG first when a code has several
LEFT, RIGHT = (0.25, 0.5), (0.75, 0.5)   # a zoom's centre: the side the doc puts the subject on

# code -> (motion, zoom focus), from each picture's "Pan:" line in docs/archive/outpost/OUTPOST_STORY_ART.md (the side named for a zoom is where it is centred: the
# subject, or what the zoom goes "toward"). Pans run over the full height and need no focus.
MOTION = {
    "OPEN-1": ("zoom_out", LEFT), "OPEN-2": ("pan_lr", RIGHT), "OPEN-3": ("pan_rl", RIGHT), "OPEN-4": ("zoom_in", LEFT),
    "OPEN-5": ("pan_lr", RIGHT), "OPEN-6": ("pan_rl", LEFT), "OPEN-7": ("zoom_in", LEFT), "OPEN-8": ("pan_lr", RIGHT),
    "C01": ("zoom_in", RIGHT), "C02": ("zoom_out", LEFT), "C03": ("pan_lr", LEFT), "C04": ("pan_rl", RIGHT), "C05": ("zoom_in", RIGHT),
    "C06": ("pan_lr", LEFT), "C07": ("zoom_out", LEFT), "C08": ("pan_rl", RIGHT), "C09": ("pan_lr", LEFT), "C10": ("zoom_in", RIGHT),
    "C11": ("pan_lr", RIGHT), "C12": ("pan_rl", RIGHT), "C13": ("zoom_out", LEFT), "C14": ("pan_lr", LEFT),
    "C15": ("pan_lr", LEFT), "C16": ("zoom_out", LEFT), "C17": ("zoom_in", RIGHT), "C18": ("pan_rl", RIGHT), "C19": ("zoom_in", LEFT),
    "C20": ("pan_lr", LEFT), "C21": ("zoom_out", LEFT), "C22": ("zoom_in", RIGHT), "C23": ("pan_rl", RIGHT), "C24": ("zoom_in", LEFT),
    "C25": ("pan_lr", LEFT), "C26": ("zoom_out", LEFT), "C27": ("zoom_in", RIGHT),
    "END-1": ("zoom_out", RIGHT), "END-2": ("pan_lr", LEFT), "END-3": ("zoom_in", RIGHT), "END-4": ("pan_rl", LEFT),
    "END-5": ("pan_lr", LEFT), "END-6": ("zoom_in", RIGHT), "END-7": ("pan_rl", RIGHT), "END-8": ("zoom_out", LEFT),
}
CODES = [f"OPEN-{i}" for i in range(1, 9)] + [f"C{n:02d}" for n in range(1, 28)] + [f"END-{i}" for i in range(1, 9)]   # the doc's 43, in story order


def find_sources(src=SRC):
    """{code: path} of the pictures in src, story order; the PNG when a code has a PNG and a JPEG (case-insensitive extension)."""
    src = Path(src)
    found = {}
    if not src.is_dir():
        return found
    files = {}
    for f in src.iterdir():
        if f.is_file() and f.suffix.lower() in EXTS:
            files.setdefault(f.stem.upper(), []).append(f)
    for code in CODES:
        if code in files:
            found[code] = sorted(files[code], key=lambda f: (EXTS.index(f.suffix.lower()), f.name))[0]
    return found


def crop_16_9(img):
    """Centre crop to 16:9 (a picture already 16:9 to the pixel is unchanged)."""
    w, h = img.size
    aw, ah = SOURCE_ASPECT
    if w * ah > h * aw:          # wider: cut the sides
        nw = round(h * aw / ah)
        x = (w - nw) // 2
        return img.crop((x, 0, x + nw, h))
    nh = round(w * ah / aw)
    if nh < h:                   # taller: cut top and bottom
        y = (h - nh) // 2
        return img.crop((0, y, w, y + nh))
    return img


def texture(img):
    """The 512 x 512 texture image of a source picture: 16:9 crop, squeezed to the square."""
    return cba.texture_of(crop_16_9(img.convert("RGB")), TEX)


def windows(code):
    """(start, end) windows as pack u16 tuples: the screen's 4:3 shape in the 16:9 picture's own pixels, as fractions of the texture."""
    motion, focus = MOTION[code]
    a, b = cba.windows(SOURCE_ASPECT, motion, focus)
    return cba.fixed(a), cba.fixed(b)


def convert(code, path):
    """One row of the pack: dict(name, fmt, blob, size, start, end, psnr)."""
    with Image.open(path) as im:
        tex = texture(im)
    blob = cba.encode(tex, cba.FMT_VQ)
    p = cba.psnr(cba.rgb_of(cba.vq_decode(blob, *TEX)), np.asarray(tex))
    start, end = windows(code)
    return dict(name=code, fmt=cba.FMT_VQ, blob=blob, size=TEX, start=start, end=end, psnr=p)


def pack(rows):
    """The pack's bytes: the credits pack layout (build_credits_art.pack) under this pack's magic and version."""
    if not rows or len(rows) > MAX_ROWS:
        raise ValueError(f"{len(rows)} pictures: 1 .. {MAX_ROWS}")
    blob = cba.pack(rows)
    return MAGIC + struct.pack("<I", VERSION) + blob[8:]


def parse(blob):
    """The rows of a story pack, validated as src/outpost_story_art.c osa_parse validates them."""
    magic, version, n, start = cba.HEADER.unpack_from(blob)
    if magic != MAGIC or version != VERSION or n < 1 or n > MAX_ROWS or start != (cba.HEADER.size + n * cba.ROW.size + cba.ALIGN - 1) // cba.ALIGN * cba.ALIGN:
        raise ValueError("not a story art pack")
    rows = []
    for i in range(n):
        f = cba.ROW.unpack_from(blob, cba.HEADER.size + i * cba.ROW.size)
        off, length, w, h, fmt, _flags = f[:6]
        win0, win1, name = f[6:10], f[10:14], f[14]
        if fmt != cba.FMT_VQ or (w, h) != TEX or length != cba.blob_bytes(fmt, w, h):
            raise ValueError(f"row {i} is bad")
        if off < start or off % cba.ALIGN or off + length > len(blob) or not cba.window_ok(win0) or not cba.window_ok(win1):
            raise ValueError(f"row {i} is bad")
        rows.append(dict(offset=off, length=length, w=w, h=h, fmt=fmt, start=win0, end=win1, name=name.rstrip(b"\0").decode("ascii")))
    return rows


def pack_bytes_for(count):
    """The size of a pack of `count` pictures (the budget: all 43 = pack_bytes_for(len(CODES)))."""
    start = (cba.HEADER.size + count * cba.ROW.size + cba.ALIGN - 1) // cba.ALIGN * cba.ALIGN
    one = cba.blob_bytes(cba.FMT_VQ, *TEX)
    return start + count * (one + (-one) % cba.ALIGN)


def build(src=SRC, out=OUT, preview=None, log=print):
    found = find_sources(src)
    if not found:
        log(f"story_art: no pictures in {src}: nothing written")
        return None
    rows = []
    for code, path in found.items():
        r = convert(code, path)
        rows.append(r)
        log(f"  {code:7} {path.name:14} {MOTION[code][0]:8} VQ {r['psnr']:.1f} dB")
        if preview:
            Path(preview).mkdir(parents=True, exist_ok=True)
            img = Image.fromarray(cba.rgb_of(cba.vq_decode(r["blob"], *TEX)), "RGB")
            cba.window_image(img, r["start"]).save(Path(preview) / f"{code}_start.png")
            cba.window_image(img, r["end"]).save(Path(preview) / f"{code}_end.png")
    data = pack(rows)
    parse(data)
    out = Path(out)
    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_bytes(data)
    log(f"story_art: {len(rows)} of {len(CODES)} pictures, {len(data)} bytes -> {out} (all {len(CODES)}: {pack_bytes_for(len(CODES))} bytes)")
    return data


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--src", default=str(SRC))
    ap.add_argument("--out", default=str(OUT))
    ap.add_argument("--preview", help="write each picture's start and end screens (640 x 480 PNG) here")
    a = ap.parse_args(argv)
    build(a.src, a.out, a.preview)
    return 0


if __name__ == "__main__":
    sys.exit(main())
