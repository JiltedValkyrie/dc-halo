"""Pack a DCBS render BSP's vertices 32 -> 20 B (F-BSP-VPACK, #138; DEPARTURE for RAM: OpenCE keeps float rasterizer vertices).

The disc copy only: assets_build/<map>/bsp/<name>.dcb stays the float file every tool and test reads; build_map.stage_map packs the BSPs named in
PACKED_BSPS when it copies them to the disc folder. src/level.c reads both (version 8 = packed) and unpacks one chunk at a time into a float scratch
(bsp_chunk_src) before the draw, so every consumer sees the float vertex it saw before.

Version 8 file = the v6 / v7 file with:
  header 160 B: @4 version 8, @128 / @132 texanim offset / count (0 / 0 when none), @136 chunk table offset, @140 its count (= chunks), @144 vertex bytes (20).
  vertices (section 3): per vertex uint16 qx qy qz qu qv, int16 nu nv, uint16 pad, uint32 argb (20 B).
  chunk table: per chunk float u0, v0; uint8 eu, ev, sx, pad; uint32 pad (16 B).
Decode (level.c bsp_unpack, the same arithmetic as unpack() here):
  position x = (float)(org + (qx << sx)) * (1 / 1024), org = (floor(lo.x * 1024) - 256) & ~255 (lo: the chunk's box);
  uv u = u0 + qu * 2^-eu;  normal nu / 32767;  argb as is.
Every vertex sits on one BSP-wide grid of 1/1024 wu (2^sx of it in a chunk wider than 64 wu, and every copy of that position in other chunks takes the same
coarse step), so a position shared by two chunks decodes to the same bits in both: no crack. Error <= 2^(sx-11) wu (sx 0: 0.00049 wu)."""
import struct
import sys
from pathlib import Path

import numpy as np

PACKED_BSPS = {"a50_muster", "a50_hangar"}   # her go 2026-11-08 (#138): the two a50 interiors under the 2 MB gate; a10 never (F78 / F82 displays)
GRID = 1024
VBYTES = 20
CHUNK_ROW = 16
VERSION = 8


def _f32(x):
    return np.asarray(x, dtype=np.float32)


def parse(d):
    if d[:4] != b"DCBS":
        raise ValueError("not a DCBS file")
    version = struct.unpack_from("<I", d, 4)[0]
    counts = list(struct.unpack_from("<7I", d, 8))
    offs = list(struct.unpack_from("<7I", d, 64))
    chunks = [struct.unpack_from("<HHIIII6fI", d, offs[2] + 48 * i) for i in range(counts[2])]
    return version, counts, offs, chunks


def _org(lo, sx=0):
    """The chunk's grid origin: floor(lo * 1024) less one 256 cell, rounded down to 256 (a position rounded to a coarser step can fall under lo; 256 = the widest step)."""
    q = np.floor(_f32(lo) * np.float32(GRID)).astype(np.int64)
    return (q - 256) & ~255


def unpack(vq, row, lo):
    """Float32 vertices (n, 8) of one chunk from its packed rows, as level.c bsp_unpack computes them."""
    u0, v0, eu, ev, sx = row
    org = _org(lo, sx)
    xyz = ((org[None, :] + (vq["q"][:, :3].astype(np.int64) << sx)).astype(np.float32)) * np.float32(1.0 / GRID)
    u = np.float32(u0) + vq["q"][:, 3].astype(np.float32) * np.float32(2.0 ** -eu)
    v = np.float32(v0) + vq["q"][:, 4].astype(np.float32) * np.float32(2.0 ** -ev)
    n = vq["n"].astype(np.float32) * np.float32(1.0 / 32767.0)
    out = np.zeros((len(vq), 8), np.float32)
    out[:, :3] = xyz; out[:, 3] = u; out[:, 4] = v; out[:, 5:7] = n
    out.view(np.uint32)[:, 7] = vq["argb"]
    return out


VQ = np.dtype([("q", "<u2", 5), ("n", "<i2", 2), ("pad", "<u2"), ("argb", "<u4")])
assert VQ.itemsize == VBYTES


def _uv_exp(span):
    e = 15
    while e > 0 and span * (2.0 ** e) > 65535.0:
        e -= 1
    return e


