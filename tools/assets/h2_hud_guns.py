#!/usr/bin/env python3
r"""Bakes each Halo 2 gun's own HUD for the Halo 2 arenas: crosshair, ammo backdrop and icon,
bullet or heat meter, ammo number, and the backpack icon of the carried second gun.
It reads the widgets of each gun's HUD tag off the arena's map and writes one
h2guns_<arena>.pak, which src/hud_game.c (h2guns_*) reads in place.

  python tools/assets/h2_hud_guns.py --map <host> [--plan]     every Halo 2 arena of the host
  python tools/assets/h2_hud_guns.py --sheet <arena> <out.png>  the pages as a picture
  python tools/assets/h2_hud_guns.py --bake-digits             rewrite h2_hud_digits.json"""
import hashlib
import json
import struct
import sys
from collections import namedtuple
from pathlib import Path

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parent))
import h2_hud  # noqa: E402
import mp_h2_guns as guns  # noqa: E402

ROOT = Path(__file__).resolve().parents[2]
BS = chr(92)
SAIRA = ROOT / "third_party" / "saira-semi-condensed" / "SairaSemiCondensed-Medium.ttf"
DIGITS_FILE = Path(__file__).resolve().parent / "h2_hud_digits.json"
DIGIT_EM = 16       # px: Saira's figures at this size match the Halo 2 number's height
DIGIT_PEN_X = DIGIT_EM // 2         # pen start: half an em of room left of each figure
DIGIT_BASE_Y = DIGIT_EM * 3 // 2    # baseline: an em and a half down, room for tall figures
DIGIT_CANVAS = DIGIT_EM * 2         # square canvas side one figure is drawn on
KMEANS_SEED = 1     # fixed, so the backdrop palette bakes the same every time
SHEET_ZOOM = 2      # --sheet picture scale

# Tag layout: weapon tag
WEAP_HUD = 0x2B4            # datum of its HUD tag
# HUD tag (nhdt): its widget blocks and the fields of a widget row
HUD_BITMAP_WIDGETS = 0x08
HUD_TEXT_WIDGETS = 0x10
BITMAP_SIZE = 0x64          # bitmap widget row
TEXT_SIZE = 0x54            # text widget row
WIDGET_INPUTS = 0x04        # 4 input bytes
INPUT_COUNT = 4
WIDGET_YES = 0x08           # 4 x u16 state masks: unit, extra, weapon, engine
WIDGET_NO = 0x10
WIDGET_ANCHOR = 0x1C        # i16 anchor, u16 flags
# Widget flags as Halo 2's widget draw (0x22AFF1) reads them: 1 / 2 flip the picture left to
# right / top to bottom; 4 / 8 also draw a mirrored copy right of / below it; 0x10 stretches
H2_FLIP_X = 0x1
H2_FLIP_Y = 0x2
H2_MIRROR_X = 0x4
H2_MIRROR_Y = 0x8
H2_MIRRORS = H2_MIRROR_X | H2_MIRROR_Y
H2_FLAGS_BAKED = H2_FLIP_X | H2_FLIP_Y | H2_MIRRORS
BITMAP_REF = 0x24
BITMAP_SHADER = 0x2C
BITMAP_SEQUENCE = 0x30
BITMAP_OFFSET = 0x34        # i16 x, y
BITMAP_REGISTRATION = 0x40  # f32 x, y, fractions of the picture
BITMAP_EFFECTS = 0x58       # effects block
BITMAP_SPECIAL = 0x60       # u16 special draw: 5 shield meter, 7 territories (no mirror copies)
SPECIALS_UNMIRRORED = (5, 7)
TEXT_SHADER = 0x24
TEXT_OFFSET = 0x40          # i16 x, y
STATE_UNIT = 0
STATE_EXTRA = 1
STATE_WEAPON = 2
STATE_ENGINE = 3

# Limits, mirrored in src/hud_game.c
PAK_MAX = 160 * 1024        # H2GUNS_PAK_MAX
GUN_ROWS = 12               # H2GUNS_GUNS
SLOT_MAX = 16 * 1024        # H2GUNS_SLOT_MAX
SLOTS = 3                   # H2GUNS_SLOTS
THRESHOLD_FULL = 255        # H2GUNS_FULL: a meter threshold's scale

# Pages
WIDTHS = (64, 128, 256, 512)
MAX_H = 512
TEXTURE_MIN = 8             # PVR's smallest texture side
TEXELS_PER_BYTE = 2         # 4 bit palette pages
PAGE_SHARED = 0
PAGE_BLOCK = 1
NO_BLOCK = 0xFF
NO_TABLE = 0xFFFF
SECTION_ALIGN = 32          # every section starts on a cache line
LEVEL_TO_BYTE = 17          # a 4 bit level times this is its 8 bit value
PALETTE_ENTRIES = 16        # entry 0 empty
PALETTE_COLOURS = PALETTE_ENTRIES - 1

