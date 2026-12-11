#!/usr/bin/env python3
"""Halo 2 guns' HUD icons as one 128 x 128 texture for the multiplayer match hosts.

Each icon is cut from the gun's Halo 2 HUD backdrop bitmap and stored as white texels whose
alpha is the gun's silhouette, so the HUD tints it. No OpenCE counterpart: Halo 2 data.
  python tools/assets/h2_gun_icons.py --map <host> [--plan]   add it to <host>/bitmaps.pak
  python tools/assets/h2_gun_icons.py --sheet <out.png>       write the cells as a picture
"""
import sys
from pathlib import Path

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parent))

ROOT = Path(__file__).resolve().parents[2]
BS = chr(92)

# Texture: data index 0, 128 x 128 ARGB4444, twiddled, VQ, one level (about 6 KB).
# Gun i sits centred in a 64 x 16 px cell, 2 cells per row, cell top left at
# ((i % 2) * 64, (i // 2) * 16): u0 = (i % 2) / 2, v0 = (i // 2) / 8.
ICON_TAG = 0x00F9FE00   # h2_weapon_model.BITMAP_TAG_BASE + 0xFE00 (the arms use 0xFF00)
CELL_W, CELL_H, COLUMNS, SIDE = 64, 16, 2, 128

# Guns whose backdrop bitmap has another name than the gun key.
BACKDROP = {"covenant_carbine": "carbine", "energy_sword": "plasma_sword"}
BACKDROP_DIR = ("ui", "hud", "bitmaps", "new_hud", "backgrounds")

# A backdrop (103 x 19 or 103 x 32 px) holds a box, its divider and the gun in the right half.
DIVIDER_SEARCH = (30, 60)   # the divider column lies between these
DIVIDER_ROWS = (1, 14)      # rows scanned for the divider
DIVIDER_LIT = 100           # blue above this counts as lit
DIVIDER_MIN_LIT = 12        # a divider has at least this many lit rows
BOX_ROWS = 18               # the box is rows 0..18; a 32 px backdrop has a heat meter below
INNER_LEFT = 2              # first icon column right of the divider
INNER_RIGHT = 5             # columns of outline at the right edge
ICON_THRESHOLD = 24         # blue above this is part of the icon's bounding box

# Bitmap tag layout (Xbox linear a8r8g8b8 bitmaps).
BITMAP_DATA_BLOCK = 0x44    # bitm field: the bitmap data block
DATA_SIZE_OFS = 4           # width, height as two int16
DATA_LOCATOR_OFS = 0x1C     # raw data locator
DATA_BYTES_OFS = 0x34       # raw data size
PAD = 64                    # row pitch is a multiple of 64 bytes

HUD_BLUE = (40, 150, 255)          # the HUD's tint, for the --sheet picture
SHEET_BACKGROUND = (40, 40, 48, 255)
SHEET_ZOOM = 4


def icon_order():
    """(gun key, backdrop name) in mp_h2_guns.GUNS order, which is src/weapon.h's Halo 2 kinds.

    The cell of a kind is kind - WPN_CE_TYPES.
    """
    import mp_h2_guns
    return tuple((g["key"], BACKDROP.get(g["key"], g["key"])) for g in mp_h2_guns.GUNS)


