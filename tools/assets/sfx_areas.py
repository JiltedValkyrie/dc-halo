#!/usr/bin/env python3
"""Split the a10 sound effects into residency groups that fit the 2 MB AICA sound RAM.

  python tools/assets/sfx_areas.py [--map a10] [--budget 1800]     (budget in KB; leaves room for the driver + music stream)

Needs assets_build/audio/{sfx.bin,audio_manifest.json} (tools/audio/convert_audio.py) and assets_build/<map>/bsp/bsp_index.json
(run convert_bsp.py for all BSPs, not with --bsp).
Output (assets_build/<map>/sfx/): sfx_common.bin, sfx_script.bin, sfx_<bsp>.bin and sfx_areas.json.

Groups (only the "sfx" category sounds; music/dialog/cutscene audio streams from the CD):
  common  reachable from the globals tag (player, weapons, projectiles, footsteps, damage ...) or used by 3+ areas
  script  reachable from the scenario outside the object palettes (script sound_impulse, effects, conversations ...);
          scripts cannot be tied to an area without simulating them, so this group is global
  <bsp>   sounds only needed by objects placed inside that BSP (position in bounds), encounters assigned to it, and the BSP's
          background-sound / sound-environment palettes
Residency per area = common + script + area; the json lists each group's sounds with offsets inside its own pak and
flags areas that exceed the budget and gives each area a `preload` list (smallest sounds first, 60% of the budget);
the rest is loaded from the CD on first use into an LRU cache."""
import json
import struct
import sys
from pathlib import Path

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parent))
import convert_bsp as cb  # noqa: E402
import halotags as ht  # noqa: E402

PRELOAD_SHARE = 0.6   # of the AICA budget kept resident per area; the rest is the on-demand cache
OBJECTS = [("scenery", "scenery palette"), ("bipeds", "biped palette"), ("vehicles", "vehicle palette"),
           ("equipment", "equipment palette"), ("weapons", "weapon palette"), ("machines", "machine palette"),
           ("controls", "control palette"), ("light fixtures", "light fixture palette"),
           ("sound scenery", "sound scenery palette")]
PALETTES = {p for _, p in OBJECTS} | {"actor palette"}


class Reach:
    def __init__(self, m):
        self.m = m
        self.cache = {}

    def deps_of(self, tag):
        if tag.index not in self.cache:
            skip = tag.cls not in ht.CLASS_STRUCT or tag.cls in ("sbsp", "bitm", "mode", "snd!")
            self.cache[tag.index] = [] if skip else [d.tag for d in self.m.deps(tag.node)]
        return self.cache[tag.index]

    def sounds(self, tags):
        """snd! tag indices reachable from the given tags (dependency graph, cycle safe)."""
        seen, out, stack = set(), set(), [t for t in tags if t]
        while stack:
            t = stack.pop()
            if t.index in seen:
                continue
            seen.add(t.index)
            if t.cls == "snd!":
                out.add(t.index)
                continue
            stack.extend(x for x in self.deps_of(t) if x)
        return out


def chunk_boxes(path):
    """(lo, hi) arrays, one box per cluster of a converted BSP (DCBS): the union of the cluster's render chunk AABBs, the
    placement-in-BSP test. Per cluster, not per chunk: chunks are subcluster cells (convert_bsp.cell_partition), and a
    placement on a floor need not lie within 0.5 wu of any single cell's box."""
    d = path.read_bytes()
    n, off = struct.unpack_from("<I", d, 16)[0], struct.unpack_from("<I", d, 72)[0]
    boxes = np.frombuffer(d, dtype=np.dtype([("h", "<u2", 2), ("i", "<u4", 4), ("lo", "<f4", 3), ("hi", "<f4", 3), ("p", "<u4")]), count=n, offset=off)
    return cluster_union(boxes["h"][:, 0], boxes["lo"], boxes["hi"])


def cluster_union(cluster, lo, hi):
    """Per cluster (in ascending cluster order) the union box of the chunks with that cluster index -> (lo (C,3), hi (C,3))."""
    ids = np.unique(cluster)
    ulo = np.array([lo[cluster == c].min(0) for c in ids]).reshape(-1, 3)
    uhi = np.array([hi[cluster == c].max(0) for c in ids]).reshape(-1, 3)
    return ulo, uhi


def node_deps(m, node):
    return [d.tag for d in m.deps(node) if d.tag]


