#!/usr/bin/env python3
"""Level banners for the menus (src/menu_banner.c): the picture of each mission (campaign LEVEL SELECT) and of each match map (MULTIPLAYER).

  python tools/assets/build_menu_banners.py [--out-dir assets_build/menu] [--mp-dir assets_build/menu_mp] [--preview DIR] [--only sp|mp]

Reads the maintainer's own discs (HALO_XISO for ui.map, HALO2_XISO's midship.map from export/h2/maps when present); nothing it writes is ever committed
(assets_build is ignored). Writes menu_banners_sp.pak (the ten campaign maps, a10 .. d40, in MAP order = map.h order) into assets_build/menu, which goes to
the disc root with the other menu files (build_map.py copies that folder), and menu_banners_mp.pak (the fourteen match maps, in ui_widget_game_data_input_functions.c
order, MIDSHIP last) into assets_build/menu_mp: staged once the match menu exists (not on the disc before then). The pictures are the Xbox shell's own level art:
  - campaign: ui\\shell\\bitmaps\\sp_levels, frame = map index (0 a10, 1 a30, 2 a50, 3 b30, 4 b40, 5 c10, 6 c20, 7 c40, 8 d20, 9 d40; 10 is the lock)
  - match maps: ui\\shell\\bitmaps\\mp_map_grafix, frame = the OpenCE table's index (0 beavercreek .. 12 longest; 13 is the "?" placeholder)
  - MIDSHIP is Halo 2's: tag bitm ui\\global_bitmaps\\map_shots\\map_mp_midship in midship.map (A8R8G8B8 linear, rows padded to 224 texels; the
    picture is its left 220 columns). Without that map MIDSHIP takes the "?" frame, and the bake never fails for it.
Each source art is 140 x 114 texels in a 256 x 128 element. A banner is the 140 x 79 window of it at crop_y (the rows kept; CROP_TABLE below is data,
tuned by eye), resampled (LANCZOS) to the 256 x 128 texture, RGB565 twiddled, no dither. The game draws it 270 x 152 with the full texture on the
screen (src/menu_banner.c). MIDSHIP's window is 220 x 124 of its 224 x 207 image (crop_y 41), the same 256 x 128 texture.

Pack (little endian), 'DCBN' | version u32 (1) | count u32 | data_offset u32 (32 aligned), then count x 32 byte rows:
  offset u32 | length u32 | width u16 | height u16 | format u8 (1 raw RGB565 twiddled) | flags u8 | reserved u16 | name[16] (ASCII, NUL padded)
then the textures, each 32 byte aligned (256 x 128 x 2 = 65,536 bytes each).
"""
import argparse
import os
import shutil
import struct
import sys
from pathlib import Path

import numpy as np
from PIL import Image

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import convert_bitmaps as cbm  # noqa: E402
import halotags as ht  # noqa: E402

MAGIC = b"DCBN"
VERSION = 1
MAX_ROWS = 16                 # src/menu_banner_pack.h MENU_BANNER_MAX: the reader refuses more
HEADER = struct.Struct("<4sIII")
ROW = struct.Struct("<IIHHBBH16s")
ALIGN = 32
FMT_RAW565 = 1
TEX = (256, 128)               # width, height of every banner texture
ART = (140, 114)               # the shell's art inside its element (top left)
WINDOW_H = 79                  # the 140 x 79 window: the widescreen crop of the art
MIDSHIP_TAG = r"ui\global_bitmaps\map_shots\map_mp_midship"
MIDSHIP_WINDOW = (220, 124, 41)   # w, h, crop_y of the Halo 2 picture (16:9, full width)
MIDSHIP_MAP = "midship.map"
MIDSHIP_BYTES = 224 * 207 * 4           # 185,472: A8R8G8B8 linear, rows padded to 224 texels
H2_FORMAT_A8R8G8B8 = 11                 # h2map.BITMAP_FORMATS
SP_FRAMES = 10                 # campaign: frames 0..9 (10 is the lock)
MP_FRAMES = 14                 # match: frames 0..12 named below, 13 is the "?" placeholder (MIDSHIP when its Halo 2 map is present)

