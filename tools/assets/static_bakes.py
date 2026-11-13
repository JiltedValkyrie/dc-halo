#!/usr/bin/env python3
"""Locked static bakes (#310, docs/archive/build/STATIC_BAKES_PLAN.md): the approved chunk visibility sidecars (bsp/<name>.vis, src/chunkvis.h) of the existing maps.

A normal build never casts a visibility ray for a BSP the lock covers. tools/assets/static_bakes/chunkvis.json records every BSP of the catalog as
  artifact          an approved .vis (tools/assets/static_bakes/chunkvis/<bsp>.vis, in version control: it survives an empty assets_build and a fresh clone)
  rejected          an approved .vis the runtime keeps off (src/level.c chunk_vis_validated: c40_c culled visible geometry); staged as before, never enabled here
  intentional-none  no table (not an outdoor BSP of export_chunk_vis.OUTDOOR_BSPS)
and the build (build_map.py chunk-vis) resolves each BSP before the P4 lock: the local .vis already the approved bytes = reuse, missing or other bytes =
restore from the store, no record of an outdoor BSP = the exporter runs (a new map: bake once, then lock it). The key of a record is the exact data the
exporter reads (visibility_key): chunk order and bounds, the triangle positions of every chunk in strip order, opacity per chunk, the outdoor chunk count,
and the pinned recipe. UVs, colours, textures, actors, scripts and audio are not in it. A BSP whose key moved stops the build with the exact mismatch:
never a silent hours-long rebake, never a stale table on the disc. A developer refreshes one BSP on purpose: --refresh (candidate, check, publish).

Host tooling only: no runtime, RAM, VRAM or AICA change; the staged bytes are the same files.

usage:
  static_bakes.py --check [--maps a50,d20] [--built DIR]   the decision per BSP, exit 1 on a mismatch or a damaged store (reads only)
  static_bakes.py --restore --maps a50 [--built DIR]       --check, then write the approved bytes into assets_build/<map>/bsp (never into the store)
  static_bakes.py --refresh --maps a50 --bsp a50_exterior  developer only: bake a candidate, check it, add it to the store, new manifest revision"""
import argparse
import hashlib
import json
import os
import struct
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
B = ROOT / "assets_build"
STORE = ROOT / "tools" / "assets" / "static_bakes"
MANIFEST = STORE / "chunkvis.json"
ARTIFACTS = STORE / "chunkvis"
KEY_VERSION = 1
# The recipe a locked table was baked with: export_chunk_vis.py's constants on 2026-11-06 (the bake the disc copies came from) and 2026-11-12 (byte-identical).
# An exporter constant that moves does not change an old map's recipe: the record keeps "r1" until a developer refresh advances it (tests/test_static_bakes.py
# compares this table with the exporter, so a moved constant is a named decision, not a silent rebake of every locked map).
RECIPES = {
    "r1": {"format": "DCVS", "version": 1, "cell": 3.0, "plan_n": 5, "max_cell": 6.0, "max_columns": 6000, "min_eyes": 30, "max_floor_spread": 3.0,
           "eye_heights": [0.4, 1.2, 2.0, 2.8, 3.6, 4.2], "band": [0.4, 4.2], "headroom": 2.0, "points": 96, "near_draw": 3.0, "walk_nz": 0.5,
           "min_outdoor_chunks": 20},
}
CURRENT_RECIPE = "r1"
GEOMETRY_PROFILE = "dcb-float"   # one geometry for every disc profile today (GDemu, emulator and CD-R stage the same .dcb); a packed disc copy (pack_bsp) is not the input


