#!/usr/bin/env python3
"""XFAR cross-quads (the far-far prop tier, her ruling 2026-10-27; Halo: DCE DEPARTURE on looks only, docs/PERF_NOTES.md "Far-far props").

  python tools/assets/xfar.py --map a30 [--preview] [--no-rock-cards] [--no-cards]    (--no-rock-cards / --no-cards: build_map.py passes them for the MULTIPLAYER maps only, her 2026-11-04 orders: no rock cross-quads, then none at all: cross_quads.pak is written empty)

A far_scenery tree past OBJECT DISTANCE is drawn out to 50 wu as a cross-quad: two crossed quads (4 triangles, one in the model's XZ plane, one in its YZ plane) over a 128 x 128 atlas
(front | side, 64 x 128 texels each), 1-bit alpha, ARGB1555 VQ twiddled with mips (7.5 KB of VRAM per tree type).  The views are rendered from the tree's own mesh in models.pak (the
bake_impostors.py renderer: orthographic, z-buffered, the same texture and lighting term), so the card is the tree the map draws, not a stand-in.  Which models: a prop model (convert_models.py
prop_lod in models.json) that is a tree, plant or rock (has_card), whatever its triangle count (her approval 2026-10-29).

Output: assets_build/<map>/cross_quads.pak  'DCXP' | count | count x {tag u32, offset u32, size u32} | blobs (32 byte aligned), always written (a stale pak never outlives a build); cross_quads.json.
'DCXC' blob (little endian, 64 byte header, the texture at tex_offset):
   0 'DCXC' | 4 u16 version 1 | 6 u16 flags 0 | 8 u16 w 128 | 10 u16 h 128 | 12 u16 pvr_fmt (convert_bitmaps FMT_1555) | 14 u16 tex_flags (F_TWIDDLE | F_VQ | F_MIPS, the DCIM texture encoding)
  16 u16 mips | 18 u16 pad | 20 f32 half_width | 24 f32 height | 28 f32 base_z | 32 f32 cx | 36 f32 cy | 40 f32 radius | 44 u32 tex_offset (64) | 48 u32 tex_bytes | 52..63 zero
  Both quads are centred on (cx, cy) in model space, bottom at z = base_z (the lowest drawn vertex), top at base_z + height, width 2 * half_width (half_width = height / 4: the 64 x 128 cell).
  FRONT: the XZ plane, x from cx - hw to cx + hw, atlas u 0..0.5.  SIDE: the YZ plane, y from cy - hw to cy + hw, atlas u 0.5..1.  Image row 0 is the top of a quad.
"""
import json
import struct
import sys
import zlib
from pathlib import Path

import numpy as np
from PIL import Image

sys.path.insert(0, str(Path(__file__).resolve().parent))
import bake_impostors as bi  # noqa: E402
import convert_bitmaps as cbm  # noqa: E402
import halotags as ht  # noqa: E402

XFAR_MIN_TRIS = 0        # every tree, plant and rock gets a cross-quad (her approval 2026-10-29; was 150: stumps, shrubs and Halo boulders kept their mesh)
CELL_W, CELL_H = 64, 128
ATLAS = 128
HI = 512                 # the render's square side; the card's 1:2 cell is its middle half
GUTTER = 0.02            # margin around the tree, as a share of the card height
MAGIC = b"DCXC"
HEADER = struct.Struct("<4sHHHHHHHHH6fII")   # padded to 64 below
PAK_NAME = "cross_quads.pak"
FRONT = (np.array([0.0, -1.0, 0.0]), np.array([1.0, 0.0, 0.0]), np.array([0.0, 0.0, 1.0]))   # (towards the camera, screen right, screen up) as bake_impostors.views()
SIDE = (np.array([1.0, 0.0, 0.0]), np.array([0.0, 1.0, 0.0]), np.array([0.0, 0.0, 1.0]))


def is_tree(path):
    return "\\trees\\" in path or path.rsplit("\\", 1)[-1].startswith("tree")


def is_plant(path):
    """Foliage props: scenery\\plants\\* (c10 fern, d20 plant_yellow*), the c10_*plant* scenery, shrubs, bushes and the b40 / c40 snow bushes."""
    tail = path.rsplit("\\", 1)[-1]
    return ("\\plants\\" in path or "\\shrubs\\" in path or "\\bushes\\" in path or (tail.startswith("c10_") and "plant" in tail)
            or ("snowbush" in tail))