# Widget kinds and flags (src/hud_game.c H2G_*)
KIND_PIECE = 1
KIND_METER = 2
KIND_HEAT = 3
KIND_NUMBER = 4
FLAG_ADD = 1
FLAG_FLASH_AIM = 2
FLAG_FUSED = 8
FUSED = -1          # a backdrop: alpha and blue fused into one picture of the backdrop palette

# Widget inputs and the states the frame can meet
INPUT_CLIP = 0x30
INPUT_BATTERY = 0x32
INPUT_TOTAL = 0x33
NUMBER_INPUTS = (INPUT_CLIP, INPUT_BATTERY, INPUT_TOTAL)
WEAPON_BACKPACK = 0x4
ANCHORS = (0, 1, 4)  # top right, top left, crosshair
TEXT_ANCHORS = (0, 1)

# Colours. A shader's pixel constants sit at its tag +0xD0 + 4 x index, RGB with alpha 00 (the
# same on every arena). FITTED: no tag constant holds the value; matched to a Halo 2 recording.
ALPHA_SHIFT = 24
RED_SHIFT = 16
GREEN_SHIFT = 8
CHANNEL_MASK = 0xFF
CHANNEL_MAX = 255
OPAQUE = 0xFF000000
BACKDROP_A = 0x1D6FC4   # FITTED; widget_gradient_flash_pulse holds 0x0078F0 at +0xD4
BACKDROP_B = 0x6D512C   # FITTED; widget_gradient_flash_pulse holds 0x0055AA at +0xD8
AMMO_LIT = OPAQUE | 0x9CFFFF    # FITTED; ammo_meter holds 0x4B95DE at +0xD4
AMMO_UNLIT = OPAQUE | 0x4A6488  # FITTED; ammo_meter holds 0x1F62A5 at +0xDC
PLASMA_LIT = OPAQUE | 0x62A3E2  # plasma_meter +0xD4
PLASMA_HOT = OPAQUE | 0xD94648  # plasma_meter +0xD8
PLASMA_EMPTY = OPAQUE | 0x3B78B2    # plasma_meter +0xDC
AIM_IDLE = OPAQUE | 0x75BAFF    # widget_simple_flash_red +0xD4; alpha: hudg default text colour
AIM_TARGET = OPAQUE | 0xFF0000  # widget_simple_flash_red +0xD8
TEXT = 0x93C9FF                 # text_flash +0xD4
TEXT_ALPHA = OPAQUE             # FITTED: text_flash +0xE4 holds alpha 0x99
TEXT_FLASH_ALPHA = 0x99         # text_flash +0xE4
DIM_TEXT_FLASH_ALPHA = 0x40     # dim_text_flash +0xE4
# dim text keeps the tags' alpha ratio against the full-alpha bright text
DIM_TEXT_ALPHA = round(CHANNEL_MAX * DIM_TEXT_FLASH_ALPHA / TEXT_FLASH_ALPHA) << ALPHA_SHIFT
assert DIM_TEXT_ALPHA == 0x6B << ALPHA_SHIFT
WHITE = 0xFFFFFFFF              # a multiplier: the backdrop palette carries the colour

GRADIENT = (
    (3, 0, OPAQUE | BACKDROP_A, 0, 0),
    (2, FLAG_ADD, OPAQUE | BACKDROP_B, 0, 0),
)
# shader -> (layers (channel, flags, lit, other, empty), widget kind)
SHADERS = {
    "widget_gradient_flash": (((FUSED, FLAG_FUSED, WHITE, 0, 0),), KIND_PIECE),
    "widget_gradient_flash_pulse": (GRADIENT, KIND_PIECE),
    "ammo_meter": (((3, 0, AMMO_LIT, AMMO_UNLIT, 0),), KIND_METER),
    "plasma_meter": (((1, FLAG_ADD, PLASMA_LIT, PLASMA_HOT, PLASMA_EMPTY),), KIND_HEAT),
    "widget_simple_flash_red": (((3, FLAG_FLASH_AIM, AIM_IDLE, AIM_TARGET, 0),), KIND_PIECE),
}
TEXT_ARGB = {
    "text_flash": TEXT_ALPHA | TEXT,
    "dim_text_flash": DIM_TEXT_ALPHA | TEXT,
}

# File layout, little endian; src/hud_game.c h2guns_*_t mirror these rows
MAGIC = b"H2GN"
VERSION = 3
HEADER = "<4sHHHHHHIIIIIII16I"   # 108 B: counts, sizes, section offsets, backdrop palette
GUN = "<HHB3x"                   # 8 B: first widget, widget count, block (NO_BLOCK none)
BLOCK = "<HHI"                   # 8 B: width, height, offset
WIDGET = "<BBBBBxH4H4HhhHHffffIII4x"   # 64 B
DIGIT = "<ffffBBbbB3x"           # 24 B: UVs, width, height, left, top, advance
METER = "<HH"                    # bullet count, pad; then a BULLET per bullet
BULLET = "<5B"                   # x0, y0, x1, y1, threshold
assert struct.calcsize(HEADER) == 108
assert struct.calcsize(GUN) == 8
assert struct.calcsize(BLOCK) == 8
assert struct.calcsize(WIDGET) == 64
assert struct.calcsize(DIGIT) == 24

