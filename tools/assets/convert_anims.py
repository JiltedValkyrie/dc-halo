#!/usr/bin/env python3
"""Bake the antr animation graphs used by the a10 bipeds and first-person weapons for the engine's own scheme.

  python tools/assets/convert_anims.py [--map a10]

The engine animates a *graph* (OpenCE models/model_animations.c): every animation gives each graph node a local orientation,
the graph's own node tree turns those into matrices, and a model node takes the matrix of the graph node with the same name
(interface/first_person_weapons.c model_build_remapping_table_for_animation_graph).  So the first-person gun (7 nodes) and the
Chief's hands (37 nodes) are both just models over the weapon's graph (42 nodes): no hierarchy is baked into a model.

Output: assets_build/<map>/anims.pak   'DCAP' | count | count x {key u32, offset u32, size u32} | blobs (32 byte aligned)
  key 0x80000000 | antr tag index          'DCN2' graph blob
  key model tag index                      'DCAR' model map of a biped / first-person weapon  (its graph: antr tag in the blob)
  key 0x40000000 | fp weapon model tag     'DCAR' map of the first-person hands over that weapon's graph
  key 0xC0000000 | antr tag index          'DCWC' the biped graph's `stand` seat weapon classes (stance clips)
'DCN2' (little endian):
  0 'DCN2', 4 node_count u16, 6 anim_count u16, 8 slots int16[28] (first person weapon animation slot -> animation, -1),
  64 parents int16[node_count] (root -1, parent < node; padded to 4), then anim_count x 48:
  name[32], frames u16, loop_frame u16, next s16, type u16 (0 base, 1 overlay, 2 replacement), data_offset u32, pad 4
  animation data: node flags (1 byte per node, padded to 4; bit0 rotation, bit1 translation animated),
                  defaults per node {int16 quat xyzw /32767 x4, f32 pos x3}, then per frame the animated nodes' {rot 8 B, pos 12 B}
'DCAR': 'DCAR', antr_tag u32, count u16, pad u16, map u8[count] (graph node index, 255 none), padded to 4.
'DCWC': 'DCWC', count u16, pad u16, count x {weapon type label char[16] (NUL padded, "" = unarmed), idle s16, move s16}: for each
        weapon type label of the `stand` seat's weapon classes, the class's idle (slot 0) and move-front (slot 8, units.h) clip as
        DCN2 animation indices (-1 none). A label in several classes keeps the last class (units.c:8151
        unit_set_or_test_seat_and_weapon_label). The runtime picks an actor's stance from its weapon's label (src/anim.c
        anim_stance_find).
Compressed animations (the cinematic graphs) are skipped.
"""
import json
import struct
import sys
from pathlib import Path

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parent))
import anim_lib as al  # noqa: E402
import halotags as ht  # noqa: E402
from convert_collision import read_pak  # noqa: E402

GRAPH_KEY, ARMS_KEY, STANCE_KEY = 0x80000000, 0x40000000, 0xC0000000
STANCE_IDLE, STANCE_MOVE = 0, 8   # weapon class animation slots: idle, move-front (units/units.h unit weapon animations)
SLOTS = 28
ARMS = "characters\\cyborg\\fp\\fp"   # the first-person hands, over every weapon's graph
WEAPONS = ("weapons\\pistol\\pistol", "weapons\\assault rifle\\assault rifle")
BIPEDS = ("characters\\grunt\\grunt", "characters\\elite\\elite", "characters\\marine\\marine")   # spawned by encounters, not placed


def q16(q):
    return np.clip(np.round(np.asarray(q, np.float32) * 32767.0), -32767, 32767).astype("<i2")


def slots_of(blob):
    """first person weapon animations: slot -> animation index"""
    out = [-1] * SLOTS
    count, off, _ = struct.unpack_from("<III", blob, al.RF["first person weapons"][0])
    if count:
        n, o, _ = struct.unpack_from("<III", blob, off + 16)   # element: 16 pad bytes, then the animations reflexive
        for i in range(min(n, SLOTS)):
            out[i] = struct.unpack_from("<h", blob, o + 2 * i)[0]
    return out