def is_rock(path):
    """Boulders and rocks (scenery\\rocks\\*, the a50 / d20 level rocks); not the cutscene pebbles or the burning rubble (an effect, not a far prop)."""
    tail = path.rsplit("\\", 1)[-1]
    return ("\\rocks\\" in path or "boulder" in tail or tail.startswith("rock_") or tail.endswith("_rock_large")) and "cutscene" not in path and "smoldering" not in tail


def has_card(path):
    """Every tree, plant and rock gets a cross-quad, whatever its triangle count (her approval 2026-10-29 of the textured preview of all 61 models of the
    ten maps). A rock with a models_x.pak far mesh (her hand low-poly rock, a QEM shard) keeps that mesh: level.c xfar_load_cross_quads skips a model with m->xfar."""
    return is_tree(path) or is_plant(path) or is_rock(path)


def shrink(img, w, h):
    """Premultiplied BOX shrink (keeps the edge colour), 1-bit alpha (xcross4_pack.half in the design report)."""
    a = np.asarray(img.convert("RGBA")).astype(np.float64) / 255.0
    pm = a.copy()
    pm[..., :3] *= pm[..., 3:4]
    s = np.asarray(Image.fromarray((pm * 255).round().astype(np.uint8), "RGBA").resize((w, h), Image.BOX)).astype(np.float64) / 255.0
    al = s[..., 3:4]
    rgb = np.where(al > 0, s[..., :3] / np.maximum(al, 1e-6), 0)
    out = np.zeros((h, w, 4), np.uint8)
    out[..., :3] = (rgb.clip(0, 1) * 255).round()
    out[..., 3] = np.where(al[..., 0] >= 0.5, 255, 0)
    return out


