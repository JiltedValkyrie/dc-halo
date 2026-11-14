#!/usr/bin/env python3
"""Convert the original Halo font tags to a Dreamcast glyph pack.

  python tools/assets/convert_fonts.py [--map a10] [--preview] [--if-stale]
  --if-stale: nothing when assets_build/menu/fonts_stamp.json matches this tree's inputs (the converter and its imports, src/menu_widgets.h,
  src/lang_ru.json, the Saira and Exo 2 files, the map, HALO_XISO) and every pak it wrote is there as written; build_map stages with it.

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
And assets_build/menu/dossier_fonts_ru.pak (H3, F-LANG-TABLE): the same three rows for Russian, the map by CP1251 byte: ASCII in Saira, the Cyrillic the
Russian text (src/lang_ru.json) uses in Exo 2 Regular (OFL 1.1, third_party/exo2) at the em whose cap height is Saira's, its other marks in Saira. Each pak also
names the other languages in themselves (LANG_NAME_GLYPHS: spare codes the text never uses; src/lang.c lang_name).
Only while src/menu_widgets.h MW_DOSSIER_SAIRA is 1 (F-DOSSIER-SAIRA-DISC, Lead 11-03): at 0 the Saira loaders compile out, so the pak is not written and
tools/assets/build_map.py never stages one (23,422 B off the disc); the credits' typeface lines go with it (src/credits_text.c).
And the subtitle rows (F-SUBTITLES, src/subtitles.c): assets_build/menu/subtitle_font_latin.pak and subtitle_font_ru.pak, one row each, the bytes >= 0x80 only
(ASCII draws from the HUD's large font atlas), packed 2: the Latin row is the large font's own Latin-1 glyphs (its level index as linear coverage, as the HUD
atlas reads it), the Russian row Exo 2 SemiBold (600) at em 19 by CP1251 byte (Gouache 2026-11-13: x-height 10 as the large font's, cap 14).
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
DOSSIER_RU_OUT = OUT.with_name("dossier_fonts_ru.pak")
SUBTITLE_LATIN_OUT = OUT.with_name("subtitle_font_latin.pak")   # F-SUBTITLES: src/level.c subtitles_level_open, read only while a level's lines need it
SUBTITLE_RU_OUT = OUT.with_name("subtitle_font_ru.pak")
HUD_RU_OUT = OUT.with_name("hud_fonts_ru.pak")   # O3 (Gouache 2026-11-13, Lead yes): the RU HUD atlas's Cyrillic, src/hud.c reads it at hud_init and frees it
HUD_RU = ((700, 17), (600, 13))   # Exo 2 weight, em px per HUD row (LARGE, SMALL): stems as Halo's (2.67 / 1.67 px to 2.88 / 1.60), caps 12 / 10 px to Halo's H 13 / 10 (17 the em under Halo's cap: 18 draws 12 too, 19 draws 14)
HUD_RU_CODES = tuple(range(0xC0, 0x100)) + (0xA8, 0xB8, 0xAB, 0xBB, 0x97)   # CP1251: А-я, Ё ё, « », the em dash (Gouache: Halo keeps digits, Latin, the rest of the marks)
SUBTITLE_RU = (600, 19)   # Exo 2 weight, em px (Gouache 2026-11-13, Lead yes): VRAM 16 KB (256 x 128 at 4 bpp), RAM ~1.3 KB of glyph rows after the upload
SUBTITLE_FIRST = 0x80
LANG_RU_JSON = ROOT / "src" / "lang_ru.json"
EXO2 = ROOT / "third_party" / "exo2" / "Exo2-wght.ttf"
EXO2_WEIGHT = 400   # Regular (Gouache 2026-11-13)
EXO2_EM = (17, 15, 11)   # per DOSSIER_FONTS row: Exo 2's x-height equals Saira Medium's at 17 / 14 / 11 px, its cap too at 14 / 11 (11 / 8 px); hinting draws whole-pixel ems, so at 17 px the cap is 13 to Saira's 12 (tests/test_dossier_fonts.py)
# A language's name in itself on the LANGUAGE row, in spare codes of the other pak (src/lang.c lang_name keeps the same codes): Latin-1 0x80..0x85 carry
# the six letters of РУССКИЙ; CP1251 0x80 (Ђ, no Russian text uses it) carries the Ê of PORTUGUÊS.
LATIN_NAME_GLYPHS = ((0x80, "\u0420"), (0x81, "\u0423"), (0x82, "\u0421"), (0x83, "\u041a"), (0x84, "\u0418"), (0x85, "\u0419"))   # Р У С К И Й
RU_NAME_GLYPHS = ((0x80, "\u00ca"),)   # Ê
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


def exo2(em, weight=EXO2_WEIGHT):
    """Exo 2 at `em` px (the variable font at `weight`, Regular unless asked)."""
    from PIL import ImageFont
    font = ImageFont.truetype(str(EXO2), em, layout_engine=ImageFont.Layout.BASIC)
    font.set_variation_by_axes([weight])
    return font


def latin_codes(row):
    """The Latin pak: ASCII, Latin-1 0xA1..0xFF (was only é and ñ, #49 Piñata / Madrigal Début), then the Russian name's letters (appended: no glyph above moves)."""
    return [(c, chr(c), None) for c in (*range(32, 127), *SAIRA_LATIN1)] + [(c, ch, EXO2_EM[row]) for c, ch in LATIN_NAME_GLYPHS]


def ru_codes(row, text=None):
    """The Russian pak, by CP1251 byte: ASCII, then every other character the Russian text uses (Cyrillic in Exo 2, marks in Saira), then the Ê of PORTUGUÊS."""
    import json
    if text is None:
        text = "".join(r.get("tr", "") for r in json.loads(LANG_RU_JSON.read_text(encoding="utf-8"))["strings"])
    used = sorted({ch for ch in text if ord(ch) > 126}, key=lambda ch: ch.encode("cp1251"))
    return ([(c, chr(c), None) for c in range(32, 127)] + [(ch.encode("cp1251")[0], ch, EXO2_EM[row] if 0x400 <= ord(ch) <= 0x4ff else None) for ch in used]
            + [(c, ch, None) for c, ch in RU_NAME_GLYPHS])


def build_saira(path, size, track, codes=None, weight=EXO2_WEIGHT):
    """One font blob of a TTF at em `size`: PIL's BASIC layout, rounded advance + track. codes: (byte, character, Exo 2 em or None for this TTF), default
    the Latin pak's row. The line metrics are always this TTF's: another face's letters never widen a row."""
    from PIL import Image, ImageDraw, ImageFont
    font = ImageFont.truetype(str(path), size, layout_engine=ImageFont.Layout.BASIC)
    asc, desc = font.getmetrics()
    glyphs, faces = [], {}
    for code, ch, em in codes if codes is not None else latin_codes([r[1] for r in DOSSIER_FONTS].index(size)):
        if em is not None:
            font_now = faces[em] = faces.get(em) or exo2(em, weight)
        else:
            font_now = font
        l, t, r, b = font_now.getbbox(ch, anchor="ls")
        im = Image.new("L", (max(r - l, 0) + 2, max(b - t, 0) + 2), 0)
        ImageDraw.Draw(im).text((-l + 1, -t + 1), ch, font=font_now, fill=255, anchor="ls")
        box = im.getbbox()
        advance = int(round(font_now.getlength(ch))) + track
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


def subtitle_latin(large):
    """The Latin subtitle row from the large font's blob (fonts.pak row 1): its glyphs of the bytes >= 0x80, re-packed into their own atlas, packed 2 with the
    same nibbles (the HUD atlas reads a nibble n as alpha n * 17: the row looks as the HUD's ASCII)."""
    asc, desc, line, count, w, h, space, packed = struct.unpack_from("<8H", large)
    mapping = struct.unpack_from("<256H", large, 16)
    atlas = large[16 + 512 + 10 * count:]
    def nib(x, y):
        b = atlas[y * ((w + 1) // 2) + x // 2]
        return b >> 4 if x & 1 else b & 15
    glyphs = []
    for code in range(SUBTITLE_FIRST, 256):
        if mapping[code] == NONE:
            continue
        gx, gy, gw, gh, ox, oy, adv, _ = struct.unpack_from("<HHBBbbBB", large, 16 + 512 + 10 * mapping[code])
        glyphs.append((gw, gh, (code, ox, oy, adv, [[nib(gx + c, gy + r) for c in range(gw)] for r in range(gh)])))
    return _subtitle_row(asc, desc, line, space, glyphs)


def _subtitle_row(asc, desc, line, space, glyphs):
    pos, height = pack(glyphs)
    out = bytearray((ATLAS_W + 1) // 2 * height)
    mapping = [NONE] * 256
    table = bytearray()
    for i, ((w, h, (code, ox, oy, adv, px)), (gx, gy)) in enumerate(zip(glyphs, pos)):
        mapping[code] = i
        table += struct.pack("<HHBBbbBB", gx, gy, w, h, ox, oy, adv, 0)
        for r in range(h):
            for c in range(w):
                x = gx + c
                out[(gy + r) * (ATLAS_W // 2) + x // 2] |= px[r][c] << 4 if x & 1 else px[r][c]
    return struct.pack("<8H", asc, desc, line, len(glyphs), ATLAS_W, height, space, 2) + struct.pack("<256H", *mapping) + bytes(table) + bytes(out)


SUBTITLE_RU_CHARS = "".join(chr(c) for c in range(0x410, 0x450)) + "Ёё«»–—°"   # 66 letters, then « » – — °


def subtitle_ru():
    """The Russian subtitle row: Exo 2 SemiBold em 19 (SUBTITLE_RU) by CP1251 byte, the letters and the marks a line can carry (subtitle_blob.py folds the rest)."""
    weight, em = SUBTITLE_RU
    return build_saira(EXO2, em, 0, [(ch.encode("cp1251")[0], ch, em) for ch in SUBTITLE_RU_CHARS], weight)


def hud_ru():
    """The two RU HUD rows (HUD_RU): Exo 2 by CP1251 byte (HUD_RU_CODES), track 0, linear 4 bit coverage (packed 2)."""
    return [build_saira(EXO2, em, 0, [(c, bytes([c]).decode("cp1251"), em) for c in HUD_RU_CODES], weight) for weight, em in HUD_RU]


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


STAMP = OUT.with_name("fonts_stamp.json")   # PC only (.json never goes on the disc: build_map PC_ONLY_SUFFIXES)


def outputs():
    """The paks main() writes in this tree."""
    out = [OUT, SUBTITLE_LATIN_OUT, SUBTITLE_RU_OUT]
    if dossier_ships():
        out.append(DOSSIER_OUT)
        if LANG_RU_JSON.is_file():
            out.append(DOSSIER_RU_OUT)
    if LANG_RU_JSON.is_file():
        out.append(HUD_RU_OUT)
    return out


def stamp(map_name):
    """What the paks are made from: {repo path: sha16 or None}, the map and the disc image setting."""
    import step_stamps
    paths = [*step_stamps.source_closure(["tools/assets/convert_fonts.py"]), MENU_WIDGETS_H, LANG_RU_JSON, EXO2, *sorted(SAIRA.glob("*.ttf"))]
    def rel(p):
        p = Path(p)
        return p.resolve().relative_to(ROOT.resolve()).as_posix() if p.is_absolute() and p.resolve().is_relative_to(ROOT.resolve()) else p.as_posix()
    return {"inputs": {rel(p): step_stamps.sha16(ROOT / rel(p)) if (ROOT / rel(p)).is_file() else None for p in paths},
            "map": map_name, "disc": step_stamps.config_value("HALO_XISO")}


def written():
    import step_stamps
    return {p.name: step_stamps.sha16(p) if p.is_file() else None for p in outputs()}


def current(map_name):
    import json
    try:
        old = json.loads(STAMP.read_text(encoding="utf-8"))
    except (OSError, ValueError):
        return False
    return old.get("stamp") == stamp(map_name) and old.get("outputs") == written() and None not in old.get("outputs", {None: None}).values()


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--map", default="a10")
    ap.add_argument("--preview", action="store_true", help="also write atlas PNGs next to the pak")
    ap.add_argument("--if-stale", action="store_true", help="nothing when the paks are this tree's (fonts_stamp.json)")
    args = ap.parse_args()
    if args.if_stale and current(args.map):
        print(f"fonts: current ({', '.join(written())})")
        return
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
    print(f"Subtitle row Latin: {SUBTITLE_LATIN_OUT} ({write_pak(SUBTITLE_LATIN_OUT, [subtitle_latin(blobs[1])])} bytes)")   # F-SUBTITLES
    print(f"Subtitle row RU: {SUBTITLE_RU_OUT} ({write_pak(SUBTITLE_RU_OUT, [subtitle_ru()])} bytes)")
    if dossier_ships():
        print(f"DOSSIER fonts: {DOSSIER_OUT} ({write_pak(DOSSIER_OUT, [build_saira(SAIRA / (name + '.ttf'), size, track) for name, size, track in DOSSIER_FONTS])} bytes)")
        if LANG_RU_JSON.is_file():   # H3: the Russian rows, only with the Russian text
            ru = [build_saira(SAIRA / (name + '.ttf'), size, track, ru_codes(i)) for i, (name, size, track) in enumerate(DOSSIER_FONTS)]
            print(f"DOSSIER fonts RU: {DOSSIER_RU_OUT} ({write_pak(DOSSIER_RU_OUT, ru)} bytes)")
    else:
        print("DOSSIER fonts: not written (MW_DOSSIER_SAIRA 0: the Halo fonts; the disc stage skips dossier_fonts.pak)")
    if LANG_RU_JSON.is_file():   # O3: the RU HUD letters, only with the Russian text
        print(f"HUD letters RU: {HUD_RU_OUT} ({write_pak(HUD_RU_OUT, hud_ru())} bytes)")
    import json
    STAMP.write_text(json.dumps({"stamp": stamp(args.map), "outputs": written()}, indent=1), encoding="utf-8")


if __name__ == "__main__":
    main()
