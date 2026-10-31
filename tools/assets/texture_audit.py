#!/usr/bin/env python3
"""Texture audit (docs/archive/graphics/PALETTE_TEXTURES.md): READ ONLY. For every bitmap of a map's bake, how well does the current encoding hold the source, and would a dithered or
paletted encoding hold it better, at what bytes?

  python tools/assets/texture_audit.py --map a30 [--out DIR] [--only SUBSTR] [--min-side 32] [--max-side 512] [--limit N] [--sheet N]

Reads assets_build/<map>/bitmaps.pak (never writes it) and the retail tags; writes ONLY under --out (default: a `texture_audit` folder in the temp directory): audit_<map>.json,
audit_<map>.csv, audit_<map>.md, and with --sheet N a PNG comparison of the N worst banded textures (source | current | best). Nothing under assets_build, out or the repo.

Per bitmap (pak data index < 16, formats ARGB1555 / RGB565 / ARGB4444): side, unique colours of the source, current format, current bytes, and for the candidates
  current        the pak entry as shipped (truncating pack + 24 pass k-means VQ)
  vq_round       the same VQ with round-to-nearest packing (no dither)
  vq_dither      ordered (Bayer 8x8) dither to the format grid BEFORE the VQ (every mip level), the same VQ
  raw_dither     uncompressed 565 (opaque) / 4444, ordered dither, with mips (2 bytes a texel)
  pal8_dither    one 256 colour palette (k-means on RGBA), ordered dither, 1 byte a texel (+ 1 KB palette: ARGB8888 entries)
  pal4_dither    a 16 colour palette, ordered dither, 0.5 byte a texel (+ 64 B palette)
the error of each against the source at the target size (level 0): RMSE (RGB, 0..255), and BANDING measured where the source is smooth (gradient below SMOOTH_GRADIENT a texel):
smooth_rms = RMS difference of the 7 x 7 box blurred decoded and source (a staircase keeps its half step error after blurring, a dither averages out), run = the mean horizontal run
of identical colours there (bands are long runs; the source's own run is the floor). Candidates a palette cannot hold (an animated or bump entry, alpha that a 4 / 8 bit palette
cannot carry) are still reported: the PVR limits are in docs/archive/graphics/PALETTE_TEXTURES.md (4 palettes of 256 or 64 of 16 per frame, shared 1024 entry RAM)."""
import argparse
import csv
import json
import os
import sys
import tempfile
from pathlib import Path

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parent))
import halotags as ht  # noqa: E402
import convert_bitmaps as cbm  # noqa: E402

ROOT = Path(__file__).resolve().parents[2]
SMOOTH_GRADIENT = 1.5   # grey levels a texel: the source is "smooth" below this (a ramp, a glow, a sky)
DERIVED_RMSE = 25.0   # a pak entry this far from the plain resampled source is a derived bake: not ranked
SMOOTH_MIN_FRACTION = 0.35   # a bitmap is a gradient class when this much of it is smooth
BAYER8 = (np.array([[0, 32, 8, 40, 2, 34, 10, 42], [48, 16, 56, 24, 50, 18, 58, 26], [12, 44, 4, 36, 14, 46, 6, 38], [60, 28, 52, 20, 62, 30, 54, 22],
                    [3, 35, 11, 43, 1, 33, 9, 41], [51, 19, 59, 27, 49, 17, 57, 25], [15, 47, 7, 39, 13, 45, 5, 37], [63, 31, 55, 23, 61, 29, 53, 21]], np.float32) + 0.5) / 64.0 - 0.5


# ---------------------------------------------------------------- the pak (read only)
def pak_entries(data):
    out = {}
    for i in range(int.from_bytes(data[4:8], "little")):
        e = data[8 + 32 * i:8 + 32 * (i + 1)]
        tag = int.from_bytes(e[0:4], "little")
        off, size = int.from_bytes(e[4:8], "little"), int.from_bytes(e[8:12], "little")
        ow, oh, side = int.from_bytes(e[12:14], "little"), int.from_bytes(e[14:16], "little"), int.from_bytes(e[16:18], "little")
        fmt, flags, mips, di = e[18], e[19], e[20], e[21]
        height = int.from_bytes(e[22:24], "little")
        out[(tag, di)] = dict(off=off, size=size, ow=ow, oh=oh, side=side, fmt=fmt, flags=flags, mips=mips, height=height)
    return out


