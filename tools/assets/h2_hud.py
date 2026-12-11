#!/usr/bin/env python3
r"""The Halo 2 HUD of a match host's Halo 2 arenas (F-H2-HUD-LATER): the pieces of ui\hud\masterchief, read off the arena's map, for src/hud_game.c.

Halo: DCE DEPARTURE (no OpenCE counterpart: Halo 2 data). Decided 2026-12-11: a Halo 2 arena shows the Halo 2 HUD in place of the Halo CE one, built in the order the
player sees most; this file holds the shield meter and the motion tracker. Master Chief frames only (frame 0 of each sequence; frame 1 is the Elite version, retail
0x22AE21; Elite players are PARKED).

What it writes, per host (tools/assets/mp_h2_assets.py calls add_bitmaps after the guns):
  - bitmaps.pak, tag TRACKER_TAG: the motion tracker in full colour (decided 2026-12-11), data index 0 sensor on, 1 sensor off; 128 x 128, 8 bits a texel paletted
    (FMT_PAL8: 256 ARGB8888 entries shared by both, so the soft glow keeps its 8 bit alpha; ARGB4444 and VQ banded it), the 83 x 83 picture at the top left.
    Premultiplied: rgb = A * TRACKER_A + B * TRACKER_B + G * TRACKER_G, alpha = A, drawn with src ONE, dst 1 - src alpha.
  - <host>/h2hud.pak: the widget table and a 4 bits a texel atlas, one 16 level layer per mask (decided 2026-12-11), drawn through the HUD's linear coverage palette
    (src/hud.c HUD_PAL_BANK) and tinted by the vertex colour. Layout (little endian, every table 4 byte aligned):
      header 20 B: "H2HD", u16 version, u16 widget count, u16 atlas width, u16 atlas height, u32 atlas offset (32 byte aligned), u32 atlas bytes
      widget 36 B: u8 kind (KIND_*), u8 source (0 atlas layer, 1 bitmaps.pak TRACKER_TAG), u16 data index (source 1);
                   u16 unit state YES mask, u16 NO mask (nhdt widget +0x08 / +0x10); i16 x, y offset from the anchor (+0x34, full screen); u8 anchor (+0x1C), u8, u16 pad;
                   u16 width, height (texels); u16 atlas x, y (source 0); u32 ARGB lit; u32 ARGB dim (the shield's unfilled part); u32 column table offset (0 none)
      column table: one u8 a texel column, the shield's grey at that column (the fill threshold: a column is lit while its grey <= shield * 255)
      atlas: twiddled 4 bit indices, low nibble first, a rectangle as squares of its height side by side (src/menu_sink_hud.c dossier_upload).

Where each value comes from:
  widget fields: the nhdt widget (docs/dce_notes in the Halo 2 notes, h2_hud_tags.md), anchors and the draw rule from retail 0x1396C7 and 0x22AFF1;
  colours: the shader combine is not decoded, so the mix is fitted to a Halo 2 recording (decided 2026-12-11): the tracker's alpha fills its disc with 0355A4 (the
  blue fill, picked over a mask-only fit), its blue mask adds 705645, its green mask 05090B (mean error 9 / 255); the full shield 34A0FF; the unfilled shield the same colour at alpha 0x37 (shader shield_test); the depleted shield
  mask red (shader widget_flash_red_pulse) at its alpha. A table entry, so a decoded combine later changes only this file.

The bake refuses a widget it cannot draw as read: any flag, effect, registration point, or an anchor other than bottom left.

  python tools/assets/h2_hud.py --map <host> [--plan]     adds the tracker to bitmaps.pak and writes h2hud.pak
  python tools/assets/h2_hud.py --sheet <out.png>         the atlas and the tracker as a picture to look at"""
import struct
import sys
from pathlib import Path

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parent))

ROOT = Path(__file__).resolve().parents[2]
BS = chr(92)
TRACKER_TAG = 0x00F9FC00   # h2_weapon_model.BITMAP_TAG_BASE + 0xFC00 (the body is 0xFD00, the gun icons 0xFE00, the arms 0xFF00); src/hud_game.c H2HUD_TRACKER_TAG
TRACKER_SIDE = 128
HUD_TAG = BS.join(["ui", "hud", "masterchief"])
SHIELD_BITMAP = BS.join(["ui", "hud", "bitmaps", "new_hud", "meters", "shield_meter"])
TRACKER_BITMAP = BS.join(["ui", "hud", "bitmaps", "new_hud", "backgrounds", "motion_sensor"])
WIDGET_SIZE, WIDGET_BLOCK = 0x64, 0x08
SPECIAL_SHIELD = 5
INPUT_DEPLETED = 0x16   # widget input: time on depleted shield
ANCHOR_BOTTOM_LEFT = 2
KIND_SHIELD, KIND_DEPLETED, KIND_TRACKER = 1, 2, 3
SOURCE_ATLAS, SOURCE_TEXTURE = 0, 1
TRACKER_A, TRACKER_B, TRACKER_G = 0x0355A4, 0x705645, 0x05090B   # fitted, see the file comment
SHIELD_ARGB, SHIELD_DIM_ARGB = 0xFF34A0FF, 0x3734A0FF
DEPLETED_ARGB = 0xFFFF0000
MAGIC, VERSION = b"H2HD", 1
HEADER, WIDGET = "<4sHHHHII", "<BBHHHhhBBHHHHHIII"
assert struct.calcsize(HEADER) == 20 and struct.calcsize(WIDGET) == 36


