#!/usr/bin/env python3
"""The found-skull pickup's model: weapons\\ball\\ball (CE's Oddball ball, which IS the skull) appended to the maps that hold a skull place (GitHub #33; Halo: DCE DEPARTURE, addition).

  python tools/assets/skull_model.py [--map c40] [--source bloodgulch]     # the `skull-model` build step; default: every campaign map (the places' maps and, since #474, the rest: HEAD START)

One shape for all seven skulls, no tint (Lead call 2026-11-06). The campaign maps' tags do not hold the ball, so its model is read from the Xbox multiplayer map `--source`
(bloodgulch: model tag 1588), converted with the converters' own code (convert_models.convert, LOW geometry only: 358 vertices / 392 triangles) and appended, like custom_models.py
appends an actor, to assets_build/<map>:
  models.pak     + one DCMD under the new model tag; its single shader points at a texture ALREADY resident in the map (skull_model_textures.json: the surface beside the skull's place),
                   the ball's own UVs map onto it, the detail layer is dropped (no detail map, not eligible)
  tagindex.bin   + one `mode` row `weapons\\ball\\ball` (the runtime finds the model by named_tag("edom", name))
  models.json   + a row (the editor and the converters see the model)
#214 (her b5 boot: the skulls wore the floor beside them and she could not see them): the ball wears its OWN base map again, the retail Oddball skull texture (shader
`weapons\\ball\\shaders\\bone`, bitmap `weapons\\ball\\bitmaps\\gameball_l00`, 512 x 512 DXT1 in the Xbox map) boxed down to 32 x 32 RGB565, twiddled, with its mip chain: a new
bitmap row in bitmaps.pak / bitmaps.json / tagindex.bin per map (2,736 B on the disc, RAM and VRAM; 0 runtime code: the DCMD shader just points at the new tag).
`--floor-texture` keeps the older look (the surface beside the place, skull_model_textures.json, 0 KB VRAM). An older build's first own row `gameball_skull` is taken out again.
It is idempotent: its own row is found by name, reused (same tag number) and replaced. custom_models.apply slices the tagindex back to the retail count, so this step
runs AFTER custom-models / preferred-models (build_map.py order) and any rebake of tags / models / bitmaps / custom-models runs it again.
Cost per map: the DCMD about 11.5 KB RAM / disc, plus the own map 2,736 B (RAM + VRAM + disc) unless --floor-texture (the numbers are in skull_model.json).

#331 (her b7: the held skull should use the oddball arm set, idle / walk / melee): the ball's FIRST PERSON graph `weapons\\ball\\fp\\fp` (OpenCE: the ball is a weapon whose first person
animations pose the Chief's hands and the ball, 38 nodes = the hands' 37 + `frame skull`) is baked into the same maps' anims.pak, three rows (keys below), clips first-person idle,
melee, moving, overlays and ready (the 83 frame `posing` clip is left out: 14.6 KB, never played). The runtime (level.c viewmodel_init, Senior) makes the held pair from them:
  GRAPH_KEY | BALL_FP_ANTR_KEY   'DCN2' of the five clips (the graph's own node list)
  BALL_GUN_KEY  | skull model tag   'DCAR' of the skull model's node 0 over that graph: the node `frame skull`
  BALL_ARMS_KEY | skull model tag   'DCAR' of the hands (characters\\cyborg\\fp\\fp of the map) over that graph, by node name
No tag, no models.pak or tagindex row: nothing but anims.pak rows (they do not touch the world skull, which has no rig). Idempotent (its own keys are replaced); convert_anims and
custom_models rewrite anims.pak, so it runs here, after them (build_map.py order, skull-model)."""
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
OWN_BITMAP_NAME = "weapons\\ball\\bitmaps\\gameball_l00"   # the retail name of the ball's base map: the new row's name
OWN_SIDE = 32   # texels a side; 32 x 32 PAL8, no mips: 1,024 B palette + 1,024 B texels = 2,048 B on disc, 1,024 B of VRAM (her pick 2026-11-24, #474)
PAL8_HEAD = 1024   # convert_bitmaps.PAL8_HEAD, level.c TEX_PAL8_HEAD: 256 ARGB8888 palette entries
F_TWIDDLE, F_PAL0 = 1, 16   # pak flags: twiddled; src/level.c TEX_F_PAL0: the PAL8 palette goes to bank 0 (entries 0..255), not the volume light's bank 3. Nothing else writes entries 0..255 in a level
SOURCE_MAP = "bloodgulch"
SOURCE_MODEL = 1588
NONE = 0xFFFFFFFF
BALL_FP_NAME = "weapons\\ball\\fp\\fp"   # the ball weapon's first person animations (antr) in the Xbox map
BALL_FP_ANTR_KEY = 0x0F000001      # the baked graph's antr number in anims.pak (GRAPH_KEY | it; far above any tag index, which are 16 bits)
BALL_GUN_KEY = 0xB0000000          # | the skull model's tag: the model's rig over the ball graph (the node `frame skull`)
BALL_ARMS_KEY = 0xD0000000         # | the skull model's tag: the hands over the ball graph
BALL_SKULL_NODE = "frame skull"
BALL_CLIPS_DROPPED = ("first-person posing",)   # 83 frames x 176 B, never played in the field
ARM_SET = Path(__file__).with_name("skull_arm_set.json")   # #474: the clips her RAM pick leaves out too (drop_clips, default none)
BALL_CLIPS_KNOWN = ("first-person idle", "first-person melee", "first-person moving", "first-person overlays", "first-person ready")
GRAPH_KEY = 0x80000000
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


