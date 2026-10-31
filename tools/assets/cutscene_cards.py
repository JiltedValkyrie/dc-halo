#!/usr/bin/env python3
"""Cutscene cards: the impostor atlases a map's baked scenes ask for, and nothing else (her ruling 2026-10-30).

  python tools/assets/cutscene_cards.py --map a10 [--assets DIR]

Impostors are deprecated in gameplay, FIREFIGHT and OUTPOST (2026-10-29, docs/archive/graphics/IMPOSTORS.md). Her ruling 2026-10-30, after x10's bridge
shot fell from 30 fps (b10) to ~19 when the editor's card rows became meshes: a cutscene card row draws its card again, exactly as b10.
This step keeps, from the full bake (bake_impostors.py -> impostors.pak, never staged now), the rows of the models that a baked scene
requests as a card, the same set the runtime asks for (src/level.c model_card_requested in a cutscene):
  - a cinematics.bin actor whose REPRESENTATION event is 2 (card) while it is not hidden: src/cinematic.c cinematic_model_uses, the
    editor's 'card' representation rows (cutscene_profiles.py) baked into the events;
  - a .pl placement row whose byte 29 bits 0-1 are 2 (card) and bit 4 (hidden in cutscenes) is clear: level.c placement_card,
    counted only in a cutscene.
The blobs are copied byte for byte (the same atlases as the full bake, so a10 equals b10's), the pak format is DCIP as before.

Output: <assets>/cutscene_cards.pak (staged; level.c load_cards reads it in a cutscene only) and cutscene_cards.json (kept rows, sizes,
the card rows that asked, the requested models with no atlas: those keep the far mesh fallback, level.c card_far).
"""
import argparse
import json
import struct
import sys
import zlib
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
OP_BSP, OP_CAMERA, OP_CREATE, OP_DESTROY, OP_CLEAR, OP_HIDE, OP_REPRESENTATION, OP_ATTACH, OP_DETACH = 1, 2, 3, 4, 10, 25, 18, 13, 14   # src/cinematic.c op enum
NO_HELD_CARD_PARENTS = ("characters\\captain\\captain", "characters\\cortana\\cortana", "characters\\cortana\\halo_enhanced\\halo_enhanced")   # level.c cine_held_card_test
PL_REP_CARD, PL_HIDDEN = 2, 0x10   # convert_placements.py byte 29: representation bits 0-1, hidden in cutscenes bit 4
PAK_NAME = "cutscene_cards.pak"


def cinematic_card_tags(path, weapons=frozenset(), names=None):
    """{model tag: [object index, ...]} of the actors a REPRESENTATION = 2 event makes a card while they are not hidden (any scene, any BSP), and of the
    weapons attached to a hand that is not the captain's or Cortana's (level.c cine_held_card_test, CINE_HELD_CARDS: a held gun is its card, as b10)."""
    names = names or {}
    out = {}
    if not path.is_file():
        return out
    data = path.read_bytes()
    magic, version, scenes, count, size, _ = struct.unpack_from("<4s5I", data)
    if magic != b"DCCI" or size != 48 or len(data) != 24 + scenes * 16 + count * 48:
        raise ValueError(f"{path}: not a DCCI pack")
    base = 24 + scenes * 16
    for s in range(scenes):
        first, n = struct.unpack_from("<2I", data, 24 + s * 16)
        active = {}   # object -> [model, hidden]
        for i in range(first, first + n):
            _tick, op, arg, aux = struct.unpack_from("<4I", data, base + i * 48)
            if op == OP_CREATE:
                active[arg] = [aux, False]
            elif op == OP_HIDE and arg in active:
                active[arg][1] = True
            elif op == OP_DESTROY:
                active.pop(arg, None)
            elif op == OP_CLEAR:
                active.clear()
            elif op == OP_REPRESENTATION and aux == 2 and arg in active and not active[arg][1]:
                out.setdefault(active[arg][0], []).append(arg)
            elif op == OP_ATTACH and arg in active and aux in active and active[arg][0] in weapons and names.get(active[aux][0]) not in NO_HELD_CARD_PARENTS:
                out.setdefault(active[arg][0], []).append(arg)
    return out


