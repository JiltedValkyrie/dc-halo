#!/usr/bin/env python3
"""First-person weapon rigs of one built map: which kinds are present, what they cost, and the per-map budget
(docs/archive/feature/WEAPONS_SPEC.md phase 6 and decision D5).

  python tools/assets/fp_rigs.py [a10 c40 ...]      print the report of each built map (default: every map with the paks)

Conventions (the C loader, src/level.c load_viewmodel, uses the same):
  weapons.bin / weapons.json   weapon kind k (WPN_* order = export_weapons.ORDER) has `fp_model`, a model tag index (absent = no rig)
  models.pak                   key = fp_model tag: the gun model (DCMD)
                               key = tag of `characters\\cyborg\\fp\\fp`: the Chief's hands, ONE entry shared by every weapon
  anims.pak                    key = fp_model tag:             'DCAR' map of the gun's nodes over the weapon's graph (its antr tag in the blob)
                               key = 0x40000000 | fp_model tag: 'DCAR' map of the hands' nodes over the SAME graph
                               key = 0x80000000 | antr tag:     the 'DCN2' graph, shared by the gun and its hands
"""
import json
import struct
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
GRAPH_KEY, ARMS_KEY = 0x80000000, 0x40000000
HANDS = "characters\\cyborg\\fp\\fp"
# SPEC phase 6 size estimate: graphs 742,536 B (all 8) + about 300 KB of guns + 32,980 B of hands, "worst case c40 about 1.1-1.25 MB".
# 1.25 MiB is the documented ceiling; above it the build fails (the engine would have to fall back per BSP, decision D5).
FP_LIMIT = 1310720


def read_index(path, magic):
    d = Path(path).read_bytes()
    if d[:4] != magic:
        raise ValueError(f"{path}: bad magic")
    n = struct.unpack_from("<I", d, 4)[0]
    return {k: (o, s) for k, o, s in (struct.unpack_from("<III", d, 8 + 12 * i) for i in range(n))}, d


def hands_tag(root):
    """model tag index of the Chief's hands from tagindex.bin ('DCTI' | count | count x {class[4], name offset, ?})"""
    d = (root / "tagindex.bin").read_bytes()
    n = struct.unpack_from("<I", d, 4)[0]
    for i in range(n):
        if d[8 + 12 * i:12 + 12 * i] == b"edom":
            off = struct.unpack_from("<I", d, 12 + 12 * i)[0]
            if d[off:d.index(0, off)].decode("ascii") == HANDS:
                return i
    return None


def report(name, assets=None):
    """Return the first-person rig report of assets_build/<name>. `problems` lists everything missing."""
    root = Path(assets) if assets else ROOT / "assets_build" / name
    wj = json.loads((root / "weapons.json").read_text(encoding="utf-8"))
    models, mdata = read_index(root / "models.pak", b"DCMP")
    anims, adata = read_index(root / "anims.pak", b"DCAP")
    hands = hands_tag(root)
    kinds, problems, graphs = [], [], set()
    for k, w in enumerate(wj["weapons"]):
        fp = w.get("fp_model")
        if fp is None or fp == 0xFFFFFFFF:
            continue
        row = {"kind": k, "path": w["path"], "fp_model": fp, "gun_bytes": models.get(fp, (0, 0))[1]}
        if fp not in models:
            problems.append(f"{w['path']}: gun model {fp} not in models.pak")
        for key, what in ((fp, "gun map"), (ARMS_KEY | fp, "hands map")):
            if key not in anims:
                problems.append(f"{w['path']}: {what} key {key:#x} not in anims.pak")
                continue
            off, size = anims[key]
            if adata[off:off + 4] != b"DCAR":
                problems.append(f"{w['path']}: {what} is not a DCAR")
                continue
            gk = GRAPH_KEY | struct.unpack_from("<I", adata, off + 4)[0]
            if gk not in anims:
                problems.append(f"{w['path']}: graph {gk:#x} not in anims.pak")
            else:
                graphs.add(gk)
                row["graph_key"] = gk
            row["maps_bytes"] = row.get("maps_bytes", 0) + size
        kinds.append(row)
    if kinds and (hands is None or hands not in models):
        problems.append("hands mesh characters\\cyborg\\fp\\fp not in models.pak")
    gun = sum(r["gun_bytes"] for r in kinds)
    graph = sum(anims[g][1] for g in graphs)
    hand = models[hands][1] if hands in models else 0   # once, however many weapons
    maps = sum(r.get("maps_bytes", 0) for r in kinds)
    return {"map": name, "kinds": kinds, "gun_bytes": gun, "graph_bytes": graph, "hands_bytes": hand, "map_bytes": maps,
            "total_bytes": gun + graph + hand + maps, "limit": FP_LIMIT, "problems": problems}


def check(name, assets=None):
    """Raise ValueError (clear message) when a rig is missing or the per-map first-person budget is exceeded."""
    r = report(name, assets)
    if r["problems"]:
        raise ValueError(f"{name}: first-person rigs incomplete: " + "; ".join(r["problems"]))
    if r["total_bytes"] > FP_LIMIT:
        raise ValueError(f"{name}: first-person rigs take {r['total_bytes']} B (guns {r['gun_bytes']}, graphs {r['graph_bytes']}, "
                         f"hands {r['hands_bytes']}), over the {FP_LIMIT} B limit of docs/archive/feature/WEAPONS_SPEC.md phase 6")
    return r


def main(argv):
    names = argv or [p.name for p in sorted((ROOT / "assets_build").iterdir()) if (p / "anims.pak").exists() and (p / "weapons.json").exists()]
    for n in names:
        r = report(n)
        print(f"{n}: {len(r['kinds'])} kinds {[Path(k['path'].replace(chr(92), '/')).name for k in r['kinds']]}  guns {r['gun_bytes']} "
              f"graphs {r['graph_bytes']} hands {r['hands_bytes']} maps {r['map_bytes']} total {r['total_bytes']} / {FP_LIMIT}"
              + (f"  PROBLEMS {r['problems']}" if r["problems"] else ""))


if __name__ == "__main__":
    main(sys.argv[1:])