def exporter_recipe():
    """The recipe export_chunk_vis.py would bake with now (its module constants), in RECIPES' form."""
    sys.path.insert(0, str(Path(__file__).resolve().parent))
    import export_chunk_vis as ev
    return {"format": "DCVS", "version": ev.VERSION, "cell": ev.CELL, "plan_n": ev.PLAN_N, "max_cell": ev.MAX_CELL, "max_columns": ev.MAX_COLUMNS,
            "min_eyes": ev.MIN_EYES, "max_floor_spread": ev.MAX_FLOOR_SPREAD, "eye_heights": list(ev.EYE_HEIGHTS), "band": [ev.BAND_LO, ev.BAND_HI],
            "headroom": ev.HEADROOM, "points": ev.POINTS, "near_draw": ev.NEAR_DRAW, "walk_nz": ev.WALK_NZ, "min_outdoor_chunks": ev.MIN_OUTDOOR_CHUNKS}


def sha256(data):
    return hashlib.sha256(data).hexdigest()


def strip_triangles(stream):
    """convert_bsp.strip_triangles (same winding), standard library only: the key must not import the converter."""
    out, i = [], 0
    while i < len(stream):
        n = stream[i]
        st = stream[i + 1:i + 1 + n]
        i += 1 + n
        for k in range(n - 2):
            out.append((st[k], st[k + 1], st[k + 2]) if k % 2 == 0 else (st[k + 1], st[k], st[k + 2]))
    return out


def visibility_key(dcb, recipe_id=CURRENT_RECIPE):
    """sha256 of exactly what export_chunk_vis.load_bsp / bake_bsp read of a .dcb, in order, plus the recipe. Raises ValueError on a file it cannot read."""
    d = bytes(dcb)
    try:
        counts = struct.unpack_from("<7I", d, 8)
        offs = struct.unpack_from("<7I", d, 64)
        nm, ncl, nch, nv, ni = counts[:5]
        mats = [struct.unpack_from("<IhHIHH", d, offs[0] + 16 * i)[4] for i in range(nm)]
        sky = [struct.unpack_from("<IIIIhhhh", d, offs[1] + i * 32)[4] for i in range(ncl)]
        chs = [struct.unpack_from("<HHIIII6f", d, offs[2] + i * 48) for i in range(nch)]
        if offs[3] + nv * 32 > len(d) or offs[4] + ni * 2 > len(d):
            raise ValueError("vertex or index block past the end")
        I = struct.unpack_from(f"<{ni}H", d, offs[4])
    except struct.error as e:
        raise ValueError(f"not a readable DCBS file ({e})") from None
    h = hashlib.sha256()
    h.update(json.dumps({"key": KEY_VERSION, "recipe": recipe_id, "params": RECIPES[recipe_id]}, sort_keys=True).encode())
    outdoor = sum(1 for c in chs if c[0] < ncl and sky[c[0]] >= 0)
    h.update(struct.pack("<II", nch, outdoor))
    for c in chs:
        fi, ic, fv = c[2], c[3], c[4]
        h.update(struct.pack("<6f", *c[6:12]))   # the chunk's bounds (near draw, cell grid extent): the float32 bytes as stored
        if not ic:
            h.update(b"\0" + struct.pack("<I", 0))
            continue
        if c[1] >= nm:
            raise ValueError(f"chunk material {c[1]} past {nm}")
        tris = strip_triangles(I[fi:fi + ic])
        h.update((b"\1" if mats[c[1]] == 0 else b"\2") + struct.pack("<I", len(tris)))
        for t in tris:
            for v in t:
                at = offs[3] + (v + fv) * 32
                if at + 12 > offs[3] + nv * 32:
                    raise ValueError("triangle index past the vertex block")
                h.update(d[at:at + 12])   # x, y, z: the first three of the vertex's eight floats (uv, colour, the rest: not read)
    return h.hexdigest()


def empty_table(nchunks):
    """What export_chunk_vis.py writes over a table a BSP must not keep: no cells = draw everything."""
    return struct.pack("<4sIIfffIII4x", b"DCVS", 1, nchunks, 8.0, 0.0, 0.0, 1, 1, 0) + struct.pack("<2I", 0, 0)


