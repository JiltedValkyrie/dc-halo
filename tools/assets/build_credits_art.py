#!/usr/bin/env python3
"""The picture carousel behind the credits roll (src/credits_art.h, src/credits_draw.h): one pack on the disc ROOT.

  python tools/assets/build_credits_art.py [--map d40] [--out assets_build/d40/credits_art.pak] [--preview DIR]

Reads the user's own disc (HALO_XISO, FFMPEG for the Bink stills); nothing it writes is ever committed (assets_build is ignored). Twenty pictures in story
order. Every picture COVERS the 640 x 480 screen (the user, 2026-10-22: "zoom them all in to fit and just scroll left to right or in and out"): a window with
the screen's 4:3 shape moves over a crop of the source, a slow pan (a wide crop) or a slow zoom in / out, anything outside the window is simply not shown.
The pack stores each crop as one PowerVR texture (512 x 512, 1024 x 512 or 1024 x 256: the crop stretched to the texture, a window is a fraction of it) and
the two windows a picture moves between.

  the a10 loading picture (above its baked LOADING caption), Bink stills (attract3 t6 / t10 / t14, attract2 t4 / t8 / t124: attract2's letterbox bars cut),
  the mission screenshots of ui.map ui\\shell\\bitmaps\\sp_levels (index 0..9 = a10 .. d40; the picture is only 140 x 114 texels: about 4.6x enlarged, soft,
  blur and grain on purpose, a zoom and never a long pan), the planets Threshold and Basis over stars, the galaxy strip (a pan). Skipped on purpose: the a10
  blastoff1 Earth photograph (rights unclear), HUD, widgets, multiplayer pictures, renders, UV atlases, anything Halo 2. No concept art exists on this disc.

Each texture is VQ (256 codewords of 2 x 2 texels: 2 KB + 1 byte a 2 x 2 block) unless that bands: the encoder measures its own error and a picture below
VQ_MIN_PSNR (or named in RAW_PICTURES: sky gradients) is stored as raw twiddled RGB565 instead; the pack says which in each table row.

Pack (little endian): 'DCCA' | version u32 (2) | count u32 | data_offset u32; then count x 40-byte rows:
  offset u32 | length u32 | width u16 | height u16 | format u8 (0 VQ RGB565 twiddled, 1 raw RGB565 twiddled) | flags u8 |
  start window x y w h u16 x 4 | end window x y w h u16 x 4 (1.0 = 32768: fractions of the texture; each window has the screen's 4:3 shape in the source's own
  pixels, so it covers the screen) | name[10] (ASCII, NUL padded)
then the data, every blob 32-byte aligned: VQ = 2048 byte codebook + (w/2) x (h/2) twiddled indices, raw = w x h x 2 twiddled texels (a rectangle is a row of
twiddled squares of its shorter side, as convert_bitmaps.twiddle_order).
"""
import argparse
import os
import shutil
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw, ImageEnhance, ImageFilter

sys.path.insert(0, str(Path(__file__).resolve().parent))
import convert_bitmaps as cbm  # noqa: E402
import halotags as ht  # noqa: E402

MAGIC = b"DCCA"
VERSION = 2
FMT_VQ, FMT_RAW = 0, 1
ROW = struct.Struct("<IIHHBB4H4H10s")
HEADER = struct.Struct("<4sIII")
ALIGN = 32
UNIT = 32768              # 1.0 in a window's fixed point
VQ_MIN_PSNR = 33.0        # dB of the decoded texture against its 8-bit source; below this VQ is visibly blocky (bands in dark gradients)
RAW_PICTURES = ("sky_thres", "sky_basis", "galaxy")   # smooth gradients: raw RGB565 from the start (3d, 2026-10-22: quality wins over size)
SCREEN = (640, 480)
SP_ENLARGE = 4.0          # the mission screenshots are 140 x 114 texels: enlarged soft before they become a texture
ZOOM = 0.80               # a zoom ends at this fraction of the window it starts from
STILLS = "bink"           # where the stills come from on the disc
TEXTURES = (128, 256, 512, 1024)
A, B3, B2 = (6, 0, 634, 480), (6, 60, 634, 420), (0, 0, 640, 350)   # crops: attract3 (a full 4:3 frame), attract2 (its letterbox bars cut), a10 loading (above its caption)

