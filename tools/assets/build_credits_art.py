#!/usr/bin/env python3
"""The picture carousel behind the credits roll (src/credits_art.h, src/credits_draw.h): one pack on the disc ROOT.

  python tools/assets/build_credits_art.py [--map d40] [--out assets_build/d40/credits_art.pak] [--preview DIR]

Reads the user's own disc (HALO_XISO, FFMPEG for the Bink stills); nothing it writes is ever committed (assets_build is ignored). Twenty pictures in story
order, each a 640x480 composite squeezed into a 512x512 PowerVR texture (the quad un-squeezes it, like the intro movie's frames):

  the a10 loading picture (the baked LOADING bar painted out), Bink stills (attract3 t6 / t14, attract2 t4 / t8 / t124), the mission screenshots of ui.map
  ui\\shell\\bitmaps\\sp_levels (index 0..9 = a10 .. d40, 256x128: enlarged soft, over a blurred copy of themselves), the planets Threshold and Basis, the galaxy
  strip, another ring still (attract3 t10). Skipped on purpose: the a10 blastoff1 Earth photograph (rights unclear), HUD, widgets, multiplayer pictures, renders,
  UV atlases, anything Halo 2. There is no concept art or character sheet on the Xbox disc.

Each picture is VQ (256 codewords of 2x2 texels, 2 KB + 64 KB) unless that bands: the encoder measures its own error and a picture below VQ_MIN_PSNR (or named
in RAW_PICTURES: sky gradients) is stored as raw twiddled RGB565 (512 KB) instead; the pack says which in each table row.

Pack (little endian): 'DCCA' | version u32 (1) | count u32 | data_offset u32; then count x 32-byte rows
  offset u32 | length u32 | width u16 | height u16 | format u8 (0 VQ RGB565 twiddled, 1 raw RGB565 twiddled) | flags u8 | zoom0 u16 | zoom1 u16 (8.8 fixed point,
  256 = the picture fills the screen) | drift_x i16 | drift_y i16 (screen pixels moved over the picture's turn) | name[10] (ASCII, NUL padded)
then the data, every blob 32-byte aligned: VQ = 2048 byte codebook + (side/2)^2 twiddled indices, raw = side*side*2 twiddled texels.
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
from PIL import Image, ImageEnhance, ImageFilter

sys.path.insert(0, str(Path(__file__).resolve().parent))
import convert_bitmaps as cbm  # noqa: E402
import halotags as ht  # noqa: E402

MAGIC = b"DCCA"
VERSION = 1
SIDE = 512
FMT_VQ, FMT_RAW = 0, 1
ROW = struct.Struct("<IIHHBBHHhh10s")
HEADER = struct.Struct("<4sIII")
ALIGN = 32
VQ_MIN_PSNR = 33.0        # dB of the decoded picture against its 8-bit source; below this VQ is visibly blocky (bands in dark gradients)
RAW_PICTURES = ("sky_thres", "sky_basis", "galaxy")   # smooth gradients: raw RGB565 from the start (3d, 2026-10-22: quality wins over size)
SCREEN = (640, 480)
SP_SCALE = 3.2            # the mission screenshots are 140 x 114 texels: enlarged soft (3.2x), over a blurred copy of themselves
STILLS = "bink"           # where the stills come from on the disc

# story order. kind: loading | still(bink file, second) | sp(index) | planet(map, tag) | strip. zoom 8.8 fixed point, drift in screen pixels.
PICTURES = [
    dict(name="att3_ring", kind="still", file="attract3", t=6),
    dict(name="att2_pil1", kind="still", file="attract2", t=4),
    dict(name="att2_pil2", kind="still", file="attract2", t=8),
    dict(name="a10_load", kind="loading"),
    dict(name="sp_a10", kind="sp", index=0),
    dict(name="att3_cryo", kind="still", file="attract3", t=14),
    dict(name="sky_thres", kind="planet", tag=r"sky\planets\threshold space", side=420, at=(430, 250)),
    dict(name="sky_basis", kind="planet", tag=r"sky\planets\basis space", side=300, at=(210, 230)),
    dict(name="att2_crash", kind="still", file="attract2", t=124),
    dict(name="sp_a30", kind="sp", index=1),
    dict(name="sp_a50", kind="sp", index=2),
    dict(name="sp_b30", kind="sp", index=3),
    dict(name="sp_b40", kind="sp", index=4),
    dict(name="att3_ring2", kind="still", file="attract3", t=10),
    dict(name="sp_c10", kind="sp", index=5),
    dict(name="sp_c20", kind="sp", index=6),
    dict(name="sp_c40", kind="sp", index=7),
    dict(name="sp_d20", kind="sp", index=8),
    dict(name="sp_d40", kind="sp", index=9),
    dict(name="galaxy", kind="strip"),
]
ZOOM0, ZOOM1 = 256, 282   # 1.00 -> 1.10 over the picture's turn
DRIFTS = [(-14, 6), (12, -6), (-10, -8), (14, 8)]   # alternating, small: the push in stays inside the 10 % overscan


# ------------------------------------------------------------------ pure helpers (host tested without a disc)
def cover(img, size=SCREEN):
    """Scale to fill size, crop the overflow from the centre."""
    w, h = img.size
    k = max(size[0] / w, size[1] / h)
    big = img.resize((max(size[0], round(w * k)), max(size[1], round(h * k))), Image.LANCZOS)
    x, y = (big.width - size[0]) // 2, (big.height - size[1]) // 2
    return big.crop((x, y, x + size[0], y + size[1]))


def black_bars(img, threshold=10):
    """Crop the black letterbox / pillarbox of a video frame."""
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


def framed(img, fit, blur=22, dim=0.45):
    """A picture of any shape on the 4:3 screen: scaled to `fit` (w, h) at the centre over a blurred, dimmed copy of itself that covers the screen."""
    bg = cover(img.convert("RGB")).filter(ImageFilter.GaussianBlur(blur))
    bg = ImageEnhance.Brightness(bg).enhance(dim)
    fg = img.convert("RGB").resize(fit, Image.LANCZOS)
    bg.paste(fg, ((SCREEN[0] - fit[0]) // 2, (SCREEN[1] - fit[1]) // 2))
    return bg


def squeeze(img):
    return img.convert("RGB").resize((SIDE, SIDE), Image.LANCZOS)


def pixels565(img):
    return cbm.pack_pixels(np.asarray(img.convert("RGBA")), cbm.FMT_565)


def encode(img, fmt):
    px = pixels565(img)
    return cbm.vq_encode([px], cbm.FMT_565) if fmt == FMT_VQ else cbm.twiddled_bytes(px)


def vq_decode(blob, side=SIDE):
    """The RGB565 texels (side x side) a PowerVR makes of a VQ blob: what the Dreamcast shows."""
    book = np.frombuffer(blob[:2048], "<u2").reshape(256, 4)
    half = side // 2
    tw = np.frombuffer(blob[2048:2048 + half * half], np.uint8)
    t, lin = cbm.twiddle_order(half)
    idx = np.empty(half * half, np.uint8)
    idx[lin] = tw[t]
    b = book[idx].reshape(half, half, 4)
    out = np.empty((side, side), np.uint16)
    out[0::2, 0::2], out[1::2, 0::2], out[0::2, 1::2], out[1::2, 1::2] = b[..., 0], b[..., 1], b[..., 2], b[..., 3]
    return out


def raw_decode(blob, side=SIDE):
    t, lin = cbm.twiddle_order(side)
    tw = np.frombuffer(blob[:side * side * 2], "<u2")
    out = np.empty(side * side, np.uint16)
    out[lin] = tw[t]
    return out.reshape(side, side)


def decode(blob, fmt, side=SIDE):
    return vq_decode(blob, side) if fmt == FMT_VQ else raw_decode(blob, side)


def rgb_of(px):
    r, g, b = (px >> 11) & 31, (px >> 5) & 63, px & 31
    return np.stack([(r * 255 // 31), (g * 255 // 63), (b * 255 // 31)], -1).astype(np.uint8)


def psnr(a, b):
    d = np.asarray(a, np.float32) - np.asarray(b, np.float32)
    mse = float((d * d).mean())
    return 99.0 if mse == 0 else 10.0 * np.log10(255.0 * 255.0 / mse)


def choose_format(name, img, forced=None):
    """(format, blob, psnr of the chosen one). VQ unless named raw or its own error says it bands."""
    sq = squeeze(img)
    ref = np.asarray(sq)
    if forced is None and name not in RAW_PICTURES:
        blob = encode(sq, FMT_VQ)
        p = psnr(rgb_of(vq_decode(blob)), ref)
        if p >= VQ_MIN_PSNR:
            return FMT_VQ, blob, p
    blob = encode(sq, FMT_RAW)
    return FMT_RAW, blob, psnr(rgb_of(raw_decode(blob)), ref)


def pack(rows):
    """rows: [dict(name, fmt, blob, zoom0, zoom1, drift)] -> the file's bytes."""
    n = len(rows)
    start = (HEADER.size + n * ROW.size + ALIGN - 1) // ALIGN * ALIGN
    table, data, pos = b"", b"", start
    for r in rows:
        blob = r["blob"]
        table += ROW.pack(pos, len(blob), SIDE, SIDE, r["fmt"], 0, r["zoom0"], r["zoom1"], r["drift"][0], r["drift"][1], r["name"].encode("ascii")[:10])
        pad = (-len(blob)) % ALIGN
        data += blob + b"\0" * pad
        pos += len(blob) + pad
    head = HEADER.pack(MAGIC, VERSION, n, start)
    return head + table + b"\0" * (start - HEADER.size - len(table)) + data