Bullet = namedtuple("Bullet", "top left right bottom threshold")
Quad = namedtuple("Quad", "flip_x flip_y x y")   # one quad a widget draws, x, y in its picture


def u16x4(mp, at):
    return struct.unpack_from("<4H", mp.m, at)


def hud_of(mp, weapon_path):
    wo = mp.tag_offset("weap", weapon_path)
    return mp.ref_name(struct.unpack_from("<I", mp.m, wo + WEAP_HUD)[0])


def masks(mp, e):
    return u16x4(mp, e + WIDGET_YES), u16x4(mp, e + WIDGET_NO)


def shows(yes):
    """can the frame meet it: a YES bit of unit, weapon or engine state (the unit state holds
    the zoom level, so the meters drawn only inside a scope count)"""
    met = yes[STATE_UNIT] or yes[STATE_WEAPON] or yes[STATE_ENGINE]
    return bool(met)


def inputs(mp, e):
    return mp.m[e + WIDGET_INPUTS:e + WIDGET_INPUTS + INPUT_COUNT]


def first_input(values):
    return next((i for i in values if i), 0)


def ref_at(mp, at):
    return mp.ref_name(struct.unpack_from("<I", mp.m, at)[0])


def mirror_drawn(mp, e, registration):
    """are this widget's mirror copies baked as Halo 2 draws them: Halo 2 skips them after a
    special draw, and rounds each quad edge on its own (whole pixels only when the
    registration point is the picture's corner)"""
    special, = struct.unpack_from("<H", mp.m, e + BITMAP_SPECIAL)
    return special not in SPECIALS_UNMIRRORED and registration == (0.0, 0.0)


def bitmap_widgets(mp, hud):
    o = mp.tag_offset("nhdt", hud)
    n, bo = mp.block(o, HUD_BITMAP_WIDGETS)
    out = []
    for k in range(n):
        e = bo + BITMAP_SIZE * k
        yes, no = masks(mp, e)
        anchor, flags = struct.unpack_from("<hH", mp.m, e + WIDGET_ANCHOR)
        bitmap = ref_at(mp, e + BITMAP_REF)
        shader = ref_at(mp, e + BITMAP_SHADER).split(BS)[-1]
        sequence = mp.m[e + BITMAP_SEQUENCE]
        scope = BS.join(["new_hud", "scope_masks"]) in bitmap
        if anchor not in ANCHORS or scope or not shows(yes):
            continue
        where = f"{hud} bitmap widget {k} ({bitmap} [{sequence}])"
        if flags & ~H2_FLAGS_BAKED or mp.block(e, BITMAP_EFFECTS)[0]:
            raise ValueError(f"{where}: flags 0x{flags:x} or effects: not drawn by this file")
        registration = struct.unpack_from("<ff", mp.m, e + BITMAP_REGISTRATION)
        if flags & H2_MIRRORS and not mirror_drawn(mp, e, registration):
            raise ValueError(f"{where}: a mirror with a special draw or registration point")
        if shader not in SHADERS:
            raise ValueError(f"{where}: shader {shader} has no colours here")
        out.append(dict(
            yes=yes,
            no=no,
            anchor=anchor,
            bitmap=bitmap,
            sequence=sequence,
            shader=shader,
            h2_flags=flags,
            input=first_input(inputs(mp, e)),
            offset=struct.unpack_from("<hh", mp.m, e + BITMAP_OFFSET),
            registration=registration,
        ))
    return out


def text_widgets(mp, hud):
    o = mp.tag_offset("nhdt", hud)
    n, bo = mp.block(o, HUD_TEXT_WIDGETS)
    out = []
    for k in range(n):
        e = bo + TEXT_SIZE * k
        yes, no = masks(mp, e)
        anchor, = struct.unpack_from("<h", mp.m, e + WIDGET_ANCHOR)
        number = [i for i in inputs(mp, e) if i in NUMBER_INPUTS]
        if anchor not in TEXT_ANCHORS or not number or not shows(yes):
            continue
        shader = ref_at(mp, e + TEXT_SHADER).split(BS)[-1]
        if shader not in TEXT_ARGB:
            raise ValueError(f"{hud} text widget {k}: shader {shader} has no colour here")
        out.append(dict(
            yes=yes,
            no=no,
            anchor=anchor,
            input=number[0],
            argb=TEXT_ARGB[shader],
            offset=struct.unpack_from("<hh", mp.m, e + TEXT_OFFSET),
        ))
    return out


def crop(layer):
    """-> (the layer cut to what it draws, x, y of the cut), None when it draws nothing"""
    ys, xs = np.nonzero(layer)
    if not len(ys):
        return None
    y0 = int(ys.min())
    x0 = int(xs.min())
    return layer[y0:ys.max() + 1, x0:xs.max() + 1], x0, y0