def load_manifest(path=None):
    path = Path(path or MANIFEST)
    m = json.loads(path.read_text(encoding="utf-8"))
    if m.get("format") != "dce-static-bakes/chunkvis" or m.get("version") != 1:
        raise ValueError(f"{path.name}: unknown manifest format")
    return m


def resolve(map_name, built=None, manifest=None, store=None):
    """-> [(bsp, action, detail)] for every BSP of assets_build/<map>/bsp/bsp_index.json. Reads only. Actions:
    reuse (local .vis = approved bytes), restore (approved bytes to write), none (no table and none wanted), clear (a .vis no record wants: the empty table),
    bake (an outdoor BSP the lock does not cover: the exporter runs), mismatch / damaged (stop the build: detail says why and what fixes it)."""
    built, store = Path(built or B), Path(store or ARTIFACTS)
    manifest = manifest or load_manifest()
    records = manifest["bsps"]
    bsp_dir = Path(built) / map_name / "bsp"
    index = json.loads((bsp_dir / "bsp_index.json").read_text(encoding="utf-8"))
    outdoor = set(manifest["outdoor_bsps"])
    out = []
    for name in index:
        rec = records.get(name)
        vis, dcb = bsp_dir / f"{name}.vis", bsp_dir / f"{name}.dcb"
        if rec is None or rec["status"] == "intentional-none":
            if rec is None and name in outdoor:
                out.append((name, "bake", "outdoor BSP with no lock record (a new map: bake once, then add it to the lock)"))
            elif vis.is_file() and dcb.is_file():
                nch = struct.unpack_from("<7I", dcb.read_bytes(), 8)[2]
                out.append((name, "none" if vis.read_bytes() == empty_table(nch) else "clear", "no table wanted"))
            else:
                out.append((name, "none", "no table wanted"))
            continue
        if rec.get("map") != map_name:
            out.append((name, "damaged", f"lock record names map {rec.get('map')}, built under {map_name}"))
            continue
        if not dcb.is_file():
            out.append((name, "mismatch", f"bsp/{name}.dcb missing: run the bsp step first"))
            continue
        data = dcb.read_bytes()
        if sha256(data) != rec["dcb_sha256"]:   # the cheap check first: an unchanged .dcb needs no decode
            try:
                key = visibility_key(data, rec["recipe"])
            except ValueError as e:
                out.append((name, "mismatch", f"bsp/{name}.dcb: {e}"))
                continue
            if key != rec["key"]:
                nch = struct.unpack_from("<7I", data, 8)[2]
                why = f"chunk count {rec['chunks']} -> {nch}" if nch != rec["chunks"] else "chunk bounds, triangle positions or opacity moved"
                out.append((name, "mismatch", f"visibility inputs changed ({why}); the locked table would cull the wrong chunks. "
                                              f"A developer refreshes it on purpose (STATIC_BAKES_PLAN.md 'Developer refresh'); a normal build never rebakes it"))
                continue
        art = Path(store) / rec["artifact"]
        try:
            approved = art.read_bytes()
        except OSError:
            out.append((name, "damaged", f"approved table {rec['artifact']} missing from the lock store (git checkout of tools/assets/static_bakes)"))
            continue
        if sha256(approved) != rec["vis_sha256"] or len(approved) != rec["vis_bytes"]:
            out.append((name, "damaged", f"approved table {rec['artifact']} is not the recorded bytes (git checkout of tools/assets/static_bakes)"))
            continue
        if vis.is_file() and vis.read_bytes() == approved:
            out.append((name, "reuse", rec["status"]))
        else:
            out.append((name, "restore", rec["status"]))
    return out


def write_atomic(path, data):
    tmp = path.with_name(path.name + ".tmp")
    tmp.write_bytes(data)
    os.replace(tmp, path)


