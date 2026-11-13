#!/usr/bin/env python3
"""Convert the original Halo font tags to a Dreamcast glyph pack.

  python tools/assets/convert_fonts.py [--map a10] [--preview]

Writes assets_build/menu/fonts.pak (disc root, /cd/fonts.pak):
  'DCFT' | count | count x {font_id u32, offset u32, length u32}, then font blobs.
Font blob (little endian):
  u16 ascent, u16 descent, u16 line_height, u16 glyph_count, u16 atlas_w, u16 atlas_h, u16 space_advance, u16 packed (1: the atlas is 4 bits a pixel, low nibble first, ATLAS_LEVELS)
  u16 map[256]                    Latin-1 code -> glyph index, 0xFFFF when the font has no glyph
  glyph[glyph_count] 10 bytes     u16 x, u16 y (atlas), u8 w, u8 h, i8 origin_x, i8 origin_y, u8 advance, u8 pad
  u8 atlas[atlas_w * atlas_h]     8-bit coverage (255 = ink); packed: u8 atlas[(atlas_w + 1) / 2 * atlas_h], indices of ATLAS_LEVELS (src/font.c font_levels)
The system font (id 3) has no reader in the port: an empty row, so FONT_COUNT stands (heap diet, -32 KB on every map).
Also writes assets_build/menu/dossier_fonts.pak (F-DOSSIER-SAIRA, the DOSSIER theme): the same layout with three rows, all Saira Semi Condensed Medium at 17 / 14 / 11 px (OFL 1.1, third_party/saira-semi-condensed),
packed 2: linear coverage, nibble * 17. Tracking is baked into the advance; no kerning. ASCII 32..126 plus E9 and F1 (#49).
Only while src/menu_widgets.h MW_DOSSIER_SAIRA is 1 (F-DOSSIER-SAIRA-DISC, Lead 11-03): at 0 the Saira loaders compile out, so the pak is not written and
tools/assets/build_map.py never stages one (23,422 B off the disc); the credits' typeface lines go with it (src/credits_text.c).
Pen model: draw the glyph at (pen_x - origin_x, baseline_y - origin_y), then pen_x += advance.
"""
import argparse
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import halotags as ht  # noqa: E402

ROOT = Path(__file__).resolve().parents[2]
OUT = ROOT / "assets_build" / "menu" / "fonts.pak"
DOSSIER_OUT = OUT.with_name("dossier_fonts.pak")
SAIRA = ROOT / "third_party" / "saira-semi-condensed"
DOSSIER_FONTS = (("SairaSemiCondensed-Medium", 17, 1), ("SairaSemiCondensed-Medium", 14, 1), ("SairaSemiCondensed-Medium", 11, 1))   # font.h FONT_DOSSIER_TITLE, _TEXT, _SMALL; px em, px tracking (Gouache, Medium only: the Bold row is gone)
ATLAS_W = 256
MENU_WIDGETS_H = ROOT / "src" / "menu_widgets.h"
# font id (runtime enum order) -> tag path
SYSTEM_FONT = 3
FONTS = [r"ui\interstate", r"ui\large_ui", r"ui\small_ui", r"old tags\internal system plain"]
NONE = 0xFFFF
ATLAS_LEVELS = (0, 104, 124, 140, 154, 167, 178, 189, 199, 208, 217, 225, 233, 240, 248, 255)   # every coverage value of the three UI fonts: the packed atlas is lossless (raises on any other)


def dossier_ships(header=MENU_WIDGETS_H):
    """True when the build carries the Saira loaders (src/menu_widgets.h MW_DOSSIER_SAIRA 1): only then dossier_fonts.pak is written and staged
    (and tools/verify_build_inputs.py refuses a disc folder holding one at 0)."""
    header = Path(header)
    import re
    m = re.search(r"^#define MW_DOSSIER_SAIRA ([01])\b", header.read_text(encoding="utf-8"), re.M)
    if not m:
        raise ValueError(f"MW_DOSSIER_SAIRA not found in {header}")
    return m.group(1) == "1"


def pack(glyphs):
    """Shelf-pack glyph bitmaps into an ATLAS_W-wide atlas with 1px gutters; returns positions, height."""
    x = y = shelf = 0
    pos = []
    for w, h, _ in glyphs:
        if x + w + 1 > ATLAS_W:
            x, y, shelf = 0, y + shelf + 1, 0
        pos.append((x, y))
        x += w + 1
        shelf = max(shelf, h)
    return pos, y + shelf + 1


def build_font(tag):
    node = tag.node
    pixels = node["pixels"].bytes()
    mapping = [NONE] * 256
    glyphs = []
    for c in node["characters"]:
        code, w, h = c["character"], c["bitmap width"], c["bitmap height"]
        off = c["pixels offset"]
        if code >= 256 or mapping[code] != NONE:
            continue
        if w <= 0 or h <= 0:
            w = h = 0  # blank glyph (space): the tag stores a negative width, only the advance matters
        if w > 255 or h > 255 or off < 0 or off + w * h > len(pixels):
            raise ValueError(f"{tag.path}: bad glyph {code}")
        if not (-128 <= c["bitmap origin x"] < 128 and -128 <= c["bitmap origin y"] < 128 and 0 <= c["character width"] < 256):
            raise ValueError(f"{tag.path}: glyph {code} metrics out of range")
        mapping[code] = len(glyphs)
        glyphs.append((w, h, c))
    pos, height = pack(glyphs)
    atlas = bytearray(ATLAS_W * height)
    table = bytearray()
    for (w, h, c), (gx, gy) in zip(glyphs, pos):
        off = c["pixels offset"]
        for row in range(h):
            atlas[(gy + row) * ATLAS_W + gx:(gy + row) * ATLAS_W + gx + w] = pixels[off + row * w:off + (row + 1) * w]
        table += struct.pack("<HHBBbbBB", gx, gy, w, h, c["bitmap origin x"], c["bitmap origin y"], c["character width"], 0)
    asc, desc = node["ascending height"], node["descending height"]
    space = glyphs[mapping[32]][2]["character width"] if mapping[32] != NONE else asc // 3
    head = struct.pack("<8H", asc, desc, asc + desc + max(node["leading height"], 0), len(glyphs), ATLAS_W, height, space, 1)
    return head + struct.pack("<256H", *mapping) + bytes(table) + pack_atlas(atlas), (glyphs, atlas, height)


