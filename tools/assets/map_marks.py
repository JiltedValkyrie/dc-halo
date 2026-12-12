#!/usr/bin/env python3
r"""The map marks of the MULTIPLAYER menus (src/menu_marks.h).

Writes assets_build/menu/map_marks.argb, cut from the user's own discs:

  python tools/assets/map_marks.py [--output assets_build/menu] [--preview out.png]

The "2" is the last letter of Halo 2's loading screen logo (mainmenu.map,
globals\loading_screen\loading_screen_logos, bitmap 0); the ring O is the last letter of Halo
CE's main menu logo (ui.map, ui\shell\main_menu\halo_logo). Each is cut out by its alpha,
scaled to MAP_MARK_H (12 px) and kept as alpha on white texels. The plus of a Map Pack map is
drawn here (5 x 5 px, 1 px arms). One 32 x 32 ARGB4444 sheet, 2,060 B with its header; the
title menu's CPU frame blits it, no VRAM.

tools/extract-menu-graphics.py writes it on every run (beside difficulty.argb, from the ui.map
it reads) when the Halo 2 maps are extracted (tools/assets/h2_maps.py). Without them there is
no file, and the menus show the names alone.
"""
import argparse
import struct
import sys
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
ROOT = HERE.parents[1]
FILE = "map_marks.argb"
W = H = 32
MARK_H = 12   # src/menu_marks.h MAP_MARK_H
PLUS = 5
# src/menu_marks.h MAP_MARK_RECT_*: (x, y, w, h) on the sheet
GLYPHS = {"two": (0, 0, 17, 12), "plus": (18, 0, 5, 5), "ring": (0, 13, 25, 12)}
H2_LOGOS = chr(92).join(("globals", "loading_screen", "loading_screen_logos"))
CE_LOGO = chr(92).join(("ui", "shell", "main_menu", "halo_logo"))
# The Halo 2 logo's alpha is not its shape: laid on this dark grey, its brightness is.
H2_BACK = (30, 30, 36)
INK = 0.25         # a column or row with more than this much alpha is part of a letter
CE_SOLID = 0.85    # the CE logo's solid letters; the blueprint lines behind them are fainter
CE_LETTERS_END = 600   # the CE logo's letters end left of this column


def last_glyph(mask):
    """The rightmost letter of a wordmark mask (0..1).

    It is the columns right of the last empty column gap, cut to its rows.
    """
    cols = mask.max(0) > INK
    x = len(cols) - 1
    while x > 0 and not cols[x]:
        x -= 1
    end = x + 1
    while x > 0 and cols[x]:
        x -= 1
    g = mask[:, x + 1:end]
    ys = np.nonzero(g.max(1) > INK)[0]
    return g[ys.min():ys.max() + 1]


def crop(mask, keep):
    ys, xs = np.nonzero(mask > keep)
    return mask[ys.min():ys.max() + 1, xs.min():xs.max() + 1]


def h2_two(name="mainmenu.map"):
    """The "2" of Halo 2's logo as a 0..1 mask."""
    import h2bsp
    mp = h2bsp.open_map(name)
    n, at = mp.block(mp.tag_offset("bitm", H2_LOGOS), 0x44)
    if n < 1:
        raise ValueError(f"{name}: {H2_LOGOS} has no bitmap")
    w, h = struct.unpack_from("<hh", mp.m, at + 4)
    locator, = struct.unpack_from("<I", mp.m, at + 0x1C)
    size, = struct.unpack_from("<I", mp.m, at + 0x34)
    pixels = mp.raw(locator, size)[:w * h]
    logo = Image.frombytes("RGBA", (w, h), pixels, "bcn", (2, "DXT3"))
    back = Image.new("RGBA", logo.size, H2_BACK + (255,))
    back.alpha_composite(logo)
    lum = np.asarray(back.convert("RGB"), np.float32).max(-1)
    return last_glyph(crop(np.clip((lum - 45) / 160, 0, 1), 0.3))


def ce_ring(logo=None):
    """The ring O of Halo CE's logo as a 0..1 mask.

    logo: CE_LOGO's bitmap as a PIL image; None reads it from HALO_XISO's ui.map. Only its
    solid letters count, left of CE_LETTERS_END.
    """
    if logo is None:
        import halotags
        import convert_bitmaps
        m = halotags.load_map("ui")
        logo = convert_bitmaps.decode(m, m.tag("bitm", CE_LOGO).node["bitmap data"][0])
    a = np.asarray(logo.convert("RGBA"), np.float32)[..., 3] / 255
    mask = a * (a > CE_SOLID)
    mask[:, CE_LETTERS_END:] = 0
    return last_glyph(crop(mask, 0.5))


def glyph(mask, height=MARK_H):
    """A 0..1 mask -> an 8 bit alpha image `height` px tall, its width by the mask's aspect."""
    h, w = mask.shape
    size = (max(1, round(w * height / h)), height)
    return Image.fromarray((mask * 255).astype(np.uint8), "L").resize(size, Image.LANCZOS)


def plus_glyph():
    im = Image.new("L", (PLUS, PLUS), 0)
    d = ImageDraw.Draw(im)
    d.line([(0, PLUS // 2), (PLUS - 1, PLUS // 2)], fill=255)
    d.line([(PLUS // 2, 0), (PLUS // 2, PLUS - 1)], fill=255)
    return im


def sheet(two, ring):
    """The 32 x 32 alpha sheet; refuses a glyph whose size src/menu_marks.h does not lay out."""
    out = Image.new("L", (W, H), 0)
    for key, im in (("two", two), ("plus", plus_glyph()), ("ring", ring)):
        x, y, w, h = GLYPHS[key]
        if im.size != (w, h):
            raise ValueError(f"map mark {key} is {im.size[0]} x {im.size[1]}, "
                             f"src/menu_marks.h lays out {w} x {h}: change both")
        out.paste(im, (x, y))
    return out


def blob(alpha):
    """'MRK1' | u16 w | u16 h | u16 count | u16 0, then the ARGB4444 texels.

    The texels are white with the alpha's top 4 bits.
    """
    a = np.asarray(alpha, np.uint16) >> 4
    head = struct.pack("<4s4H", b"MRK1", W, H, len(GLYPHS), 0)
    return head + ((a << 12) | 0x0fff).astype("<u2").tobytes()


def available():
    """The Halo 2 map the "2" comes from is extracted (tools/assets/h2_maps.py)."""
    import h2map
    return h2map.find_map("mainmenu.map") is not None


def build(ce_logo=None):
    """-> (the file's bytes, the alpha sheet)"""
    alpha = sheet(glyph(h2_two()), glyph(ce_ring(ce_logo)))
    return blob(alpha), alpha


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--output", type=Path, default=ROOT / "assets_build" / "menu")
    ap.add_argument("--preview", type=Path, help="also write the sheet x8 as a PNG")
    ns = ap.parse_args(argv)
    data, alpha = build()
    ns.output.mkdir(parents=True, exist_ok=True)
    (ns.output / FILE).write_bytes(data)
    if ns.preview:
        alpha.resize((W * 8, H * 8), Image.NEAREST).save(ns.preview)
    print(f"map_marks: {ns.output / FILE} {len(data)} B (main RAM, no VRAM)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