def label(mask):
    """4-connected regions of a boolean picture -> (labels, count)"""
    lab = np.zeros(mask.shape, np.int32)
    n = 0
    h, w = mask.shape
    for y0, x0 in zip(*np.nonzero(mask)):
        if lab[y0, x0]:
            continue
        n += 1
        stack = [(y0, x0)]
        lab[y0, x0] = n
        while stack:
            y, x = stack.pop()
            for yy, xx in ((y - 1, x), (y + 1, x), (y, x - 1), (y, x + 1)):
                if 0 <= yy < h and 0 <= xx < w and mask[yy, xx] and not lab[yy, xx]:
                    lab[yy, xx] = n
                    stack.append((yy, xx))
    return lab, n


def pad4(blob):
    return blob + bytes(-len(blob) % 4)


def bullets(px, x0, y0, w, h):
    """an ammo meter's table: one bullet per drawn icon, its threshold the icon's median blue;
    each bullet cut to its layer (edge pixels fainter than the first level are not drawn)"""
    lab, n = label((px[..., 3] > 0) | (px[..., 1] > 0))
    out = []
    for r in range(1, n + 1):
        ys, xs = np.nonzero(lab == r)
        out.append(Bullet(
            top=max(int(ys.min()) - y0, 0),
            left=max(int(xs.min()) - x0, 0),
            right=min(int(xs.max()) + 1 - x0, w),
            bottom=min(int(ys.max()) + 1 - y0, h),
            threshold=int(np.median(px[..., 2][lab == r])),
        ))
    out.sort(key=lambda b: (b.top, b.left))
    for b in out:
        if not (0 <= b.left < b.right <= w and 0 <= b.top < b.bottom <= h):
            raise ValueError("a bullet outside its layer")
    rows = b"".join(struct.pack(BULLET, b.left, b.top, b.right, b.bottom, b.threshold)
                    for b in out)
    return pad4(struct.pack(METER, len(out), 0) + rows)


def heat_columns(px, x0, w):
    """a heat meter's table: per column the median blue where its green draws"""
    green = px[..., 1] > 0
    cols = []
    for c in range(w):
        drawn = green[:, x0 + c]
        if drawn.any():
            cols.append(int(np.median(px[..., 2][:, x0 + c][drawn])))
        else:
            cols.append(THRESHOLD_FULL)
    return pad4(bytes(cols))


def render_digits():
    """Saira's ten figures -> [(16 level layer, left, top from the baseline, advance)]"""
    from PIL import Image, ImageDraw, ImageFont
    font = ImageFont.truetype(str(SAIRA), DIGIT_EM, layout_engine=ImageFont.Layout.BASIC)
    out = []
    for ch in "0123456789":
        im = Image.new("L", (DIGIT_CANVAS, DIGIT_CANVAS), 0)
        pen = (DIGIT_PEN_X, DIGIT_BASE_Y)
        ImageDraw.Draw(im).text(pen, ch, fill=CHANNEL_MAX, font=font, anchor="ls")
        layer, x, y = crop(h2_hud.levels16(np.asarray(im)))
        advance = int(round(font.getlength(ch)))
        out.append((layer, x - DIGIT_PEN_X, y - DIGIT_BASE_Y, advance))
    return out


def bake_digits():
    """writes the figures to DIGITS_FILE: one hex level a texel, one string a row"""
    rows = []
    for layer, left, top, advance in render_digits():
        texels = ["".join(f"{v:x}" for v in row) for row in layer.tolist()]
        rows.append(dict(left=left, top=top, advance=advance, texels=texels))
    doc = dict(font=SAIRA.name, em=DIGIT_EM, digits=rows)
    DIGITS_FILE.write_text(json.dumps(doc, indent=1) + "\n", encoding="utf-8")


def digits():
    """the figures from DIGITS_FILE, so the pak does not depend on the installed font tools"""
    doc = json.loads(DIGITS_FILE.read_text(encoding="utf-8"))
    out = []
    for d in doc["digits"]:
        texels = [[int(c, 16) for c in row] for row in d["texels"]]
        out.append((np.array(texels, np.uint8), d["left"], d["top"], d["advance"]))
    return out


def longest_side_first(item):
    """sort key of a page's (key, layer): longest side, then the other side, both descending"""
    h, w = item[1].shape
    return -max(h, w), -min(h, w)


