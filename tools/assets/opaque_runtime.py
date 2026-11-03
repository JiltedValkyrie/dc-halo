#!/usr/bin/env python3
"""Bitmap tags whose alpha the game never reads, so convert_bitmaps may store them RGB565 (F-RGB565-STRAGGLERS, her ask 2026-11-02: opaque textures RGB565).

  python tools/assets/opaque_runtime.py --map a30 [--write]     print (or write tools/assets/opaque_runtime/<map>.json) the tag list
  python tools/assets/opaque_runtime.py --check                 every committed table must equal what the baked bsp/*.dcb + models.pak give now (tests/test_opaque_runtime.py)

A tag is listed (TIER A) only when ALL hold, read from the baked map (assets_build/<map>/):
  - it is the base bitmap of at least one BSP material (DCBS material row: base_bitmap_tag_index) and EVERY such material has kind 0: drawn in the opaque list, where the
    PVR ignores the texture alpha (convert_bsp.material_kind: 1 alpha, 2 additive, 3 punch-through, 4 glass, 5 multiply all read it);
  - none of those materials has a world_env water, glass or flow row (WATER_ROW 2, GLASS_ROW 8, FLOW_ROW 32 in src/level.c: the base map's alpha is the water mask / the glass or flow shape);
  - none of those materials is texture animated (DCBS v7 texanim table);
  - TIER A: no model shader (models.pak DCMD shader table) uses it as base. TIER B (second bake step, held): model shaders use it, every one kind 0 AND flags 0 (no numeric digits, RAIN, CC, CC map,
    METER, SH4DER, HAIR: src/level.c MODEL_SHADER_* ~5138); a base with a CC copy (convert_bitmaps CC_COPIES) is also left out at bake time;
a10 is never listed (F78 / F82 frozen). convert_bitmaps applies the table to cat `default` base level data (data index 0) only; it never changes a texture that is already RGB565.
The table is committed (not derived during the bitmaps step) so the bake order bsp -> models -> bitmaps is not a dependency of the bitmaps step."""
import argparse
import json
import struct
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent.parent
TABLES = Path(__file__).resolve().parent / "opaque_runtime"
NO_TABLE = ("a10",)
MAPS = ("a30", "a50", "b30", "b40", "c10", "c20", "c40", "d20", "d40", "bloodgulch", "hangemhigh")   # the two MULTIPLAYER maps too (her b3 shot 106: Blood Gulch ground blotches, the a30 spots again: no table, so no opaque_flatten)
ENV_ALPHA_ROWS = 2 | 8 | 32
NONE = 0xFFFFFFFF


def bsp_materials(path):
    """-> [(base tag, kind, world_env flags or 0, animated)] for one .dcb (DCBS header layout in convert_bsp.py)."""
    d = Path(path).read_bytes()
    if d[:4] != b"DCBS":
        return []
    ver, n = struct.unpack_from("<II", d, 4)
    off = struct.unpack_from("<I", d, 64)[0]
    env_off, env_n = struct.unpack_from("<II", d, 116) if ver >= 6 else (0, 0)
    anim = set()
    if ver >= 7:
        ta_off, ta_n = struct.unpack_from("<II", d, 128)
        anim = {struct.unpack_from("<H", d, ta_off + 80 * i)[0] for i in range(ta_n)}
    rows = []
    for i in range(n):
        _shader, _lm, _flags, base, kind, _two = struct.unpack_from("<IhHIHH", d, off + 16 * i)
        flags = struct.unpack_from("<I", d, env_off + 40 * i + 36)[0] if env_off and env_n >= n else 0
        rows.append((base, kind, flags, i in anim))
    return rows


def model_uses(pak):
    """base bitmap tag -> list of (shader kind, shader flags) over every shader of every model in a models.pak."""
    d = Path(pak).read_bytes()
    out = {}
    for i in range(struct.unpack_from("<I", d, 4)[0]):
        _tag, off, size = struct.unpack_from("<III", d, 8 + 12 * i)
        b = d[off:off + size]
        if b[:4] != b"DCMD":
            continue
        shaders = struct.unpack_from("<8H", b, 4)[4]
        table = struct.unpack_from("<I", b, 36 + 16)[0]
        for k in range(shaders):
            _perm, kind, base, flags = struct.unpack_from("<HHII", b, table + 16 * k + 4)
            if base != NONE:
                out.setdefault(base, []).append((kind, flags))
    return out


def derive(built):
    """(tier A tags, tier B tags), both sorted, for one built map folder (assets_build/<map>)."""
    built = Path(built)
    ok, bad = set(), set()
    for f in sorted((built / "bsp").glob("*.dcb")):
        for base, kind, flags, animated in bsp_materials(f):
            if base == NONE:
                continue
            (bad if kind != 0 or flags & ENV_ALPHA_ROWS or animated else ok).add(base)
    ok -= bad
    uses = model_uses(built / "models.pak")
    tier_a = sorted(t for t in ok if t not in uses)
    tier_b = sorted(t for t in ok if t in uses and all(k == 0 and fl == 0 for k, fl in uses[t]))
    return tier_a, tier_b


def table_path(map_id):
    return TABLES / f"{map_id}.json"


def load(map_id, tier_b=False):
    """The committed tag set for a map (tier A, plus tier B when asked); empty for a10 or a map without a table."""
    p = table_path(map_id)
    if map_id in NO_TABLE or not p.exists():
        return frozenset()
    t = json.loads(p.read_text(encoding="utf-8"))
    return frozenset(t["tags"]) | (frozenset(t.get("tier_b", ())) if tier_b else frozenset())


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--map", choices=MAPS)
    ap.add_argument("--write", action="store_true")
    ap.add_argument("--check", action="store_true")
    ap.add_argument("--built", help="assets_build folder (default: this tree's)")
    a = ap.parse_args(argv)
    built = Path(a.built) if a.built else ROOT / "assets_build"
    bad = 0
    for m in ([a.map] if a.map else MAPS):
        tags, tier_b = derive(built / m)
        if a.check:
            t = json.loads(table_path(m).read_text(encoding="utf-8")) if table_path(m).exists() else {}
            same = bool(t) and t["tags"] == tags and t.get("tier_b", []) == tier_b
            print(f"{m}: {len(tags)} + {len(tier_b)} tier B tags {'match' if same else 'DIFFER from the committed table'}")
            bad += not same
        elif a.write:
            TABLES.mkdir(exist_ok=True)
            table_path(m).write_text(json.dumps({"map": m, "tags": tags, "tier_b": tier_b}, indent=0) + "\n", encoding="utf-8")
            print(f"{m}: wrote {len(tags)} tier A + {len(tier_b)} tier B tags")
        else:
            print(f"{m}: tier A {len(tags)} {tags}; tier B {len(tier_b)} {tier_b}")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