# The per-map crop: the first art row kept (crop_y), the 79 rows after it. Data, not code: Cortana tunes it by eye (her edits, the bake reruns).
CAMPAIGN = ("a10", "a30", "a50", "b30", "b40", "c10", "c20", "c40", "d20", "d40")
CAMPAIGN_CROP_Y = {"a10": 17, "a30": 17, "a50": 6, "b30": 17, "b40": 17, "c10": 17, "c20": 35, "c40": 17, "d20": 8, "d40": 17}
# Gamma per banner (Cortana 11-03: c20 is too dark, average brightness 27 -> 44 at 0.80): out = round(255 * (in / 255) ** gamma) per channel, after the resize and
# before the RGB565 pack. A name not in the table is 1.0 = no step, so every other banner is byte-identical to a build without this table.
CAMPAIGN_GAMMA = {"c20": 0.80}
MULTIPLAYER = ("beavercreek", "sidewinder", "damnation", "ratrace", "prisoner", "hangemhigh", "chillout", "carousel", "boardingaction",
               "bloodgulch", "wizard", "putput", "longest", "midship")
MULTIPLAYER_CROP_Y = {"beavercreek": 17, "sidewinder": 12, "damnation": 17, "ratrace": 17, "prisoner": 17, "hangemhigh": 17, "chillout": 17,
                      "carousel": 17, "boardingaction": 24, "bloodgulch": 24, "wizard": 17, "putput": 22, "longest": 17, "midship": 26}
DEFAULT_CROP_Y = (ART[1] - WINDOW_H) // 2   # 17: the middle rows (a name missing from a table takes this)


def crop_y(table, name):
    return table.get(name, DEFAULT_CROP_Y)


# ------------------------------------------------------------------ pure helpers (host tested without a disc)
def gamma_lut(gamma):
    """The 256-entry uint8 table of out = round(255 * (in / 255) ** gamma)."""
    return np.round(255.0 * (np.arange(256) / 255.0) ** gamma).astype(np.uint8)


def banner_from_art(art, y0, gamma=1.0):
    """RGB565 twiddled bytes of one banner: the 140 x 79 window at row y0 of a 140 x 114 art (PIL RGB), resampled to 256 x 128, then gamma (1.0 = none)."""
    if art.size[0] < ART[0] or art.size[1] < y0 + WINDOW_H:
        raise ValueError(f"art {art.size} has no window at row {y0}")
    window = art.convert("RGB").crop((0, y0, ART[0], y0 + WINDOW_H)).resize(TEX, Image.LANCZOS)
    rgb = np.asarray(window)
    if gamma != 1.0:
        rgb = gamma_lut(gamma)[rgb]
    return cbm.twiddled_bytes(cbm.pack_pixels(np.asarray(Image.fromarray(rgb, "RGB").convert("RGBA")), cbm.FMT_565))


def midship_art(raw, width=224, height=207, keep=220):
    """The Halo 2 picture: `raw` is the A8R8G8B8 linear block of 224 x 207 texels (BGRA bytes); keeps the left `keep` columns as RGB."""
    if len(raw) != width * height * 4:
        raise ValueError(f"midship picture is {len(raw)} bytes, not {width * height * 4}")
    bgra = np.frombuffer(raw, np.uint8).reshape(height, width, 4)[:, :keep]
    return Image.fromarray(np.ascontiguousarray(bgra[..., [2, 1, 0]]), "RGB")


def midship_banner(raw):
    """The MIDSHIP banner from its Halo 2 picture: the 220 x 124 window at crop_y 41, to 256 x 128 RGB565 twiddled."""
    w, h, y0 = MIDSHIP_WINDOW
    art = midship_art(raw)
    window = art.crop((0, y0, w, y0 + h)).resize(TEX, Image.LANCZOS)
    return cbm.twiddled_bytes(cbm.pack_pixels(np.asarray(window.convert("RGBA")), cbm.FMT_565))


