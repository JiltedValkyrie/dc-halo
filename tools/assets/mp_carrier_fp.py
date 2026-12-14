#!/usr/bin/env python3
"""First-person flag and ball for a Halo CE match map: the carried object's arm clips.

  python tools/assets/mp_carrier_fp.py --map bloodgulch
  (called by mp_anims.py after the anims step)

When a player holds the flag or the Oddball ball, the hands play the object's own first-person
clips (ready, idle, moving, melee) and the object rides the pole or ball node of that graph.
The meshes are the world flag and ball the map already holds: no new model and no new texture,
so no video memory. For each object this adds three anims.pak rows:

  GRAPH_KEY | graph key   the clips (weapons flag fp / weapons ball fp, from the map's own tags)
  BALL_GUN_KEY | tag      the world model's one node mapped onto the graph's pole or skull node
  BALL_ARMS_KEY | tag     the hands' nodes mapped onto the graph

A map whose tags lack the object's graph, or whose models.pak lacks the object, gets no row for
it and the game draws no first-person object for it. The posing clip is never played and is not
baked."""
import struct
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
ASSETS = ROOT / "assets_build"
sys.path.insert(0, str(HERE))
import skull_model as sm  # noqa: E402

HANDS_NAME = "characters\\cyborg\\fp\\fp"
FLAG_FP_NAME = "weapons\\flag\\fp\\fp"
FLAG_FP_ANTR_KEY = 0x0F000002   # the flag graph's number in anims.pak
FLAG_NODE = "frame pole"
FLAG_MODEL_NAME = "weapons\\flag\\flag"
OBJECTS = (
    dict(label="ball", model=sm.MODEL_NAME, graph=sm.BALL_FP_NAME,
         key=sm.BALL_FP_ANTR_KEY, node=sm.BALL_SKULL_NODE),
    dict(label="flag", model=FLAG_MODEL_NAME, graph=FLAG_FP_NAME,
         key=FLAG_FP_ANTR_KEY, node=FLAG_NODE),
)


def model_tag(tagindex, name):
    """The tag index of the model called `name` in a map's tagindex rows, None when it has none."""
    rows = [i for i, (cls, n, _flags) in enumerate(tagindex) if cls == b"edom" and n == name]
    return rows[0] if len(rows) == 1 else None


def graph_for(name, graph_name, node):
    """The baked graph of `graph_name` in map `name`: (blob, node names, clip names), or None."""
    import anim_lib as al
    import convert_anims as ca
    import convert_collision as cc
    import halotags as ht
    m = ht.load_map(name)
    antr = [t for t in m.tags if t.cls == "antr" and t.path == graph_name]
    if len(antr) != 1:
        return None
    blob = cc.read_pak(ASSETS / name)[antr[0].index][1]
    _nodes, clips = al.load_antr(blob)
    dropped = sm.dropped_clips()
    keep = {i for i, a in enumerate(clips)
            if a.name not in dropped and a.data is not None and a.frames > 0}
    graph, _count, names = ca.bake_graph(blob, keep=keep)
    if node not in names:
        raise SystemExit(f"{name}: {graph_name} has no node {node!r}")
    return graph, names, [clips[i].name for i in sorted(keep)]


def object_rows(name, obj, models, tagindex, hands_nodes):
    """The three anims.pak rows (key, blob) of one carried object on map `name`; [] if absent."""
    import convert_anims as ca
    tag = model_tag(tagindex, obj["model"])
    if tag is None or tag not in models:
        return []
    built = graph_for(name, obj["graph"], obj["node"])
    if built is None:
        return []
    graph, names, _clips = built
    nodes = struct.unpack_from("<H", models[tag], 4)[0]
    mapping = bytes([names.index(obj["node"])] + [255] * (nodes - 1))
    gun = struct.pack("<4sIHH", b"DCAR", obj["key"], nodes, 0) + mapping
    gun += b"\0" * (-len(gun) % 4)
    arms, _missing = ca.bake_map(obj["key"], names, hands_nodes)
    return [(sm.GRAPH_KEY | obj["key"], graph),
            (sm.BALL_GUN_KEY | tag, gun),
            (sm.BALL_ARMS_KEY | tag, arms)]


def add_anims(name):
    """Add the carried flag's and ball's rows to assets_build/<name>/anims.pak. -> bytes added."""
    import custom_models as cust
    import halotags as ht
    root = ASSETS / name
    pak = root / "anims.pak"
    if not pak.is_file() or not (root / "models.pak").is_file():
        return 0
    hands = [t for t in ht.load_map(name).tags if t.cls == "mode" and t.path == HANDS_NAME]
    if len(hands) != 1:
        print(f"mp_carrier_fp: {name}: {len(hands)} models named {HANDS_NAME}, no carrier rows")
        return 0
    models = dict(cust.read_models((root / "models.pak").read_bytes()))
    tagindex = cust.read_tagindex((root / "tagindex.bin").read_bytes())
    rows = []
    for obj in OBJECTS:
        got = object_rows(name, obj, models, tagindex, hands[0].node["nodes"])
        size = sum(len(blob) for _key, blob in got)
        what = f"{size} B" if got else "not on this map"
        print(f"mp_carrier_fp: {name}: {obj['label']}: {what}")
        rows += got
    keys = {k for k, _b in rows}
    before = pak.read_bytes()
    kept = [(k, b) for k, b in cust.read_anims(before) if k not in keys]
    after = cust.write_anims(kept + rows)
    pak.write_bytes(after)
    return len(after) - len(before)


def main(argv):
    if "--map" not in argv:
        print(__doc__)
        return 2
    name = argv[argv.index("--map") + 1]
    print(f"mp_carrier_fp: {name}: anims.pak {add_anims(name):+d} B")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
