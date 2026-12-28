#!/usr/bin/env python3
"""Bitmap tags whose alpha the game never reads, so convert_bitmaps may store them RGB565 (F-RGB565-STRAGGLERS, 2026-11-02: opaque textures RGB565).

  python tools/assets/opaque_runtime.py --map a30 [--write]     print (or write tools/assets/opaque_runtime/<map>.json) the tag list
  python tools/assets/opaque_runtime.py --check                 every committed table must equal what the baked bsp/*.dcb + models.pak give now (tests/test_opaque_runtime.py)

A tag is listed (TIER A) only when ALL hold, read from the baked map (assets_build/<map>/):
  - it is the base bitmap of at least one BSP material (DCBS material row: base_bitmap_tag_index) and EVERY such material has kind 0: drawn in the opaque list, where the
    PVR ignores the texture alpha (convert_bsp.material_kind: 1 alpha, 2 additive, 3 punch-through, 4 glass, 5 multiply all read it);
  - none of those materials has a world_env water, glass or flow row (WATER_ROW 2, GLASS_ROW 8, FLOW_ROW 32 in src/level.c: the base map's alpha is the water mask / the glass or flow shape);
  - none of those materials is texture animated (DCBS v7 texanim table);
  - TIER A: no model shader (models.pak DCMD shader table) uses it as base. TIER B (second bake step): model shaders use it (or ONLY model shaders do, no BSP material), every one kind 0 AND flags 0 (no numeric digits, RAIN, CC, CC map,
    METER, SH4DER, HAIR: src/level.c MODEL_SHADER_* ~5138); a base with a CC copy (convert_bitmaps CC_COPIES) is also left out at bake time. The tier_b list is what the baked data allows; `tier_b_ok` is
    the subset verified from the TAGS (verify_tier_b, `--write` needs the map) and is the only part convert_bitmaps takes. A MODEL texture is verified per user shader, OpenCE
    rasterizer_xbox_models.c: a senv shader on a model blends nothing and tests alpha only with its alpha-tested flag (:1155-1180, a TESTED senv shader reads the BASE map alpha (stage T0, final combiner G = T0 alpha, set_environment_shader_pixel_shader :729+; :1217-1222 only binds the bump map to stage 2, it is not the alpha source; the second caller :2319, soso self-illum, follows the same T0 rule), so a base whose
    senv users all have the flag clear never has its alpha read; a soso shader tests the base alpha (ALPHAREF 0x7F) unless flag bit 2 not_alpha_tested (:1824-1834; flags :189-196), so a soso user needs
    bit 2 set and bit 3 (alpha_blended_decal) clear, OR the minimum alpha over EVERY converter mip level >= 0x80 (the test then passes everywhere); any other referrer class (particle, decal, HUD, transparent
    shader, multipurpose map, ...) drops the tag. The dropped tags and the reason are listed in `tier_b_dropped`.
a10 (F78 / F82 frozen displays): its table holds only the metal relief family (metal_relief.relief_table: the bases F-BUMP-BAKE-METAL bakes), never a display, a lit panel or a command display; --write
for a10 passes that family as `only`. convert_bitmaps applies the table to cat `default` base level data (data index 0) only; it never changes a texture that is already RGB565.
The table is committed (not derived during the bitmaps step) so the bake order bsp -> models -> bitmaps is not a dependency of the bitmaps step."""
import argparse
import json
import struct
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent.parent
TABLES = Path(__file__).resolve().parent / "opaque_runtime"
NO_TABLE = ()
MAPS = ("a10", "a30", "a50", "b30", "b40", "c10", "c20", "c40", "d20", "d40", "bloodgulch", "hangemhigh",
        "timberland", "icefields", "deathisland", "dangercanyon", "gephyrophobia", "infinity")   # MP maps too (avoids ARGB4444 ground blotches)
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