def pack(rows):
    """rows: [(name, blob)] -> the pack's bytes."""
    count = len(rows)
    if not 1 <= count <= MAX_ROWS:
        raise ValueError(f"{count} banners: the reader takes 1 .. {MAX_ROWS}")
    start = (HEADER.size + count * ROW.size + ALIGN - 1) // ALIGN * ALIGN
    table, data, pos = b"", b"", start
    for name, blob in rows:
        table += ROW.pack(pos, len(blob), TEX[0], TEX[1], FMT_RAW565, 0, 0, name.encode("ascii")[:16])
        data += blob + b"\0" * ((-len(blob)) % ALIGN)
        pos += len(blob) + (-len(blob)) % ALIGN
    return HEADER.pack(MAGIC, VERSION, count, start) + table + b"\0" * (start - HEADER.size - len(table)) + data


def parse(blob):
    """The rows of a pack, validated as src/menu_banner_pack.h validates them."""
    magic, version, count, start = HEADER.unpack_from(blob)
    if magic != MAGIC or version != VERSION or count < 1 or count > MAX_ROWS or start != (HEADER.size + count * ROW.size + ALIGN - 1) // ALIGN * ALIGN:
        raise ValueError("not a menu banner pack")
    rows = []
    for i in range(count):
        off, length, w, h, fmt, _flags, _res, name = ROW.unpack_from(blob, HEADER.size + i * ROW.size)
        if fmt != FMT_RAW565 or (w, h) != TEX or length != TEX[0] * TEX[1] * 2:
            raise ValueError(f"row {i} is bad")
        if off < start or off % ALIGN or off + length > len(blob):
            raise ValueError(f"row {i} is bad")
        rows.append(dict(offset=off, length=length, name=name.rstrip(b"\0").decode("ascii")))
    return rows


# ------------------------------------------------------------------ the discs
class Source:
    def __init__(self):
        cfg = ht.config()
        from xiso import XIso
        self.iso = XIso(cfg.get("HALO_XISO") or sys.exit("HALO_XISO not set (config/config.local, or the environment)"))
        self.ui = ht.HaloMap(self.iso.read_file("maps/ui.map"))
        self.h2_path = None
        try:
            import h2map
            self.h2_path = h2map.find_map(MIDSHIP_MAP)
        except ImportError:
            self.h2_path = None

    def shell(self, path, index):
        for t in self.ui.find("bitm"):
            if t.path.lower() == path.lower():
                n = len(t.node["bitmap data"])
                if index >= n:
                    raise SystemExit(f"{path}: frame {index} of {n}")
                return cbm.decode(self.ui, t.node["bitmap data"][index]).convert("RGB")
        raise SystemExit(f"bitmap {path} not in ui.map")

    def midship_raw(self):
        """The Halo 2 picture's BGRA bytes, or None (no midship.map here, or no picture in it: the "?" frame is used, the bake does not fail)."""
        if self.h2_path is None:
            return None
        import h2map
        try:
            with h2map.H2Map(self.h2_path) as m:
                o = m.tag_offset("bitm", MIDSHIP_TAG)
                n, b = m.block(o, 0x44)
                if n < 1:
                    return None
                fmt, = struct.unpack_from("<H", m.m, b + 0xC)
                locator, = struct.unpack_from("<I", m.m, b + 0x1C)
                size, = struct.unpack_from("<I", m.m, b + 0x34)
                if fmt != H2_FORMAT_A8R8G8B8 or size != MIDSHIP_BYTES:
                    return None
                return bytes(m.raw(locator, size))
        except (h2map.H2Error, OSError, ValueError) as e:
            print(f"midship.map not read ({e}): the \"?\" frame 13")
            return None

    def close(self):
        self.iso.f.close()


