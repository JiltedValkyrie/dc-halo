#!/usr/bin/env python3
"""The found-skull pickup's model: weapons\\ball\\ball (CE's Oddball ball, which IS the skull) appended to the maps that hold a skull place (GitHub #33; Halo: DCE DEPARTURE, addition).

  python tools/assets/skull_model.py [--map c40] [--source bloodgulch]     # the `skull-model` build step; default: every map named in skull_places.json

One shape for all seven skulls, no tint (Lead call 2026-11-06). The campaign maps' tags do not hold the ball, so its model is read from the Xbox multiplayer map `--source`
(bloodgulch: model tag 1588), converted with the converters' own code (convert_models.convert, LOW geometry only: 358 vertices / 392 triangles) and appended, like custom_models.py
appends an actor, to assets_build/<map>:
  models.pak     + one DCMD under the new model tag; its single shader points at a texture ALREADY resident in the map (skull_model_textures.json: the surface beside the skull's place),
                   the ball's own UVs map onto it, the detail layer is dropped (no detail map, not eligible)
  tagindex.bin   + one `mode` row `weapons\\ball\\ball` (the runtime finds the model by named_tag("edom", name))
  models.json   + a row (the editor and the converters see the model)
No bitmap of its own (Lead call 2026-11-06, her idea: DEPARTURE, reuse of a resident asset): 0 KB VRAM, 0 KB disc bitmap. An older build's own bitmap row (a 32 x 32 map) is taken out again.
It is idempotent: its own row is found by name, reused (same tag number) and replaced. custom_models.apply slices the tagindex back to the retail count, so this step
runs AFTER custom-models / preferred-models (build_map.py order) and any rebake of tags / models / bitmaps / custom-models runs it again.
Cost per map: RAM about 11.5 KB (the DCMD), VRAM 0, disc 11.5 KB (the numbers are in skull_model.json)."""
from __future__ import annotations

import argparse
import json
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import custom_models as cust  # noqa: E402
import export_skulls as E  # noqa: E402

ROOT = Path(__file__).resolve().parents[2]
MODEL_NAME = "weapons\\ball\\ball"
OLD_BITMAP_NAME = "weapons\\ball\\bitmaps\\gameball_skull"   # the own 32 x 32 map of the first version: taken out again
TEXTURES = Path(__file__).with_name("skull_model_textures.json")   # map -> the name of the resident bitmap its skull wears
SOURCE_MAP = "bloodgulch"
SOURCE_MODEL = 1588
NONE = 0xFFFFFFFF
TARGET_TRIS = 120   # Lead call 2026-11-06 (Parity memory gate): about 4 KB RAM per map, silhouette still readable at 5 m


def build_source(source=SOURCE_MAP):
    """-> (model blob, stats) from the Xbox map (the low geometry, converted by convert_models.py)."""
    import halotags as ht
    import convert_models as cm
    m = ht.load_map(source)
    model = {t.index: t for t in m.tags}[SOURCE_MODEL]
    if model.path != MODEL_NAME:
        raise SystemExit(f"{source}: tag {SOURCE_MODEL} is not the ball ({model.path})")
    cm.DECIMATE = (TARGET_TRIS / 392, None)   # the ball's low geometry is 392 triangles in one part; quadric collapse down to ~TARGET_TRIS
    try:
        blob, stats, _data = cm.convert(m, model, True)
    finally:
        cm.DECIMATE = None
    return blob, stats


def texture_name(name):
    """The resident bitmap the map's skull wears (skull_model_textures.json)."""
    table = json.loads(TEXTURES.read_text(encoding="utf-8"))
    if name not in table:
        raise SystemExit(f"{TEXTURES.name} names no texture for {name}")
    return table[name]


def retarget(blob, bitmap_tag):
    """The DCMD with its one shader on `bitmap_tag` and no detail layer (convert_models layout: 9 section offsets from byte 48, detail table at @72 / @76, shader 16 B <IHHII>)."""
    out = bytearray(blob)
    offs = struct.unpack_from("<9I", out, 48)
    count = struct.unpack_from("<H", out, 12)[0]   # shaders
    if count != 1:
        raise SystemExit(f"the ball model has {count} shaders, expected 1")
    _tag, perm, _kind, _base, flags = struct.unpack_from("<IHHII", out, offs[4])
    struct.pack_into("<IHHII", out, offs[4], bitmap_tag, perm, 0, bitmap_tag, flags & 1)   # opaque; only the two-sided bit survives
    detail_off, detail_count = struct.unpack_from("<II", out, 72)
    for i in range(detail_count):
        struct.pack_into("<IfffBBH", out, detail_off + 20 * i, NONE, 0.0, 0.0, 0.0, 0, 0, 0)
    return bytes(out)