def decode_blob(blob, side, height, fmt, flags, mips):
    """Level 0 of a DCBM texture blob -> RGBA uint8 (rows x side)."""
    h = height if height else side
    twiddled, vq, mipped = bool(flags & cbm.F_TWIDDLE), bool(flags & cbm.F_VQ), bool(flags & cbm.F_MIPS)
    if vq:
        book = np.frombuffer(blob, "<u2", 1024).reshape(256, 4)
        start = 2048
        if mipped:
            start += sum(max(1, (side >> k) // 2) ** 2 for k in range(1, max(mips, 1)))
        bw, bh = side // 2, h // 2
        index = np.frombuffer(blob, np.uint8, bw * bh, start)
        if twiddled:
            t, lin = cbm.twiddle_order(bw, bh)
            plain = np.empty(bw * bh, np.uint8)
            plain[lin] = index[t]
            index = plain
        b = book[index].reshape(bh, bw, 4)
        px = np.empty((h, side), np.uint16)
        px[0::2, 0::2], px[1::2, 0::2], px[0::2, 1::2], px[1::2, 1::2] = b[..., 0], b[..., 1], b[..., 2], b[..., 3]
    else:
        raw = np.frombuffer(blob, "<u2", side * h, len(blob) - side * h * 2)
        if twiddled:
            t, lin = cbm.twiddle_order(side, h)
            px = np.empty(side * h, np.uint16)
            px[lin] = raw[t]
            px = px.reshape(h, side)
        else:
            px = raw.reshape(h, side).copy()
    return unpack_rgba(px, fmt)


def unpack_rgba(px, fmt):
    if fmt == cbm.FMT_1555:
        a = ((px >> 15) & 1) * 255
        r, g, b = ((px >> 10) & 31) * 255 // 31, ((px >> 5) & 31) * 255 // 31, (px & 31) * 255 // 31
    elif fmt == cbm.FMT_4444:
        a, r, g, b = ((px >> 12) & 15) * 17, ((px >> 8) & 15) * 17, ((px >> 4) & 15) * 17, (px & 15) * 17
    else:
        a = np.full(px.shape, 255)
        r, g, b = ((px >> 11) & 31) * 255 // 31, ((px >> 5) & 63) * 255 // 63, (px & 31) * 255 // 31
    return np.stack([r, g, b, a], -1).astype(np.uint8)


# ---------------------------------------------------------------- quantisers
def dither_pack(rgba, fmt, dither=True):
    """RGBA uint8 -> packed 16 bit pixels, round to nearest, optionally with an ordered dither of one LSB (alpha of 1555 stays a threshold)."""
    h, w = rgba.shape[:2]
    thr = np.tile(BAYER8, (h // 8 + 1, w // 8 + 1))[:h, :w] if dither else 0.0
    f = rgba.astype(np.float32) / 255.0

    def q(c, top, shift=0.0):
        t = (np.roll(thr, int(shift), axis=1) if dither else 0.0)
        return np.clip(np.floor(c * top + 0.5 + t), 0, top).astype(np.uint16)
    if fmt == cbm.FMT_565:
        return (q(f[..., 0], 31) << 11) | (q(f[..., 1], 63, 3) << 5) | q(f[..., 2], 31, 5)
    if fmt == cbm.FMT_1555:
        a = (rgba[..., 3] >= 128).astype(np.uint16)
        return (a << 15) | (q(f[..., 0], 31) << 10) | (q(f[..., 1], 31, 3) << 5) | q(f[..., 2], 31, 5)
    return (q(f[..., 3], 15, 7) << 12) | (q(f[..., 0], 15) << 8) | (q(f[..., 1], 15, 3) << 4) | q(f[..., 2], 15, 5)


def palette_encode(rgba, k, iters=8):
    """A k colour palette over the RGBA texels (k-means, sampled) and the ordered dithered indices. -> (decoded RGBA, indices)."""
    h, w = rgba.shape[:2]
    flat = rgba.reshape(-1, 4).astype(np.float32)
    rng = np.random.default_rng(3)
    sample = flat[rng.choice(len(flat), size=min(len(flat), 24000), replace=False)]
    centers, _ = cbm.kmeans(sample, k=k, iters=iters, seed=1)
    centers = np.asarray(centers, np.float32)
    spread = (255.0 / max(k - 1, 1)) * 0.5 if k <= 16 else (255.0 / 16.0) * 0.5   # the dither amplitude: a fraction of the palette's typical step
    thr = np.tile(BAYER8, (h // 8 + 1, w // 8 + 1))[:h, :w].reshape(-1, 1)
    shifted = np.clip(flat[:, :3] + thr * spread * 0.6, 0, 255)
    probe = np.concatenate([shifted, flat[:, 3:]], 1)
    idx = cbm.nearest(probe, centers)
    dec = np.clip(np.rint(centers[idx]), 0, 255).astype(np.uint8)
    return dec.reshape(h, w, 4), idx


# ---------------------------------------------------------------- metrics
def box(a, r=3):
    k = 2 * r + 1
    p = np.pad(a.astype(np.float32), ((r, r), (r, r), (0, 0)), mode="edge")
    c = np.cumsum(np.cumsum(p, 0), 1)
    c = np.pad(c, ((1, 0), (1, 0), (0, 0)))
    return (c[k:, k:] - c[:-k, k:] - c[k:, :-k] + c[:-k, :-k]) / (k * k)


def runs(rgb, mask):
    """Mean length of horizontal runs of identical RGB inside the mask."""
    same = (rgb[:, 1:] == rgb[:, :-1]).all(-1) & mask[:, 1:] & mask[:, :-1]
    n_pairs = same.sum()
    breaks = (~(rgb[:, 1:] == rgb[:, :-1]).all(-1) & mask[:, 1:] & mask[:, :-1]).sum()
    return float((n_pairs + breaks) / max(breaks, 1))


def smooth_mask(src):
    lum = src[..., :3].astype(np.float32) @ np.array([0.3, 0.59, 0.11], np.float32)
    gy, gx = np.gradient(box(lum[..., None], 1)[..., 0])
    return np.hypot(gx, gy) < SMOOTH_GRADIENT


def measure(src, dec, mask):
    d = dec[..., :3].astype(np.float32) - src[..., :3].astype(np.float32)
    out = dict(rmse=float(np.sqrt((d * d).mean())), a_rmse=float(np.sqrt(((dec[..., 3].astype(np.float32) - src[..., 3]) ** 2).mean())))
    if mask.sum() > 64:
        bd, bs = box(dec[..., :3]), box(src[..., :3])
        out["smooth_rms"] = float(np.sqrt(((bd - bs)[mask] ** 2).mean()))
        out["run"] = runs(dec[..., :3], mask)
    else:
        out["smooth_rms"], out["run"] = 0.0, 0.0
    return out


def mip_bytes(side, height, mips, per_texel):
    h = height if height else side
    total, w, hh = 0.0, side, h
    for _ in range(max(mips, 1)):
        total += max(w, 1) * max(hh, 1) * per_texel
        w, hh = max(w // 2, 1), max(hh // 2, 1)
    return int(total)


# ---------------------------------------------------------------- one bitmap
def audit_entry(m, tag, di, e, blob):
    side, height, fmt, flags, mips = e["side"], e["height"], e["fmt"], e["flags"], e["mips"]
    bds = tag.node["bitmap data"]
    img = cbm.decode(m, bds[di]).convert("RGBA")
    levels = cbm.mip_chain(img, side, height or None)
    lv = [np.asarray(l).astype(np.uint8) for l in levels]
    if e["mips"] <= 1:
        lv = lv[:1]
    src = lv[0]
    mask = smooth_mask(src)
    frac = float(mask.mean())
    cur = decode_blob(blob, side, height, fmt, flags, mips)
    row = dict(tag=tag.index, path=tag.path, data=di, side=side, height=height or side, fmt=fmt, flags=flags, mips=mips, cur_bytes=len(blob),
               unique=int(len(np.unique(src.reshape(-1, 4), axis=0))), smooth_fraction=round(frac, 3), cls="gradient" if frac >= SMOOTH_MIN_FRACTION else "detail",
               source_run=round(runs(src[..., :3], mask), 2) if mask.sum() > 64 else 0.0)
    cand = {"current": (cur, len(blob))}
    use_vq = bool(flags & cbm.F_VQ)   # VQ candidates only where the entry is VQ today (HUD / interface art stays raw on purpose)
    px_r = [dither_pack(l, fmt, False) for l in lv]
    px_d = [dither_pack(l, fmt, True) for l in lv]
    if use_vq:
        for name, px in (("vq_round", px_r), ("vq_dither", px_d)):
            b = cbm.vq_encode(px, fmt, None, cbm.VQ_KMEANS_ITERS)
            cand[name] = (decode_blob(b, side, height, fmt, flags | cbm.F_VQ, mips), len(b))
    rawfmt = cbm.FMT_565 if src[..., 3].min() >= 250 and fmt == cbm.FMT_4444 else fmt   # an opaque 4444 gains by 565; no other format change
    cand["raw_dither"] = (unpack_rgba(dither_pack(src, rawfmt, True), rawfmt), mip_bytes(side, height, mips, 2.0))
    for name, k, per in (("pal8_dither", 256, 1.0), ("pal4_dither", 16, 0.5)):
        dec, _ = palette_encode(src, k)
        cand[name] = (dec, mip_bytes(side, height, mips, per) + (1024 if k == 256 else 64))
    row["candidates"] = {name: dict(bytes=int(b), **measure(src, d, mask)) for name, (d, b) in cand.items()}
    row["derived"] = row["candidates"]["current"]["rmse"] > DERIVED_RMSE   # not a plain resample of the source (env sphere, vehicle / tint bake, first person art): listed, not ranked
    return row, src, {name: d for name, (d, _) in cand.items()}


def pick_best(row):
    """Per class: the best candidate the CURRENT loader can show (VQ / raw: no palette support in src/ yet) and the best overall; both by smooth_rms + 0.25 rmse, bytes capped."""
    c = row["candidates"]
    cur = c["current"]
    if row.get("derived"):
        return "current", "current"

    def score(x):
        return x["smooth_rms"] + 0.25 * x["rmse"]
    loader = [k for k in ("current", "vq_round", "vq_dither", "raw_dither") if k in c and (k == "current" or c[k]["bytes"] <= max(cur["bytes"] * 1.0, 1))]
    best_loader = min(loader, key=lambda k: score(c[k]))
    pal = [k for k in ("pal8_dither", "pal4_dither") if k in c]
    best_any = min(loader + pal, key=lambda k: score(c[k]))
    return best_loader, best_any


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--map", required=True)
    ap.add_argument("--out", default=str(Path(tempfile.gettempdir()) / "texture_audit"))
    ap.add_argument("--only", default="")
    ap.add_argument("--min-side", type=int, default=32)
    ap.add_argument("--max-side", type=int, default=512)
    ap.add_argument("--limit", type=int, default=0)
    ap.add_argument("--sheet", type=int, default=0)
    a = ap.parse_args(argv)
    out = Path(a.out).resolve()
    if ROOT in out.parents or out == ROOT:
        if "assets_build" in out.parts or "out" in out.parts[len(ROOT.parts):][:1]:
            raise SystemExit("texture_audit is read only: --out must not be under assets_build or out")
    out.mkdir(parents=True, exist_ok=True)
    m = ht.load_map(a.map)
    cbm.enable_edits(m, a.map, True)
    tags = {t.index: t for t in m.tags if t.cls == "bitm"}
    pak = (ROOT / "assets_build" / a.map / "bitmaps.pak").read_bytes()
    ents = pak_entries(pak)
    skip = set()
    for name in ("tint_table", "reflect_table", "wear_table"):
        try:
            skip |= set(getattr(cbm, name)(m).keys())
        except Exception:  # noqa: BLE001
            pass
    rows, keep = [], {}
    for (ti, di), e in sorted(ents.items()):
        if di >= 16 or e["fmt"] not in (0, 1, 2) or ti not in tags or ti in skip or e["height"] not in (0, e["side"]):   # squares only (the pak decoder's rule)
            continue
        if min(e["side"], e["height"] or e["side"]) < a.min_side or e["side"] > a.max_side or a.only.lower() not in tags[ti].path.lower():
            continue
        try:
            row, src, dec = audit_entry(a_map(m), tags[ti], di, e, pak[e["off"]:e["off"] + e["size"]])
        except Exception as exc:  # noqa: BLE001
            rows.append(dict(tag=ti, path=tags[ti].path, data=di, error=repr(exc)[:160]))
            continue
        row["best_loader"], row["best_any"] = pick_best(row)
        rows.append(row)
        keep[(ti, di)] = (src, dec)
        print(f"{a.map} {ti:5} {row['path'][-44:]:44} {row['side']:4} fmt{row['fmt']} {row['cls']:8} cur {row['cur_bytes']:7} best {row['best_loader']:10}/{row['best_any']}", flush=True)
        if a.limit and len(keep) >= a.limit:
            break
    good = [r for r in rows if "candidates" in r]
    tot = dict(current=sum(r["cur_bytes"] for r in good), best_loader=sum(r["candidates"][r["best_loader"]]["bytes"] for r in good),
               best_any=sum(r["candidates"][r["best_any"]]["bytes"] for r in good), textures=len(good), gradients=sum(r["cls"] == "gradient" for r in good))
    (out / f"audit_{a.map}.json").write_text(json.dumps(dict(map=a.map, totals=tot, rows=rows), indent=1))
    with open(out / f"audit_{a.map}.csv", "w", newline="") as f:
        w = csv.writer(f)
        w.writerow(["tag", "path", "side", "fmt", "cls", "smooth", "unique", "cur_bytes", "cur_smooth_rms", "cur_run", "src_run", "best_loader", "best_loader_bytes", "best_loader_smooth_rms",
                    "best_any", "best_any_bytes", "best_any_smooth_rms"])
        for r in good:
            c = r["candidates"]
            w.writerow([r["tag"], r["path"], r["side"], r["fmt"], r["cls"], r["smooth_fraction"], r["unique"], r["cur_bytes"], round(c["current"]["smooth_rms"], 2), round(c["current"]["run"], 2),
                        r["source_run"], r["best_loader"], c[r["best_loader"]]["bytes"], round(c[r["best_loader"]]["smooth_rms"], 2), r["best_any"], c[r["best_any"]]["bytes"],
                        round(c[r["best_any"]]["smooth_rms"], 2)])
    worst = sorted([r for r in good if r["cls"] == "gradient"], key=lambda r: -r["candidates"]["current"]["smooth_rms"])
    lines = [f"# texture audit {a.map}", "", f"{tot['textures']} bitmaps ({tot['gradients']} gradient class). Bytes: current {tot['current']:,}, best the current loader can show {tot['best_loader']:,}, "
             f"best with palettes {tot['best_any']:,}.", "", "| bitmap | side | cur bytes | cur smooth_rms | cur run | src run | best loader | best any |", "|---|---|---|---|---|---|---|---|"]
    for r in worst[:40]:
        c = r["candidates"]
        lines.append(f"| {r['path']} | {r['side']} | {r['cur_bytes']:,} | {c['current']['smooth_rms']:.2f} | {c['current']['run']:.1f} | {r['source_run']:.1f} | "
                     f"{r['best_loader']} ({c[r['best_loader']]['bytes']:,}, {c[r['best_loader']]['smooth_rms']:.2f}) | {r['best_any']} ({c[r['best_any']]['bytes']:,}, {c[r['best_any']]['smooth_rms']:.2f}) |")
    (out / f"audit_{a.map}.md").write_text("\n".join(lines) + "\n", encoding="utf-8")
    if a.sheet:
        from PIL import Image, ImageDraw
        pick = [r for r in worst[:a.sheet]]
        cell = 192
        sheet = Image.new("RGB", (3 * (cell + 8) + 8, len(pick) * (cell + 28) + 8), (16, 16, 16))
        dr = ImageDraw.Draw(sheet)
        for i, r in enumerate(pick):
            src, dec = keep[(r["tag"], r["data"])]
            for j, (name, im) in enumerate((("source", src), ("current", dec["current"]), (r["best_any"], dec[r["best_any"]]))):
                x, y = 8 + j * (cell + 8), 8 + i * (cell + 28)
                dr.text((x, y), f"{r['path'].split(chr(92))[-1][:22]} {name}", fill=(255, 255, 255))
                p = Image.fromarray(np.asarray(im)[..., :3]).resize((cell, cell), Image.NEAREST)
                sheet.paste(p, (x, y + 14))
        sheet.save(out / f"audit_{a.map}_sheet.png")
    print(f"{a.map}: {tot}")
    return 0


def a_map(m):
    return m


if __name__ == "__main__":
    sys.exit(main())