def dropped_clips():
    """The ball graph clip names not baked: the never played posing clip and the drop_clips of skull_arm_set.json (a name outside BALL_CLIPS_KNOWN is an error, a typo would cut nothing)."""
    names = list(json.loads(ARM_SET.read_text(encoding="utf-8")).get("drop_clips", []))
    bad = [n for n in names if n not in BALL_CLIPS_KNOWN]
    if bad:
        raise SystemExit(f"{ARM_SET.name}: unknown clip {bad} (known: {list(BALL_CLIPS_KNOWN)})")
    return list(BALL_CLIPS_DROPPED) + names


def build_ball_fp(source=SOURCE_MAP):
    """-> dict(graph = the DCN2 blob of the ball's first person clips, names = its node names, clips = [the clip names baked], dropped = [..]) from the Xbox map's tags.pak."""
    import anim_lib as al
    import convert_anims as ca
    import convert_collision as cc
    import halotags as ht
    m = ht.load_map(source)
    antr = [t for t in m.tags if t.cls == "antr" and t.path == BALL_FP_NAME]
    if len(antr) != 1:
        raise SystemExit(f"{source}: {len(antr)} animation graphs named {BALL_FP_NAME}")
    blob = cc.read_pak(ROOT / "assets_build" / source)[antr[0].index][1]
    _nodes, clips = al.load_antr(blob)
    keep = {i for i, a in enumerate(clips) if a.name not in dropped_clips() and a.data is not None and a.frames > 0}
    graph, count, names = ca.bake_graph(blob, keep=keep)
    if BALL_SKULL_NODE not in names:
        raise SystemExit(f"{BALL_FP_NAME}: no node {BALL_SKULL_NODE!r}")
    return dict(graph=graph, names=names, clips=[clips[i].name for i in sorted(keep)], dropped=[a.name for i, a in enumerate(clips) if i not in keep], count=count)


def ball_fp_rows(root, mtag, ball, model_nodes_of_arms):
    """The three anims.pak rows (key, blob) of the held skull for the map folder `root`: model_nodes_of_arms = the map's hands model nodes (halotags dicts with "name")."""
    import convert_anims as ca
    models = dict(cust.read_models((root / "models.pak").read_bytes()))
    skull = models[mtag]
    nodes = struct.unpack_from("<8H", skull, 4)[0]
    index = ball["names"].index(BALL_SKULL_NODE)
    gun = struct.pack("<4sIHH", b"DCAR", BALL_FP_ANTR_KEY, nodes, 0) + bytes([index] + [255] * (nodes - 1))
    gun += b"\0" * (-len(gun) % 4)
    arms, missing = ca.bake_map(BALL_FP_ANTR_KEY, ball["names"], model_nodes_of_arms)
    return [(GRAPH_KEY | BALL_FP_ANTR_KEY, ball["graph"]), (BALL_GUN_KEY | mtag, gun), (BALL_ARMS_KEY | mtag, arms)], missing


def apply_ball_fp(root, mtag, ball, arms_nodes):
    """Replace this step's anims.pak rows (found by key) with fresh ones. -> report dict."""
    root = Path(root)
    rows, missing = ball_fp_rows(root, mtag, ball, arms_nodes)
    keys = {k for k, _ in rows} | {BALL_GUN_KEY | mtag, BALL_ARMS_KEY | mtag}
    old = [(k, b) for k, b in cust.read_anims((root / "anims.pak").read_bytes()) if k not in keys]
    (root / "anims.pak").write_bytes(cust.write_anims(old + rows))
    return {"graph_bytes": len(ball["graph"]), "rig_bytes": len(rows[1][1]) + len(rows[2][1]), "clips": ball["clips"], "dropped": ball["dropped"], "hand_nodes_unmapped": missing,
            "keys": ["0x%08X" % k for k, _ in rows]}