class Page:
    """shelf packing of cropped layers, tallest first; a repeated layer is placed once"""

    def __init__(self, kind):
        self.kind = kind
        self.layers = {}
        self.seen = {}
        self.picture = None
        self.width = 0
        self.height = 0

    @staticmethod
    def key(layer):
        return hashlib.md5(layer.tobytes() + struct.pack("<HH", *layer.shape)).digest()

    def add(self, layer):
        self.layers[self.key(layer)] = layer

    def pack(self, width):
        """places the layers at this width -> rows used (over MAX_H: does not fit)"""
        self.width = width
        x = 0
        y = 0
        shelf = 0
        tallest = sorted(self.layers.items(), key=lambda kv: (-kv[1].shape[0], -kv[1].shape[1]))
        for k, layer in tallest:
            h, w = layer.shape
            if w > width:
                return MAX_H + 1
            if x + w > width:
                y += shelf
                x = 0
                shelf = 0
            self.seen[k] = (x, y)
            x += w
            shelf = max(shelf, h)
        return y + shelf

    def pack_skyline(self, width):
        """places the layers at this width, longest side first, each at the lowest then
        leftmost spot on top of those placed -> rows used (over MAX_H: does not fit)"""
        self.width = width
        sky = np.zeros(width, np.int64)
        for k, layer in sorted(self.layers.items(), key=longest_side_first):
            h, w = layer.shape
            if w > width:
                return MAX_H + 1
            tops = np.lib.stride_tricks.sliding_window_view(sky, w).max(axis=1)
            x = int(np.argmin(tops))
            y = int(tops[x])
            self.seen[k] = (x, y)
            sky[x:x + w] = y + h
        return int(sky.max())

    def draw(self):
        self.picture = np.zeros((self.height, self.width), np.uint8)
        for k, layer in self.layers.items():
            x, y = self.seen[k]
            self.picture[y:y + layer.shape[0], x:x + layer.shape[1]] = layer
        return h2_hud.twiddle4(self.picture)

    def uv(self, layer):
        """-> (u0, v0, u1, v1) of the layer in this page"""
        x, y = self.seen[self.key(layer)]
        h, w = layer.shape
        return x / self.width, y / self.height, (x + w) / self.width, (y + h) / self.height


def power2(n):
    return max(TEXTURE_MIN, 1 << (max(n, 1) - 1).bit_length())


def smallest_size(pack):
    """the smallest power of two (width, height), width >= height, that pack fills; None"""
    best = None
    for width in WIDTHS:
        height = power2(pack(width))
        fits = height <= width and height <= MAX_H
        if fits and (best is None or width * height < best[0] * best[1]):
            best = (width, height)
    return best


def page_bytes(size):
    return size[0] * size[1] // TEXELS_PER_BYTE


def fit(page, skyline=False):
    """packs the page into the smallest power of two size, width >= height: in shelves, or,
    with skyline, each layer at the lowest spot it fits when that page is smaller"""
    pack = page.pack
    best = smallest_size(pack)
    sky = smallest_size(page.pack_skyline) if skyline else None
    if sky is not None and (best is None or page_bytes(sky) < page_bytes(best)):
        pack = page.pack_skyline
        best = sky
    if best is None:
        raise ValueError("the layers do not fit a page")
    pack(best[0])
    page.height = best[1]


def backpack_only(yes):
    """drawn only for the carried gun: its layers live in the shared page"""
    others = yes[STATE_UNIT] or yes[STATE_EXTRA] or yes[STATE_ENGINE]
    return not others and yes[STATE_WEAPON] == WEAPON_BACKPACK


def rgb(v):
    """0xRRGGBB -> red, green, blue in 0..1"""
    red = (v >> RED_SHIFT) & CHANNEL_MASK
    green = (v >> GREEN_SHIFT) & CHANNEL_MASK
    blue = v & CHANNEL_MASK
    return np.array([red, green, blue], np.float64) / CHANNEL_MAX


def argb(e):
    """a float palette entry (red, green, blue, alpha) -> ARGB8888"""
    alpha = int(e[3]) << ALPHA_SHIFT
    red = int(e[0]) << RED_SHIFT
    green = int(e[1]) << GREEN_SHIFT
    return alpha | red | green | int(e[2])


def backdrop_rgba(ab):
    """(alpha, blue) in 0..1 -> the backdrop's premultiplied colour and alpha"""
    colour = ab[:, :1] * rgb(BACKDROP_A) + ab[:, 1:2] * rgb(BACKDROP_B)
    return np.concatenate([colour, ab[:, :1]], 1)


def backdrop_palette(pairs):
    """the arena's backdrop palette (entry 0 empty) -> (ARGB8888 list, float entries)"""
    import convert_bitmaps as cbm
    pts = np.zeros((0, 2), np.float32)
    if pairs:
        pts = np.concatenate([np.stack([a.ravel(), b.ravel()], 1) for a, b in pairs])
        pts = pts[(pts[:, 0] > 0) | (pts[:, 1] > 0)].astype(np.float32)
    colours = backdrop_rgba(pts / 255.0) * 255.0
    uniq = np.unique(colours, axis=0)
    if len(uniq) <= PALETTE_COLOURS:
        centres = uniq
    else:
        km = cbm.kmeans(colours.astype(np.float32), k=PALETTE_COLOURS,
                        iters=cbm.PAL8_KMEANS_ITERS, seed=KMEANS_SEED)
        centres = np.asarray(km[0], np.float64)
    entries = np.zeros((PALETTE_ENTRIES, 4), np.float64)
    entries[1:1 + len(centres)] = np.clip(np.rint(centres), 0, CHANNEL_MAX)
    return [argb(e) for e in entries], entries


