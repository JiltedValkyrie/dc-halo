#!/usr/bin/env python3
r"""Bake the Halo 2 HUD (shield meter and motion tracker) of a host's Halo 2 arena.

Reads ui\hud\masterchief off the arena's map. Writes the tracker into bitmaps.pak and the
widget table plus atlas into <host>/h2hud.pak, both read by src/hud_game.c.
  python tools/assets/h2_hud.py --map <host> [--plan]
  python tools/assets/h2_hud.py --sheet <out.png>    (the atlas as a picture to look at)"""
# No OpenCE counterpart: Halo 2 data. Master Chief frames only: frame 0
# of each sequence; frame 1 is the Elite version (retail 0x22AE21).
#
# Widget fields come from the nhdt widget; anchors and the draw rule from retail 0x1396C7 and
# 0x22AFF1. The shader combine is not decoded, so the colours are fitted to a Halo 2 recording.
# The bake refuses a widget it cannot draw as read: any flag, effect, registration point, or
# an anchor other than bottom left.
import struct
import sys
from pathlib import Path

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parent))

ROOT = Path(__file__).resolve().parents[2]
BS = chr(92)

# The tracker in bitmaps.pak: data index 0 sensor on, 1 sensor off; 128 x 128, 8 bit paletted
# (256 ARGB8888 entries shared by both, so the soft glow keeps its 8 bit alpha), the picture
# at the top left. Premultiplied: rgb = A * TRACKER_A + B * TRACKER_B + G * TRACKER_G,
# alpha = A, drawn with src ONE, dst 1 - src alpha.
TRACKER_TAG = 0x00F9FC00   # h2_weapon_model.BITMAP_TAG_BASE + 0xFC00; src/hud_game.c
TRACKER_SIDE = 128
HUD_TAG = BS.join(["ui", "hud", "masterchief"])
SHIELD_BITMAP = BS.join(["ui", "hud", "bitmaps", "new_hud", "meters", "shield_meter"])
TRACKER_BITMAP = BS.join(["ui", "hud", "bitmaps", "new_hud", "backgrounds", "motion_sensor"])

# nhdt bitmap widget: block, entry size and field offsets.
WIDGET_BLOCK = 0x08
WIDGET_SIZE = 0x64
W_INPUTS = 0x04
W_YES = 0x08
W_NO = 0x10
W_ANCHOR = 0x1C
W_BITMAP = 0x24
W_SEQUENCE = 0x30
W_OFFSET = 0x34
W_REGISTRATION = 0x40
W_EFFECTS = 0x58
W_SPECIAL = 0x60
NO_DATUM = 0xFFFFFFFF
BITM_SEQUENCES = 0x3C   # bitm sequence block

SPECIAL_SHIELD = 5
INPUT_DEPLETED = 0x16   # widget input: time on depleted shield
ANCHOR_BOTTOM_LEFT = 2
KIND_SHIELD = 1
KIND_DEPLETED = 2
KIND_TRACKER = 3
SOURCE_ATLAS = 0
SOURCE_TEXTURE = 1

# Colours, fitted to a Halo 2 recording (mean error 9 / 255): the tracker's alpha fills its disc
# blue, its blue and green masks add the other two. The unfilled shield is the full colour at
# alpha 0x37; the depleted mask is red at its alpha.
TRACKER_A = 0x0355A4
TRACKER_B = 0x705645
TRACKER_G = 0x05090B
SHIELD_ARGB = 0xFF34A0FF
SHIELD_DIM_ARGB = 0x3734A0FF
DEPLETED_ARGB = 0xFFFF0000
TRACKER_ARGB = 0xFFFFFFFF
SHIELD_MAX_SPREAD = 2   # grey change allowed down one shield column

# h2hud.pak, little endian, every table 4 byte aligned:
#   header 20 B: "H2HD", u16 version, u16 widget count, u16 atlas width, height,
#                u32 atlas offset (32 byte aligned), u32 atlas bytes
#   widget 36 B: u8 kind, u8 source, u16 data index (source 1), u16 unit state YES mask,
#                u16 NO mask, i16 x, y offset from the anchor, u8 anchor, u8, u16 pad,
#                u16 width, height, u16 atlas x, y (source 0), u32 ARGB lit, u32 ARGB dim,
#                u32 column table offset (0 none)
#   column table: one u8 per texel column, the shield's grey there (lit while grey <= shield * 255)
#   atlas: twiddled 4 bit indices, low nibble first, squares of its height side by side
MAGIC = b"H2HD"
VERSION = 1
HEADER = "<4sHHHHII"
WIDGET = "<BBHHHhhBBHHHHHIII"
ATLAS_ALIGN = 32
assert struct.calcsize(HEADER) == 20 and struct.calcsize(WIDGET) == 36