def placement_card_tags(bsp_dir):
    """{model tag: [(bsp, row), ...]} of the .pl rows marked card and not hidden in cutscenes."""
    out = {}
    for pl in sorted(bsp_dir.glob("*.pl")):
        data = pl.read_bytes()
        if len(data) < 8 or data[:4] != b"DCPL":
            continue
        count = struct.unpack_from("<I", data, 4)[0]
        row = next((r for r in (48, 32) if len(data) == 8 + count * r), 0)
        for i in range(count if row else 0):
            tag = struct.unpack_from("<I", data, 8 + i * row)[0]
            flags = data[8 + i * row + 29]
            if (flags & 3) == PL_REP_CARD and not flags & PL_HIDDEN:
                out.setdefault(tag, []).append((pl.stem, i))
    return out


def read_dcip(data):
    if data[:4] != b"DCIP":
        raise ValueError("impostors.pak: not a DCIP pak")
    count = struct.unpack_from("<I", data, 4)[0]
    return [struct.unpack_from("<3I", data, 8 + i * 12) for i in range(count)]


def write_dcip(rows):
    """rows: [(tag, blob)] -> DCIP bytes (32 B aligned blobs, as bake_impostors.py writes)."""
    head = 8 + len(rows) * 12
    off = (head + 31) & ~31
    table, body = [], bytearray()
    for tag, blob in rows:
        table.append((tag, off + len(body), len(blob)))
        body += blob
        body += b"\0" * (((len(body) + 31) & ~31) - len(body))
    out = bytearray(b"DCIP" + struct.pack("<I", len(rows)))
    for t in table:
        out += struct.pack("<3I", *t)
    out += b"\0" * (off - len(out))
    return bytes(out + body)


def stale_rows(assets, tags):
    """The kept atlases whose impostors.json model_crc is not the crc32 of today's models.pak blob (a model changed since the bake: rebake
    with build_map.py --only impostors,cutscene-cards). Warning only: the card still draws, from the older model."""
    try:
        baked = {i["tag"]: i.get("model_crc") for i in json.loads((assets / "impostors.json").read_text())}
        data = (assets / "models.pak").read_bytes()
    except (OSError, ValueError):
        return []
    table = {}
    for i in range(struct.unpack_from("<I", data, 4)[0]):
        tag, off, size = struct.unpack_from("<III", data, 8 + 12 * i)
        table[tag] = zlib.crc32(data[off:off + size])
    return [t for t in tags if baked.get(t) is not None and table.get(t) is not None and baked[t] != table[t]]


def held_weapons(assets):
    """The weapons.bin kinds' third person model tags (weapons.json, export_weapons.py): what level.c cine_held_card_test calls a weapon."""
    try:
        return frozenset(w["model"] for w in json.loads((assets / "weapons.json").read_text())["weapons"] if "model" in w)
    except (OSError, ValueError, KeyError):
        return frozenset()


def model_names(assets):
    try:
        return {i["tag"]: i["name"] for i in json.loads((assets / "models.json").read_text())}
    except (OSError, ValueError, KeyError):
        return {}


def build(assets):
    full = assets / "impostors.pak"
    cine = cinematic_card_tags(assets / "campaign" / "cinematics.bin", held_weapons(assets), model_names(assets))
    plc = placement_card_tags(assets / "bsp")
    wanted = sorted(set(cine) | set(plc))
    rows, missing = [], []
    data = full.read_bytes() if full.is_file() else b""
    table = {t: (o, s) for t, o, s in read_dcip(data)} if data else {}
    for tag in wanted:
        if tag in table:
            o, s = table[tag]
            rows.append((tag, data[o:o + s]))
        else:
            missing.append(tag)
    pak = write_dcip(rows)
    if rows or (assets / PAK_NAME).is_file():   # a map with no card row gets no pak (nothing staged); one that had rows is rewritten, never left stale
        (assets / PAK_NAME).write_bytes(pak)
    info = {"rows": [{"tag": t, "bytes": len(b), "cinematic_objects": cine.get(t, []), "pl_rows": [list(x) for x in plc.get(t, [])]} for t, b in rows],
            "no_atlas": missing, "stale": stale_rows(assets, [t for t, _ in rows]), "pak_bytes": len(pak), "full_pak_bytes": len(data)}
    (assets / "cutscene_cards.json").write_text(json.dumps(info, indent=1))
    return info


def main(argv=None):
    p = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    p.add_argument("--map", default="a10")
    p.add_argument("--assets")
    a = p.parse_args(argv)
    assets = Path(a.assets) if a.assets else ROOT / "assets_build" / a.map
    info = build(assets)
    print(f"cutscene cards ({a.map}): {len(info['rows'])} atlases, {info['pak_bytes']} bytes (full bake {info['full_pak_bytes']}); no atlas: {info['no_atlas']}; "
          f"baked from an older model: {info['stale']}")


if __name__ == "__main__":
    sys.exit(main())