def read_widgets(mp):
    """the nhdt's bitmap widgets -> [dict]"""
    o = mp.tag_offset("nhdt", HUD_TAG)
    n, bo = mp.block(o, WIDGET_BLOCK)
    out = []
    for k in range(n):
        e = bo + WIDGET_SIZE * k
        datum, = struct.unpack_from("<I", mp.m, e + 0x24)
        anchor, flags = struct.unpack_from("<hH", mp.m, e + 0x1C)
        out.append(dict(index=k, inputs=bytes(mp.m[e + 4:e + 8]), yes=struct.unpack_from("<H", mp.m, e + 0x08)[0], no=struct.unpack_from("<H", mp.m, e + 0x10)[0],
                        anchor=anchor, flags=flags, bitmap=mp.ref_name(datum) if datum != 0xFFFFFFFF else None, sequence=mp.m[e + 0x30],
                        offset=struct.unpack_from("<hh", mp.m, e + 0x34), registration=struct.unpack_from("<ff", mp.m, e + 0x40),
                        effects=mp.block(e, 0x58)[0], special=struct.unpack_from("<h", mp.m, e + 0x60)[0]))
    return out


def picture(mp, name, sequence):
    """frame 0 of a sequence -> (h, w, 4) RGBA uint8"""
    import h2_scopes
    sequences, _ = mp.block(mp.tag_offset("bitm", name), 0x3C)
    if not sequences and sequence:
        raise ValueError(f"{name}: sequence {sequence} of a bitmap with no sequences")
    i = h2_scopes.sequence_bitmap(mp, name, sequence) if sequences else 0   # no sequence block: the one bitmap
    try:
        return h2_scopes.bitmap_alpha(mp, name, i)   # linear a8r8g8b8 (the tracker: 83 x 83, rows padded)
    except ValueError:
        return np.asarray(mp.bitmap(name, i))       # the shield: a8y8, swizzled


def check(w):
    where = f"{HUD_TAG} widget {w['index']} ({w['bitmap']} [{w['sequence']}])"
    if w["flags"] or w["effects"] or any(w["registration"]):
        raise ValueError(f"{where}: flags 0x{w['flags']:x}, {w['effects']} effects, registration {w['registration']}: not drawn by this file")
    if w["anchor"] != ANCHOR_BOTTOM_LEFT:
        raise ValueError(f"{where}: anchor {w['anchor']}, only bottom left (2) is drawn")


def levels16(a):
    return np.clip(np.rint(a.astype(np.float64) / 17.0), 0, 15).astype(np.uint8)


def spread(v):
    v = (v | v << 8) & 0x00FF00FF
    v = (v | v << 4) & 0x0F0F0F0F
    v = (v | v << 2) & 0x33333333
    return (v | v << 1) & 0x55555555