def apply(root, source=SOURCE_MAP, built=None, texture=None):
    """Append (or replace) the ball in the built files of `root`. Returns the report dict."""
    root = Path(root)
    blob, stats = built or build_source(source)
    tagindex = cust.read_tagindex((root / "tagindex.bin").read_bytes())
    wanted = texture or texture_name(root.name)
    bitmap_rows = [i for i, (cls, name, _f) in enumerate(tagindex) if cls == b"mtib" and name == wanted]
    if len(bitmap_rows) != 1:
        raise cust.CustomModelError(f"{root.name}: the bitmap {wanted!r} is in the tagindex {len(bitmap_rows)} times (skull_model_textures.json)")
    btag = bitmap_rows[0]
    bitmaps = cust.read_bitmaps((root / "bitmaps.pak").read_bytes())
    if not any(r[0] == btag for r in bitmaps):
        raise cust.CustomModelError(f"{root.name}: bitmap {wanted!r} (tag {btag}) is not in bitmaps.pak")
    old = [i for i, (cls, name, _f) in enumerate(tagindex) if cls == b"mtib" and name == OLD_BITMAP_NAME]
    old_tag = old[0] if old else None
    if old_tag is not None:   # the first version's own map: its bitmaps.pak entry, json row and (it is the last tagindex row) the tagindex row go
        if old_tag != len(tagindex) - 1:
            raise cust.CustomModelError(f"{root.name}: the old skull bitmap row {old_tag} is not the last tagindex row; rebuild the map")
        tagindex = tagindex[:old_tag]
        bitmaps = [r for r in bitmaps if r[0] != old_tag]
    names = {(cls, name): i for i, (cls, name, _f) in enumerate(tagindex)}
    mtag = names.get((b"edom", MODEL_NAME))
    if mtag is None:
        mtag = len(tagindex)
        tagindex.append((b"edom", MODEL_NAME, 1))
    if mtag > cust.MAX_TAG:
        raise cust.CustomModelError(f"tag {mtag} does not fit 16 bits")
    models = [(t, b) for t, b in cust.read_models((root / "models.pak").read_bytes()) if t != mtag]
    if len(models) + 1 > 1024:
        raise cust.CustomModelError(f"models.pak would hold {len(models) + 1} models (the runtime reads at most 1024)")
    model_blob = retarget(blob, btag)
    models.append((mtag, model_blob))
    mj = [r for r in json.loads((root / "models.json").read_text(encoding="utf-8")) if r.get("tag") != mtag]
    bj = [r for r in json.loads((root / "bitmaps.json").read_text(encoding="utf-8")) if r.get("tag") != old_tag]
    mj.append(dict(tag=mtag, name=MODEL_NAME, **{k: stats[k] for k in ("nodes", "regions", "perms", "markers", "parts", "vertices", "triangles")},
                   bytes=len(model_blob), shaders=[], skull=True))
    (root / "models.pak").write_bytes(cust.write_models(models))
    (root / "bitmaps.pak").write_bytes(cust.write_bitmaps(bitmaps))
    (root / "tagindex.bin").write_bytes(cust.write_tagindex(tagindex))
    (root / "models.json").write_text(json.dumps(mj, indent=1), encoding="utf-8")
    (root / "bitmaps.json").write_text(json.dumps(bj, indent=1), encoding="utf-8")
    report = {"model_tag": mtag, "bitmap_tag": btag, "bitmap": wanted, "model_bytes": len(model_blob), "bitmap_bytes": 0, "vram_bytes": 0,
              "vertices": stats["vertices"], "triangles": stats["triangles"], "source": source}
    (root / "skull_model.json").write_text(json.dumps(report, indent=1), encoding="utf-8")
    return report


def main(argv=None):
    ap = argparse.ArgumentParser()
    ap.add_argument("--map")
    ap.add_argument("--source", default=SOURCE_MAP)
    ap.add_argument("--assets", help="assets_build folder holding the map folders (default: this project's)")
    a = ap.parse_args(argv)
    _skulls, places = E.load()
    maps = [a.map] if a.map else sorted({p["map"] for p in places})
    built = build_source(a.source)
    base = Path(a.assets) if a.assets else ROOT / "assets_build"
    for name in maps:
        r = apply(base / name, a.source, built)
        print(f"{name}: skull model tag {r['model_tag']} ({r['model_bytes']} B, {r['triangles']} tris) wears bitmap tag {r['bitmap_tag']} {r['bitmap']} (0 B VRAM)")


if __name__ == "__main__":
    main()
