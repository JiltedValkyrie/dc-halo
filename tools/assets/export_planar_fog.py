#!/usr/bin/env python3
"""Export a map's PLANAR FOG (OpenCE structures.c structure_get_planar_fog :937-1104): bsp/<name>.dcf per BSP that has a fog palette.

  python tools/assets/export_planar_fog.py [--map a10] [--assets DIR]

The clusters' designators are in the .dcb already (convert_bsp.py writes the sbsp cluster `fog`: -1 none, bit 15 set a fog plane index, else a
fog region index: the region-only 'fully fogged' mode). This file carries what they point at, read by src/planarfog.h.

DCPF (little endian):
  header 32 B: 'DCPF', version u32 (1), plane count u32, region count u32, fog count u32, 12 B pad
  plane  20 B: normal xyz f32, d f32 (s(P) = n . P - d; the fogged side is s < 0, scenario.c:629), region u32
  region  4 B: fog index u32 (0xFFFFFFFF: a palette entry without a fog tag)
  fog    32 B: colour rgb f32, maximum density f32 (<= 0 reads 1, rasterizer_xbox.c:900-901), opaque distance f32, opaque depth f32,
              flags u32 (bit 0 is water, bit 1 atmosphere dominant, bit 2 fog screen only), 4 B pad
No file for a BSP without a fog palette (most of them)."""
import argparse
import json
import struct
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(Path(__file__).resolve().parent))

# The maps whose planar fog is exported (the user's ruling 2026-10-21: a10's smoke first). Every other map's fog (a30 valley, b30 / d20 / d40 water,
# b40 / c40 snow, b40 machine and pit, c10 swamp, c20 shaft) waits for its own go and a boot of its cost: those maps get no file, so no fog pass.
# Her ruling 2026-10-25 (a10 Autumn, every mode): no planar fog on any map, so no .dcf is written (level.c PLANAR_FOG_ENABLED is 0 too). Put "a10" back here to export it.
ENABLED_MAPS = ()
MAGIC = b"DCPF"
VERSION = 1
HEADER = struct.Struct("<4s4I12x")
PLANE = struct.Struct("<4fI")
REGION = struct.Struct("<I")
FOG = struct.Struct("<6fI4x")
NONE = 0xFFFFFFFF


def fog_row(tag):
    """One fog tag -> the FOG record values (colour, maximum density, opaque distance, opaque depth, flags)."""
    n = tag.node
    colour = tuple(float(c) for c in n["color"])
    return (*colour, float(n["maximum density"]), float(n["opaque distance"]), float(n["opaque depth"]), int(n["flags"]) & 0xFFFFFFFF)


def pack(planes, regions, fogs):
    """Pure packer (the tests build files with it). planes: (nx, ny, nz, d, region); regions: fog index or None; fogs: FOG tuples."""
    out = bytearray(HEADER.pack(MAGIC, VERSION, len(planes), len(regions), len(fogs)))
    for p in planes:
        out += PLANE.pack(*p)
    for r in regions:
        out += REGION.pack(NONE if r is None else r)
    for f in fogs:
        out += FOG.pack(*f)
    return bytes(out)


def bsp_fog(m, entry):
    """-> (planes, regions, fogs, report) of one scenario BSP, or None when it has no fog palette."""
    import convert_bsp as cb
    n = cb.bsp_node(m, entry)
    palette = n["fog palette"] or []
    if not palette:
        return None
    fogs, fog_of_palette = [], []
    for p in palette:
        dep = p["fog"]
        if dep and dep.tag:
            fog_of_palette.append(len(fogs))
            fogs.append(fog_row(dep.tag))
        else:
            fog_of_palette.append(None)
    regions = [fog_of_palette[r["fog"]] if 0 <= r["fog"] < len(fog_of_palette) else None for r in (n["fog regions"] or [])]
    planes = [(*(float(x) for x in pl["plane"]), int(pl["front region"]) & 0xFFFFFFFF) for pl in (n["fog planes"] or [])]
    designators = sorted({int(c["fog"]) for c in n["clusters"]})
    report = dict(fogs=[p["fog"].tag.path if p["fog"] and p["fog"].tag else None for p in palette], planes=len(planes), regions=len(regions),
                  designators=designators, fogged_clusters=sum(1 for c in n["clusters"] if int(c["fog"]) != -1))
    return planes, regions, fogs, report


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--map", default="a10")
    ap.add_argument("--assets", type=Path, help="asset root (default assets_build/<map>)")
    args = ap.parse_args(argv)
    import halotags as ht
    root = args.assets or ROOT / "assets_build" / args.map
    m = ht.load_map(args.map)
    scn = m.find("scnr")[0].node
    summary = {"map": args.map, "bsps": {}}
    for entry in scn["structure bsps"]:
        if not entry["structure bsp"] or not entry["structure bsp"].tag:
            continue
        short = entry["structure bsp"].tag.path.split("\\")[-1]
        out = root / "bsp" / f"{short}.dcf"
        got = bsp_fog(m, entry) if args.map in ENABLED_MAPS else None
        if got is None:
            if out.exists():
                out.unlink()   # a stale file from an older export
            continue
        planes, regions, fogs, report = got
        out.write_bytes(pack(planes, regions, fogs))
        summary["bsps"][short] = report
        print(f"{short:12} fogs {report['fogs']}  planes {report['planes']}  regions {report['regions']}  fogged clusters {report['fogged_clusters']}")
    (root / "planar_fog.json").write_text(json.dumps(summary, indent=1))


if __name__ == "__main__":
    main()