def write_index(path, groups, preload, areas):
    """Binary index the engine reads (src/sfx.c); little endian.
      'DCSX' | version=1 | groups | entries | areas | tags | preload_total            (7 x u32)
      groups  : groups x char[24]   name -> file sfx_<name>.bin
      entries : entries x {tag u32, offset u32, size u32, samples u32, rate u16, channels u8, group u8, perm u16, flags u16}
                flags bit0 = the engine cannot play it (stereo, or over 65534 samples = the AICA loop counter)
      tags    : tags x {tag u32, first_entry u32, count u32}     sorted by tag
      areas   : areas x {name char[16], first u32, count u32}    first/count index the preload array
      preload : u32 entry ids, per area ordered by (group, offset) so the CD reads are sequential"""
    order = ["common", "script"] + areas
    base, entries = {}, []
    for gi, g in enumerate(order):
        base[g] = len(entries)
        for perm_idx, e in enumerate(groups[g]["entries"]):
            flags = 1 if (e["channels"] > 1 or e["samples"] > 65534) else 0
            entries.append((e["tag"], e["offset"], e["size"], e["samples"], e["rate"], e["channels"], gi, perm_idx, flags))
    # perm number within its sound
    seen, rows = {}, []
    for tag, off, size, samples, rate, ch, gi, _, flags in entries:
        perm = seen.get(tag, 0)
        seen[tag] = perm + 1
        rows.append((tag, off, size, samples, rate, ch, gi, perm, flags))
    tags = {}
    for i, r in enumerate(rows):
        t = tags.setdefault(r[0], [i, 0])
        t[1] += 1
    pre, area_rows = [], []
    for a in areas:
        ids = sorted((base[g] + i for g, i in preload[a]["entries"]), key=lambda i: (rows[i][6], rows[i][1]))
        area_rows.append((a, len(pre), len(ids)))
        pre.extend(ids)
    out = bytearray(b"DCSX" + struct.pack("<6I", 1, len(order), len(rows), len(areas), len(tags), len(pre)))
    for g in order:
        out += g.encode()[:23].ljust(24, b"\0")
    for r in rows:
        out += struct.pack("<IIIIHBBHH", *r)
    for t in sorted(tags):
        out += struct.pack("<III", t, *tags[t])
    for a, first, count in area_rows:
        out += a.encode()[:15].ljust(16, b"\0") + struct.pack("<II", first, count)
    for i in pre:
        out += struct.pack("<I", i)
    path.write_bytes(bytes(out))


def bsp_node_surfaces(entry):
    """The BSP's surface count (convert_bsp.py skips a BSP without surfaces)."""
    import convert_bsp as cbsp
    return len(cbsp.bsp_node(entry["structure bsp"].tag.m, entry)["surfaces"])