def bake_graph(blob):
    """antr blob -> ('DCN2' bytes, animation count, node names)"""
    nodes, anims = al.load_antr(blob)
    return bake_values(nodes, anims, slots_of(blob))


def bake_values(nodes, anims, source_slots=None):
    """Bake already decoded clips, including offline cinematic retargeting."""
    nn = len(nodes)
    parents = [(-1 if p == i or p < 0 else p) for i, (_, p) in enumerate(nodes)]
    assert all(p < i for i, p in enumerate(parents)), "graph nodes are not parent-first"
    usable = [a for a in anims if a.data is not None and a.frames > 0]
    new_index = {anims.index(a): i for i, a in enumerate(usable)}
    slots = [new_index.get(i, -1) if i >= 0 else -1 for i in (source_slots or [-1] * SLOTS)]
    table_off = 64 + ((nn * 2 + 3) & ~3)
    base = table_off + 48 * len(usable)
    table, data = [], bytearray()
    for a in usable:
        while (base + len(data)) % 4:
            data.append(0)
        off = base + len(data)
        flags = bytearray(-(-nn // 4) * 4)
        defaults = bytearray()
        for n in range(nn):
            if np.ptp(a.rot[:, n], axis=0).max() > 1e-4:
                flags[n] |= 1
            if np.ptp(a.pos[:, n], axis=0).max() > 1e-5:
                flags[n] |= 2
            defaults += q16(a.rot[0, n]).tobytes() + np.asarray(a.pos[0, n], "<f4").tobytes()
        data += flags + defaults
        for f in range(a.frames):
            for n in range(nn):
                if flags[n] & 1:
                    data += q16(a.rot[f, n]).tobytes()
                if flags[n] & 2:
                    data += np.asarray(a.pos[f, n], "<f4").tobytes()
        table.append(struct.pack("<32sHHhHI4x", a.name.encode("latin-1")[:31], a.frames, a.loop, new_index.get(a.next, -1), a.type, off))
    head = b"DCN2" + struct.pack("<HH", nn, len(usable)) + struct.pack("<28h", *slots)
    head += struct.pack("<%dh" % nn, *parents) + b"\0" * (table_off - 64 - nn * 2)
    return head + b"".join(table) + bytes(data), len(usable), [n for n, _ in nodes]


def usable_index(anims):
    """antr animation index -> DCN2 animation index (bake_values keeps only the clips with data, in order)."""
    usable = [i for i, a in enumerate(anims) if a.data is not None and a.frames > 0]
    return {old: new for new, old in enumerate(usable)}


def bake_stances(antr, index):
    """antr node (units -> stand seat -> weapon classes) + usable_index -> 'DCWC' blob, rows {label: (idle, move)}."""
    rows = {}
    for seat in antr["units"]:
        if (seat["label"] or "").lower() != "stand":
            continue
        for cls in seat["weapons"]:
            slots = [x["animation"] for x in cls["animations"]]
            pick = lambda k: index.get(slots[k], -1) if k < len(slots) and slots[k] is not None and slots[k] >= 0 else -1
            for wt in cls["weapon types"]:
                label = (wt["label"] or "").lower()
                if len(label) >= 16:
                    raise ValueError(f"weapon type label too long: {label!r}")
                rows[label] = (pick(STANCE_IDLE), pick(STANCE_MOVE))
    blob = b"DCWC" + struct.pack("<HH", len(rows), 0)
    for label, (idle, move) in rows.items():
        blob += label.encode("latin-1").ljust(16, b"\0") + struct.pack("<hh", idle, move)
    return blob, rows


def bake_map(antr_tag, graph_names, model_nodes):
    idx = {}
    for i, n in enumerate(graph_names):
        idx.setdefault(n, i)
    mapping = [idx.get(n["name"], 255) for n in model_nodes]
    raw = struct.pack("<4sIHH", b"DCAR", antr_tag, len(mapping), 0) + bytes(mapping)
    return raw + b"\0" * (-len(raw) % 4), sum(1 for m in mapping if m == 255)


def main(argv):
    name = argv[argv.index("--map") + 1] if "--map" in argv else "a10"
    root = ht.ROOT / "assets_build" / name
    m = ht.load_map(name)
    scn = m.find("scnr")[0].node
    pak = read_pak(root)
    mp = (root / "models.pak").read_bytes()
    models = {struct.unpack_from("<I", mp, 8 + 12 * i)[0] for i in range(struct.unpack_from("<I", mp, 4)[0])}
    by_index = {t.index: t for t in m.tags}

    pairs = {}   # model tag -> antr tag
    for e in scn["biped palette"]:
        o = e["name"].tag.node
        if o["model"] and o["animation graph"]:
            pairs[o["model"].tag.index] = o["animation graph"].tag.index
    for t in m.tags:
        if t.cls == "bipd" and t.path in BIPEDS and t.node["model"] and t.node["animation graph"]:
            pairs[t.node["model"].tag.index] = t.node["animation graph"].tag.index
    weapons = [e["name"].tag for e in scn["weapon palette"]] + [t for t in m.tags if t.cls == "weap" and t.path in WEAPONS]
    weapon_models = {}   # first person model tag -> antr tag
    for t in weapons:
        o = t.node
        if o["first person model"] and o["first person animations"]:
            weapon_models[o["first person model"].tag.index] = o["first person animations"].tag.index
    arms = [t.index for t in m.tags if t.cls == "mode" and t.path == ARMS]

    jobs = [(mt, mt, at) for mt, at in sorted(pairs.items())] + [(wm, wm, at) for wm, at in sorted(weapon_models.items())]
    jobs += [(ARMS_KEY | wm, arms[0], at) for wm, at in sorted(weapon_models.items()) if arms]
    graphs, rows, blobs, report = {}, [], bytearray(), {}

    def add(key, blob):
        while len(blobs) % 32:
            blobs.append(0)
        rows.append((key, len(blobs), len(blob)))
        blobs.extend(blob)

    for key, mt, at in jobs:
        if mt not in models or at not in pak:
            continue
        if at not in graphs:
            blob, count, names = bake_graph(pak[at][1])
            graphs[at] = names
            add(GRAPH_KEY | at, blob)
            report[f"graph {by_index[at].path}"] = {"antr_tag": at, "nodes": len(names), "animations": count, "bytes": len(blob)}
            print(f"  graph {by_index[at].path:48} {len(names):3} nodes {count:4} anims {len(blob) / 1024:8.1f} KB")
            if mt in pairs and by_index[at].node["units"]:   # a biped graph: its stand seat weapon classes
                stance, stance_rows = bake_stances(by_index[at].node, usable_index(al.load_antr(pak[at][1])[1]))
                add(STANCE_KEY | at, stance)
                report[f"stances {by_index[at].path}"] = {label or "unarmed": list(v) for label, v in stance_rows.items()}
        mapped, missing = bake_map(at, graphs[at], by_index[mt].node["nodes"])
        add(key, mapped)
        label = by_index[mt].path + (f" (hands for {key & 0xFFFFFF})" if key & ARMS_KEY else "")
        report[label] = {"model_tag": mt, "antr_tag": at, "unmapped_nodes": missing}
        print(f"  map   {label:48} {len(by_index[mt].node['nodes']):3} nodes, {missing} without a graph node")
    hdr = (8 + 12 * len(rows) + 31) & ~31
    out = bytearray(b"DCAP" + struct.pack("<I", len(rows)))
    for key, off, size in rows:
        out += struct.pack("<III", key, hdr + off, size)
    out += b"\0" * (hdr - len(out)) + blobs
    (root / "anims.pak").write_bytes(out)
    (root / "anims.json").write_text(json.dumps(report, indent=1))
    print(f"anims.pak {len(out) / 1048576:.2f} MB, {len(graphs)} graphs, {len(rows) - len(graphs)} model maps")


if __name__ == "__main__":
    main(sys.argv[1:])