def twiddle4(idx):
    """(h, w) 4 bit indices, w >= h, both powers of two -> the twiddled bytes (src/menu_sink_hud.c dossier_upload)"""
    h, w = idx.shape
    out = bytearray(w * h // 2)
    ys, xs = np.mgrid[0:h, 0:w]
    xs, ys = xs.ravel().astype(np.uint32), ys.ravel().astype(np.uint32)
    pos = spread(xs % h) << 1 | spread(ys) | (xs // h) * h * h
    for p, n in zip(pos.tolist(), idx.ravel().tolist()):
        if n:
            out[p >> 1] |= n << 4 if p & 1 else n
    return bytes(out)


def tracker_rows(mp, sequences):
    """bitmaps.pak rows of TRACKER_TAG, one per sequence (data index = place in `sequences`), 8 bit paletted with ONE palette for all of them (each upload writes
    level.c's one 8 bit bank, TEX_PAL8_BANK, so whichever loaded last leaves the same entries) -> (rows, size (w, h), the pictures as drawn)"""
    import convert_bitmaps as cbm
    col = lambda v: np.array([(v >> 16) & 255, (v >> 8) & 255, v & 255], np.float64) / 255.0
    imgs, size = [], None
    for seq in sequences:
        px = picture(mp, TRACKER_BITMAP, seq).astype(np.float64) / 255.0
        h, w = px.shape[:2]
        if w > TRACKER_SIDE or h > TRACKER_SIDE:
            raise ValueError(f"{TRACKER_BITMAP} [{seq}]: {w} x {h} is over {TRACKER_SIDE}")
        size = size or (w, h)
        if (w, h) != size:
            raise ValueError(f"{TRACKER_BITMAP}: sequences differ in size")
        rgb = px[..., 3:4] * col(TRACKER_A) + px[..., 2:3] * col(TRACKER_B) + px[..., 1:2] * col(TRACKER_G)
        img = np.zeros((TRACKER_SIDE, TRACKER_SIDE, 4), np.uint8)
        img[:h, :w, :3] = np.clip(np.rint(rgb * 255), 0, 255)
        img[:h, :w, 3] = np.rint(px[..., 3] * 255)
        imgs.append(img)
    flat = np.concatenate([i.reshape(-1, 4) for i in imgs]).astype(np.float32)
    centers, _ = cbm.kmeans(flat, k=256, iters=cbm.PAL8_KMEANS_ITERS, seed=1)
    centers = np.clip(np.rint(np.asarray(centers, np.float32)), 0, 255)
    pal = np.zeros((256, 4), np.uint32)
    pal[:len(centers)] = centers.astype(np.uint32)
    argb = ((pal[:, 3] << 24) | (pal[:, 0] << 16) | (pal[:, 1] << 8) | pal[:, 2]).astype("<u4").tobytes()
    t, lin = cbm.twiddle_order(TRACKER_SIDE, TRACKER_SIDE)
    rows, shown = [], []
    for bi, img in enumerate(imgs):
        index = np.asarray(cbm.nearest(img.reshape(-1, 4).astype(np.float32), centers)).astype(np.uint8)
        tw = np.empty(index.size, np.uint8)
        tw[t] = index[lin]
        blob = argb + tw.tobytes()
        rows.append((bi, TRACKER_SIDE, TRACKER_SIDE, TRACKER_SIDE, 0, cbm.FMT_PAL8, cbm.F_TWIDDLE, 1, blob))
        shown.append(cbm.pal8_decode(blob, TRACKER_SIDE))
    return rows, size, shown


def build(mp):
    """-> (h2hud.pak bytes, bitmaps.pak rows of TRACKER_TAG, report)"""
    widgets = [w for w in read_widgets(mp) if w["bitmap"] in (SHIELD_BITMAP, TRACKER_BITMAP)]
    for w in widgets:
        check(w)
    tracker_seqs = sorted({w["sequence"] for w in widgets if w["bitmap"] == TRACKER_BITMAP})
    rows, (tw, th), _shown = tracker_rows(mp, tracker_seqs)
    layers, table = [], []   # layers: (h, w) 16 level alpha, placed in the atlas below
    for w in widgets:
        if w["bitmap"] == TRACKER_BITMAP:
            table.append(dict(w, kind=KIND_TRACKER, source=SOURCE_TEXTURE, data=tracker_seqs.index(w["sequence"]), size=(tw, th), argb=0xFFFFFFFF, dim=0, columns=None))
            continue
        px = picture(mp, SHIELD_BITMAP, w["sequence"])
        if w["special"] == SPECIAL_SHIELD:
            grey = px[..., 0].astype(np.int32)
            lit = px[..., 3] > 0
            cols = np.array([int(np.median(grey[:, c][lit[:, c]])) if lit[:, c].any() else 255 for c in range(px.shape[1])], np.uint8)
            spread_ = max((int(np.ptp(grey[:, c][lit[:, c]])) for c in range(px.shape[1]) if lit[:, c].any()), default=0)
            if spread_ > 2:
                raise ValueError(f"{SHIELD_BITMAP} [{w['sequence']}]: the fill threshold changes down a column ({spread_}); the column cut cannot draw it")
            kind, argb, dim = KIND_SHIELD, SHIELD_ARGB, SHIELD_DIM_ARGB
        elif w["inputs"][0] == INPUT_DEPLETED:
            kind, argb, dim, cols = KIND_DEPLETED, DEPLETED_ARGB, 0, None
        else:
            raise ValueError(f"{HUD_TAG} widget {w['index']}: a shield widget that is neither the meter nor the depleted mask")
        table.append(dict(w, kind=kind, source=SOURCE_ATLAS, data=0, size=(px.shape[1], px.shape[0]), argb=argb, dim=dim, columns=cols, layer=len(layers)))
        layers.append(levels16(px[..., 3]))
    # atlas: the layers stacked top to bottom, width the widest, both sides powers of two, width >= height (one twiddled square row)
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
    tex = twiddle4(atlas)
    # the file
    head = struct.calcsize(HEADER)
    widgets_at = head
    cols_at = widgets_at + struct.calcsize(WIDGET) * len(table)
    col_blob, col_off = bytearray(), {}
    for i, t in enumerate(table):
        if t["columns"] is not None:
            col_off[i] = cols_at + len(col_blob)
            col_blob += bytes(t["columns"]) + bytes(-len(t["columns"]) % 4)
    atlas_at = (cols_at + len(col_blob) + 31) // 32 * 32
    body = bytearray()
    for i, t in enumerate(table):
        ax, ay = places[t["layer"]] if t["source"] == SOURCE_ATLAS else (0, 0)
        body += struct.pack(WIDGET, t["kind"], t["source"], t["data"], t["yes"], t["no"], t["offset"][0], t["offset"][1], t["anchor"], 0, 0,
                            t["size"][0], t["size"][1], ax, ay, t["argb"], t["dim"], col_off.get(i, 0))
    out = struct.pack(HEADER, MAGIC, VERSION, len(table), aw, ah, atlas_at, len(tex)) + bytes(body) + bytes(col_blob)
    out += bytes(atlas_at - len(out)) + tex
    report = dict(widgets=len(table), atlas=f"{aw} x {ah}", atlas_vram=len(tex), tracker_vram=sum(len(r[-1]) - 1024 for r in rows), pak_bytes=len(out),
                  rows=[(t["index"], t["kind"], t["bitmap"].split(BS)[-1], t["sequence"], t["offset"]) for t in table])
    return out, rows, report


PAL0_FLAG = 16   # level.c TEX_F_PAL0: expanded to RGB565 at upload, no palette bank


def pal8_entries(archive: bytes, skip_tag: int):
    """the (tag, data index) of every 8 bit paletted entry of a bitmaps.pak (DCBM rows, convert_bitmaps.replace_tag_entries) that writes the 8 bit bank, `skip_tag` left out"""
    import convert_bitmaps as cbm
    count, = struct.unpack_from("<I", archive, 4)
    out = []
    for i in range(count):
        idx, _off, _size, _ow, _oh, _side, fmt, flags, _mips, bi, _height = struct.unpack_from("<IIIHHHBBBBH8x", archive, 8 + i * 32)
        if fmt == cbm.FMT_PAL8 and not (flags & PAL0_FLAG) and idx != skip_tag:
            out.append((idx, bi))
    return out


def add_bitmaps(host: str, plan: bool = False):
    """the tracker into assets_build/<host>/bitmaps.pak, the table and atlas to assets_build/<host>/h2hud.pak; None for a host without an active Halo 2 arena"""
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
    if others:   # each 8 bit upload writes the level's one 8 bit bank (level.c TEX_PAL8_BANK 3): a second owner would recolour the tracker or itself
        raise ValueError(f"{host}: bitmaps.pak holds other 8 bit paletted pictures (tag, data index) {others}; the tracker's palette bank would be shared")
    out = bytes(cbm.replace_tag_entries(old, TRACKER_TAG, rows))
    if not plan:
        pak.write_bytes(out)
        (ROOT / "assets_build" / host / "h2hud.pak").write_bytes(data)
    print(f"h2_hud {host}: {report['widgets']} widgets, atlas {report['atlas']} {report['atlas_vram']} B, tracker {report['tracker_vram']} B; "
          f"h2hud.pak {report['pak_bytes']} B, bitmaps.pak +{len(out) - len(old)} B")
    return report


def main(argv):
    if "--sheet" in argv:
        import os
        from PIL import Image
        import h2_maps
        import h2bsp
        os.environ["DCE_H2_MAPS"] = os.pathsep.join([p for p in os.environ.get("DCE_H2_MAPS", "").split(os.pathsep) if p] + [str(h2_maps.MAPS)])
        mp = h2bsp.open_map("zanzibar.map")
        data, rows, rep = build(mp)
        print(rep)
        _magic, _v, n, aw, ah, at, size = struct.unpack_from(HEADER, data)
        idx = np.zeros((ah, aw), np.uint8)
        ys, xs = np.mgrid[0:ah, 0:aw]
        pos = spread(xs.astype(np.uint32) % ah) << 1 | spread(ys.astype(np.uint32)) | (xs.astype(np.uint32) // ah) * ah * ah
        raw = np.frombuffer(data, np.uint8, size, at)
        idx = np.where(pos & 1, raw[pos >> 1] >> 4, raw[pos >> 1] & 15)
        Image.fromarray((idx * 17).astype(np.uint8)).resize((aw * 4, ah * 4), Image.NEAREST).save(argv[argv.index("--sheet") + 1])
        return 0
    host = argv[argv.index("--map") + 1]
    add_bitmaps(host, "--plan" in argv)
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