# story order. motion: pan_lr | pan_rl | zoom_in | zoom_out (a pan on a crop that is not wider than 4:3 becomes a zoom); focus = where a zoom is centred.
PICTURES = [
    dict(name="att3_ring", kind="still", file="attract3", t=6, crop=A, tex=(512, 512), motion="zoom_in", focus=(0.55, 0.5)),
    dict(name="att2_pil1", kind="still", file="attract2", t=4, crop=B3, tex=(1024, 512), motion="pan_lr"),
    dict(name="att2_pil2", kind="still", file="attract2", t=8, crop=B3, tex=(1024, 512), motion="zoom_out", focus=(0.7, 0.4)),
    dict(name="a10_load", kind="loading", crop=B2, tex=(1024, 512), motion="pan_lr"),
    dict(name="sp_a10", kind="sp", index=0, tex=(512, 512), motion="zoom_in"),
    dict(name="att3_cryo", kind="still", file="attract3", t=14, crop=A, tex=(512, 512), motion="zoom_out", focus=(0.25, 0.5)),
    dict(name="sky_thres", kind="planet", tag=r"sky\planets\threshold space", side=420, at=(430, 250), tex=(512, 512), motion="zoom_in", focus=(430 / 640, 250 / 480)),
    dict(name="sky_basis", kind="planet", tag=r"sky\planets\basis space", side=300, at=(210, 230), tex=(512, 512), motion="zoom_out", focus=(210 / 640, 230 / 480)),
    dict(name="att2_crash", kind="still", file="attract2", t=124, crop=B3, tex=(1024, 512), motion="pan_rl"),
    dict(name="sp_a30", kind="sp", index=1, tex=(512, 512), motion="zoom_out"),
    dict(name="sp_a50", kind="sp", index=2, tex=(512, 512), motion="zoom_in"),
    dict(name="sp_b30", kind="sp", index=3, tex=(512, 512), motion="zoom_out"),
    dict(name="sp_b40", kind="sp", index=4, tex=(512, 512), motion="zoom_in"),
    dict(name="att3_ring2", kind="still", file="attract3", t=10, crop=A, tex=(512, 512), motion="zoom_out", focus=(0.6, 0.5)),
    dict(name="sp_c10", kind="sp", index=5, tex=(512, 512), motion="zoom_in"),
    dict(name="sp_c20", kind="sp", index=6, tex=(512, 512), motion="zoom_out"),
    dict(name="sp_c40", kind="sp", index=7, tex=(512, 512), motion="zoom_in"),
    dict(name="sp_d20", kind="sp", index=8, tex=(512, 512), motion="zoom_out"),
    dict(name="sp_d40", kind="sp", index=9, tex=(512, 512), motion="zoom_in"),
    dict(name="galaxy", kind="strip", tex=(1024, 256), motion="pan_lr"),
]


# ------------------------------------------------------------------ pure helpers (host tested without a disc)
def black_bars(img, threshold=10):
    """Crop the black letterbox / pillarbox of a picture."""
    a = np.asarray(img.convert("L"))
    rows, cols = np.where(a.max(1) > threshold)[0], np.where(a.max(0) > threshold)[0]
    if not len(rows) or not len(cols):
        return img
    return img.crop((cols[0], rows[0], cols[-1] + 1, rows[-1] + 1))


def vignette(img, strength=0.55):
    w, h = img.size
    y, x = np.mgrid[0:h, 0:w]
    d = np.sqrt(((x - w / 2) / (w / 2)) ** 2 + ((y - h / 2) / (h / 2)) ** 2) / 1.414
    k = 1.0 - strength * np.clip(d, 0, 1) ** 2.2
    return Image.fromarray(np.clip(np.asarray(img, np.float32) * k[..., None], 0, 255).astype(np.uint8), "RGB")