def pack(d):
    """-> (packed bytes, report dict). Raises on a vertex outside its chunk box or a span no shift fits."""
    version, counts, offs, chunks = parse(d)
    if version not in (6, 7):
        raise ValueError(f"DCBS version {version}: only 6 / 7 are packed")
    nv = counts[3]
    if [c[4] for c in chunks] != sorted(c[4] for c in chunks) or sum(c[5] for c in chunks) != nv or any(a[4] + a[5] != b[4] for a, b in zip(chunks, chunks[1:])):
        raise ValueError("chunk vertex ranges not ascending and gapless (level.c bsp_vertex_get searches them)")
    V = np.frombuffer(d, dtype=np.float32, count=nv * 8, offset=offs[3]).reshape(nv, 8).copy()
    argb = np.frombuffer(d, dtype=np.uint32, count=nv * 8, offset=offs[3]).reshape(nv, 8)[:, 7].copy()
    # per chunk: the xyz shift that fits its box in 16 bits
    sx = np.zeros(len(chunks), np.int64)
    for i, c in enumerate(chunks):
        fv, vc, lo = c[4], c[5], c[6:9]
        if not vc:
            continue
        hi_q = np.ceil(V[fv:fv + vc, :3].astype(np.float64).max(0) * GRID).astype(np.int64)
        s = 0
        while (hi_q - _org(lo, s)).max() >> s > 65535 - 1:
            s += 1
            if s > 8:
                raise ValueError(f"chunk {i}: box too wide to pack")
        sx[i] = s
    # per position: the coarsest step of any chunk that holds it (a shared position decodes the same in all of them)
    key = np.ascontiguousarray(V[:, :3]).view(np.dtype((np.void, 12))).ravel()
    owner = np.zeros(nv, np.int64)
    for i, c in enumerate(chunks):
        owner[c[4]:c[4] + c[5]] = i
    vstep = sx[owner]
    uniq, inv = np.unique(key, return_inverse=True)
    coarse = np.zeros(len(uniq), np.int64)
    np.maximum.at(coarse, inv, vstep)
    vstep = coarse[inv]
    xq = np.round(V[:, :3].astype(np.float64) * GRID / (1 << vstep)[:, None]).astype(np.int64) << vstep[:, None]
    out_v = np.zeros(nv, VQ)
    rows = []
    for i, c in enumerate(chunks):
        fv, vc, lo = c[4], c[5], c[6:9]
        if not vc:
            rows.append((0.0, 0.0, 0, 0, 0)); continue
        s = int(sx[i])
        q = (xq[fv:fv + vc] - _org(lo, s)[None, :])
        if (q < 0).any() or (q & ((1 << s) - 1)).any() or (q >> s).max() > 65535:
            raise ValueError(f"chunk {i}: a vertex outside its box or off its grid")
        out_v["q"][fv:fv + vc, :3] = q >> s
        uv = V[fv:fv + vc, 3:5]
        u0, v0 = _f32(uv[:, 0].min()), _f32(uv[:, 1].min())
        eu, ev = _uv_exp(float(uv[:, 0].max() - u0)), _uv_exp(float(uv[:, 1].max() - v0))
        out_v["q"][fv:fv + vc, 3] = np.clip(np.round((uv[:, 0].astype(np.float64) - u0) * 2.0 ** eu), 0, 65535)
        out_v["q"][fv:fv + vc, 4] = np.clip(np.round((uv[:, 1].astype(np.float64) - v0) * 2.0 ** ev), 0, 65535)
        rows.append((float(u0), float(v0), eu, ev, s))
    out_v["n"] = np.clip(np.round(V[:, 5:7].astype(np.float64) * 32767.0), -32767, 32767)
    out_v["argb"] = argb
    # the file: a 160 B header, the sections as before with the vertex section shorter, the chunk table last
    h0 = 160 if version == 7 else 128
    vend = offs[3] + nv * 32
    vnew = (nv * VBYTES + 31) & ~31
    grow, shrink = 160 - h0, nv * 32 - vnew

    def moved(o):
        if not o:
            return 0
        return o + grow if o <= offs[3] else o + grow - shrink

    out = bytearray(d[:124]) + bytes(160 - 124)
    struct.pack_into("<I", out, 4, VERSION)
    struct.pack_into("<7I", out, 64, *[moved(o) for o in offs])
    for at in (108, 116):
        struct.pack_into("<I", out, at, moved(struct.unpack_from("<I", d, at)[0]))
    if version == 7:
        ta_off, ta_n = struct.unpack_from("<II", d, 128)
        struct.pack_into("<II", out, 128, moved(ta_off), ta_n)
    out += d[h0:offs[3]]
    vb = out_v.tobytes()
    out += vb + bytes(vnew - len(vb))
    out += d[vend:]
    out += bytes(((len(out) + 31) & ~31) - len(out))
    table_off = len(out)
    for u0, v0, eu, ev, s in rows:
        out += struct.pack("<ffBBBBI", u0, v0, eu, ev, s, 0, 0)
    struct.pack_into("<III", out, 136, table_off, len(chunks), VBYTES)
    # checks: the decode error, the seam (every position shared by two chunks decodes to the same bits), the sections after the vertices unchanged
    worst_xyz = worst_uv = worst_n = 0.0
    dec = np.zeros_like(V)
    for i, c in enumerate(chunks):
        fv, vc = c[4], c[5]
        if vc:
            dec[fv:fv + vc] = unpack(out_v[fv:fv + vc], rows[i], c[6:9])
    worst_xyz = float(np.abs(dec[:, :3].astype(np.float64) - V[:, :3]).max())
    worst_uv = float(np.abs(dec[:, 3:5].astype(np.float64) - V[:, 3:5]).max())
    worst_n = float(np.abs(dec[:, 5:7].astype(np.float64) - V[:, 5:7]).max())
    dkey = np.ascontiguousarray(dec[:, :3]).view(np.dtype((np.void, 12))).ravel()
    first = np.full(len(uniq), -1, np.int64)
    first[inv[::-1]] = np.arange(nv)[::-1]
    seam_breaks = int((dkey != dkey[first[inv]]).sum())
    shared = int((np.bincount(inv) > 1).sum())
    if (dec.view(np.uint32)[:, 7] != argb).any():
        raise ValueError("argb changed")
    report = {"vertices": nv, "chunks": len(chunks), "bytes_before": len(d), "bytes_after": len(out), "saved": len(d) - len(out),
              "worst_xyz_wu": worst_xyz, "worst_uv": worst_uv, "worst_normal": worst_n, "shared_positions": shared, "seam_breaks": seam_breaks,
              "wide_chunks": int((sx > 0).sum()), "max_shift": int(sx.max()) if len(sx) else 0}
    return bytes(out), report