def fuse(pair, entries):
    """one backdrop's (alpha, blue) -> its 4 bit indices into the backdrop palette"""
    import convert_bitmaps as cbm
    a, b = pair
    ab = np.stack([a.ravel(), b.ravel()], 1).astype(np.float32)
    want = (backdrop_rgba(ab / 255.0) * 255.0).astype(np.float32)
    idx = np.asarray(cbm.nearest(want, entries[1:].astype(np.float32))).astype(np.uint8) + 1
    idx[(ab[:, 0] == 0) & (ab[:, 1] == 0)] = 0
    return idx.reshape(a.shape)


def palette_error(pairs, entries):
    """mean colour error of the fused backdrops, in 1/255"""
    if not pairs:
        return 0.0
    want = np.concatenate([backdrop_rgba(np.stack([a.ravel(), b.ravel()], 1) / 255.0)
                           for a, b in pairs])
    got = np.concatenate([entries[fuse(p, entries).ravel()] / 255.0 for p in pairs])
    return float(np.abs(want - got).mean() * 255.0)


def layer_of(px, channel):
    """-> (raw layer, or (alpha, blue) for a fused one; x, y of the crop), None when empty"""
    if channel != FUSED:
        return crop(h2_hud.levels16(px[..., channel]))
    a = h2_hud.levels16(px[..., 3]) * LEVEL_TO_BYTE
    b = h2_hud.levels16(px[..., 2]) * LEVEL_TO_BYTE
    c = crop(np.maximum(a, b))
    if c is None:
        return None
    cut, x, y = c
    h, w = cut.shape
    return (a[y:y + h, x:x + w], b[y:y + h, x:x + w]), x, y


def meter_table(kind, px, cx, cy, w, h, tables):
    """a meter's table appended to tables -> its offset, NO_TABLE for a plain piece"""
    if kind not in (KIND_METER, KIND_HEAT):
        return NO_TABLE
    table = len(tables)
    if kind == KIND_METER:
        tables += bullets(px, cx, cy, w, h)
    else:
        tables += heat_columns(px, cx, w)
    if table >= NO_TABLE:
        raise ValueError("the tables are over 64 KB")
    return table


def widget_quads(h2_flags, full_w, full_h):
    """the quads Halo 2 draws for one widget: its picture flipped by the flags, then the
    mirrored copies right of, below and across from it"""
    flip_x = bool(h2_flags & H2_FLIP_X)
    flip_y = bool(h2_flags & H2_FLIP_Y)
    mirror_x = bool(h2_flags & H2_MIRROR_X)
    mirror_y = bool(h2_flags & H2_MIRROR_Y)
    quads = [Quad(flip_x, flip_y, 0, 0)]
    if mirror_x:
        quads.append(Quad(not flip_x, flip_y, full_w, 0))
    if mirror_y:
        quads.append(Quad(flip_x, not flip_y, 0, full_h))
    if mirror_x and mirror_y:
        quads.append(Quad(not flip_x, not flip_y, full_w, full_h))
    return quads


def oriented(px, flip_x, flip_y):
    if flip_x:
        px = px[:, ::-1]
    if flip_y:
        px = px[::-1]
    return np.ascontiguousarray(px)


def bitmap_pieces(mp, gi, w, tables):
    """the layers of one bitmap widget -> [(raw layer, backpack only, widget fields)]"""
    px = h2_hud.picture(mp, w["bitmap"], w["sequence"])
    full_h, full_w = px.shape[:2]
    reg_x = int(round(w["registration"][0] * full_w))
    reg_y = int(round(w["registration"][1] * full_h))
    out = []
    for q in widget_quads(w["h2_flags"], full_w, full_h):
        x0 = w["offset"][0] + q.x - reg_x
        y0 = w["offset"][1] + q.y - reg_y
        out += quad_pieces(px, gi, w, q, x0, y0, tables)
    return out


def quad_pieces(px, gi, w, q, x0, y0, tables):
    """the layers of one quad of a widget, its top left at x0, y0 -> as bitmap_pieces. A plain
    piece keeps its layer as it is and flips by its texture coordinates, so every orientation
    shares one layer; a meter's bullets index its layer, so a flipped meter bakes it flipped."""
    layers, kind = SHADERS[w["shader"]]
    uv_flip = kind == KIND_PIECE
    if not uv_flip:
        px = oriented(px, q.flip_x, q.flip_y)
    full_h, full_w = px.shape[:2]
    out = []
    for channel, flags, lit, other, empty in layers:
        got = layer_of(px, channel)
        if got is None:
            continue
        raw, cx, cy = got
        h, wd = (raw[0] if channel == FUSED else raw).shape
        table = meter_table(kind, px, cx, cy, wd, h, tables)
        flip_x = uv_flip and q.flip_x
        flip_y = uv_flip and q.flip_y
        if flip_x:
            cx = full_w - cx - wd
        if flip_y:
            cy = full_h - cy - h
        fields = dict(
            gun=gi,
            kind=kind,
            input=w["input"],
            flags=flags,
            yes=w["yes"],
            no=w["no"],
            anchor=w["anchor"],
            table=table,
            x=x0 + cx,
            y=y0 + cy,
            flip_x=flip_x,
            flip_y=flip_y,
            argb=(lit, other, empty),
        )
        out.append((raw, backpack_only(w["yes"]), fields))
    return out