# bitmaps.pak (DCBM): u32 count at 4, then 32 byte entries from 8.
PAK_COUNT_AT = 4
PAK_ENTRIES_AT = 8
PAK_ENTRY_SIZE = 32
PAK_ENTRY = "<IIIHHHBBBBH8x"
PAL0_FLAG = 16   # level.c TEX_F_PAL0: expanded to RGB565 at upload, no palette bank
PAL8_BYTES = 256 * 4


def u16_at(m, at):
    return struct.unpack_from("<H", m, at)[0]


def read_widget(mp, k, e):
    """one nhdt bitmap widget at map offset e -> dict"""
    datum, = struct.unpack_from("<I", mp.m, e + W_BITMAP)
    anchor, flags = struct.unpack_from("<hH", mp.m, e + W_ANCHOR)
    bitmap = mp.ref_name(datum) if datum != NO_DATUM else None
    return dict(
        index=k,
        inputs=bytes(mp.m[e + W_INPUTS:e + W_INPUTS + 4]),
        yes=u16_at(mp.m, e + W_YES),
        no=u16_at(mp.m, e + W_NO),
        anchor=anchor,
        flags=flags,
        bitmap=bitmap,
        sequence=mp.m[e + W_SEQUENCE],
        offset=struct.unpack_from("<hh", mp.m, e + W_OFFSET),
        registration=struct.unpack_from("<ff", mp.m, e + W_REGISTRATION),
        effects=mp.block(e, W_EFFECTS)[0],
        special=struct.unpack_from("<h", mp.m, e + W_SPECIAL)[0],
    )


def read_widgets(mp):
    """the nhdt's bitmap widgets -> [dict]"""
    o = mp.tag_offset("nhdt", HUD_TAG)
    n, bo = mp.block(o, WIDGET_BLOCK)
    return [read_widget(mp, k, bo + WIDGET_SIZE * k) for k in range(n)]


def picture(mp, name, sequence):
    """frame 0 of a sequence -> (h, w, 4) RGBA uint8"""
    import h2_scopes
    sequences, _ = mp.block(mp.tag_offset("bitm", name), BITM_SEQUENCES)
    if not sequences and sequence:
        raise ValueError(f"{name}: sequence {sequence} of a bitmap with no sequences")
    if sequences:
        i = h2_scopes.sequence_bitmap(mp, name, sequence)
    else:
        i = 0   # no sequence block: the one bitmap
    try:
        # linear a8r8g8b8 (the tracker: 83 x 83, rows padded)
        return h2_scopes.bitmap_alpha(mp, name, i)
    except ValueError:
        # the shield: a8y8, swizzled
        return np.asarray(mp.bitmap(name, i))


def check(w):
    where = f"{HUD_TAG} widget {w['index']} ({w['bitmap']} [{w['sequence']}])"
    if w["flags"] or w["effects"] or any(w["registration"]):
        raise ValueError(f"{where}: flags 0x{w['flags']:x}, {w['effects']} effects, "
                         f"registration {w['registration']}: not drawn by this file")
    if w["anchor"] != ANCHOR_BOTTOM_LEFT:
        raise ValueError(f"{where}: anchor {w['anchor']}, only bottom left (2) is drawn")


def levels16(a):
    return np.clip(np.rint(a.astype(np.float64) / 17.0), 0, 15).astype(np.uint8)


def spread(v):
    v = (v | v << 8) & 0x00FF00FF
    v = (v | v << 4) & 0x0F0F0F0F
    v = (v | v << 2) & 0x33333333
    return (v | v << 1) & 0x55555555