def build_campaign(src, log):
    rows = []
    for i, name in enumerate(CAMPAIGN):
        art = src.shell(r"ui\shell\bitmaps\sp_levels", i)
        gamma = CAMPAIGN_GAMMA.get(name, 1.0)
        rows.append((name, banner_from_art(art, crop_y(CAMPAIGN_CROP_Y, name), gamma)))
        log(f"  sp {name:12s} frame {i:2d} crop_y {crop_y(CAMPAIGN_CROP_Y, name):2d}" + (f" gamma {gamma:.2f}" if gamma != 1.0 else ""))
    return rows


def build_multiplayer(src, log):
    rows = []
    for i, name in enumerate(MULTIPLAYER[:-1]):
        art = src.shell(r"ui\shell\bitmaps\mp_map_grafix", i)
        rows.append((name, banner_from_art(art, crop_y(MULTIPLAYER_CROP_Y, name))))
        log(f"  mp {name:14s} frame {i:2d} crop_y {crop_y(MULTIPLAYER_CROP_Y, name):2d}")
    raw = src.midship_raw()
    if raw is not None:
        rows.append(("midship", midship_banner(raw)))
        log(f"  mp midship       Halo 2 picture (midship.map) crop_y {MIDSHIP_WINDOW[2]}")
    else:
        art = src.shell(r"ui\shell\bitmaps\mp_map_grafix", 13)
        rows.append(("midship", banner_from_art(art, crop_y(MULTIPLAYER_CROP_Y, "midship"))))
        log("  mp midship       midship.map not found: the \"?\" frame 13")
    return rows


def write_preview(folder, rows):
    folder.mkdir(parents=True, exist_ok=True)
    for name, blob in rows:
        img = Image.fromarray(np.asarray(_decode(blob)), "RGB")
        img.save(folder / f"{name}.png")


def _decode(blob):
    px = np.frombuffer(blob, "<u2").reshape(-1)
    t, lin = cbm.twiddle_order(TEX[0], TEX[1])
    lin_px = np.empty(px.size, np.uint16)
    lin_px[lin] = px[t]
    lin_px = lin_px.reshape(TEX[1], TEX[0])
    r, g, b = (lin_px >> 11) & 31, (lin_px >> 5) & 63, lin_px & 31
    return np.stack([r * 255 // 31, g * 255 // 63, b * 255 // 31], -1).astype(np.uint8)


def build(out_dir=None, only=None, preview=None, log=print, mp_dir=None):
    out_dirs = {"sp": Path(out_dir) if out_dir else ht.ROOT / "assets_build" / "menu",
                "mp": Path(mp_dir) if mp_dir else ht.ROOT / "assets_build" / "menu_mp"}
    src = Source()
    made = {}
    try:
        if only in (None, "sp"):
            made["sp"] = build_campaign(src, log)
        if only in (None, "mp"):
            made["mp"] = build_multiplayer(src, log)
    finally:
        src.close()
    for key, rows in made.items():
        data = pack(rows)
        parse(data)
        out_dir = out_dirs[key]
        out_dir.mkdir(parents=True, exist_ok=True)
        out = out_dir / f"menu_banners_{key}.pak"
        tmp = out.with_suffix(".tmp")
        tmp.write_bytes(data)
        os.replace(tmp, out)   # a failed build never replaces an existing pack
        log(f"{out}: {len(rows)} banners, {len(data)} bytes ({len(data) / 1024:.0f} KB)")
        if preview:
            write_preview(Path(preview) / key, rows)
    return made


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--out-dir", type=Path, help="the campaign pack's folder, default assets_build/menu (the disc root's menu files)")
    ap.add_argument("--mp-dir", type=Path, help="the match pack's folder, default assets_build/menu_mp")
    ap.add_argument("--only", choices=("sp", "mp"), help="one pack (a trial)")
    ap.add_argument("--preview", type=Path, help="write each banner as a PNG (decoded from the texture) here")
    a = ap.parse_args(argv)
    build(a.out_dir, a.only, a.preview, mp_dir=a.mp_dir)
    return 0


if __name__ == "__main__":
    sys.exit(main())