def backdrop(mp, bitmap_name: str):
    """Frame 0 of an a8r8g8b8 linear backdrop -> (h, w, 4) RGBA uint8."""
    import struct
    o = mp.tag_offset("bitm", bitmap_name)
    _n, bo = mp.block(o, BITMAP_DATA_BLOCK)
    w, h = struct.unpack_from("<hh", mp.m, bo + DATA_SIZE_OFS)
    locator, = struct.unpack_from("<I", mp.m, bo + DATA_LOCATOR_OFS)
    size, = struct.unpack_from("<I", mp.m, bo + DATA_BYTES_OFS)
    pitch = (w * 4 + PAD - 1) // PAD * PAD
    raw = mp.raw(locator, size)[:pitch * h]
    a = np.frombuffer(raw, np.uint8).reshape(h, pitch // 4, 4)[:, :w]
    return np.stack([a[..., 2], a[..., 1], a[..., 0], a[..., 3]], -1)


def divider_column(blue):
    """The box's divider: the column whose blue is lit in the most rows.

    The box fill is green (no blue) and the gun is never a full column tall.
    """
    lo, hi = DIVIDER_SEARCH
    lit = (blue[DIVIDER_ROWS[0]:DIVIDER_ROWS[1], lo:hi] > DIVIDER_LIT).sum(0)
    col = int(np.argmax(lit)) + lo
    if lit.max() < DIVIDER_MIN_LIT:
        raise ValueError("no divider found")
    return col


def icon_alpha(img):
    """The gun's silhouette: blue right of the divider, inside the outline.

    Returns ((h, w) uint8 cropped to its bounding box, divider column).
    """
    h, w, _ = img.shape
    blue = img[..., 2].astype(np.int32)
    col = divider_column(blue)
    # Inside the outline: right of the divider, under the top line, above the bottom line.
    inner = np.zeros_like(blue)
    rows = slice(1, BOX_ROWS - 1)
    cols = slice(col + INNER_LEFT, w - INNER_RIGHT)
    inner[rows, cols] = blue[rows, cols]
    ys, xs = np.nonzero(inner > ICON_THRESHOLD)
    if not len(ys):
        raise ValueError("no icon found")
    crop = inner[ys.min():ys.max() + 1, xs.min():xs.max() + 1]
    return np.clip(crop, 0, 255).astype(np.uint8), col


def fit_to_cell(a):
    """Scale a silhouette larger than a cell down to fit it, keeping its proportions."""
    from PIL import Image
    h, w = a.shape
    if w <= CELL_W and h <= CELL_H:
        return a
    f = min(CELL_W / w, CELL_H / h)
    size = (max(1, int(round(w * f))), max(1, int(round(h * f))))
    return np.asarray(Image.fromarray(a).resize(size, Image.LANCZOS))


def sheet_image(mp):
    """The 128 x 128 RGBA texture and a report per gun."""
    from PIL import Image
    sheet = np.zeros((SIDE, SIDE, 4), np.uint8)
    sheet[..., :3] = 255
    report = {}
    for i, (name, bkd) in enumerate(icon_order()):
        bitmap_name = BS.join(list(BACKDROP_DIR) + [bkd + "_bkd"])
        a, col = icon_alpha(backdrop(mp, bitmap_name))
        a = fit_to_cell(a)
        h, w = a.shape
        x0 = (i % COLUMNS) * CELL_W + (CELL_W - w) // 2
        y0 = (i // COLUMNS) * CELL_H + (CELL_H - h) // 2
        sheet[y0:y0 + h, x0:x0 + w, 3] = a
        report[name] = dict(cell=i, size=[int(w), int(h)], divider_column=col)
    return Image.fromarray(sheet, "RGBA"), report


def bitmap_rows(mp):
    """bitmaps.pak rows of ICON_TAG: (data index 0, VQ entry fields ...), ARGB4444, one level."""
    import convert_bitmaps as cbm
    img, _report = sheet_image(mp)
    levels = [cbm.pack_pixels(np.asarray(img), cbm.FMT_4444)]
    blob = cbm.vq_encode(levels, cbm.FMT_4444, None, cbm.VQ_KMEANS_ITERS)
    flags = cbm.F_TWIDDLE | cbm.F_VQ
    return [(0, img.width, img.height, SIDE, 0, cbm.FMT_4444, flags, 1, blob)]


def add_bitmaps(host: str, plan: bool = False):
    """Put the icon texture into assets_build/<host>/bitmaps.pak (plan: report only)."""
    import h2_arms
    import h2map
    import convert_bitmaps as cbm
    path = h2_arms._arena_map(host)
    if not path:
        return None
    pak = ROOT / "assets_build" / host / "bitmaps.pak"
    data = pak.read_bytes()
    rows = bitmap_rows(h2map.H2Map(path))
    out = bytes(cbm.replace_tag_entries(data, ICON_TAG, rows))
    if not plan:
        pak.write_bytes(out)
    texture_bytes = len(rows[0][-1])
    growth = len(out) - len(data)
    print(f"h2_gun_icons {host}: {len(icon_order())} icons, {texture_bytes} B texture; "
          f"bitmaps.pak +{growth} B")
    return dict(texture_bytes=texture_bytes, pak_growth=growth)


def write_sheet(out_path: str):
    """Write the cells, tinted HUD blue and zoomed, as a picture; print the per-gun report."""
    import os
    from PIL import Image
    import h2_maps
    import h2bsp
    dirs = [p for p in os.environ.get("DCE_H2_MAPS", "").split(os.pathsep) if p]
    os.environ["DCE_H2_MAPS"] = os.pathsep.join(dirs + [str(h2_maps.MAPS)])
    img, rep = sheet_image(h2bsp.open_map("zanzibar.map"))
    px = np.asarray(img).copy()
    px[..., :3] = HUD_BLUE
    bg = Image.new("RGBA", img.size, SHEET_BACKGROUND)
    bg.alpha_composite(Image.fromarray(px, "RGBA"))
    zoomed = (img.width * SHEET_ZOOM, img.height * SHEET_ZOOM)
    bg.resize(zoomed, Image.NEAREST).save(out_path)
    for name, r in rep.items():
        print(name, r)


if __name__ == "__main__":
    if "--sheet" in sys.argv:
        write_sheet(sys.argv[sys.argv.index("--sheet") + 1])
    else:
        host = sys.argv[sys.argv.index("--map") + 1]
        add_bitmaps(host, "--plan" in sys.argv)