def build_bitmap(source=SOURCE_MAP, side=OWN_SIDE):
    """-> (bitmaps.pak row, bitmaps.json data row, PIL RGB image of level 0) for the ball's own base map from the Xbox map: the shader's base bitmap, boxed down to side x side
    (an area average, no aliasing), then convert_bitmaps' own pal8_encode (256 ARGB8888 entries by k-means, twiddled index bytes, one level, no mips: the skull is small on screen and a
    mip chain costs 1.4 times the base). fmt 4 on palette bank 0 (F_PAL0). The image returned is the unquantised level 0."""
    import halotags as ht
    import convert_bsp as cb
    import convert_bitmaps as cbm
    import numpy as np
    from PIL import Image
    m = ht.load_map(source)
    tags = {t.index: t for t in m.tags}
    shaders = tags[SOURCE_MODEL].node["shaders"]
    if len(shaders) != 1:
        raise SystemExit(f"{source}: the ball model has {len(shaders)} shaders, expected 1")
    base, _kind = cb.base_map(shaders[0]["shader"])
    bm = tags[base]
    if not bm.path.endswith("gameball_l00"):
        raise SystemExit(f"{source}: the ball's base map is {bm.path}, expected gameball_l00")
    bd = bm.node["bitmap data"][0]
    img = cbm.decode_raw(m, bd).convert("RGB")
    small = img.resize((side, side), Image.BOX)
    blob = cbm.pal8_encode(np.asarray(small.convert("RGBA"), dtype=np.uint8))
    flags = F_TWIDDLE | F_PAL0   # no mips
    row = (0, 0, bd["width"], bd["height"], side, cbm.FMT_PAL8, flags, 1, blob, 0)   # tag filled in by apply()
    data = {"w": bd["width"], "h": bd["height"], "format": "pal8", "side": side, "height": 0, "fmt": cbm.FMT_PAL8, "flags": flags, "mips": 1, "bytes": len(blob), "cat": "skull"}
    return row, data, small


def texture_name(name):
    """The resident bitmap the map's skull wears (skull_model_textures.json)."""
    table = json.loads(TEXTURES.read_text(encoding="utf-8"))
    if name not in table:
        raise SystemExit(f"{TEXTURES.name} names no texture for {name}")
    return table[name]


def retarget(blob, bitmap_tag):
    """The DCMD with its one shader on `bitmap_tag` and no detail layer (convert_models layout: 9 section offsets from byte 36, detail table at @72 / @76, shader 16 B <IHHII>)."""
    out = bytearray(blob)
    offs = struct.unpack_from("<9I", out, 36)
    count = struct.unpack_from("<H", out, 12)[0]   # shaders
    if count != 1:
        raise SystemExit(f"the ball model has {count} shaders, expected 1")
    _tag, perm, _kind, _base, flags = struct.unpack_from("<IHHII", out, offs[4])
    struct.pack_into("<IHHII", out, offs[4], bitmap_tag, perm, 0, bitmap_tag, flags & 1)   # opaque; only the two-sided bit survives
    detail_off, detail_count = struct.unpack_from("<II", out, 72)
    for i in range(detail_count):
        struct.pack_into("<IfffBBH", out, detail_off + 20 * i, NONE, 0.0, 0.0, 0.0, 0, 0, 0)
    return bytes(out)