def apply(map_name, decisions, built=None, manifest=None, store=None):
    """Write what resolve() decided into assets_build/<map>/bsp (restore, clear). The store is only read. Returns the bytes written."""
    built, store = Path(built or B), Path(store or ARTIFACTS)
    manifest = manifest or load_manifest()
    bsp_dir = built / map_name / "bsp"
    written = 0
    for name, action, _ in decisions:
        if action == "restore":
            data = (Path(store) / manifest["bsps"][name]["artifact"]).read_bytes()
        elif action == "clear":
            data = empty_table(struct.unpack_from("<7I", (bsp_dir / f"{name}.dcb").read_bytes(), 8)[2])
        else:
            continue
        write_atomic(bsp_dir / f"{name}.vis", data)
        written += len(data)
    return written


def lock_step(map_name, built=None, log=print):
    """build_map.py chunk-vis, before the P4 lock and its thread budget: None when there is no lock (the exporter runs as it always did), else the outdoor
    BSPs that still need the exporter (no record: a new map; run it with --bsp for those only, so a locked neighbour is never rebaked). Everything else is
    reused or restored here. A mismatch or a damaged store stops the build."""
    if not MANIFEST.is_file():
        return None
    manifest = load_manifest()
    decisions = resolve(map_name, built, manifest)
    bad = [d for d in decisions if d[1] in ("mismatch", "damaged")]
    if bad:
        raise SystemExit("chunk-vis lock: " + "; ".join(f"{map_name}/{n}: {why}" for n, _, why in bad))
    written = apply(map_name, decisions, built, manifest)
    tally = {}
    for _, a, _ in decisions:
        tally[a] = tally.get(a, 0) + 1
    left = [n for n, a, _ in decisions if a == "bake"]
    log(f"   {map_name} chunk-vis: locked ({', '.join(f'{v} {k}' for k, v in sorted(tally.items()))}; {written:,} B restored, 0 rays)"
        + (f"; not locked yet: {', '.join(left)} (bake, then lock it: static_bakes.py --refresh --maps {map_name} --bsp <name>)" if left else ""), flush=True)
    return left


TABLE_HEADER = struct.Struct("<4sIIfffIII4x")


def table_problem(data, nchunks):
    """Why `data` is not a well-formed DCVS v1 table for a BSP of `nchunks` chunks (src/chunkvis.c chunkvis_load's checks, and the exact length); '' when it is."""
    if len(data) < TABLE_HEADER.size:
        return "shorter than the 40-byte header"
    magic, version, nch, cell, ox, oy, nx, ny, ncells = TABLE_HEADER.unpack_from(data)
    if magic != b"DCVS" or version != 1:
        return "not DCVS version 1"
    if nch != nchunks:
        return f"built for {nch} chunks, the BSP has {nchunks}"
    if not cell > 0.0 or nx * ny == 0:
        return "empty grid"
    words = (nchunks + 31) // 32
    want = TABLE_HEADER.size + 4 * (nx * ny + 1) + 8 * ncells + 4 * words * ncells
    if len(data) != want:
        return f"{len(data)} bytes, the header says {want}"
    offs = struct.unpack_from(f"<{nx * ny + 1}I", data, TABLE_HEADER.size)
    if offs[0] != 0 or offs[-1] != ncells or any(b < a for a, b in zip(offs, offs[1:])):
        return "column offsets out of order"
    bands = struct.unpack_from(f"<{2 * ncells}f", data, TABLE_HEADER.size + 4 * len(offs))
    if any(not lo < hi for lo, hi in zip(bands[::2], bands[1::2])):
        return "a cell band with z_lo >= z_hi"
    return ""


def runtime_enabled(bsp):
    """src/level.c chunk_vis_validated's list holds `bsp` (the runtime decides; the lock only records it)."""
    import re
    level = (ROOT / "src" / "level.c").read_text(encoding="utf-8")
    m = re.search(r"chunk_vis_validated\(const char \*name\) \{\s*static const char \*const ok\[\] = \{([^}]*)\}", level)
    return bool(m) and f'"{bsp}"' in m.group(1)


