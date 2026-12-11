#!/usr/bin/env python3
"""The Halo 2 guns' HUD icons as one small texture of the match hosts (tools/assets/mp_h2_assets.py), for the gun icon of the ammo block.

Halo: DCE DEPARTURE (no OpenCE counterpart: Halo 2 data). Decided 2026-12-10: a Halo 2 map shows each Halo 2 gun's own icon, not the Halo CE pistol's.
The icons are cut from the Halo 2 HUD itself: each gun's backdrop bitmap (ui\\hud\\bitmaps\\new_hud\\backgrounds\\<gun>_bkd, 103 x 19 or 103 x 32 px, frame 0) holds
the box, its divider and the gun's silhouette in the right half; the silhouette is the blue channel there (the green is the box's fill, the outline sits at the edges).
The cut keeps that blue as the texel alpha and the texel colour white, so the HUD tints it as it tints its other sprites.

Texture: ICON_TAG, data index 0, 128 x 128 ARGB4444, twiddled, VQ, one level (about 6 KB); the guns are cells of 64 x 16 px in 2 columns, in icon_order(), each icon
centred in its cell at its native size (a Halo 2 icon is at most 55 x 15 px): cell i has its top left at ((i % 2) * 64, (i // 2) * 16) of the texture, so
u0 = (i % 2) / 2, v0 = (i // 2) / 8, and the cell is 0.5 wide and 0.125 high in u and v. Rows 6 and below are empty.
  python tools/assets/h2_gun_icons.py --map <host> [--plan]   adds the texture to assets_build/<host>/bitmaps.pak
  python tools/assets/h2_gun_icons.py --sheet <out.png>        writes the cells as a picture to look at"""
import sys
from pathlib import Path

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parent))

ROOT = Path(__file__).resolve().parents[2]
BS = chr(92)
ICON_TAG = 0x00F9FE00   # h2_weapon_model.BITMAP_TAG_BASE + 0xFE00; the arms' map is 0xFF00 (h2_arms.ARMS_BITMAP_TAG)
CELL_W, CELL_H, COLUMNS, SIDE = 64, 16, 2, 128
BACKDROP = {"covenant_carbine": "carbine", "energy_sword": "plasma_sword"}   # a gun whose backdrop bitmap has another name


def icon_order():
    """(gun key, backdrop bitmap name) in the order of mp_h2_guns.GUNS, which is src/weapon.h's order of the Halo 2 kinds: the cell of a kind is kind - WPN_CE_TYPES"""
    import mp_h2_guns
    return tuple((g["key"], BACKDROP.get(g["key"], g["key"])) for g in mp_h2_guns.GUNS)
DIVIDER_SEARCH = (30, 60)   # the column of the box's divider lies between these
BOX_ROWS = 18               # the box is rows 0..18 of a backdrop; a two line backdrop (103 x 32) holds the heat meter under it
PAD = 64                    # an Xbox linear bitmap's row pitch is a multiple of 64 bytes