def main(argv):
    name = argv[argv.index("--map") + 1] if "--map" in argv else "a10"
    budget = int(argv[argv.index("--budget") + 1]) * 1024 if "--budget" in argv else 1800 * 1024
    root = ht.ROOT / "assets_build"
    audio = ht.audio_dir(name)
    manifest = json.loads((audio / "audio_manifest.json").read_text())
    sfx_bin = (audio / "sfx.bin").read_bytes()
    index = json.loads((root / name / "bsp" / "bsp_index.json").read_text())
    by_tag = {}
    for e in manifest["entries"]:
        if e["pak"] == "sfx":
            by_tag.setdefault(e["tag"], []).append(e)

    m = ht.load_map(name)
    reach = Reach(m)
    scn = m.find("scnr")[0].node
    glob = reach.sounds(m.find("matg"))

    # scenario outside the object palettes
    rest = []
    for k, (off, sz, f) in scn.f.items():
        if k in PALETTES or f["type"] not in ("TagReflexive", "TagDependency"):
            continue
        v = scn[k]
        if f["type"] == "TagDependency":
            if v:
                rest.append(v.tag)
        else:
            for ch in v:
                rest.extend(node_deps(m, ch))
    script = reach.sounds(rest)

    palette = {}
    for pk in PALETTES:
        palette[pk] = [(node_deps(m, e) or [None])[0] for e in scn[pk]]

    per_bsp = {}
    for bi, entry in enumerate(scn["structure bsps"]):
        short = entry["structure bsp"].path.split("\\")[-1]
        info = index.get(short)
        if not info:
            if not bsp_node_surfaces(entry):   # an empty BSP (d40_space) is not converted: no area of its own
                continue
            sys.exit(f"{short} missing in bsp_index.json (run convert_bsp.py without --bsp)")
        lo, hi = chunk_boxes(root / name / "bsp" / f"{short}.dcb")
        tags = []
        for obj, pk in OBJECTS:
            for p in scn[obj]:
                x, y, z = p["position"]
                t = p["type"]
                if 0 <= t < len(palette[pk]) and palette[pk][t] and bool(((lo - 0.5 <= (x, y, z)) & ((x, y, z) <= hi + 0.5)).all(1).any()):
                    tags.append(palette[pk][t])
        for enc in scn["encounters"]:
            b = enc["manual bsp index"] if enc["manual bsp index"] >= 0 else enc["precomputed bsp index"]
            if b != bi:
                continue
            for sq in enc["squads"]:
                t = sq["actor type"]
                if 0 <= t < len(palette["actor palette"]) and palette["actor palette"][t]:
                    tags.append(palette["actor palette"][t])
        bn = cb.bsp_node(m, entry)
        for pk in ("background sound palette", "sound environment palette"):
            for e in bn[pk]:
                tags.extend(node_deps(m, e))
        per_bsp[short] = reach.sounds(tags)

    counts = {}
    for s in per_bsp.values():
        for t in s:
            counts[t] = counts.get(t, 0) + 1
    common = set(glob) | {t for t, c in counts.items() if c >= 3}
    script -= common
    area = {k: v - common - script for k, v in per_bsp.items()}

    (root / name / "sfx").mkdir(parents=True, exist_ok=True)

    def pack(tags, fname):
        pak, rows = bytearray(), []
        for t in sorted(tags):
            for e in by_tag.get(t, []):
                while len(pak) % 32:
                    pak.append(0)
                rows.append(dict(tag=t, sound=e["sound"], perm=e["perm"], offset=len(pak), size=e["size"], rate=e["rate"],
                                 channels=e["channels"], samples=e["samples"], gain=e["gain"]))
                pak += sfx_bin[e["offset"]:e["offset"] + e["size"]]
        (root / name / "sfx" / fname).write_bytes(pak)
        return rows, len(pak)

    groups, sizes = {}, {}
    for gname, tags in [("common", common), ("script", script)] + sorted(area.items()):
        rows, size = pack(tags, f"sfx_{gname}.bin")
        groups[gname] = dict(file=f"sfx_{gname}.bin", bytes=size, sounds=len({r["tag"] for r in rows}), entries=rows)
        sizes[gname] = size
    assigned = set(common) | set(script)
    for v in area.values():
        assigned |= v
    unassigned = sorted({e["sound"] for t, es in by_tag.items() if t not in assigned for e in es})
    report = {"budget_bytes": budget, "sfx_total_bytes": len(sfx_bin), "unassigned_sounds": len(unassigned),
              "resident": {k: sizes["common"] + sizes["script"] + sizes[k] for k in area}}
    report["over_budget"] = [k for k, v in report["resident"].items() if v > budget]
    # The static split cannot fit (the player, weapons and shared AI use ~5 MB), so every area gets a preload list: the
    # smallest sounds first until PRELOAD_SHARE of the budget is used; everything else is loaded from the CD on first use
    # into the remaining LRU cache (the engine finds it through the same group/entry ids).
    preload = {}
    for k in area:
        cand = [(g, i, e["size"]) for g in ("common", "script", k) for i, e in enumerate(groups[g]["entries"])]
        used, chosen = 0, []
        for g, i, size in sorted(cand, key=lambda c: c[2]):
            if used + size > budget * PRELOAD_SHARE:
                break
            used += size
            chosen.append([g, i])
        preload[k] = dict(bytes=used, entries=chosen, on_demand_bytes=sum(c[2] for c in cand) - used,
                          cache_bytes=budget - used)
    report["preload_share"] = PRELOAD_SHARE
    write_index(root / name / "sfx" / "sfx_index.bin", groups, preload, sorted(area))
    (root / name / "sfx" / "sfx_areas.json").write_text(json.dumps({"report": report, "groups": groups, "preload": preload, "unassigned": unassigned}, indent=1))
    print(f"sfx total {len(sfx_bin) / 1024:.0f} KB; never referenced from tags/placements: {len(unassigned)} sounds")
    for g in groups:
        print(f"  {g:10} {groups[g]['bytes'] / 1024:8.0f} KB  {groups[g]['sounds']:4} sounds")
    for k, v in report["resident"].items():
        p = preload[k]
        print(f"  {k:10} needs {v / 1024:6.0f} KB: preload {p['bytes'] / 1024:5.0f} KB ({len(p['entries'])} samples), "
              f"on demand {p['on_demand_bytes'] / 1024:6.0f} KB, LRU cache {p['cache_bytes'] / 1024:5.0f} KB")


if __name__ == "__main__":
    main(sys.argv[1:])