def grain(img, amount=3.0, seed=7):
    rng = np.random.default_rng(seed)
    n = rng.normal(0, amount, (img.height, img.width, 1)).astype(np.float32)
    return Image.fromarray(np.clip(np.asarray(img, np.float32) + n, 0, 255).astype(np.uint8), "RGB")


def windows(crop, motion, focus=(0.5, 0.5), zoom=ZOOM):
    """The window a picture starts in and the one it ends in, as (x, y, w, h) fractions of its crop, each the screen's 4:3 shape in the crop's own pixels.
    crop = (width, height) in source pixels. A pan slides a full height window over a wide crop; a zoom starts from the largest window that fits and ends
    at `zoom` times it (or the reverse), centred on `focus`. A pan of a crop that is not clearly wider than 4:3 becomes a zoom."""
    cw, ch = crop
    fh = min(1.0, cw * 3.0 / (4.0 * ch))        # the tallest 4:3 window, as a fraction of the crop's height
    fw = fh * ch * 4.0 / (3.0 * cw)             # and its width as a fraction of the crop's width (1.0 when the crop is not wider than 4:3)
    kind = motion
    if kind.startswith("pan") and fw > 0.9:
        kind = "zoom_in"
    if kind.startswith("pan"):
        a, b = (0.0, 1.0 - fw) if kind == "pan_lr" else (1.0 - fw, 0.0)
        return (a, 0.0, fw, fh), (b, 0.0, fw, fh)
    big, small = (fw, fh), (fw * zoom, fh * zoom)

    def place(size):
        x = min(max(focus[0] - size[0] / 2, 0.0), 1.0 - size[0])
        y = min(max(focus[1] - size[1] / 2, 0.0), 1.0 - size[1])
        return (x, y, size[0], size[1])
    start, end = place(big), place(small)
    return (start, end) if kind == "zoom_in" else (end, start)


def fixed(window):
    """A window's fractions as the pack's u16 (UNIT = 1.0); never past the texture."""
    x, y, w, h = (min(max(round(v * UNIT), 0), UNIT) for v in window)
    return (min(x, UNIT - w), min(y, UNIT - h), w, h)


def window_shape(window, crop):
    """Width / height of a pack window in the crop's own pixels (the screen's 4/3 when the window covers the screen)."""
    return window[2] * crop[0] / (window[3] * crop[1])


def window_image(texture, window, size=SCREEN):
    """The screen a window shows of a decoded texture (a PIL image): what the PowerVR draws with the window as the quad's texture coordinates."""
    w, h = texture.size
    box = (window[0] / UNIT * w, window[1] / UNIT * h, (window[0] + window[2]) / UNIT * w, (window[1] + window[3]) / UNIT * h)
    return texture.resize(size, Image.BICUBIC, box=box)


def texture_of(img, tex):
    return img.convert("RGB").resize(tex, Image.LANCZOS)


def pixels565(img):
    return cbm.pack_pixels(np.asarray(img.convert("RGBA")), cbm.FMT_565)


def encode(img, fmt):
    px = pixels565(img)
    return cbm.vq_encode([px], cbm.FMT_565) if fmt == FMT_VQ else cbm.twiddled_bytes(px)


def vq_decode(blob, w, h):
    """The RGB565 texels (h x w) a PowerVR makes of a VQ blob: what the Dreamcast shows."""
    book = np.frombuffer(blob[:2048], "<u2").reshape(256, 4)
    hw, hh = w // 2, h // 2
    tw = np.frombuffer(blob[2048:2048 + hw * hh], np.uint8)
    t, lin = cbm.twiddle_order(hw, hh)
    idx = np.empty(hw * hh, np.uint8)
    idx[lin] = tw[t]
    b = book[idx].reshape(hh, hw, 4)
    out = np.empty((h, w), np.uint16)
    out[0::2, 0::2], out[1::2, 0::2], out[0::2, 1::2], out[1::2, 1::2] = b[..., 0], b[..., 1], b[..., 2], b[..., 3]
    return out