def derive(built, only=None):
    """(tier A tags, tier B tags), both sorted, for one built map folder (assets_build/<map>). only: a tag set to restrict the answer to (a10: the metal relief family)."""
    built = Path(built)
    ok, bad, seen = set(), set(), set()
    for f in sorted((built / "bsp").glob("*.dcb")):
        for base, kind, flags, animated in bsp_materials(f):
            if base == NONE:
                continue
            seen.add(base)
            (bad if kind != 0 or flags & ENV_ALPHA_ROWS or animated else ok).add(base)
    ok -= bad
    if only is not None:
        ok &= set(only)
    uses = model_uses(built / "models.pak")
    tier_a = sorted(t for t in ok if t not in uses)
    model_only = {t for t in uses if t not in seen}   # no BSP material draws it (a senv or soso shader on a model only): the same tier B rules
    cand = ok | (model_only & set(only) if only is not None else model_only)
    tier_b = sorted(t for t in cand if t in uses and all(k == 0 and fl == 0 for k, fl in uses[t]))
    return tier_a, tier_b


def referrers(m):
    """bitmap tag index -> {(referrer class, field path)}: a field aware walk of every tag of a halotags map (halotags.deps names no fields)."""
    import collections
    import halotags as ht
    out = collections.defaultdict(set)

    def walk(node, cls, path, depth=0):
        for k, (off, _, f) in node.f.items():
            if f["type"] == "TagDependency":
                dp = m.decode(f, node.off + off)
                if dp and dp.tag is not None and dp.cls == "bitm":
                    out[dp.tag.index].add((cls, path + k))
            elif f["type"] == "TagReflexive" and ht.schema().has_deps(f["struct"]) and depth < 6:
                for ch in node[k]:
                    walk(ch, cls, path + k + "/", depth + 1)
    for t in m.tags:
        if t.cls in ht.CLASS_STRUCT and t.cls not in ("sbsp", "bitm"):
            walk(t.node, t.cls, "")
    return out


NOT_ALPHA_FIELDS = ("bump map", "primary detail", "secondary detail", "micro detail", "detail map", "reflection cube", "reflection map")


def verify_tier_b(m, tier_b, map_id=None):
    """(ok tags, {dropped tag: reason}) for the tier B candidates of a halotags map, read from the TAGS (module docstring for the rule and the OpenCE lines)."""
    import numpy as np
    import convert_bitmaps as cb
    if map_id:
        cb.MAP_ID = map_id   # apply_texture_override looks the import / 3d edit up by map
    refs = referrers(m)
    base_flags = {"senv": {}, "soso": {}}
    for cls, key in (("senv", "shader environment flags"), ("soso", "shader model flags")):
        for t in m.find(cls):
            bm = t.node["base map"]
            if bm and bm.tag:
                base_flags[cls].setdefault(bm.tag.index, []).append(t.node[key])
    ok, dropped = [], {}
    for tag in tier_b:
        if tag >= len(m.tags):
            dropped[tag] = "a synthetic tag (a custom model's bitmap, not in the map file): nothing to verify"
            continue
        other = sorted((c, f) for c, f in refs.get(tag, ()) if (c, f) not in (("senv", "base map"), ("soso", "base map")) and not f.startswith(NOT_ALPHA_FIELDS))
        if other:
            dropped[tag] = f"other referrer {other[:2]}"
            continue
        if any(f & 1 for f in base_flags["senv"].get(tag, ())):
            dropped[tag] = "a senv user is alpha tested"
            continue
        soso = base_flags["soso"].get(tag, ())
        if any(f & 8 for f in soso):
            dropped[tag] = "a soso user is an alpha blended decal (bit 3)"
            continue
        if any(not f & 4 for f in soso):
            node = m.tags[tag].node
            bd = node["bitmap data"][0]
            cat, limit = cb.choose(node, bd, m.tags[tag].path, False)
            side, height = cb.target_size(m.tags[tag].path, bd["width"], bd["height"], cat, limit)
            img = cb.decode(m, bd)
            if img is None:
                dropped[tag] = "the bitmap does not decode: no pixels to prove the alpha from"
                continue
            if cb.USE_IMPORT:
                img = cb.apply_texture_override(m.tags[tag], img)   # the pixels convert_tag ships (an import / 3d edit replaces the decoded base)
            amin = min(int(np.asarray(lv)[..., 3].min()) for lv in cb.mip_chain(img, side, height or None))
            if amin < 0x80:
                dropped[tag] = f"a soso user alpha tests it (flag bit 2 clear) and a texel is {amin} < 0x80"
                continue
        ok.append(tag)
    return sorted(ok), dropped


