#!/usr/bin/env python3
r"""Zanzibar's own sky textures (F-ZANZIBAR-SKY, her order 2026-11-19; Halo: DCE DEPARTURE, Dreamcast VRAM: a match draws its sky maps at half size, VQ).

  python tools/assets/zanzibar_sky.py [--map bloodgulch] [--out assets_build/bloodgulch/sky_zanzibar.bin]

Zanzibar is hosted by bloodgulch (mp_maps.MP_H2_HOSTED) and draws that map's sky model (sky\mp clear afternoon). The shared bitmaps.pak is NOT touched: this writes a side file the
OCEAN image's Zanzibar alone reads (src/level.c og_sky_load; every other map and every other image draws the pak's textures as before). The one row replaces the sky's cloud composite (the dome's clouds: sky_clouds.make, the cover mask x the cloud picture tiled `scale` times) by a 512 px, 16 bit ARGB4444,
twiddled, un-mipped, un-compressed copy made at 512 from the retail pixels (the pak's own is the same product at 256 px, VQ; a match then draws it at 128 px): 524,288 B. Rounded to nearest
(sky_clouds' own rule: the clouds' low alpha and dark colours are the whole picture). The runtime also uploads the sky's other maps at their baked size instead of half (src/level.c gsky_load).

File ('ZSKY', little endian): magic u32, version u32 (1), count u32, 0; count x 16 B rows: bitmap tag u32, data index u16, format u8 (1 RGB565, 2 ARGB4444: convert_bitmaps FMT_*),
log2 side u8, offset u32, size u32; then the texels at their offsets (32 B aligned)."""
import struct
import sys
from pathlib import Path

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parent))
import halotags as ht  # noqa: E402
import convert_bitmaps as cbm  # noqa: E402
import sky_clouds  # noqa: E402,F401

SIDE = 512


def build(m):
    """[(picture tag index, data index, fmt, side, texel bytes, note)] for the sky's cloud composite; ValueError when the map has none."""
    import sky_clouds as sc
    found = sc.scan(m)
    if not found:
        raise ValueError("this map has no sky cloud composite")
    by_index = {t.index: t for t in m.find("bitm")}
    out = []
    for picture_index, rows in found.items():
        for data_index, (mask_index, scale) in rows.items():
            mask = mask_index if hasattr(mask_index, "node") else by_index[mask_index]
            img = sc.make(m, by_index[picture_index], mask, scale, SIDE)
            if img is None:
                raise ValueError(f"composite of tag {picture_index} does not decode")
            px = cbm.pack_pixels_rounded(np.asarray(img), cbm.FMT_4444)
            out.append((picture_index, data_index, cbm.FMT_4444, SIDE, cbm.twiddled_bytes(px), f"cloud composite of tag {picture_index} data {data_index}, mask {getattr(mask_index, "path", mask_index)}, scale {scale}"))
    return out


def pack(rows):
    head = struct.pack("<4sIII", b"ZSKY", 1, len(rows), 0)
    offset = (len(head) + 16 * len(rows) + 31) & ~31
    table, blob = b"", b""
    for tag, data_index, fmt, side, texels, _note in rows:
        table += struct.pack("<IHBBII", tag, data_index, fmt, side.bit_length() - 1, offset + len(blob), len(texels))
        blob += texels + b"\0" * (-len(texels) % 32)
    return head + table + b"\0" * (offset - len(head) - len(table)) + blob


def main(argv=None):
    argv = sys.argv[1:] if argv is None else argv
    name = argv[argv.index("--map") + 1] if "--map" in argv else "bloodgulch"
    out = Path(argv[argv.index("--out") + 1]) if "--out" in argv else ht.ROOT / "assets_build" / name / "sky_zanzibar.bin"
    rows = build(ht.load_map(name))
    data = pack(rows)
    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_bytes(data)
    for tag, _di, fmt, side, texels, note in rows:
        print(f"zanzibar_sky: tag {tag} {side}x{side} {'RGB565' if fmt == cbm.FMT_565 else 'ARGB4444'} {len(texels)} B  ({note})")
    print(f"zanzibar_sky: {out} {len(data)} B, {len(rows)} textures")
    return 0


if __name__ == "__main__":
    sys.exit(main())