def unpack_file(p):
    """The float vertices (n, 8) a version 8 file decodes to (tests)."""
    d = Path(p).read_bytes() if not isinstance(p, (bytes, bytearray)) else p
    version, counts, offs, chunks = parse(d)
    assert version == VERSION
    table, n, vb = struct.unpack_from("<III", d, 136)
    assert n == counts[2] and vb == VBYTES
    vq = np.frombuffer(d, dtype=VQ, count=counts[3], offset=offs[3])
    out = np.zeros((counts[3], 8), np.float32)
    for i, c in enumerate(chunks):
        if c[5]:
            u0, v0, eu, ev, s, _, _ = struct.unpack_from("<ffBBBBI", d, table + CHUNK_ROW * i)
            out[c[4]:c[4] + c[5]] = unpack(vq[c[4]:c[4] + c[5]], (u0, v0, eu, ev, s), c[6:9])
    return out


def main(argv):
    for a in argv:
        packed, r = pack(Path(a).read_bytes())
        print(f"{Path(a).name}: {r['bytes_before']:,} -> {r['bytes_after']:,} B (saved {r['saved']:,}), worst xyz {r['worst_xyz_wu']:.6f} wu, uv {r['worst_uv']:.6f}, "
              f"normal {r['worst_normal']:.6f}, {r['shared_positions']:,} shared positions, {r['seam_breaks']} seam breaks, {r['wide_chunks']} wide chunks (shift <= {r['max_shift']})")


if __name__ == "__main__":
    main(sys.argv[1:])