def producer_revision():
    import subprocess
    try:
        rev = subprocess.run(["git", "-C", str(ROOT), "rev-parse", "--short=8", "HEAD"], capture_output=True, text=True, check=True).stdout.strip()
        dirty = subprocess.run(["git", "-C", str(ROOT), "status", "--porcelain", "--", "tools/assets/export_chunk_vis.py"], capture_output=True, text=True, check=True).stdout.strip()
        return rev + ("-dirty" if dirty else "")
    except (OSError, subprocess.CalledProcessError):
        return "unknown"


def run_exporter(argv):
    """The exporter on the whole bake thread budget (build_map.run_exclusive's environment)."""
    import subprocess
    import bake_limits
    env = dict(os.environ, BAKE_WIDTH="1")
    for name in bake_limits.THREAD_VARS:
        env[name] = str(bake_limits.budget())
    subprocess.run([sys.executable, str(Path(__file__).resolve().parent / "export_chunk_vis.py"), *argv], check=True, cwd=ROOT, env=env)


def refresh(map_name, bsp, built=None, run=None, log=print):
    """Developer refresh (STATIC_BAKES_PLAN.md delivery step 5), one BSP, on purpose only: bake a candidate into assets_build/<map>/static_bakes_candidate
    (never over the approved table), check it against the exact .dcb it was baked from, then add it to the store under its own hash and publish a new
    manifest revision. The record it replaces stays in the record's history and its bytes stay in the store. A failed bake or check changes nothing.
    -> the new record (the old one when the visibility key did not move: nothing to bake)."""
    sys.path.insert(0, str(Path(__file__).resolve().parent))
    built, run = Path(built or B), run or run_exporter
    manifest = load_manifest()
    bsp_dir = built / map_name / "bsp"
    if bsp not in json.loads((bsp_dir / "bsp_index.json").read_text(encoding="utf-8")):
        raise SystemExit(f"refresh: {map_name} has no BSP {bsp}")
    import export_chunk_vis as ev
    if list(ev.OUTDOOR_BSPS) != manifest["outdoor_bsps"]:   # the list is reviewed in its own change, never carried in by a one-BSP refresh (Parity 2026-11-12)
        raise SystemExit("refresh: export_chunk_vis.OUTDOOR_BSPS differs from chunkvis.json outdoor_bsps; change both in one reviewed change first")
    if bsp not in manifest["outdoor_bsps"]:
        raise SystemExit(f"refresh: {bsp} is not in export_chunk_vis.OUTDOOR_BSPS (adding one is a measured decision, docs/PERF_NOTES.md)")
    recipe = next((k for k, v in RECIPES.items() if v == exporter_recipe()), None)
    if recipe is None:
        raise SystemExit("refresh: export_chunk_vis.py's constants match no recipe of static_bakes.RECIPES; add the new one (a named decision) first")
    dcb = (bsp_dir / f"{bsp}.dcb").read_bytes()
    key = visibility_key(dcb, recipe)
    old = manifest["bsps"].get(bsp)
    if old and old.get("key") == key and old.get("recipe") == recipe:
        log(f"refresh: {map_name}/{bsp}: visibility inputs unchanged (key {key[:12]}), the locked table stays")
        return old
    cand = built / map_name / "static_bakes_candidate"
    cand.mkdir(parents=True, exist_ok=True)
    if (cand / f"{bsp}.vis").is_file():   # the candidate folder's own output of an earlier refresh: moved aside, not deleted
        os.replace(cand / f"{bsp}.vis", cand / f"{bsp}.vis.prev")
    run(["--map", map_name, "--bsp", bsp, "--out", str(cand)])
    if sha256((bsp_dir / f"{bsp}.dcb").read_bytes()) != sha256(dcb):
        raise SystemExit(f"refresh: bsp/{bsp}.dcb changed during the bake; nothing published")
    try:
        data = (cand / f"{bsp}.vis").read_bytes()
    except OSError:
        raise SystemExit(f"refresh: the exporter wrote no table for {bsp} (vis_{map_name}.json in the candidate folder says why); nothing published") from None
    nch = struct.unpack_from("<7I", dcb, 8)[2]
    why = table_problem(data, nch)
    if why:
        raise SystemExit(f"refresh: candidate {bsp}.vis rejected ({why}); nothing published")
    digest = sha256(data)
    art = ARTIFACTS / f"{bsp}.{digest[:12]}.vis"
    if not art.is_file():
        write_atomic(art, data)
    elif sha256(art.read_bytes()) != digest:   # a file under this name with other bytes: never record a good digest over it, never overwrite it
        raise SystemExit(f"refresh: store file {art.name} exists with other bytes than its name says (git checkout of tools/assets/static_bakes); nothing published")
    enabled = old["runtime_enabled"] if old and "runtime_enabled" in old else runtime_enabled(bsp)   # no expansion here: an existing record keeps its eligibility
    revision = manifest.get("revision", 1) + 1
    rec = {"map": map_name, "status": "artifact" if enabled else "rejected", "artifact": art.name, "vis_sha256": digest, "vis_bytes": len(data),
           "chunks": nch, "format": "DCVS1", "recipe": recipe, "geometry_profile": GEOMETRY_PROFILE, "key": key, "dcb_sha256": sha256(dcb),
           "producer": producer_revision(), "evidence": f"developer refresh, manifest revision {revision}: candidate checked "
           f"(DCVS v1, {nch} chunks, {TABLE_HEADER.unpack_from(data)[8]} cells) against the .dcb it was baked from", "runtime_enabled": enabled}
    if not enabled:
        rec["reason"] = (old or {}).get("reason") or "not in src/level.c chunk_vis_validated: staged, never enabled"
    if old:
        rec["history"] = old.get("history", []) + [{k: v for k, v in old.items() if k != "history"}]
    manifest["bsps"][bsp] = rec
    manifest["bsps"] = dict(sorted(manifest["bsps"].items()))
    manifest["revision"] = revision
    tmp = MANIFEST.with_name(MANIFEST.name + ".tmp")
    tmp.write_text(json.dumps(manifest, indent=1) + "\n", encoding="utf-8")
    os.replace(tmp, MANIFEST)
    write_atomic(bsp_dir / f"{bsp}.vis", data)
    log(f"refresh: {map_name}/{bsp}: published {art.name} ({len(data):,} B), manifest revision {revision}"
        + ("" if enabled else " (runtime keeps it off: src/level.c chunk_vis_validated)") + "; commit tools/assets/static_bakes")
    return rec


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--check", action="store_true")
    ap.add_argument("--restore", action="store_true")
    ap.add_argument("--refresh", action="store_true", help="developer only: bake, check and publish one BSP (--maps <one map> --bsp <name>)")
    ap.add_argument("--bsp")
    ap.add_argument("--maps", help="comma-separated maps (default: every map the lock names)")
    ap.add_argument("--built", type=Path)
    a = ap.parse_args(argv)
    if a.refresh:
        if not a.maps or "," in a.maps or not a.bsp:
            ap.error("--refresh needs exactly one --maps and one --bsp")
        refresh(a.maps, a.bsp, a.built)
        return 0
    manifest = load_manifest()
    maps = a.maps.split(",") if a.maps else sorted({r["map"] for r in manifest["bsps"].values()})
    bad = 0
    a.built = a.built or B
    for m in maps:
        if not (a.built / m / "bsp" / "bsp_index.json").is_file():
            print(f"{m}: not built (bsp/bsp_index.json missing)")
            continue
        decisions = resolve(m, a.built, manifest)
        for name, action, why in decisions:
            if action != "none":
                print(f"{m}/{name}: {action} ({why})")
            bad += action in ("mismatch", "damaged")
        if a.restore and not any(d[1] in ("mismatch", "damaged") for d in decisions):
            print(f"{m}: {apply(m, decisions, a.built, manifest):,} B restored")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
