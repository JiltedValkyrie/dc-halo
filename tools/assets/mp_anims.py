#!/usr/bin/env python3
"""MULTIPLAYER anims step (F15; docs/archive/multiplayer/MP_PORT_PLAN.md section 13): convert_anims.py for a multiplayer map, plus the match's player unit.

  python tools/assets/mp_anims.py --map hangemhigh [convert_anims.py arguments]    (build_map.steps: the MP maps' "anims" step)

The match's player unit is matg `multiplayer information` unit (OpenCE game/players.c:1448-1454 player_spawn: game_engine_running -> multiplayer_information[0].unit,
else player_information.player_unit): characters\\cyborg_mp\\cyborg_mp on Blood Gulch and Hang 'Em High, whose model is the cyborg mode and whose graph is the
cyborg antr. convert_anims.py pairs a model with its graph only through the biped palette, BIPEDS and the actor palette; Hang 'Em High's biped palette is empty,
so its anims.pak had the cyborg graph but no rig map (DCAR) for the model, and the human's body and the bots (actor_body = cyborg_mp, export_weapons.mp_bot_rows)
had no rig (MP bake 2026-11-03: build_map's player body check stopped the bake). This step runs convert_anims.main with that one pair added to its first pairing
pass (placed_biped_graphs, setdefault), so a model the palette already pairs keeps its graph (Blood Gulch: 151 -> 160, unchanged).

A separate module, not an edit of convert_anims.py (Lead call 2026-11-03): convert_anims.py is a gallery input (verify_build_inputs GALLERY_SOURCES), and the
campaign tool stays byte-untouched. A solo scenario adds nothing (mp_player_unit_pairs returns {}); the campaign maps never run this step."""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import convert_anims  # noqa: E402
import halotags as ht  # noqa: E402

SCENARIO_MULTIPLAYER = 1   # scenario `type`: singleplayer 0, multiplayer 1, user interface 2 (export_weapons.SCENARIO_MULTIPLAYER)


def mp_player_unit_pairs(m, scn):
    """{model tag: graph tag} of the match's player unit (OpenCE game/players.c:1448-1454), {} for a solo scenario or a map without the unit."""
    kind = scn["type"]
    if isinstance(kind, str):
        _, _, f = scn.f["type"]
        kind = ht.schema().defs[f["type"]]["options"].index(kind)
    if kind != SCENARIO_MULTIPLAYER:
        return {}
    matg = m.find("matg")
    info = matg[0].node["multiplayer information"] if matg else []
    unit = info[0]["unit"] if len(info) and info[0]["unit"] else None
    o = unit.tag.node if unit else None
    if not o or not o["model"] or not o["animation graph"]:
        return {}
    return {o["model"].tag.index: o["animation graph"].tag.index}


def with_pairs(extra, base):
    """placed_biped_graphs `base` with the `extra` pairs added (setdefault: the palette's own pair wins)."""
    def placed(scn):
        pairs = base(scn)
        for model_tag, graph_tag in extra.items():
            pairs.setdefault(model_tag, graph_tag)
        return pairs
    return placed


def class_throw_slots(blob):
    """Stand-class idle -> throw source indices (OpenCE units.c:10715-10721).

    tags.pak reflexive pointers are blob-relative. A class can share another
    class's clip; its animation slot 20 is authoritative, not the clip name.
    """
    class PackedGraph(ht.HaloMap):
        def __init__(self):
            self.data = blob

        def a2o(self, address):
            return address

    graph = ht.Node(PackedGraph(), 'ModelAnimations', 0)
    rows = {}
    for seat in graph['units']:
        if (seat['label'] or '').lower() != 'stand':
            continue
        for cls in seat['weapons']:
            slots = cls['animations']
            if len(slots) <= 20:
                continue
            idle, throw = slots[0]['animation'], slots[20]['animation']
            if idle < 0 or throw < 0:
                continue
            if idle in rows and rows[idle] != throw:
                raise ValueError('ambiguous MP grenade class idle')
            rows[idle] = throw
    return rows