def table_path(map_id):
    return TABLES / f"{map_id}.json"


def load(map_id, tier_b=False):
    """The committed tag set for a map (tier A, plus the verified tier B when asked); empty for a map without a table."""
    p = table_path(map_id)
    if map_id in NO_TABLE or not p.exists():
        return frozenset()
    t = json.loads(p.read_text(encoding="utf-8"))
    return frozenset(t["tags"]) | (frozenset(t.get("tier_b_ok", ())) if tier_b else frozenset())


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--map", choices=MAPS)
    ap.add_argument("--write", action="store_true")
    ap.add_argument("--check", action="store_true")
    ap.add_argument("--verify-tier-b", action="store_true", help="re-verify the committed tier_b list of --map from the tags (no baked data needed: the MP maps)")
    ap.add_argument("--built", help="assets_build folder (default: this tree's)")
    a = ap.parse_args(argv)
    built = Path(a.built) if a.built else ROOT / "assets_build"
    bad = 0
    for m in ([a.map] if a.map else MAPS):
        if a.verify_tier_b:
            import halotags as ht
            t = json.loads(table_path(m).read_text(encoding="utf-8"))
            ok, dropped = verify_tier_b(ht.load_map(m), t.get("tier_b", []), m)
            t["tier_b_ok"], t["tier_b_dropped"] = ok, {str(k): v for k, v in sorted(dropped.items())}
            table_path(m).write_text(json.dumps(t, indent=0) + "\n", encoding="utf-8")
            print(f"{m}: {len(ok)} of {len(t.get('tier_b', []))} tier B tags verified, {len(dropped)} dropped")
            continue
        if not (built / m / "models.pak").exists():
            print(f"{m}: no baked data here, skipped")
            continue
        game = None
        only = None
        if m == "a10" or a.write:   # a10 keeps only the metal relief family; --write verifies tier B from the tags
            import halotags as ht
            import metal_relief
            game = ht.load_map(m)
            if m == "a10":
                only = set(metal_relief.relief_table(game))
        tags, tier_b = derive(built / m, only)
        if m == "a10":
            tier_b = [t for t in tier_b if t in only]
        if a.check:
            t = json.loads(table_path(m).read_text(encoding="utf-8")) if table_path(m).exists() else {}
            same = bool(t) and t["tags"] == tags and t.get("tier_b", []) == tier_b
            print(f"{m}: {len(tags)} + {len(tier_b)} tier B tags {'match' if same else 'DIFFER from the committed table'}")
            bad += not same
        elif a.write:
            TABLES.mkdir(exist_ok=True)
            ok, dropped = verify_tier_b(game, tier_b, m)
            table_path(m).write_text(json.dumps({"map": m, "tags": tags, "tier_b": tier_b, "tier_b_ok": ok, "tier_b_dropped": {str(k): v for k, v in sorted(dropped.items())}}, indent=0) + "\n", encoding="utf-8")
            print(f"{m}: wrote {len(tags)} tier A + {len(tier_b)} tier B tags, {len(ok)} verified, {len(dropped)} dropped")
        else:
            print(f"{m}: tier A {len(tags)} {tags}; tier B {len(tier_b)} {tier_b}")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