def backdrop(mp, bitmap_name: str):
    """frame 0 of an a8r8g8b8 linear backdrop -> (h, w, 4) RGBA uint8"""
    import struct
    o = mp.tag_offset("bitm", bitmap_name)
    _n, bo = mp.block(o, 0x44)
    w, h = struct.unpack_from("<hh", mp.m, bo + 4)
    locator, = struct.unpack_from("<I", mp.m, bo + 0x1C)
    size, = struct.unpack_from("<I", mp.m, bo + 0x34)
    pitch = (w * 4 + PAD - 1) // PAD * PAD
    a = np.frombuffer(mp.raw(locator, size)[:pitch * h], np.uint8).reshape(h, pitch // 4, 4)[:, :w]
    return np.stack([a[..., 2], a[..., 1], a[..., 0], a[..., 3]], -1)


def icon_alpha(img):
    """the silhouette of the gun: the blue channel right of the divider, inside the outline -> (h, w) uint8, tight to its bounding box"""
    h, w, _ = img.shape
    blue = img[..., 2].astype(np.int32)
    # the divider: the column of the box's rows 1..13 whose blue is lit the most (the fill is green, no blue; the gun is not a full column tall)
    lit = (blue[1:14, DIVIDER_SEARCH[0]:DIVIDER_SEARCH[1]] > 100).sum(0)
    col = int(np.argmax(lit)) + DIVIDER_SEARCH[0]
    if lit.max() < 12:
        raise ValueError("no divider found")
    inner = np.zeros_like(blue)
    inner[1:BOX_ROWS - 1, col + 2:w - 5] = blue[1:BOX_ROWS - 1, col + 2:w - 5]   # inside the outline: right of the divider, under the top line, above the bottom line
    ys, xs = np.nonzero(inner > 24)
    if not len(ys):
        raise ValueError("no icon found")
    return np.clip(inner[ys.min():ys.max() + 1, xs.min():xs.max() + 1], 0, 255).astype(np.uint8), col


def sheet_image(mp):
    """the 128 x 128 RGBA texture and a report per gun"""
    from PIL import Image
    sheet = np.zeros((SIDE, SIDE, 4), np.uint8)
    sheet[..., :3] = 255
    report = {}
    for i, (name, bkd) in enumerate(icon_order()):
        a, col = icon_alpha(backdrop(mp, BS.join(["ui", "hud", "bitmaps", "new_hud", "backgrounds", bkd + "_bkd"])))
        h, w = a.shape
        if w > CELL_W or h > CELL_H:   # a wider silhouette than the cell is scaled down to fit it, its proportions kept
            f = min(CELL_W / w, CELL_H / h)
            a = np.asarray(Image.fromarray(a).resize((max(1, int(round(w * f))), max(1, int(round(h * f)))), Image.LANCZOS))
            h, w = a.shape
        x0, y0 = (i % COLUMNS) * CELL_W + (CELL_W - w) // 2, (i // COLUMNS) * CELL_H + (CELL_H - h) // 2
        sheet[y0:y0 + h, x0:x0 + w, 3] = a
        report[name] = dict(cell=i, size=[int(w), int(h)], divider_column=col)
    return Image.fromarray(sheet, "RGBA"), report


def bitmap_rows(mp):
    """bitmaps.pak rows of ICON_TAG: (data index 0, VQ entry fields ...), ARGB4444, one level"""
    import convert_bitmaps as cbm
    img, _report = sheet_image(mp)
    levels = [cbm.pack_pixels(np.asarray(img), cbm.FMT_4444)]
    blob = cbm.vq_encode(levels, cbm.FMT_4444, None, cbm.VQ_KMEANS_ITERS)
    return [(0, img.width, img.height, SIDE, 0, cbm.FMT_4444, cbm.F_TWIDDLE | cbm.F_VQ, 1, blob)]


def add_bitmaps(host: str, plan: bool = False):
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
    print(f"h2_gun_icons {host}: {len(icon_order())} icons, {len(rows[0][-1])} B texture; bitmaps.pak +{len(out) - len(data)} B")
    return dict(texture_bytes=len(rows[0][-1]), pak_growth=len(out) - len(data))


if __name__ == "__main__":
    if "--sheet" in sys.argv:
        import os
        from PIL import Image
        import h2_maps
        import h2bsp
        os.environ["DCE_H2_MAPS"] = os.pathsep.join([p for p in os.environ.get("DCE_H2_MAPS", "").split(os.pathsep) if p] + [str(h2_maps.MAPS)])
        img, rep = sheet_image(h2bsp.open_map("zanzibar.map"))
        px = np.asarray(img).copy()
        px[..., :3] = (40, 150, 255)   # the HUD's blue, as the block tints it
        bg = Image.new("RGBA", img.size, (40, 40, 48, 255))
        bg.alpha_composite(Image.fromarray(px, "RGBA"))
        bg.resize((img.width * 4, img.height * 4), Image.NEAREST).save(sys.argv[sys.argv.index("--sheet") + 1])
        for name, r in rep.items():
            print(name, r)
    else:
        host = sys.argv[sys.argv.index("--map") + 1]
        add_bitmaps(host, "--plan" in sys.argv)