def apply(root, source=SOURCE_MAP, built=None, texture=None, own=None, ball=None):
    """Append (or replace) the ball in the built files of `root`. `own` = build_bitmap()'s (row, data, image): the ball wears its own new map; None: the resident `texture` of
    the map (skull_model_textures.json). Returns the report dict."""
    root = Path(root)
    blob, stats = built or build_source(source)
    tagindex = cust.read_tagindex((root / "tagindex.bin").read_bytes())
    bitmaps = cust.read_bitmaps((root / "bitmaps.pak").read_bytes())
    if own is None:
        wanted = texture or texture_name(root.name)
        bitmap_rows = [i for i, (cls, name, _f) in enumerate(tagindex) if cls == b"mtib" and name == wanted]
        if len(bitmap_rows) != 1:
            raise cust.CustomModelError(f"{root.name}: the bitmap {wanted!r} is in the tagindex {len(bitmap_rows)} times (skull_model_textures.json)")
        btag = bitmap_rows[0]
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
    own_bj = None
    if own is not None:   # the ball's own map: its tagindex row is found by name (a rebuild reuses the tag), else appended; an old row of the same tag is replaced
        wanted = OWN_BITMAP_NAME
        btag = names.get((b"mtib", wanted))
        if btag is None:
            btag = len(tagindex)
            tagindex.append((b"mtib", wanted, 1))
            names[(b"mtib", wanted)] = btag
        row, own_bj, _img = own
        bitmaps = [r for r in bitmaps if r[0] != btag] + [(btag,) + tuple(row[1:])]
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
    bj = [r for r in json.loads((root / "bitmaps.json").read_text(encoding="utf-8")) if r.get("tag") != old_tag and not (own is not None and r.get("tag") == btag)]
    if own_bj is not None:
        bj.append(dict(tag=btag, name=wanted, type="2d textures", usage="default", sequences=[dict(name="", first=0, count=1, sprites=[])], data=[own_bj]))
    mj.append(dict(tag=mtag, name=MODEL_NAME, **{k: stats[k] for k in ("nodes", "regions", "perms", "markers", "parts", "vertices", "triangles")},
                   bytes=len(model_blob), shaders=[], skull=True))
    (root / "models.pak").write_bytes(cust.write_models(models))
    (root / "bitmaps.pak").write_bytes(cust.write_bitmaps(bitmaps))
    (root / "tagindex.bin").write_bytes(cust.write_tagindex(tagindex))
    (root / "models.json").write_text(json.dumps(mj, indent=1), encoding="utf-8")
    (root / "bitmaps.json").write_text(json.dumps(bj, indent=1), encoding="utf-8")
    report = {"model_tag": mtag, "bitmap_tag": btag, "bitmap": wanted, "own_bitmap": own is not None, "bitmap_format": "pal8" if own is not None else "", "model_bytes": len(model_blob),
              "bitmap_bytes": len(own[0][8]) if own is not None else 0, "vram_bytes": len(own[0][8]) - PAL8_HEAD if own is not None else 0,   # the palette goes to the PVR palette RAM, the texels alone to VRAM
              "vertices": stats["vertices"], "triangles": stats["triangles"], "source": source}
    if ball is not None and (root / "anims.pak").is_file():   # #331: the held skull's oddball arm set (anims.pak rows only)
        import halotags as ht
        arms = [t for t in ht.load_map(root.name).tags if t.cls == "mode" and t.path == "characters\\cyborg\\fp\\fp"]
        if len(arms) != 1:
            raise cust.CustomModelError(f"{root.name}: {len(arms)} models named characters\\cyborg\\fp\\fp (the hands)")
        report["ball_fp"] = apply_ball_fp(root, mtag, ball, arms[0].node["nodes"])
    (root / "skull_model.json").write_text(json.dumps(report, indent=1), encoding="utf-8")
    return report


def main(argv=None):
    ap = argparse.ArgumentParser()
    ap.add_argument("--map")
    ap.add_argument("--source", default=SOURCE_MAP)
    ap.add_argument("--floor-texture", action="store_true", help="the older look: the ball wears a bitmap already resident in the map (skull_model_textures.json), no bitmap of its own")
    ap.add_argument("--proof", help="folder for the proof pictures (the 32 x 32 map, 16x)")
    ap.add_argument("--assets", help="assets_build folder holding the map folders (default: this project's)")
    a = ap.parse_args(argv)
    _skulls, places = E.load()
    maps = [a.map] if a.map else sorted(set(E.CAMPAIGN) | {p["map"] for p in places})   # #474: every campaign map, not only the ones with a place
    built = build_source(a.source)
    own = None if a.floor_texture else build_bitmap(a.source)
    ball = build_ball_fp(a.source)
    if own is not None and a.proof:
        Path(a.proof).mkdir(parents=True, exist_ok=True)
        own[2].resize((OWN_SIDE * 16, OWN_SIDE * 16), 0).save(Path(a.proof) / "gameball_l00_32.png")   # 0 = NEAREST
    base = Path(a.assets) if a.assets else ROOT / "assets_build"
    for name in maps:
        r = apply(base / name, a.source, built, own=own, ball=ball)
        print(f"{name}: skull model tag {r['model_tag']} ({r['model_bytes']} B, {r['triangles']} tris) wears bitmap tag {r['bitmap_tag']} {r['bitmap']} ({r['vram_bytes']} B VRAM)"
              + (f"; ball fp graph {r['ball_fp']['graph_bytes']} B + rigs {r['ball_fp']['rig_bytes']} B in anims.pak" if "ball_fp" in r else ""))


if __name__ == "__main__":
    main()
