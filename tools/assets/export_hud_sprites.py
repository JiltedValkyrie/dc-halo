#!/usr/bin/env python3
"""Export the sprite sequence tables of the HUD bitmaps as a small runtime pak.

  python tools/assets/export_hud_sprites.py [--map a10]

Input:  assets_build/<map>/bitmaps.json (written by convert_bitmaps.py)
Output: assets_build/<map>/hud_sprites.pak

bitmaps.pak holds only the textures. OpenCE HUD tags pick a sprite by (bitmap tag, sequence_index) and a frame inside
that sequence (interface/hud_draw.c hud_draw_bitmap_internal), so the runtime needs the sequence -> sprite rectangle
table. Textures are resampled to side x side, so rectangles stay normalized; the pixel size of a sprite is
(right - left) * orig_w by (bottom - top) * orig_h with orig_w/orig_h from the bitmaps.pak entry.

Layout (little endian):
  'DCHS' | tag_count u32 | seq_count u32 | sprite_count u32
  tag_count x { tag_index u32, first_seq u32, seq_count u32 }
  seq_count x { first_sprite u32, sprite_count u32 }
  sprite_count x { data_index u16, pad u16, left, top, right, bottom, reg_x, reg_y f32 }   (28 bytes)
"""
import json
import struct
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]


def wanted(name):
    n = name.lower()
    return "\\hud" in n or n.startswith("ui\\") or "scope" in n


def build(infos):
    tags, seqs, sprites = [], [], []
    for info in sorted(infos, key=lambda i: i.get("tag", 0)):
        if "error" in info or not wanted(info["name"]):
            continue
        first_seq = len(seqs)
        for seq in info["sequences"]:
            first = len(sprites)
            for sp in seq["sprites"]:
                sprites.append((sp["bitmap"], sp["left"], sp["top"], sp["right"], sp["bottom"], sp["reg"][0], sp["reg"][1]))
            seqs.append((first, len(sprites) - first))
        tags.append((info["tag"], first_seq, len(seqs) - first_seq))
    out = bytearray(b"DCHS" + struct.pack("<III", len(tags), len(seqs), len(sprites)))
    for t in tags:
        out += struct.pack("<III", *t)
    for s in seqs:
        out += struct.pack("<II", *s)
    for s in sprites:
        out += struct.pack("<HHffffff", s[0], 0, *s[1:])
    return bytes(out), len(tags), len(seqs), len(sprites)


def main(argv):
    name = "a10"
    if "--map" in argv:
        name = argv[argv.index("--map") + 1]
    base = ROOT / "assets_build" / name
    infos = json.loads((base / "bitmaps.json").read_text())
    data, nt, ns, nsp = build(infos)
    (base / "hud_sprites.pak").write_bytes(data)
    print(f"hud_sprites.pak: {nt} bitmaps, {ns} sequences, {nsp} sprites, {len(data)} bytes")


if __name__ == "__main__":
    main(sys.argv[1:])