def parse(blob):
    """The rows of a pack, validated (the C reader checks the same things)."""
    magic, version, n, start = HEADER.unpack_from(blob)
    if magic != MAGIC or version != VERSION or n < 1 or n > 32 or start != (HEADER.size + n * ROW.size + ALIGN - 1) // ALIGN * ALIGN:
        raise ValueError("not a credits pack")
    rows = []
    for i in range(n):
        off, length, w, h, fmt, flags, z0, z1, dx, dy, name = ROW.unpack_from(blob, HEADER.size + i * ROW.size)
        need = 2048 + (w // 2) * (h // 2) if fmt == FMT_VQ else w * h * 2
        if fmt not in (FMT_VQ, FMT_RAW) or w != SIDE or h != SIDE or length != need or off < start or off % ALIGN or off + length > len(blob):
            raise ValueError(f"row {i} is bad")
        rows.append(dict(offset=off, length=length, w=w, h=h, fmt=fmt, zoom0=z0, zoom1=z1, drift=(dx, dy), name=name.rstrip(b"\0").decode("ascii")))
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
    """Black with sparse stars, the backdrop of the planet pictures (the a10 sky's own star bitmap is too regular at this size)."""
    rng = np.random.default_rng(seed)
    a = np.zeros((SCREEN[1], SCREEN[0], 3), np.float32)
    for _ in range(260):
        x, y, b = rng.integers(0, SCREEN[0]), rng.integers(0, SCREEN[1]), rng.uniform(60, 230)
        a[y, x] = b
    img = Image.fromarray(a.astype(np.uint8), "RGB").filter(ImageFilter.GaussianBlur(0.6))
    return ImageEnhance.Brightness(img).enhance(2.2)


LOADING_CROP = (0, 0, 467, 350)   # the picture's 640x480 corner above its baked LOADING caption and bar (y 358 .. 436), 4:3, enlarged 1.37x


def loading_picture(disc):
    """ui\\shell\\bitmaps\\loading: the part of the screen picture above the LOADING caption and bar, which are baked into it."""
    pic = disc.bitmap("a10", r"ui\shell\bitmaps\loading").convert("RGB")
    return cover(pic.crop(LOADING_CROP))


def build_picture(disc, spec):
    kind = spec["kind"]
    if kind == "loading":
        return loading_picture(disc)
    if kind == "still":
        return cover(black_bars(disc.still(spec["file"], spec["t"])))
    if kind == "sp":   # 256x128 enlarged 2.5x over a blurred copy: soft, and said to be so; grain and a vignette hide the DXT blocks
        shot = black_bars(disc.bitmap("ui", r"ui\shell\bitmaps\sp_levels", spec["index"]).convert("RGB"))   # the shot fills 140 x 114 of the 256 x 128 element
        fit = (round(shot.width * SP_SCALE), round(shot.height * SP_SCALE))
        shot = shot.resize((fit[0] * 2, fit[1] * 2), Image.BICUBIC).filter(ImageFilter.GaussianBlur(1.2)).resize(fit, Image.LANCZOS)
        return vignette(grain(framed(shot, fit), 3.0), 0.45)
    if kind == "planet":
        rgba = disc.bitmap("a10", spec["tag"]).convert("RGBA")
        side = spec["side"]
        planet = rgba.resize((side, side), Image.LANCZOS)
        img = stars_field(len(spec["name"]))
        img.paste(planet, (spec["at"][0] - side // 2, spec["at"][1] - side // 2), planet)
        return vignette(img, 0.4)
    if kind == "strip":   # the a10 galaxy: 1024x256 across the screen's width over its own blurred glow
        galaxy = disc.bitmap("a10", r"sky\sky_x10\bitmaps\galaxy").convert("RGB")
        return vignette(framed(galaxy, (640, 160), 30, 0.5), 0.5)
    raise ValueError(kind)


def build(out, preview=None, only=None):
    disc = Disc()
    rows, shots = [], []
    try:
        for i, spec in enumerate(PICTURES):
            if only and spec["name"] not in only:
                continue
            img = build_picture(disc, spec)
            if img.size != SCREEN:
                raise ValueError(f"{spec['name']}: {img.size}")
            fmt, blob, p = choose_format(spec["name"], img)
            zx, zy = DRIFTS[i % 4]
            rows.append(dict(name=spec["name"], fmt=fmt, blob=blob, zoom0=ZOOM0, zoom1=ZOOM1, drift=(zx, zy)))
            shots.append((spec["name"], img, fmt, p, len(blob)))
            print(f"  {spec['name']:10s} {'VQ ' if fmt == FMT_VQ else 'raw'} {len(blob) / 1024:6.0f} KB  {p:5.1f} dB")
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
    """What the Dreamcast shows (the decoded texture, un-squeezed) next to the source, one PNG each and a contact sheet."""
    folder.mkdir(parents=True, exist_ok=True)
    cell = (320, 240)
    sheet = Image.new("RGB", (cell[0] * 4 + 10, (cell[1] + 18) * ((len(shots) + 3) // 4) + 10), (24, 24, 28))
    from PIL import ImageDraw
    d = ImageDraw.Draw(sheet)
    for i, ((name, img, fmt, p, size), row) in enumerate(zip(shots, rows)):
        shown = Image.fromarray(rgb_of(decode(row["blob"], fmt)), "RGB").resize(SCREEN, Image.BICUBIC)
        shown.save(folder / f"{i + 1:02d}_{name}.png")
        x, y = 5 + (i % 4) * cell[0], 5 + (i // 4) * (cell[1] + 18)
        sheet.paste(shown.resize(cell, Image.LANCZOS), (x, y))
        d.text((x + 2, y + cell[1] + 3), f"{i + 1:02d} {name}  {'VQ' if fmt == FMT_VQ else 'raw 565'}  {size // 1024} KB  {p:.1f} dB", fill=(220, 220, 230))
    sheet.save(folder / "sheet.png")
    print(f"preview: {folder}")


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--map", default="d40", help="the map folder that carries the pack (the credits' last map)")
    parser.add_argument("--out", type=Path, help="default assets_build/<map>/credits_art.pak")
    parser.add_argument("--preview", type=Path, help="write the decoded pictures and a contact sheet here")
    parser.add_argument("--only", nargs="*", help="build only these picture names (a trial pack)")
    args = parser.parse_args(argv)
    build(args.out or ht.ROOT / "assets_build" / args.map / "credits_art.pak", args.preview, args.only)


if __name__ == "__main__":
    main()