def twiddle_positions(xs, ys, h):
    """nibble positions of texels (xs, ys) uint32 in a twiddled atlas of height h"""
    return spread(xs % h) << 1 | spread(ys) | (xs // h) * h * h


def twiddle4(idx):
    """(h, w) 4 bit indices, w >= h, both powers of two -> the twiddled bytes
    (src/menu_sink_hud.c dossier_upload)"""
    h, w = idx.shape
    out = bytearray(w * h // 2)
    ys, xs = np.mgrid[0:h, 0:w]
    xs = xs.ravel().astype(np.uint32)
    ys = ys.ravel().astype(np.uint32)
    pos = twiddle_positions(xs, ys, h)
    for p, n in zip(pos.tolist(), idx.ravel().tolist()):
        if n:
            out[p >> 1] |= n << 4 if p & 1 else n
    return bytes(out)


def rgb_unit(v):
    """0xRRGGBB -> float64 [r, g, b] in 0..1"""
    return np.array([(v >> 16) & 255, (v >> 8) & 255, v & 255], np.float64) / 255.0


def tracker_picture(mp, seq):
    """one tracker sequence, colour mixed and premultiplied -> (128 x 128 RGBA uint8, (w, h))"""
    px = picture(mp, TRACKER_BITMAP, seq).astype(np.float64) / 255.0
    h, w = px.shape[:2]
    if w > TRACKER_SIDE or h > TRACKER_SIDE:
        raise ValueError(f"{TRACKER_BITMAP} [{seq}]: {w} x {h} is over {TRACKER_SIDE}")
    rgb = (px[..., 3:4] * rgb_unit(TRACKER_A)
           + px[..., 2:3] * rgb_unit(TRACKER_B)
           + px[..., 1:2] * rgb_unit(TRACKER_G))
    img = np.zeros((TRACKER_SIDE, TRACKER_SIDE, 4), np.uint8)
    img[:h, :w, :3] = np.clip(np.rint(rgb * 255), 0, 255)
    img[:h, :w, 3] = np.rint(px[..., 3] * 255)
    return img, (w, h)


def shared_palette(cbm, imgs):
    """one 256 colour palette for all pictures -> (centers, ARGB8888 palette bytes)"""
    flat = np.concatenate([i.reshape(-1, 4) for i in imgs]).astype(np.float32)
    centers, _ = cbm.kmeans(flat, k=256, iters=cbm.PAL8_KMEANS_ITERS, seed=1)
    centers = np.clip(np.rint(np.asarray(centers, np.float32)), 0, 255)
    pal = np.zeros((256, 4), np.uint32)
    pal[:len(centers)] = centers.astype(np.uint32)
    argb = (pal[:, 3] << 24) | (pal[:, 0] << 16) | (pal[:, 1] << 8) | pal[:, 2]
    return centers, argb.astype("<u4").tobytes()


def tracker_rows(mp, sequences):
    """bitmaps.pak rows of TRACKER_TAG, one per sequence (data index = place in `sequences`),
    8 bit paletted with ONE palette for all of them (each upload writes level.c's one 8 bit
    bank, TEX_PAL8_BANK, so whichever loaded last leaves the same entries)
    -> (rows, size (w, h), the pictures as drawn)"""
    import convert_bitmaps as cbm
    imgs = []
    size = None
    for seq in sequences:
        img, wh = tracker_picture(mp, seq)
        size = size or wh
        if wh != size:
            raise ValueError(f"{TRACKER_BITMAP}: sequences differ in size")
        imgs.append(img)
    centers, argb = shared_palette(cbm, imgs)
    t, lin = cbm.twiddle_order(TRACKER_SIDE, TRACKER_SIDE)
    rows = []
    shown = []
    for bi, img in enumerate(imgs):
        flat = img.reshape(-1, 4).astype(np.float32)
        index = np.asarray(cbm.nearest(flat, centers)).astype(np.uint8)
        tw = np.empty(index.size, np.uint8)
        tw[t] = index[lin]
        blob = argb + tw.tobytes()
        rows.append((bi, TRACKER_SIDE, TRACKER_SIDE, TRACKER_SIDE, 0,
                     cbm.FMT_PAL8, cbm.F_TWIDDLE, 1, blob))
        shown.append(cbm.pal8_decode(blob, TRACKER_SIDE))
    return rows, size, shown


def shield_columns(w, px):
    """the meter's fill threshold per column (u8 grey, 255 where nothing is lit)"""
    grey = px[..., 0].astype(np.int32)
    lit = px[..., 3] > 0
    width = px.shape[1]
    cols = np.array([int(np.median(grey[:, c][lit[:, c]])) if lit[:, c].any() else 255
                     for c in range(width)], np.uint8)
    spread_ = max((int(np.ptp(grey[:, c][lit[:, c]]))
                   for c in range(width) if lit[:, c].any()), default=0)
    if spread_ > SHIELD_MAX_SPREAD:
        raise ValueError(f"{SHIELD_BITMAP} [{w['sequence']}]: the fill threshold changes down "
                         f"a column ({spread_}); the column cut cannot draw it")
    return cols


def shield_entry(mp, w, layer):
    """a shield widget -> (table entry, its 16 level alpha layer)"""
    px = picture(mp, SHIELD_BITMAP, w["sequence"])
    if w["special"] == SPECIAL_SHIELD:
        cols = shield_columns(w, px)
        kind = KIND_SHIELD
        argb = SHIELD_ARGB
        dim = SHIELD_DIM_ARGB
    elif w["inputs"][0] == INPUT_DEPLETED:
        kind = KIND_DEPLETED
        argb = DEPLETED_ARGB
        dim = 0
        cols = None
    else:
        raise ValueError(f"{HUD_TAG} widget {w['index']}: a shield widget that is neither "
                         f"the meter nor the depleted mask")
    entry = dict(w, kind=kind, source=SOURCE_ATLAS, data=0, size=(px.shape[1], px.shape[0]),
                 argb=argb, dim=dim, columns=cols, layer=layer)
    return entry, levels16(px[..., 3])


def pack_atlas(layers):
    """the layers stacked top to bottom, width the widest, both sides powers of two,
    width >= height (one twiddled square row) -> (width, height, places [(x, y)], bytes)"""
    aw = 1 << (max(L.shape[1] for L in layers) - 1).bit_length()
    used = sum(L.shape[0] for L in layers)
    ah = 1 << (used - 1).bit_length()
    if ah > aw:
        raise ValueError(f"atlas {aw} x {ah}: taller than wide")
    atlas = np.zeros((ah, aw), np.uint8)
    y = 0
    places = []
    for L in layers:
        atlas[y:y + L.shape[0], :L.shape[1]] = L
        places.append((0, y))
        y += L.shape[0]
    return aw, ah, places, twiddle4(atlas)


def pack_file(table, places, aw, ah, tex):
    """header, widgets, column tables and atlas -> h2hud.pak bytes"""
    head = struct.calcsize(HEADER)
    widgets_at = head
    cols_at = widgets_at + struct.calcsize(WIDGET) * len(table)
    col_blob = bytearray()
    col_off = {}
    for i, t in enumerate(table):
        if t["columns"] is not None:
            col_off[i] = cols_at + len(col_blob)
            col_blob += bytes(t["columns"]) + bytes(-len(t["columns"]) % 4)
    atlas_at = (cols_at + len(col_blob) + ATLAS_ALIGN - 1) // ATLAS_ALIGN * ATLAS_ALIGN
    body = bytearray()
    for i, t in enumerate(table):
        if t["source"] == SOURCE_ATLAS:
            ax, ay = places[t["layer"]]
        else:
            ax, ay = (0, 0)
        body += struct.pack(WIDGET, t["kind"], t["source"], t["data"], t["yes"], t["no"],
                            t["offset"][0], t["offset"][1], t["anchor"], 0, 0,
                            t["size"][0], t["size"][1], ax, ay,
                            t["argb"], t["dim"], col_off.get(i, 0))
    header = struct.pack(HEADER, MAGIC, VERSION, len(table), aw, ah, atlas_at, len(tex))
    out = header + bytes(body) + bytes(col_blob)
    out += bytes(atlas_at - len(out)) + tex
    return out


def build(mp):
    """-> (h2hud.pak bytes, bitmaps.pak rows of TRACKER_TAG, report)"""
    widgets = [w for w in read_widgets(mp) if w["bitmap"] in (SHIELD_BITMAP, TRACKER_BITMAP)]
    for w in widgets:
        check(w)
    tracker_seqs = sorted({w["sequence"] for w in widgets if w["bitmap"] == TRACKER_BITMAP})
    rows, (tw, th), _shown = tracker_rows(mp, tracker_seqs)
    layers = []   # (h, w) 16 level alpha, placed in the atlas
    table = []
    for w in widgets:
        if w["bitmap"] == TRACKER_BITMAP:
            table.append(dict(w, kind=KIND_TRACKER, source=SOURCE_TEXTURE,
                              data=tracker_seqs.index(w["sequence"]), size=(tw, th),
                              argb=TRACKER_ARGB, dim=0, columns=None))
            continue
        entry, layer = shield_entry(mp, w, len(layers))
        table.append(entry)
        layers.append(layer)
    aw, ah, places, tex = pack_atlas(layers)
    out = pack_file(table, places, aw, ah, tex)
    report = dict(
        widgets=len(table),
        atlas=f"{aw} x {ah}",
        atlas_vram=len(tex),
        tracker_vram=sum(len(r[-1]) - PAL8_BYTES for r in rows),
        pak_bytes=len(out),
        rows=[(t["index"], t["kind"], t["bitmap"].split(BS)[-1], t["sequence"], t["offset"])
              for t in table],
    )
    return out, rows, report


def pal8_entries(archive: bytes, skip_tag: int):
    """the (tag, data index) of every 8 bit paletted entry of a bitmaps.pak that writes
    the 8 bit bank (convert_bitmaps.replace_tag_entries rows), `skip_tag` left out"""
    import convert_bitmaps as cbm
    count, = struct.unpack_from("<I", archive, PAK_COUNT_AT)
    out = []
    for i in range(count):
        entry = struct.unpack_from(PAK_ENTRY, archive, PAK_ENTRIES_AT + i * PAK_ENTRY_SIZE)
        idx, _off, _size, _ow, _oh, _side, fmt, flags, _mips, bi, _height = entry
        if fmt == cbm.FMT_PAL8 and not (flags & PAL0_FLAG) and idx != skip_tag:
            out.append((idx, bi))
    return out


def add_bitmaps(host: str, plan: bool = False):
    """the tracker into assets_build/<host>/bitmaps.pak, the table and atlas to
    assets_build/<host>/h2hud.pak; None for a host without an active Halo 2 arena"""
    import h2_arms
    import h2map
    import convert_bitmaps as cbm
    path = h2_arms._arena_map(host)
    if not path:
        return None
    with h2map.H2Map(path) as mp:
        data, rows, report = build(mp)
    pak = ROOT / "assets_build" / host / "bitmaps.pak"
    old = pak.read_bytes()
    others = pal8_entries(old, TRACKER_TAG)
    if others:
        # each 8 bit upload writes the level's one 8 bit bank (level.c TEX_PAL8_BANK 3):
        # a second owner would recolour the tracker or itself
        raise ValueError(f"{host}: bitmaps.pak holds other 8 bit paletted pictures "
                         f"(tag, data index) {others}; the tracker's palette bank would be shared")
    out = bytes(cbm.replace_tag_entries(old, TRACKER_TAG, rows))
    if not plan:
        pak.write_bytes(out)
        (ROOT / "assets_build" / host / "h2hud.pak").write_bytes(data)
    print(f"h2_hud {host}: {report['widgets']} widgets, atlas {report['atlas']} "
          f"{report['atlas_vram']} B, tracker {report['tracker_vram']} B; "
          f"h2hud.pak {report['pak_bytes']} B, bitmaps.pak +{len(out) - len(old)} B")
    return report


def write_sheet(out_png):
    """bake Zanzibar's HUD in memory and save its atlas, 4x enlarged, as a PNG"""
    import os
    from PIL import Image
    import h2_maps
    import h2bsp
    dirs = [p for p in os.environ.get("DCE_H2_MAPS", "").split(os.pathsep) if p]
    os.environ["DCE_H2_MAPS"] = os.pathsep.join(dirs + [str(h2_maps.MAPS)])
    mp = h2bsp.open_map("zanzibar.map")
    data, rows, rep = build(mp)
    print(rep)
    _magic, _v, n, aw, ah, at, size = struct.unpack_from(HEADER, data)
    ys, xs = np.mgrid[0:ah, 0:aw]
    pos = twiddle_positions(xs.astype(np.uint32), ys.astype(np.uint32), ah)
    raw = np.frombuffer(data, np.uint8, size, at)
    idx = np.where(pos & 1, raw[pos >> 1] >> 4, raw[pos >> 1] & 15)
    sheet = Image.fromarray((idx * 17).astype(np.uint8))
    sheet.resize((aw * 4, ah * 4), Image.NEAREST).save(out_png)


def main(argv):
    if "--sheet" in argv:
        write_sheet(argv[argv.index("--sheet") + 1])
        return 0
    host = argv[argv.index("--map") + 1]
    add_bitmaps(host, "--plan" in argv)
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