def with_grenade_keys(base):
    """Keep MP throw release keys in DCN2's existing two spare bytes.

    units.c unit_throw_grenade_begin / unit_update_animation use the third-person
    class clip's primary key, not the first-person animation. Zero remains the
    old/unknown format; key+1 distinguishes it without growing a graph. Only
    Class idles store 0x8000 | (throw index + 1) in their own spare bytes;
    this preserves shared class targets without growing a graph. Campaign's
    converter and bytes remain untouched.
    """
    def bake(blob, *args, **kwargs):
        cooked, count, names = base(blob, *args, **kwargs)
        keys = convert_anims.clip_keys(blob)
        class_throws = class_throw_slots(blob)
        targets = set(class_throws.values())
        _, offset, _ = struct.unpack_from('<III', blob, convert_anims.al.RF['animations'][0])
        source, source_names = {}, []
        for i, key in enumerate(keys):
            at = offset + i * convert_anims.al.ANIM_SIZE
            name = blob[at:at + 31].split(b'\0', 1)[0]
            source_names.append(name)
            # OpenCE source/units/units.c:unit_throw_grenade_begin sends the FP
            # message separately; only the unit class clip schedules release.
            # Retail FP throw clips have key 0 and must keep their spare bytes.
            if i not in targets and (name.startswith(b'first-person ') or b' throw-grenade' not in name):
                continue
            if name in source:
                raise ValueError('ambiguous MP grenade animation name')
            source[name] = key
        out = bytearray(cooked)
        nodes, clips = struct.unpack_from('<HH', out, 4)
        table = 64 + ((nodes * 2 + 3) & ~3)
        retained = {}
        for i in range(clips):
            at = table + i * 48
            name = bytes(out[at:at + 32]).split(b'\0', 1)[0]
            if name in retained:
                raise ValueError('ambiguous MP animation name')
            retained[name] = i
            if name not in source:
                continue
            frames = struct.unpack_from('<H', out, at + 32)[0]
            key = source[name]
            if not 3 <= key <= 255 or key >= frames:  # release must follow the hand-off at frame 2
                raise ValueError(f'MP grenade animation {name!r} has no supported release key: {key} / {frames} frames')
            struct.pack_into('<H', out, at + 46, key + 1)
        for idle, throw in class_throws.items():
            if max(idle, throw) >= len(source_names):
                raise ValueError('invalid MP grenade class animation index')
            idle_index = retained.get(source_names[idle])
            if idle_index is None:
                continue
            throw_index = retained.get(source_names[throw])
            if throw_index is None or throw_index >= 0x7fff or source_names[idle] in source:
                raise ValueError('MP grenade class target is missing or unsupported')
            struct.pack_into('<H', out, table + idle_index * 48 + 46, 0x8000 | (throw_index + 1))
        return bytes(out), count, names
    return bake


def main(argv):
    name = argv[argv.index("--map") + 1]
    m = ht.load_map(name)
    extra = mp_player_unit_pairs(m, m.find("scnr")[0].node)
    base = convert_anims.placed_biped_graphs
    base_bake = convert_anims.bake_graph
    convert_anims.placed_biped_graphs = with_pairs(extra, base)
    if extra:
        convert_anims.bake_graph = with_grenade_keys(base_bake)
    try:
        convert_anims.main(argv)
    finally:
        convert_anims.placed_biped_graphs = base
        convert_anims.bake_graph = base_bake
    print(f"mp_anims: {name}: player unit pair {extra or 'none'}")
    import mp_h2_assets   # the Halo 2 gun's graph and node maps (#530), on the maps that host a Halo 2 arena
    mp_h2_assets.add_anims(name)
    import mp_carrier_fp   # the carried flag's and ball's first-person arm clips
    mp_carrier_fp.add_anims(name)


if __name__ == "__main__":
    main(sys.argv[1:])
