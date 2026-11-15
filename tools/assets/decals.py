#!/usr/bin/env python3
"""Placed decals of a campaign map, phase 1 (#379: the floor paint / signage and the scorches the scenario placed; the Xbox shows them, the port drew none).

  python tools/assets/decals.py [--map a10]

Source: the scenario `decals` (position, yaw, pitch, palette index) and `decal palette` blocks (the scenario has no BSP index: the runtime draws by distance, see level.c
placed_decals_draw). OpenCE makes them per structure cluster while the cluster is in the combined PVS (structures/structure_runtime_decals.c:150-240, decal_new permanent,
MAXIMUM_DECALS_PER_MAP 2048); this port keeps a table and draws the nearest few (DEPARTURE rows in docs/plans/FEATURE_GAPS.md F-DECALS-379).

Output assets_build/<map>/decals.pak ('DCDL', little endian) and decals.json (the report):
   0 'DCDL' | 4 u16 version 1 | 6 u16 ntex | 8 u32 count | 12 u32 rows_off | 16 u32 tex_vram (bytes the textures take in VRAM, 32 B aligned) | 20..63 zero
  64 ntex x 32 B texture rows: u32 offset, u32 bytes, u16 side, u16 pvr_fmt, u16 tex_flags, u16 mips (0), 16 zero
  rows_off: count x 20 B: f32 x, y, z | i8 yaw, i8 pitch (OpenCE: yaw x pi/127, pitch x pi/254, the decal's normal) | u8 kind (0 scorch, 1 sign) | u8 tex (index, 255 none) |
            u16 radius in 1/1000 wu (the half size of the quad) | u16 the decal tag's flags (bit 3: no random rotation, bit 5: snap to axis)
  The position and yaw / pitch are the scenario's: OpenCE casts a ray of 1 wu from the position along the direction (yaw x pi/127, pitch x pi/254) onto the BSP (decal_new -> collision_test_vector)
  and puts the decal where it lands, so the runtime does the same ray against the loaded BSP (a decal of another BSP finds no surface and is dropped).
  then each texture (ARGB4444, VQ + twiddled, no mips: a decal is drawn near and flat), 32 B aligned.
Signs: only SQUARE power of two bitmaps (the PVR twiddles squares: the 256 x 256 floor paint and the 64 x 64 symbols); the 64 x 256 / 256 x 128 wall strips are left out, and at most
MAX_TEX (10) textures a map, the most used first (placements x sqrt(radius)). A scorch (a `burn` decal tag) has no texture of its own: the runtime draws the existing scorch cell.
"""
import json
import math
import struct
import sys
from pathlib import Path

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parent))
import convert_bitmaps as cbm  # noqa: E402
import halotags as ht  # noqa: E402

MAGIC = b"DCDL"
PAK_NAME = "decals.pak"
MAX_TEX = 10
ROW = struct.Struct("<fffbbBBHH")   # 20 B
HEAD = struct.Struct("<4sHHIII")
TEXROW = struct.Struct("<IIHHHH16x")
KIND_SCORCH, KIND_SIGN = 0, 1
NO_TEX = 255


def tag_path(ref):
    s = str(ref)
    return s[s.index(":") + 1:].rstrip(")") if ":" in s else s


def kind_of(dec_type, path):
    """0 scorch, 1 sign, None (blood, bullet holes, anything else: not phase 1)."""
    low = path.lower()
    if str(dec_type) == "burn" and "bullet holes" in low:
        return KIND_SCORCH
    if str(dec_type) == "painted sign" and low.startswith("levels"):
        return KIND_SIGN
    return None


def encode_texture(m, bd):
    """-> (side, blob) ARGB4444 VQ twiddled, one level; None for a non square or non power of two bitmap."""
    w, h = int(bd["width"]), int(bd["height"])
    if w != h or w & (w - 1) or w < 8 or w > 256:
        return None
    img = cbm.decode(m, bd)
    if img is None:
        return None
    arr = np.asarray(img.convert("RGBA"))
    blob = cbm.vq_encode([cbm.pack_pixels(arr, cbm.FMT_4444)], cbm.FMT_4444)
    return w, blob