def pack_atlas(atlas):
    """8-bit coverage -> 4 bits a pixel, low nibble first."""
    level = {v: i for i, v in enumerate(ATLAS_LEVELS)}
    return bytes(level[atlas[i]] | (level[atlas[i + 1]] << 4) for i in range(0, len(atlas), 2))


def empty_font():
    """The row of a font with no reader: no glyphs, no atlas."""
    return struct.pack("<8H", 0, 0, 0, 0, ATLAS_W, 0, 0, 1) + struct.pack("<256H", *([NONE] * 256))


SAIRA_LATIN1 = tuple(range(0xA1, 0x100))   # H2 (Lead 2026-11-13, F-LANG-TABLE): Latin-1 past the no-break space, for the Latin languages' menu text (PT-BR first)


def build_saira(path, size, track):
    """One font blob of a TTF at em `size`: PIL's BASIC layout, rounded advance + track."""
    from PIL import Image, ImageDraw, ImageFont
    font = ImageFont.truetype(str(path), size, layout_engine=ImageFont.Layout.BASIC)
    asc, desc = font.getmetrics()
    glyphs = []
    for code in (*range(32, 127), *SAIRA_LATIN1):   # ASCII, then Latin-1 0xA1..0xFF (was only é and ñ, #49 Piñata / Madrigal Début)
        ch = chr(code)
        l, t, r, b = font.getbbox(ch, anchor="ls")
        im = Image.new("L", (max(r - l, 0) + 2, max(b - t, 0) + 2), 0)
        ImageDraw.Draw(im).text((-l + 1, -t + 1), ch, font=font, fill=255, anchor="ls")
        box = im.getbbox()
        advance = int(round(font.getlength(ch))) + track
        if not box:
            glyphs.append((0, 0, (code, 0, 0, advance, None)))
            continue
        x0, y0, x1, y1 = box
        glyphs.append((x1 - x0, y1 - y0, (code, -(l - 1 + x0), -(t - 1 + y0), advance, im.crop(box))))
    pos, height = pack(glyphs)
    atlas = bytearray((ATLAS_W + 1) // 2 * height)
    mapping = [NONE] * 256
    table = bytearray()
    for i, ((w, h, (code, ox, oy, advance, im)), (gx, gy)) in enumerate(zip(glyphs, pos)):
        mapping[code] = i
        table += struct.pack("<HHBBbbBB", gx, gy, w, h, ox, oy, advance, 0)
        if im is None:
            continue
        px = im.tobytes()
        for row in range(h):
            for col in range(w):
                x, n = gx + col, (px[row * w + col] + 8) // 17
                atlas[(gy + row) * (ATLAS_W // 2) + x // 2] |= n << 4 if x & 1 else n
    space = glyphs[0][2][3]
    return struct.pack("<8H", asc, desc, asc + desc, len(glyphs), ATLAS_W, height, space, 2) + struct.pack("<256H", *mapping) + bytes(table) + bytes(atlas)


def write_pak(path, blobs):
    out = bytearray(b"DCFT" + struct.pack("<I", len(blobs)))
    offset = 8 + len(blobs) * 12
    for i, blob in enumerate(blobs):
        out += struct.pack("<III", i, offset, len(blob))
        offset += len(blob)
    for blob in blobs:
        out += blob
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_bytes(out)
    return len(out)


def preview(font_id, name, info):
    from PIL import Image
    glyphs, atlas, height = info
    Image.frombytes("L", (ATLAS_W, height), bytes(atlas)).save(OUT.parent / f"font{font_id}_{Path(name.replace(chr(92), '/')).name.replace(' ', '_')}.png")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--map", default="a10")
    ap.add_argument("--preview", action="store_true", help="also write atlas PNGs next to the pak")
    args = ap.parse_args()
    game = ht.load_map(args.map)
    tags = {t.path: t for t in game.find("font")}
    blobs = []
    for i, name in enumerate(FONTS):
        if name not in tags:
            raise ValueError(f"font tag missing: {name}")
        if i == SYSTEM_FONT:
            blobs.append(empty_font())
            continue
        blob, info = build_font(tags[name])
        blobs.append(blob)
        print(f"font {i} {name}: {len(info[0])} glyphs, atlas {ATLAS_W}x{info[2]}, {len(blob)} bytes")
        if args.preview:
            OUT.parent.mkdir(parents=True, exist_ok=True)
            preview(i, name, info)
    print(f"Original Halo fonts: {OUT} ({write_pak(OUT, blobs)} bytes)")
    if dossier_ships():
        print(f"DOSSIER fonts: {DOSSIER_OUT} ({write_pak(DOSSIER_OUT, [build_saira(SAIRA / (name + '.ttf'), size, track) for name, size, track in DOSSIER_FONTS])} bytes)")
    else:
        print("DOSSIER fonts: not written (MW_DOSSIER_SAIRA 0: the Halo fonts; the disc stage skips dossier_fonts.pak)")


if __name__ == "__main__":
    main()