def text_piece(gi, t):
    fields = dict(
        gun=gi,
        kind=KIND_NUMBER,
        input=t["input"],
        flags=0,
        yes=t["yes"],
        no=t["no"],
        anchor=t["anchor"],
        table=NO_TABLE,
        x=t["offset"][0],
        y=t["offset"][1],
        flip_x=False,
        flip_y=False,
        argb=(t["argb"], 0, 0),
    )
    return None, True, fields


def gun_pieces(mp, gi, hud, tables):
    """-> [(raw layer or None, backpack only, widget fields)] of one gun; tables grow"""
    pieces = []
    for w in bitmap_widgets(mp, hud):
        pieces += bitmap_pieces(mp, gi, w, tables)
    for t in text_widgets(mp, hud):
        pieces.append(text_piece(gi, t))
    return pieces


def collect_pieces(mp, gun_keys):
    """-> (every piece of the arena's guns in gun order, the meter tables)"""
    tables = bytearray()
    pieces = []
    for g in guns.GUNS:
        if g["key"] in gun_keys:
            pieces += gun_pieces(mp, guns.index(g), hud_of(mp, g["weapon"]), tables)
    return pieces, tables


def place_layers(pieces, entries, digit_layers):
    """the layers onto the shared page and one block page a gun
    -> (shared, blocks, order: the guns with a block, placed)"""
    shared = Page(PAGE_SHARED)
    blocks = {}
    for layer, *_rest in digit_layers:
        shared.add(layer)
    placed = []   # (layer, page, fields), in gun order
    for raw, backpack, f in pieces:
        layer = raw
        if raw is not None and f["flags"] & FLAG_FUSED:
            layer = fuse(raw, entries)
        if backpack:
            page = shared
        else:
            page = blocks.setdefault(f["gun"], Page(PAGE_BLOCK))
        if layer is not None:
            page.add(layer)
        placed.append((layer, page, f))
    fit(shared)
    order = [gi for gi in sorted(blocks) if blocks[gi].layers]
    for gi in order:
        fit(blocks[gi], skyline=True)
    return shared, blocks, order, placed


def gun_table(placed, order, gun_keys):
    """one GUN row per Halo 2 kind: its run of widgets and its block"""
    rows = b""
    for gi, g in enumerate(guns.GUNS):
        mine = [i for i, (_l, _p, f) in enumerate(placed) if f["gun"] == gi]
        if g["key"] in gun_keys and not mine:
            raise ValueError(f"{g['key']}: no widget drawn by this file")
        first = mine[0] if mine else 0
        if mine != list(range(first, first + len(mine))):
            raise ValueError("a gun's widgets are not one run")
        block = order.index(gi) if gi in order else NO_BLOCK
        rows += struct.pack(GUN, first, len(mine), block)
    return rows


def flipped_uv(uv, flip_x, flip_y):
    """a layer's (u0, v0, u1, v1) with the ends swapped on each flipped axis"""
    u0, v0, u1, v1 = uv
    if flip_x:
        u0, u1 = u1, u0
    if flip_y:
        v0, v1 = v1, v0
    return u0, v0, u1, v1


def widget_row(layer, page, f):
    if layer is None:
        uv = (0.0, 0.0, 0.0, 0.0)
        h = 0
        w = 0
        where = PAGE_SHARED
    else:
        uv = flipped_uv(page.uv(layer), f["flip_x"], f["flip_y"])
        h, w = layer.shape
        where = page.kind
    return struct.pack(WIDGET, f["kind"], f["input"], f["flags"], f["anchor"], where,
                       f["table"], *f["yes"], *f["no"], f["x"], f["y"], w, h, *uv, *f["argb"])


def digit_rows(shared, digit_layers):
    rows = b""
    for layer, left, top, advance in digit_layers:
        h, w = layer.shape
        rows += struct.pack(DIGIT, *shared.uv(layer), w, h, left, top, advance)
    return rows


def section_starts(sizes):
    """each section's offset in file order, on a SECTION_ALIGN boundary after the header"""
    starts = []
    at = struct.calcsize(HEADER)
    for size in sizes:
        at += -at % SECTION_ALIGN
        starts.append(at)
        at += size
    return starts


def block_rows(blocks, order, block_tex, tex_at):
    rows = b""
    for gi, tex in zip(order, block_tex):
        rows += struct.pack(BLOCK, blocks[gi].width, blocks[gi].height, tex_at)
        tex_at += len(tex)
    return rows