def bake(name):
    m = ht.load_map(name)
    scn = m.find("scnr")[0].node
    palette = scn["decal palette"]
    placed = scn["decals"]
    deca = {str(t.path): t for t in m.find("deca")}
    bits = {str(t.path): t for t in m.find("bitm")}
    pal = []   # per palette index: dict(kind, radius, bitmap path)
    for e in palette:
        path = tag_path(e["reference"])
        t = deca.get(path)
        if t is None:
            pal.append(None)
            continue
        nd = t.node
        kind = kind_of(nd["type"], path)
        lo, hi = nd["radius"]
        pal.append(dict(path=path, kind=kind, radius=float(lo if kind == KIND_SIGN else (lo + hi) / 2.0), bitmap=tag_path(nd["map"]), flags=int(nd["flags"]) & 0xFFFF))
    use = {}
    for d in placed:
        p = pal[d["decal type"]] if d["decal type"] < len(pal) else None
        if p and p["kind"] == KIND_SIGN:
            e = use.setdefault(p["bitmap"], dict(n=0, radius=p["radius"]))
            e["n"] += 1
    ranked = sorted(use.items(), key=lambda kv: -(kv[1]["n"] * math.sqrt(kv[1]["radius"])))
    textures, tex_index, skipped = [], {}, []
    for bpath, e in ranked:
        b = bits.get(bpath)
        enc = encode_texture(m, b.node["bitmap data"][0]) if b is not None else None
        if enc is None:
            skipped.append(dict(bitmap=bpath, placements=e["n"], reason="not a square power of two" if b is not None else "no bitmap"))
            continue
        if len(textures) >= MAX_TEX:
            skipped.append(dict(bitmap=bpath, placements=e["n"], reason=f"over the {MAX_TEX} texture cap"))
            continue
        tex_index[bpath] = len(textures)
        textures.append((bpath, enc[0], enc[1], e["n"]))
    rows, dropped = [], 0
    for d in placed:
        p = pal[d["decal type"]] if d["decal type"] < len(pal) else None
        if not p or p["kind"] is None:
            continue
        if p["kind"] == KIND_SIGN and p["bitmap"] not in tex_index:
            dropped += 1
            continue
        pos = d["position"]
        rows.append((float(pos[0]), float(pos[1]), float(pos[2]), int(d["yaw"]), int(d["pitch"]), p["kind"], tex_index.get(p["bitmap"], NO_TEX) if p["kind"] == KIND_SIGN else NO_TEX,
                     int(round(p["radius"] * 1000.0)) & 0xFFFF, p["flags"]))
    rows_off = 64 + 32 * len(textures)
    off = (rows_off + ROW.size * len(rows) + 31) & ~31
    trows, blobs, vram = [], bytearray(), 0
    for bpath, side, blob, n in textures:
        trows.append(TEXROW.pack(off + len(blobs), len(blob), side, cbm.FMT_4444, cbm.F_TWIDDLE | cbm.F_VQ, 0))
        blobs += blob + b"\0" * (-len(blob) % 32)
        vram += (len(blob) + 31) & ~31
    head = HEAD.pack(MAGIC, 1, len(textures), len(rows), rows_off, vram)
    out = head + b"\0" * (64 - len(head)) + b"".join(trows) + b"".join(ROW.pack(*r) for r in rows)
    out += b"\0" * (off - len(out)) + bytes(blobs)
    d = ht.ROOT / "assets_build" / name
    d.mkdir(parents=True, exist_ok=True)
    (d / PAK_NAME).write_bytes(out)
    report = dict(map=name, placements_in_scenario=len(placed), rows=len(rows), scorches=sum(r[5] == KIND_SCORCH for r in rows), signs=sum(r[5] == KIND_SIGN for r in rows),
                  textures=[dict(bitmap=t[0], side=t[1], bytes=len(t[2]), placements=t[3]) for t in textures], tex_vram_bytes=vram, skipped=skipped, sign_rows_dropped=dropped, bytes=len(out))
    (d / "decals.json").write_text(json.dumps(report, indent=1))
    print(f"decals {name}: {len(rows)} rows ({report['scorches']} scorch, {report['signs']} sign), {len(textures)} textures {vram / 1024:.0f} KB VRAM, {len(out)} bytes ({PAK_NAME})")
    return report


def read_pak(data):
    """The Python mirror of the runtime reader (tests): -> dict(textures, rows)."""
    magic, ver, ntex, count, rows_off, vram = HEAD.unpack_from(data, 0)
    if magic != MAGIC or ver != 1:
        raise ValueError("not a DCDL pak")
    tex = [TEXROW.unpack_from(data, 64 + 32 * i) for i in range(ntex)]
    rows = [ROW.unpack_from(data, rows_off + ROW.size * i) for i in range(count)]
    return dict(textures=tex, rows=rows, vram=vram)


def main(argv):
    name = argv[argv.index("--map") + 1] if "--map" in argv else "a10"
    bake(name)


if __name__ == "__main__":
    import bake_limits
    bake_limits.apply()   # the desktop stays usable during a bake
    main(sys.argv[1:])