def bake_card(model, textures):
    """-> (blob, atlas image, info) or None when the tree has no textured surface."""
    used = np.unique(np.concatenate([idx.reshape(-1) for _, idx in bi.drawn_pieces(model, textures)] or [np.zeros(0, np.int64)]))
    if not len(used):
        return None
    pts = model["p"][used]
    lo, hi = pts.min(0), pts.max(0)
    centre = (lo + hi) / 2
    width = max(hi[0] - lo[0], hi[1] - lo[1])
    height = max(hi[2] - lo[2], 2.0 * width) * (1.0 + 2 * GUTTER)   # the 1:2 cell holds the tree whichever way it is wider than tall / 2
    base_z = float(lo[2]) - GUTTER * height
    mid = np.array([centre[0], centre[1], base_z + height / 2])
    half = height / 2
    cells = []
    for view in (FRONT, SIDE):
        sq = bi.render_view(model, textures, view, HI, mid, half)   # HI x HI, the card's height across; its middle half is the 1:2 cell
        crop = sq[:, HI // 4: HI - HI // 4]
        cells.append(shrink(Image.fromarray(crop, "RGBA"), CELL_W, CELL_H))
    atlas = np.zeros((ATLAS, ATLAS, 4), np.uint8)
    atlas[:, :CELL_W] = cells[0]
    atlas[:, CELL_W:] = cells[1]
    atlas = bi.bleed(atlas)
    image = Image.fromarray(atlas, "RGBA")
    levels = cbm.mip_chain(image, ATLAS)
    texture = cbm.vq_encode([cbm.pack_pixels(np.asarray(lv), cbm.FMT_1555) for lv in levels], cbm.FMT_1555)
    flags = cbm.F_TWIDDLE | cbm.F_VQ | cbm.F_MIPS
    head = struct.pack("<4sHHHHHHHHH", MAGIC, 1, 0, ATLAS, ATLAS, cbm.FMT_1555, flags, len(levels), 0, 0)[:20]
    head += struct.pack("<6f", height / 4, height, base_z, float(centre[0]), float(centre[1]), float(model["radius"]))
    head += struct.pack("<II", 64, len(texture))
    head += b"\0" * (64 - len(head))
    info = dict(half_width=round(height / 4, 3), height=round(height, 3), base_z=round(base_z, 3), cx=round(float(centre[0]), 3), cy=round(float(centre[1]), 3),
                tree_width=round(float(width), 3), tree_height=round(float(hi[2] - lo[2]), 3), texture_bytes=len(texture), bytes=64 + len(texture))
    return head + texture, image, info


def read_card(blob):
    """The Python mirror of the runtime reader: -> dict of the header fields and the texture bytes."""
    if blob[:4] != MAGIC:
        raise ValueError("not a DCXC card")
    ver, flags, w, h, fmt, tflags, mips, _pad = struct.unpack_from("<8H", blob, 4)[:8]
    hw, height, base_z, cx, cy, radius = struct.unpack_from("<6f", blob, 20)
    off, size = struct.unpack_from("<II", blob, 44)
    if ver != 1 or off != 64 or off + size > len(blob):
        raise ValueError("bad DCXC card")
    return dict(w=w, h=h, fmt=fmt, tex_flags=tflags, mips=mips, half_width=hw, height=height, base_z=base_z, cx=cx, cy=cy, radius=radius, texture=blob[off:off + size])


def pack(rows):
    """[(tag, blob)] -> a DCXP archive."""
    rows = sorted(rows)
    hdr = (8 + 12 * len(rows) + 31) & ~31
    body = bytearray()
    index = bytearray(b"DCXP" + struct.pack("<I", len(rows)))
    for tag, blob in rows:
        body += b"\0" * (-len(body) % 32)
        index += struct.pack("<III", tag, hdr + len(body), len(blob))
        body += blob
    return bytes(index + b"\0" * (hdr - len(index)) + body)


def read_pak(data):
    if data[:4] != b"DCXP":
        raise ValueError("not an XFAR card pak")
    return [(t, data[o:o + s]) for t, o, s in (struct.unpack_from("<III", data, 8 + 12 * i) for i in range(struct.unpack_from("<I", data, 4)[0]))]


def trees_of(models_json, rocks=True, cards=True):
    """[(tag, path, near_tris)]: the prop models of models.json that get a card. rocks=False (--no-rock-cards, the MULTIPLAYER maps): no rock card, a rock's far form
    is its models_x.pak hand cut (convert_models.py, import/3d/<map>/scenery/<name>/<name>_xfar.obj) or nothing (it fades at OBJECT DISTANCE)."""
    if not cards:   # --no-cards (the MULTIPLAYER maps): a far tree / plant is the models_x.pak cut or its own mesh (convert_models.xfar_mp_tree)
        return []
    return [(i["tag"], i["name"], i["prop_lod"]["near_tris"]) for i in models_json
            if "prop_lod" in i and has_card(i["name"]) and (rocks or not is_rock(i["name"])) and i["prop_lod"]["near_tris"] >= XFAR_MIN_TRIS]


def main(argv):
    name = argv[argv.index("--map") + 1] if "--map" in argv else "a10"
    out = ht.ROOT / "assets_build" / name
    rows, infos = [], []
    models = json.loads((out / "models.json").read_text(encoding="utf-8"))
    todo = trees_of(models, "--no-rock-cards" not in argv, "--no-cards" not in argv)
    if todo:
        data = (out / "models.pak").read_bytes()
        table = {struct.unpack_from("<I", data, 8 + 12 * i)[0]: struct.unpack_from("<II", data, 12 + 12 * i) for i in range(struct.unpack_from("<I", data, 4)[0])}
        m = ht.load_map(name)
        tint = cbm.tint_table(m)
        for tag, path, tris in todo:
            off, size = table[tag]
            model = bi.parse_dcmd(data[off:off + size])
            baked = bake_card(model, bi.load_textures(m, model, tint))
            if baked is None:
                infos.append({"tag": tag, "name": path, "skipped": "no textured surface"})
                continue
            blob, image, info = baked
            if "--preview" in argv:
                (out / "preview").mkdir(exist_ok=True)
                image.save(out / "preview" / f"xfar_{tag:04d}_{path.rsplit(chr(92), 1)[-1]}.png")
            rows.append((tag, blob))
            infos.append(dict(tag=tag, name=path, near_tris=tris, model_crc=zlib.crc32(data[off:off + size]), **info))
            print(f"  xfar card {path[-44:]:44} {tris:4} tris -> 4, {info['bytes'] / 1024:5.1f} KB (height {info['height']} wu, width {info['tree_width']})")
    (out / PAK_NAME).write_bytes(pack(rows))
    (out / "cross_quads.json").write_text(json.dumps(infos, indent=1))
    print(f"cross-quads: {len(rows)} trees, {sum(len(b) for _, b in rows)} bytes ({PAK_NAME})")


if __name__ == "__main__":
    import bake_limits
    bake_limits.apply()   # the desktop stays usable during a bake
    main(sys.argv[1:])