def pack_file(sections, shared, blocks, order, palette, widget_count):
    """the pak: header, the sections in file order, then the block textures"""
    gun_rows, widgets, digits_blob, tables, shared_tex, block_tex = sections
    sizes = (len(gun_rows), len(widgets), len(digits_blob), len(tables),
             len(order) * struct.calcsize(BLOCK), len(shared_tex))
    starts = section_starts(sizes)
    guns_at, widgets_at, digits_at, tables_at, blocks_at, shared_at = starts
    blocks_blob = block_rows(blocks, order, block_tex, shared_at + len(shared_tex))
    slot_bytes = max((len(t) for t in block_tex), default=0)
    if slot_bytes > SLOT_MAX:
        raise ValueError(f"a gun block of {slot_bytes} B is over SLOT_MAX")
    out = struct.pack(HEADER, MAGIC, VERSION, widget_count, shared.width, shared.height,
                      len(order), 0, slot_bytes, guns_at, blocks_at, widgets_at,
                      digits_at, tables_at, shared_at, *palette)
    blobs = (gun_rows, widgets, digits_blob, bytes(tables), blocks_blob, shared_tex)
    for start, blob in zip(starts, blobs):
        out += bytes(start - len(out)) + blob
    out += b"".join(block_tex)
    if len(out) > PAK_MAX:
        raise ValueError(f"the pak is {len(out)} B, over PAK_MAX")
    return out, slot_bytes


def make_report(placed, order, slot_bytes, shared, sections, out, error):
    _guns, _widgets, _digits, tables, shared_tex, block_tex = sections
    return dict(
        widgets=len(placed),
        blocks=len(order),
        slot_bytes=slot_bytes,
        shared=f"{shared.width} x {shared.height}",
        vram=len(shared_tex) + SLOTS * slot_bytes,
        resident_all=len(shared_tex) + sum(len(t) for t in block_tex),
        tables=len(tables),
        pak_bytes=len(out),
        palette_error=round(error, 1),
    )


def check_gun_rows():
    """the pak's GUN table has one row per Halo 2 gun kind; src/hud_game.c expects GUN_ROWS"""
    if len(guns.GUNS) != GUN_ROWS:
        raise ValueError(f"{len(guns.GUNS)} Halo 2 guns, the pak holds {GUN_ROWS} GUN rows")


def build(mp, gun_keys):
    """-> (pak bytes, report, [shared page, blocks] as pictures) for the arena's guns"""
    check_gun_rows()
    pieces, tables = collect_pieces(mp, gun_keys)
    pairs = [raw for raw, _b, f in pieces if f["flags"] & FLAG_FUSED]
    palette, entries = backdrop_palette(pairs)
    digit_layers = digits()
    shared, blocks, order, placed = place_layers(pieces, entries, digit_layers)
    sections = (
        gun_table(placed, order, gun_keys),
        b"".join(widget_row(*p) for p in placed),
        digit_rows(shared, digit_layers),
        tables,
        shared.draw(),
        [blocks[gi].draw() for gi in order],
    )
    out, slot_bytes = pack_file(sections, shared, blocks, order, palette, len(placed))
    error = palette_error(pairs, entries)
    report = make_report(placed, order, slot_bytes, shared, sections, out, error)
    return out, report, [shared.picture] + [blocks[gi].picture for gi in order]


def arena_guns(arena):
    placed = guns.placed_paths(arena)
    return [g["key"] for g in guns.GUNS if g["weapon"] in placed]


def add_arenas(host: str, plan: bool = False):
    """h2guns_<arena>.pak for every Halo 2 arena of the host -> {arena: report}, None if none"""
    import h2map
    import mp_h2_assets
    if not mp_h2_assets.active(host):
        return None
    reports = {}
    for arena in guns.arenas_of(host):
        keys = arena_guns(arena)
        with h2map.H2Map(h2map.find_map(arena + ".map")) as mp:
            data, rep, _pages = build(mp, keys)
        if not plan:
            (ROOT / "assets_build" / host / f"h2guns_{arena}.pak").write_bytes(data)
        reports[arena] = rep
        print(f"h2_hud_guns {host}/{arena}: {len(keys)} guns, {rep['widgets']} widgets, "
              f"shared {rep['shared']}, {rep['blocks']} blocks, largest {rep['slot_bytes']} B; "
              f"VRAM {rep['vram']} B, pak {rep['pak_bytes']} B in RAM, "
              f"palette error {rep['palette_error']} / 255")
    return reports


def sheet(arena, dst):
    import h2map
    from PIL import Image
    with h2map.H2Map(h2map.find_map(arena + ".map")) as mp:
        _data, rep, pages = build(mp, arena_guns(arena))
    print(rep)
    tall = max(pg.shape[0] for pg in pages)
    wide = max(pg.shape[1] for pg in pages)
    pages = [np.pad(pg, ((0, tall - pg.shape[0]), (0, wide - pg.shape[1]))) for pg in pages]
    picture = Image.fromarray((np.hstack(pages) * LEVEL_TO_BYTE).astype(np.uint8))
    size = (wide * len(pages) * SHEET_ZOOM, tall * SHEET_ZOOM)
    picture.resize(size, Image.NEAREST).save(dst)


def main(argv):
    if not argv:
        sys.exit(__doc__)
    if "--bake-digits" in argv:
        bake_digits()
        return 0
    if "--sheet" in argv:
        i = argv.index("--sheet")
        sheet(argv[i + 1], argv[i + 2])
        return 0
    add_arenas(argv[argv.index("--map") + 1], "--plan" in argv)
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