def raw_decode(blob, w, h):
    t, lin = cbm.twiddle_order(w, h)
    tw = np.frombuffer(blob[:w * h * 2], "<u2")
    out = np.empty(w * h, np.uint16)
    out[lin] = tw[t]
    return out.reshape(h, w)


def decode(blob, fmt, w, h):
    return vq_decode(blob, w, h) if fmt == FMT_VQ else raw_decode(blob, w, h)


def blob_bytes(fmt, w, h):
    return 2048 + (w // 2) * (h // 2) if fmt == FMT_VQ else w * h * 2


def rgb_of(px):
    r, g, b = (px >> 11) & 31, (px >> 5) & 63, px & 31
    return np.stack([(r * 255 // 31), (g * 255 // 63), (b * 255 // 31)], -1).astype(np.uint8)


def psnr(a, b):
    d = np.asarray(a, np.float32) - np.asarray(b, np.float32)
    mse = float((d * d).mean())
    return 99.0 if mse == 0 else 10.0 * np.log10(255.0 * 255.0 / mse)


def choose_format(name, tex_img, forced=None):
    """(format, blob, psnr of the chosen one) for a texture image. VQ unless named raw or its own error says it bands."""
    w, h = tex_img.size
    ref = np.asarray(tex_img.convert("RGB"))
    if forced is None and name not in RAW_PICTURES:
        blob = encode(tex_img, FMT_VQ)
        p = psnr(rgb_of(vq_decode(blob, w, h)), ref)
        if p >= VQ_MIN_PSNR:
            return FMT_VQ, blob, p
    blob = encode(tex_img, FMT_RAW)
    return FMT_RAW, blob, psnr(rgb_of(raw_decode(blob, w, h)), ref)


def pack(rows):
    """rows: [dict(name, fmt, blob, size=(w, h), start=window, end=window)] -> the file's bytes."""
    n = len(rows)
    start = (HEADER.size + n * ROW.size + ALIGN - 1) // ALIGN * ALIGN
    table, data, pos = b"", b"", start
    for r in rows:
        blob = r["blob"]
        table += ROW.pack(pos, len(blob), r["size"][0], r["size"][1], r["fmt"], 0, *r["start"], *r["end"], r["name"].encode("ascii")[:10])
        data += blob + b"\0" * ((-len(blob)) % ALIGN)
        pos += len(blob) + (-len(blob)) % ALIGN
    head = HEADER.pack(MAGIC, VERSION, n, start)
    return head + table + b"\0" * (start - HEADER.size - len(table)) + data


def window_ok(w):
    x, y, ww, hh = w
    return ww >= UNIT // 10 and hh >= UNIT // 10 and x + ww <= UNIT and y + hh <= UNIT


def parse(blob):
    """The rows of a pack, validated (the C reader checks the same things)."""
    magic, version, n, start = HEADER.unpack_from(blob)
    if magic != MAGIC or version != VERSION or n < 1 or n > 32 or start != (HEADER.size + n * ROW.size + ALIGN - 1) // ALIGN * ALIGN:
        raise ValueError("not a credits pack")
    rows = []
    for i in range(n):
        f = ROW.unpack_from(blob, HEADER.size + i * ROW.size)
        off, length, w, h, fmt, flags = f[:6]
        win0, win1, name = f[6:10], f[10:14], f[14]
        if fmt not in (FMT_VQ, FMT_RAW) or w not in TEXTURES or h not in TEXTURES or length != blob_bytes(fmt, w, h):
            raise ValueError(f"row {i} is bad")
        if off < start or off % ALIGN or off + length > len(blob) or not window_ok(win0) or not window_ok(win1):
            raise ValueError(f"row {i} is bad")
        rows.append(dict(offset=off, length=length, w=w, h=h, fmt=fmt, start=win0, end=win1, name=name.rstrip(b"\0").decode("ascii")))
    return rows


# ------------------------------------------------------------------ the disc
class Disc:
    def __init__(self):
        cfg = ht.config()
        from xiso import XIso
        self.cfg = cfg
        self.iso = XIso(cfg.get("HALO_XISO") or sys.exit("HALO_XISO not set (config/config.local)"))
        self.ffmpeg = cfg.get("FFMPEG") or shutil.which("ffmpeg") or sys.exit("ffmpeg not found (FFMPEG in config.local, or on PATH)")
        self.maps = {}
        self.temp = tempfile.TemporaryDirectory(prefix=".credits_art_")

    def map(self, name):
        if name not in self.maps:
            self.maps[name] = ht.HaloMap(self.iso.read_file(f"maps/{name}.map"))
        return self.maps[name]

    def bitmap(self, mapname, path, index=0):
        m = self.map(mapname)
        for t in m.find("bitm"):
            if t.path.lower() == path.lower():
                return cbm.decode(m, t.node["bitmap data"][index])
        raise SystemExit(f"bitmap {path} not in {mapname}.map")

    def still(self, file, second):
        src = Path(self.temp.name) / f"{file}.bik"
        if not src.exists():
            src.write_bytes(self.iso.read_file(f"{STILLS}/{file}.bik"))
        png = Path(self.temp.name) / f"{file}_{second}.png"
        subprocess.run([self.ffmpeg, "-v", "error", "-y", "-ss", str(second), "-i", str(src), "-frames:v", "1", str(png)], check=True)
        return Image.open(png).convert("RGB")

    def close(self):
        self.iso.f.close()
        self.temp.cleanup()


def stars_field(seed=3):
    """Black with sparse stars, the backdrop of the planet pictures."""
    rng = np.random.default_rng(seed)
    a = np.zeros((SCREEN[1], SCREEN[0], 3), np.float32)
    for _ in range(260):
        x, y, b = rng.integers(0, SCREEN[0]), rng.integers(0, SCREEN[1]), rng.uniform(60, 230)
        a[y, x] = b
    img = Image.fromarray(a.astype(np.uint8), "RGB").filter(ImageFilter.GaussianBlur(0.6))
    return ImageEnhance.Brightness(img).enhance(2.2)


def crop_of(disc, spec):
    """The picture's crop (a PIL image of any shape): the part of the source that may be seen."""
    kind = spec["kind"]
    if kind == "loading":   # ui\shell\bitmaps\loading: above the LOADING caption and bar that are baked into it (y 358 .. 436)
        return disc.bitmap("a10", r"ui\shell\bitmaps\loading").convert("RGB").crop(spec["crop"])
    if kind == "still":
        return disc.still(spec["file"], spec["t"]).crop(spec["crop"])
    if kind == "sp":   # 140 x 114 texels of a 256 x 128 element: enlarged soft, with grain on purpose
        shot = black_bars(disc.bitmap("ui", r"ui\shell\bitmaps\sp_levels", spec["index"]).convert("RGB"))
        big = shot.resize((round(shot.width * SP_ENLARGE), round(shot.height * SP_ENLARGE)), Image.BICUBIC).filter(ImageFilter.GaussianBlur(1.4))
        return vignette(grain(big, 3.0, spec["index"] + 1), 0.2)
    if kind == "planet":
        rgba = disc.bitmap("a10", spec["tag"]).convert("RGBA")
        planet = rgba.resize((spec["side"], spec["side"]), Image.LANCZOS)
        img = stars_field(len(spec["name"]))
        img.paste(planet, (spec["at"][0] - spec["side"] // 2, spec["at"][1] - spec["side"] // 2), planet)
        return vignette(img, 0.3)
    if kind == "strip":   # the a10 galaxy, 1024 x 256: a wide crop for a pan
        return disc.bitmap("a10", r"sky\sky_x10\bitmaps\galaxy").convert("RGB")
    raise ValueError(kind)


def build(out, preview=None, only=None):
    disc = Disc()
    rows, shots = [], []
    try:
        for spec in PICTURES:
            if only and spec["name"] not in only:
                continue
            crop = crop_of(disc, spec)
            tex = texture_of(crop, spec["tex"])
            start, end = (fixed(w) for w in windows(crop.size, spec["motion"], spec.get("focus", (0.5, 0.5))))
            for w in (start, end):
                if abs(window_shape(w, crop.size) / (4.0 / 3.0) - 1.0) > 0.01:
                    raise ValueError(f"{spec['name']}: a window is not 4:3 in the crop's pixels")
            fmt, blob, p = choose_format(spec["name"], tex)
            rows.append(dict(name=spec["name"], fmt=fmt, blob=blob, size=tex.size, start=start, end=end))
            shots.append((spec["name"], crop.size, spec["motion"], fmt, p, len(blob)))
            print(f"  {spec['name']:10s} {crop.size[0]:4d}x{crop.size[1]:<4d} -> {tex.size[0]}x{tex.size[1]} {spec['motion']:8s} {'VQ ' if fmt == FMT_VQ else 'raw'} {len(blob) / 1024:6.0f} KB  {p:5.1f} dB")
    finally:
        disc.close()
    data = pack(rows)
    parse(data)
    out.parent.mkdir(parents=True, exist_ok=True)
    tmp = out.with_suffix(".tmp")
    tmp.write_bytes(data)
    os.replace(tmp, out)   # a failed build never replaces an existing pack
    print(f"{out}: {len(rows)} pictures, {len(data) / 1048576:.2f} MB")
    if preview:
        write_preview(Path(preview), rows, shots)
    return data


def write_preview(folder, rows, shots):
    """What the Dreamcast shows: the screen at the start and at the end of every picture's move (decoded textures, the windows as texture coordinates),
    one PNG each and a contact sheet."""
    folder.mkdir(parents=True, exist_ok=True)
    cell = (240, 180)
    cols = 3
    per = (len(shots) + cols - 1) // cols
    sheet = Image.new("RGB", (cols * (2 * cell[0] + 14) + 6, per * (cell[1] + 20) + 6), (24, 24, 28))
    d = ImageDraw.Draw(sheet)
    for i, ((name, crop, motion, fmt, p, size), row) in enumerate(zip(shots, rows)):
        tex = Image.fromarray(rgb_of(decode(row["blob"], fmt, *row["size"])), "RGB")
        a, b = window_image(tex, row["start"]), window_image(tex, row["end"])
        a.save(folder / f"{i + 1:02d}_{name}_start.png")
        b.save(folder / f"{i + 1:02d}_{name}_end.png")
        x, y = 6 + (i % cols) * (2 * cell[0] + 14), 6 + (i // cols) * (cell[1] + 20)
        sheet.paste(a.resize(cell, Image.LANCZOS), (x, y))
        sheet.paste(b.resize(cell, Image.LANCZOS), (x + cell[0] + 4, y))
        d.text((x + 2, y + cell[1] + 3), f"{i + 1:02d} {name} {motion} {'VQ' if fmt == FMT_VQ else 'raw 565'} {size // 1024} KB {p:.1f} dB", fill=(220, 220, 230))
    sheet.save(folder / "sheet.png")
    print(f"preview: {folder}")


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--map", default="d40", help="the map folder that carries the pack (the credits' last map)")
    parser.add_argument("--out", type=Path, help="default assets_build/<map>/credits_art.pak")
    parser.add_argument("--preview", type=Path, help="write the decoded windows of every picture and a contact sheet here")
    parser.add_argument("--only", nargs="*", help="build only these picture names (a trial pack)")
    args = parser.parse_args(argv)
    build(args.out or ht.ROOT / "assets_build" / args.map / "credits_art.pak", args.preview, args.only)


if __name__ == "__main__":
    main()
