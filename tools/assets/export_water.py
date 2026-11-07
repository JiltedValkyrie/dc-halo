#!/usr/bin/env python3
"""Export a map's WATER MEDIA (OpenCE scenario.c scenario_location_underwater :646, scenario_get_fog_region_index :587): bsp/<name>.dcw per BSP
whose fog palette holds a fog tag with the `is water` flag (b30 sea, c10 swamp, d20 coolant). Not the planar fog PASS (export_planar_fog.py, a10
only): this file only answers "is this point under water", for the material effects and footsteps (src/water.h).

  python tools/assets/export_water.py [--map b30] [--assets DIR]

The clusters' designators are in the .dcb already (convert_bsp.py writes the sbsp cluster `fog`: -1 none, bit 15 set a fog plane index, else a
fog region index). This file carries what they point at.

DCWT (little endian):
  header 16 B: 'DCWT', version u32 (2), plane count u32, region count u32
  plane  24 B: normal xyz f32, d f32 (s(P) = n . P - d; under water when s + plane distance < 0, scenario.c:632), region u32,
               material i32 (the plane's runtime_material_type: 28 water, -1 none; collisions.c:358 a plane without one is no media for
               collision_test_vector, which the projectiles' water entry uses: src/water.h water_media)
  region  8 B: water u32 (1: the region's fog tag has flag bit 0 `is water`), plane distance f32 (the tag's `distance to water plane`, 0 for a
               region that is not water: scenario.c:624-630)
No file for a BSP without a water fog (every other map)."""
import argparse
import json
import struct
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(Path(__file__).resolve().parent))

MAGIC = b"DCWT"
VERSION = 2
HEADER = struct.Struct("<4s3I")
PLANE = struct.Struct("<4fIi")
REGION = struct.Struct("<If")
WATER_FLAG = 1   # fog_definition flags bit 0 (scenario.c:675, :741)
MATERIAL_WATER = 28   # game_globals.h _material_water
NO_MATERIAL = 65535   # the BSP's `material type` of a plane with none (a10's planar smoke)


def plane_material(value):
    """The enum as halotags spells it (or its number) -> the runtime material: water 28, none -1."""
    if value == "water":
        return MATERIAL_WATER
    if isinstance(value, str) and value.isdigit():
        value = int(value)
    if value in (None, "NONE", "none") or (isinstance(value, int) and value >= NO_MATERIAL):
        return -1
    raise ValueError(f"fog plane material {value!r}: only water is exported")


def pack(planes, regions):
    """Pure packer (the tests build files with it). planes: (nx, ny, nz, d, region, material); regions: (water 0/1, plane distance)."""
    out = bytearray(HEADER.pack(MAGIC, VERSION, len(planes), len(regions)))
    for p in planes:
        out += PLANE.pack(*p)
    for r in regions:
        out += REGION.pack(*r)
    return bytes(out)


def bsp_water(m, entry):
    """-> (planes, regions, report) of one scenario BSP, or None when none of its fog tags is water."""
    import convert_bsp as cb
    n = cb.bsp_node(m, entry)
    palette = n["fog palette"] or []
    rows = []   # per palette entry: (water, plane distance), None without a fog tag
    for p in palette:
        dep = p["fog"]
        if dep and dep.tag:
            fn = dep.tag.node
            water = 1 if int(fn["flags"]) & WATER_FLAG else 0
            rows.append((water, float(fn["distance to water plane"]) if water else 0.0))
        else:
            rows.append(None)
    if not any(r and r[0] for r in rows):
        return None
    regions = []
    for r in (n["fog regions"] or []):
        k = int(r["fog"])
        regions.append(rows[k] if 0 <= k < len(rows) and rows[k] else (0, 0.0))
    planes = [(*(float(x) for x in pl["plane"]), int(pl["front region"]) & 0xFFFFFFFF, plane_material(pl["material type"]))
              for pl in (n["fog planes"] or [])]
    if not any(r[0] for r in regions):
        return None   # a water fog in the palette that no region uses (b30b): no cluster can be under it
    designators = sorted({int(c["fog"]) for c in n["clusters"]})
    report = dict(planes=len(planes), regions=len(regions), water_regions=sum(1 for r in regions if r[0]), designators=designators,
                  clusters_with_fog=sum(1 for c in n["clusters"] if int(c["fog"]) != -1))
    return planes, regions, report


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--map", default="b30")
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
        out = root / "bsp" / f"{short}.dcw"
        got = bsp_water(m, entry)
        if got is None:
            continue   # no file: a map's water fog never stops being water, so there is no stale file to clear (nothing is deleted here)
        planes, regions, report = got
        (root / "bsp").mkdir(parents=True, exist_ok=True)
        out.write_bytes(pack(planes, regions))
        summary["bsps"][short] = report
        print(f"{short:14} water planes {report['planes']}  regions {report['regions']} (water {report['water_regions']})  clusters with fog {report['clusters_with_fog']}")
    (root / "water.json").write_text(json.dumps(summary, indent=1))


if __name__ == "__main__":
    main()
