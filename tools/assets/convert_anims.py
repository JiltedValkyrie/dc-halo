#!/usr/bin/env python3
"""Bake the antr animation graphs used by the bipeds, first-person weapons and device machines for the engine's own scheme.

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
  key 0x20000000 | antr tag index          'DCDV' a machine's device animations: 'DCDV' | int16 position_anim | int16 power_anim,
                                           DCN2 animation indices of antr devices[0].animations[0] / [1] (-1 none)
  key 0xA0000000 | antr tag index          'DCDA' a biped graph's unit damage animations (ping / kill), see below
  key 0xE0000000 | antr tag index          'DCFA' a biped graph's AI weapon overlays (fire / charged / chamber), see below
'DCN2' (little endian):
  0 'DCN2', 4 node_count u16, 6 anim_count u16, 8 slots int16[28] (first person weapon animation slot -> animation, -1),
  64 parents int16[node_count] (root -1, parent < node; padded to 4), then anim_count x 48:
  name[32], frames u16, loop_frame u16, next s16, type u16 (0 base, 1 overlay, 2 replacement), data_offset u32,
  left_foot u8, right_foot u8, 2 spare bytes (0). The foot frames are the antr animation's `left/right foot frame index`
  (OpenCE units/bipeds.c biped_try_to_make_footsteps: a footstep when the clip frame equals one of them and the clip has
  either non-zero); a graph baked before this field existed decodes as 0 0, which is "no footstep" (src/anim.c anim_foot_frames)
  animation data: node flags (1 byte per node, padded to 4; bit0 rotation, bit1 translation animated),
                  defaults per node {int16 quat xyzw /32767 x4, f32 pos x3}, then per frame the animated nodes' {rot 8 B, pos 12 B}
'DCAR': 'DCAR', antr_tag u32, count u16, pad u16, map u8[count] (graph node index, 255 none), padded to 4.
'DCWC': 'DCWC', count u16, pad u16, count x {weapon type label char[16] (NUL padded, "" = unarmed), idle s16, move s16}: for each
        weapon type label of the `stand` seat's weapon classes, the class's idle (slot 0) and move-front (slot 8, units.h) clip as
        DCN2 animation indices (-1 none). A label in several classes keeps the last class (units.c:8151
        unit_set_or_test_seat_and_weapon_label). The runtime picks an actor's stance from its weapon's label (src/anim.c
        anim_stance_find).
'DCDA' (little endian; M4 death / ping; reader src/anim.c anim_damage_init): the biped graph's `unit damage` block and what a
        ping or a death needs around it.  Every animation index is a DCN2 index (-1 none), i.e. already through usable_index.
  0 'DCDA', 4 table_count u16 (176, OpenCE models/model_animations.c NUMBER_OF_ANIMATION_DAMAGE_TYPES 4 x DIRECTIONS 4 x
  DAMAGE_PARTS 11), 6 clip_count u16 (the DCN2 anim_count this was baked against), 8 airborne_dead s16, 10 landing_dead s16
  (the `stand` seat's animations[0] / [1], units.c unit_animation_set_state), 12 variant_count u16 (>= 1), 14 flags u16 (bit 0:
  every variant row is identical), 16 table_off, 20 clips_off, 24 variants_off, 28 info_off (u32, from the blob start)
  table:    table_count x s16: raw OpenCE index ((type * 4 + direction) * 11 + part) -> the head of the permutation chain.
            type 0 s-ping 1 h-ping 2 s-kill 3 h-kill; direction 0 front 1 left 2 right 3 back; part 0 gut 1 chest 2 head 3.. limbs
  clips:    clip_count x 16: weight f32 (runtime_normalized_weight, cumulative: the walk of animation_choose_random_permutation_
            internal takes the first clip whose weight is >= r), next s16 (next_animation_index), main s16
            (runtime_parent_animation_index = the chain head), info_type u8 (0 none, 1 dx dy, 2 dx dy dyaw, 3 dx dy dz dyaw),
            flags u8 (bit 0 damage clip: in the table, a chain, or a stand seat death clip), info_frames u16, info_off u32
            (0 none).  Weight / next / main are filled for every clip; frame info only for the damage clips.
  variants: variant_count x 24: biped tag u32, soft_ping_threshold f32, hard_ping_threshold f32, hard_death_threshold f32,
            soft ping interrupt ticks u16, hard ping interrupt ticks u16 (the cache's own tick fields), flags u32 (bit 0 resists pings, bit 1 does not reorient during pings, bit 2 biped has no dying airborne).
            One row per `bipd` tag using the graph, ascending tag; row 0 is the graph's default.  Bipeds sharing a graph do
            NOT always agree (jackal / jackal major, marine / captain_fatigues, grunt / grunt specops on other maps).
  info:     frame_info of the damage clips, raw float32 as authored: info_frames x 2 / 3 / 4 floats for info_type 1 / 2 / 3.  Units CONFIRMED in
            OpenCE units/bipeds.c biped_update_moving: per tick, in the unit's own frame (dx forward i, dy left j, dz up k).
'DCFA' (little endian; M4 fire overlay; reader src/anim.c anim_fire_find / anim_fire_pick): what units.c unit_animation_start_overlay_action
        looks up when a unit's weapon changes state, per weapon type label of the `stand` seat.  Every animation index is a DCN2 index.
  0 'DCFA', 4 label_count u16, 6 chain_count u16, then label_count x 28 {label char[16] (lower case, NUL padded, "" = unarmed), clips s16[6]}
  then chain_count x 8 {clip s16, next s16, weight f32}.
  clips[k] is the weapon type animation of overlay_action k + 1 (units.c:719 _unit_weapon_overlay_*): [0] primary recoil = slot 4 fire-1,
        [1] secondary recoil = slot 5 fire-2, [2] primary charged = slot 6 charged-1, [3] secondary charged = slot 7 charged-2,
        [4] primary chamber = slot 2 chamber-1, [5] secondary chamber = slot 3 chamber-2.  The slot is the code's own mapping (the
        overlay_action switch picks _unit_weapon_class_animation_diving_front.. turning_right, whose values 4 5 6 7 2 3 index the weapon
        TYPE animations, models/model_animation_definitions.c weapon_type_animation_list); -1 none.  The entry is the head of a
        permutation chain (animation_choose_random_permutation_internal(TRUE, ..)).
  chains: every clip reachable from a head through next, once each: next (DCN2 index, -1 end) and runtime_normalized_weight (cumulative,
        'relative weight').  The walk is the one of DCDA: the first clip whose weight is >= r.
  A label that several weapon classes of the stand seat share keeps the LAST class (units.c:8151 unit_set_or_test_seat_and_weapon_label
  continues over the classes) and the FIRST type of one class (it breaks out of that class's type loop on a match); DCWC keeps the last
  of a class's duplicates, which retail data never has (tests/test_anim_fire.py pins that).
Compressed animations (the cinematic graphs) are skipped.
Machine graphs (every `scnr` machine palette entry with a model and an animation graph: doors, platforms, lights, cryotubes): a
door's antr has no node list of its own, OpenCE poses the model's own nodes (devices.c device_preprocess_node_orientations: the
model's default node orientations, then the position/power overlay), so for an empty antr node list the graph nodes are the model's
(anim_lib.load_antr model_nodes) and the DCAR map is the identity.  A clip is baked only when its node count equals the graph's;
the report lists dropped clips and whether each baked clip starts at the identity (an overlay's frame 0 is "closed"; the DCN2 bake
keeps per-frame data only for nodes that change, so a constant non-identity offset would be lost).  DCN2 layout unchanged.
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

GRAPH_KEY, ARMS_KEY, STANCE_KEY, DEVICE_KEY = 0x80000000, 0x40000000, 0xC0000000, 0x20000000
# The four keys above use the top three bits 100 / 010 / 110 / 001, DAMAGE_KEY 101 and FIRE_KEY 111.  A key must stay >= 0x20000000, the lower bound of
# the rows custom_models.apply keeps (it drops rows k in [first custom tag, 0x20000000): the rig records, plain tag indices), and
# every reader looks anim keys up exactly (tests/test_fp_rigs.py picks the hands maps by "top bits 01 and bit 29 clear", which 101
# does not match).  tests/test_anim_damage.py pins both.
DAMAGE_KEY = 0xA0000000
# DCFA: 111 is the last free prefix (011 is free too but a hands-map predicate would have to exclude it); same >= 0x20000000 rule.
FIRE_KEY = 0xE0000000
STANCE_IDLE, STANCE_MOVE = 0, 8   # weapon class animation slots: idle, move-front (units/units.h unit weapon animations)
DAMAGE_TYPES, DAMAGE_DIRECTIONS, DAMAGE_PARTS = 4, 4, 11   # models/model_animations.c; the table is 176 shorts
DAMAGE_TABLE = DAMAGE_TYPES * DAMAGE_DIRECTIONS * DAMAGE_PARTS
SEAT_AIRBORNE_DEAD, SEAT_LANDING_DEAD = 0, 1   # units/units.h _unit_seat_animation_*
INFO_FLOATS = {0: 0, 1: 2, 2: 3, 3: 4}   # frame_info_type -> floats per frame (dx dy [dyaw] / dx dy dz dyaw)
DAMAGE_HEAD = struct.Struct("<4sHHhhHHIIII")   # 32 bytes
DAMAGE_CLIP = struct.Struct("<fhhBBHI")        # 16 bytes
DAMAGE_VARIANT = struct.Struct("<IfffHHI")     # 24 bytes
# OpenCE units.c unit_animation_start_overlay_action: overlay_action 1..6 (units.c:719 _unit_weapon_overlay_primary_recoil, secondary_recoil,
# primary_charged, secondary_charged, primary_chamber, secondary_chamber) -> the weapon type animation slot (weapon_type_animation_list:
# 0 reload-1, 1 reload-2, 2 chamber-1, 3 chamber-2, 4 fire-1, 5 fire-2, 6 charged-1, 7 charged-2, 8 melee, 9 overheat)
OVERLAY_SLOTS = (4, 5, 6, 7, 2, 3)
FIRE_HEAD = struct.Struct("<4sHH")   # 8 bytes
FIRE_ROW = struct.Struct("<16s6h")   # 28 bytes
FIRE_CHAIN = struct.Struct("<hhf")   # 8 bytes
SLOTS = 28
ARMS = "characters\\cyborg\\fp\\fp"   # the first-person hands, over every weapon's graph
# every player weapon kind (export_weapons.py ORDER); a map without one has no such weap tag, so the `t.path in WEAPONS` filter skips it
WEAPONS = ("weapons\\pistol\\pistol", "weapons\\assault rifle\\assault rifle", "weapons\\plasma pistol\\plasma pistol",
           "weapons\\plasma rifle\\plasma rifle", "weapons\\sniper rifle\\sniper rifle", "weapons\\shotgun\\shotgun",
           "weapons\\rocket launcher\\rocket launcher", "weapons\\needler\\needler")
BIPEDS = ("characters\\grunt\\grunt", "characters\\elite\\elite", "characters\\marine\\marine")   # spawned by encounters, not placed
PLAYER_BIPEDS = ("characters\\cyborg\\cyborg",)   # the player's body: its graph is baked for the death clips even when another biped owns its model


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


def bake_graph(blob, model_nodes=None):
    """antr blob -> ('DCN2' bytes, animation count, node names)"""
    nodes, anims = al.load_antr(blob, model_nodes=model_nodes)
    return bake_values(nodes, anims, slots_of(blob), overlay_offsets=model_nodes is not None)


def bake_values(nodes, anims, source_slots=None, overlay_offsets=False):
    """Bake already decoded clips, including offline cinematic retargeting.

    overlay_offsets (machine graphs only): an overlay clip adds its values to the node's orientation, so a node whose value is
    constant but not the identity must still be kept (the usual rule keeps only nodes that change between frames)."""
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
            if overlay_offsets and a.type == 1:
                if np.abs(np.abs(a.rot[:, n, 3]) - 1.0).max() > 1e-4:
                    flags[n] |= 1
                if np.abs(a.pos[:, n]).max() > 1e-5:
                    flags[n] |= 2
            defaults += q16(a.rot[0, n]).tobytes() + np.asarray(a.pos[0, n], "<f4").tobytes()
        data += flags + defaults
        for f in range(a.frames):
            for n in range(nn):
                if flags[n] & 1:
                    data += q16(a.rot[f, n]).tobytes()
                if flags[n] & 2:
                    data += np.asarray(a.pos[f, n], "<f4").tobytes()
        table.append(struct.pack("<32sHHhHIBBxx", a.name.encode("latin-1")[:31], a.frames, a.loop, new_index.get(a.next, -1), a.type, off,
                                 getattr(a, "left_foot", 0) & 255, getattr(a, "right_foot", 0) & 255))   # clips without foot frames: 0 0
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


def fire_labels(antr):
    """antr node (units -> stand seat -> weapon classes -> weapon types) -> {weapon type label (lower case): the antr animation index of
    each OVERLAY_SLOTS slot, -1 none}.  Resolved as units.c:8151 unit_set_or_test_seat_and_weapon_label does (its change_flag branch stores
    the indices): every seat labelled `stand` (case-insensitive), every weapon class, the FIRST weapon type of a class whose label matches
    (the type loop breaks), a later class with the same label replaces an earlier one."""
    rows = {}
    for seat in antr["units"]:
        if (seat["label"] or "").lower() != "stand":
            continue
        for cls in seat["weapons"]:
            first = {}
            for wt in cls["weapon types"]:
                label = (wt["label"] or "").lower()
                if len(label) >= 16:
                    raise ValueError(f"weapon type label too long: {label!r}")
                if label in first:
                    continue
                slots = [x["animation"] for x in wt["animations"]]
                first[label] = [slots[k] if k < len(slots) and slots[k] is not None and slots[k] >= 0 else -1 for k in OVERLAY_SLOTS]
            rows.update(first)
    return rows


def bake_fire(antr, anims, fields, index):
    """'DCFA' blob.  antr: the antr node; anims: anim_lib.load_antr clips; fields: clip_fields; index: usable_index.  -> (blob, report).
    A clip that is not baked (no data) is -1, and a chain is cut where its next is not baked; both are reported."""
    n = len(anims)
    baked = lambda i: index.get(i, -1) if i is not None and 0 <= i < n else -1   # noqa: E731
    labels = fire_labels(antr)
    used, order = set(), []
    for heads in labels.values():
        for head in heads:
            c = head
            while c is not None and 0 <= c < n and c not in used:   # the permutation chain, once each (a loop ends here, as the port's guard)
                used.add(c)
                order.append(c)
                if c not in index:
                    break   # a clip without data ends the chain: its own next is not reachable at run time
                c = anims[c].next
    dropped = sorted({anims[c].name for c in used if c not in index})
    not_overlay = sorted({anims[c].name for c in used if c in index and anims[c].type != 1})   # overlay_animation_apply ignores a non-overlay clip
    chains = sorted((index[c], baked(anims[c].next), fields[c][0]) for c in order if c in index)
    rows = {label: [baked(h) for h in heads] for label, heads in labels.items()}
    blob = FIRE_HEAD.pack(b"DCFA", len(rows), len(chains))
    for label, clips in rows.items():
        blob += FIRE_ROW.pack(label.encode("latin-1"), *clips)
    for clip, nxt, weight in chains:
        blob += FIRE_CHAIN.pack(clip, nxt, weight)
    report = {"labels": {label or "unarmed": clips for label, clips in rows.items()}, "chains": len(chains),
              "with_clips": sum(1 for c in rows.values() if any(x >= 0 for x in c)), "dropped": dropped, "not_overlay": not_overlay,
              "bytes": len(blob)}
    return blob, report


def read_fire(blob):
    """'DCFA' blob -> dict(labels {label: [6 clips]}, chains {clip: (next, weight)}).  The Python mirror of src/anim.c anim_fire_find / anim_fire_pick."""
    magic, count, chain_count = FIRE_HEAD.unpack_from(blob, 0)
    assert magic == b"DCFA", magic
    labels = {}
    for i in range(count):
        label, *clips = FIRE_ROW.unpack_from(blob, FIRE_HEAD.size + FIRE_ROW.size * i)
        labels[label.rstrip(b"\0").decode("latin-1")] = clips
    at = FIRE_HEAD.size + FIRE_ROW.size * count
    chains = {}
    for i in range(chain_count):
        clip, nxt, weight = FIRE_CHAIN.unpack_from(blob, at + FIRE_CHAIN.size * i)
        chains[clip] = (nxt, weight)
    return {"labels": labels, "chains": chains}


def bake_devices(position, power, index):
    """'DCDV' blob from antr animation indices (-1 none) and usable_index."""
    pick = lambda a: index.get(a, -1) if a >= 0 else -1  # noqa: E731
    return b"DCDV" + struct.pack("<hh", pick(position), pick(power))


def device_report(anims, index):
    """per clip: frames, baked or not, and whether frame 0 is the identity on every node (rotation +-(0,0,0,1), translation 0)"""
    rows = []
    for i, a in enumerate(anims):
        row = {"name": a.name, "type": a.type, "frames": a.frames, "baked": i in index}
        if a.data is not None and a.frames > 0:
            q = np.asarray(a.rot[0])
            row["frame0_identity"] = bool(np.all(np.abs(np.abs(q[:, 3]) - 1.0) < 1e-3) and np.abs(q[:, :3]).max() < 1e-3
                                          and np.abs(a.pos[0]).max() < 1e-5)
        rows.append(row)
    return rows


def clip_fields(blob):
    """antr blob -> [(runtime_normalized_weight, runtime_parent_animation_index)] per antr animation (-1 none): the cache fields
    anim_lib.load_antr does not read ('relative weight' and 'main animation index', models/model_animation_definitions.h)."""
    count, offset, _ = struct.unpack_from("<III", blob, al.RF["animations"][0])
    rows = []
    for k in range(count):
        b = offset + al.ANIM_SIZE * k
        rows.append((struct.unpack_from("<f", blob, b + al.AF["relative weight"][0])[0],
                     struct.unpack_from("<h", blob, b + al.AF["main animation index"][0])[0]))
    return rows


def _flag(struct_name, label):
    return 1 << ht.schema().defs[struct_name]["fields"].index(label)


def damage_variant(tag_index, node):
    """bipd tag (halotags node, or any mapping with its field names) -> one DCDA variant row as a dict.  The ping thresholds are
    fractions of the biped's vitality (units.c unit_ping_animation); the interrupt ticks are the cache's own runtime fields
    (0.3 s = 9, 0.4 s = 12, ... so seconds x 30)."""
    unit_flags, biped_flags = node["unit flags"], node["biped flags"]
    flags = ((1 if unit_flags & _flag("UnitFlags", "resists pings") else 0)
             | (2 if unit_flags & _flag("UnitFlags", "don't reface during pings") else 0)
             | (4 if biped_flags & _flag("BipedFlags", "has no dying airborne") else 0))
    return {"tag": tag_index, "soft_ping": node["soft ping threshold"], "hard_ping": node["hard ping threshold"],
            "hard_death": node["hard death threshold"],
            "soft_ticks": node["soft ping interrupt ticks"], "hard_ticks": node["hard ping interrupt ticks"], "flags": flags}


def bake_damage(table, seat, anims, fields, index, variants):
    """'DCDA' blob.  table: the antr `unit damage` animation indices (-1 none); seat: the `stand` seat's (airborne-dead,
    landing-dead) antr animation indices; anims: anim_lib.load_antr clips; fields: clip_fields; index: usable_index;
    variants: damage_variant rows.  -> (blob, report)"""
    n = len(anims)
    baked = lambda i: index.get(i, -1) if i is not None and 0 <= i < n else -1   # noqa: E731
    used, dropped = set(), []
    for head in [x for x in list(table) + list(seat) if x is not None and 0 <= x < n]:
        c = head
        while c is not None and 0 <= c < n and c not in used:   # the permutation chain, once each (the port guards a loop the same way)
            used.add(c)
            c = anims[c].next
    for old in sorted(used):
        if old not in index:
            dropped.append(anims[old].name)
    order = sorted(index, key=index.get)   # antr indices in DCN2 order
    clips, info, info_types, bad_info = bytearray(), bytearray(), {}, []
    clips_off = DAMAGE_HEAD.size + ((DAMAGE_TABLE * 2 + 3) & ~3)
    variants_off = clips_off + DAMAGE_CLIP.size * len(order)
    info_off = variants_off + DAMAGE_VARIANT.size * len(variants)
    for old in order:
        a = anims[old]
        kind, off, frames, flags = 0, 0, 0, 1 if old in used else 0
        if old in used and a.info_type:
            floats = INFO_FLOATS.get(a.info_type)
            if floats and len(a.info) == a.frames * floats * 4:
                kind, frames, off = a.info_type, a.frames, info_off + len(info)
                info += bytes(a.info)
            else:
                bad_info.append(a.name)   # an authored frame_info that does not fit its clip: no root motion rather than a guess
        if old in used:
            info_types[kind] = info_types.get(kind, 0) + 1
        weight, main = fields[old]
        clips += DAMAGE_CLIP.pack(weight, baked(a.next), baked(main), kind, flags, frames, off)
    ids = [baked(table[i]) if i < len(table) else -1 for i in range(DAMAGE_TABLE)]
    rows = sorted(variants, key=lambda v: v["tag"])
    packed = [DAMAGE_VARIANT.pack(v["tag"], v["soft_ping"], v["hard_ping"], v["hard_death"], v["soft_ticks"], v["hard_ticks"],
                                  v["flags"]) for v in rows]
    identical = len({p[4:] for p in packed}) <= 1
    head = DAMAGE_HEAD.pack(b"DCDA", DAMAGE_TABLE, len(order), baked(seat[0]), baked(seat[1]), len(rows), 1 if identical else 0,
                            DAMAGE_HEAD.size, clips_off, variants_off, info_off)
    blob = head + struct.pack("<%dh" % DAMAGE_TABLE, *ids) + b"\0" * (clips_off - DAMAGE_HEAD.size - DAMAGE_TABLE * 2)
    blob += bytes(clips) + b"".join(packed) + bytes(info)
    populated = sum(1 for x in ids if x >= 0)
    report = {"table_populated": populated, "table_none": DAMAGE_TABLE - populated, "clips": len(order),
              "damage_clips": sum(1 for o in used if o in index), "dropped": dropped, "bad_frame_info": bad_info,
              "frame_info_types": {str(k): v for k, v in sorted(info_types.items())}, "airborne_dead": baked(seat[0]),
              "landing_dead": baked(seat[1]), "variants": rows, "variants_identical": identical, "bytes": len(blob)}
    return blob, report


def read_damage(blob):
    """'DCDA' blob -> dict(table, airborne_dead, landing_dead, clips[{weight, next, main, info_type, flags, info}], variants, flags).
    The Python mirror of src/anim.c anim_damage_init, for tests and reports."""
    magic, tcount, ccount, air, land, vcount, flags, toff, coff, voff, ioff = DAMAGE_HEAD.unpack_from(blob, 0)
    assert magic == b"DCDA", magic
    clips = []
    for i in range(ccount):
        weight, nxt, main, kind, cflags, frames, off = DAMAGE_CLIP.unpack_from(blob, coff + DAMAGE_CLIP.size * i)
        floats = INFO_FLOATS[kind]
        data = struct.unpack_from("<%df" % (frames * floats), blob, off) if kind else ()
        clips.append({"weight": weight, "next": nxt, "main": main, "info_type": kind, "flags": cflags, "frames": frames,
                      "info": [data[k * floats:(k + 1) * floats] for k in range(frames)]})
    variants = []
    for i in range(vcount):
        tag, soft, hard, death, st, ht_, vflags = DAMAGE_VARIANT.unpack_from(blob, voff + DAMAGE_VARIANT.size * i)
        variants.append({"tag": tag, "soft_ping": soft, "hard_ping": hard, "hard_death": death,
                         "soft_ticks": st, "hard_ticks": ht_, "flags": vflags})
    return {"table": list(struct.unpack_from("<%dh" % tcount, blob, toff)), "airborne_dead": air, "landing_dead": land,
            "clips": clips, "variants": variants, "flags": flags, "info_off": ioff}


def stand_seat(antr):
    """the antr node's `stand` seat (the seat units.c unit_ping_animation forces before choosing a death clip) -> (airborne-dead,
    landing-dead) antr animation indices, -1 none"""
    for seat in antr["units"]:
        if (seat["label"] or "").lower() == "stand":
            slots = [x["animation"] for x in seat["animations"]]
            pick = lambda k: slots[k] if k < len(slots) and slots[k] is not None and slots[k] >= 0 else -1  # noqa: E731
            return pick(SEAT_AIRBORNE_DEAD), pick(SEAT_LANDING_DEAD)
    return -1, -1


def bake_map(antr_tag, graph_names, model_nodes, identity=False):
    """identity: the graph's nodes ARE the model's (synthesised), so model node i is graph node i even with repeated names"""
    idx = {}
    for i, n in enumerate(graph_names):
        idx.setdefault(n, i)
    mapping = [i if identity else idx.get(n["name"], 255) for i, n in enumerate(model_nodes)]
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
    # M4: the graphs of every biped the map can place or spawn get a DCDA, and `pairs` above is keyed by MODEL so a model used with
    # two graphs keeps only the last one (a10: the player's cyborg model 1386 has graphs 1393 and 1911, the empty cinematic x30).
    damage_graphs = {e["name"].tag.node["animation graph"].tag.index for e in scn["biped palette"] if e["name"].tag.node["animation graph"]}
    damage_graphs |= {t.node["animation graph"].tag.index for t in m.tags if t.cls == "bipd" and t.path in BIPEDS and t.node["animation graph"]}
    player_graphs = {t.node["animation graph"].tag.index for t in m.tags if t.cls == "bipd" and t.path in PLAYER_BIPEDS and t.node["animation graph"]}
    damage_graphs |= player_graphs
    bipeds_of = {}   # antr tag -> every bipd tag of the map that uses it
    for t in m.tags:
        if t.cls == "bipd" and t.node["animation graph"]:
            bipeds_of.setdefault(t.node["animation graph"].tag.index, []).append(t)
    weapons =[e["name"].tag for e in scn["weapon palette"]] + [t for t in m.tags if t.cls == "weap" and t.path in WEAPONS]
    weapon_models = {}   # first person model tag -> antr tag
    for t in weapons:
        o = t.node
        if o["first person model"] and o["first person animations"]:
            weapon_models[o["first person model"].tag.index] = o["first person animations"].tag.index
    arms = [t.index for t in m.tags if t.cls == "mode" and t.path == ARMS]

    machines = {}   # machine model tag -> antr tag (scenario machine palette: doors, platforms, lights, cryotubes)
    for e in scn["machine palette"]:
        o = e["name"].tag.node
        if o["model"] and o["animation graph"]:
            machines[o["model"].tag.index] = o["animation graph"].tag.index
    for mt in [k for k in machines if k in pairs or k in weapon_models]:
        del machines[mt]   # a model already baked as a biped / weapon keeps that role

    jobs = [(mt, mt, at) for mt, at in sorted(pairs.items())] + [(wm, wm, at) for wm, at in sorted(weapon_models.items())]
    jobs += [(ARMS_KEY | wm, arms[0], at) for wm, at in sorted(weapon_models.items()) if arms]
    jobs += [(mt, mt, at) for mt, at in sorted(machines.items())]
    graphs, rows, blobs, report, device_done = {}, [], bytearray(), {}, set()
    decoded = {}   # antr tag -> anim_lib.load_antr clips (decoding is the slow part; the biped graphs are read twice)

    def clips_of(at):
        if at not in decoded:
            decoded[at] = al.load_antr(pak[at][1])[1]
        return decoded[at]

    def add(key, blob):
        while len(blobs) % 32:
            blobs.append(0)
        rows.append((key, len(blobs), len(blob)))
        blobs.extend(blob)

    def add_fire(at):
        """the biped graph's DCFA (AI fire / charged / chamber overlays); no row when the graph has none, the runtime then plays no overlay"""
        blob, rep = bake_fire(by_index[at].node, clips_of(at), clip_fields(pak[at][1]), usable_index(clips_of(at)))
        if not rep["with_clips"]:
            print(f"  fire   {by_index[at].path:47} no fire / charged / chamber overlay: no DCFA")
            return
        add(FIRE_KEY | at, blob)
        report[f"fire {by_index[at].path}"] = dict(rep, antr_tag=at)
        print(f"  fire   {by_index[at].path:47} {rep['with_clips']:2}/{len(rep['labels'])} weapon labels, {rep['chains']} chain clips, {rep['bytes']} B"
              + (f"  DROPPED {rep['dropped']}" if rep["dropped"] else "") + (f"  NOT OVERLAY {rep['not_overlay']}" if rep["not_overlay"] else ""))

    for key, mt, at in jobs:
        if mt not in models or at not in pak:
            continue
        device = key in machines
        if device and at in graphs and len(graphs[at]) != len(by_index[mt].node["nodes"]):
            print(f"  SKIP  {by_index[mt].path}: graph {by_index[at].path} was baked for another node layout")
            report[f"device {by_index[mt].path}"] = {"model_tag": mt, "antr_tag": at, "skipped": "graph node count differs from the model"}
            continue
        if at not in graphs:
            blob, count, names = bake_graph(pak[at][1], by_index[mt].node["nodes"] if device else None)
            graphs[at] = names
            add(GRAPH_KEY | at, blob)
            report[f"graph {by_index[at].path}"] = {"antr_tag": at, "nodes": len(names), "animations": count, "bytes": len(blob)}
            print(f"  graph {by_index[at].path:48} {len(names):3} nodes {count:4} anims {len(blob) / 1024:8.1f} KB")
            if mt in pairs and by_index[at].node["units"]:   # a biped graph: its stand seat weapon classes
                stance, stance_rows = bake_stances(by_index[at].node, usable_index(clips_of(at)))
                add(STANCE_KEY | at, stance)
                report[f"stances {by_index[at].path}"] = {label or "unarmed": list(v) for label, v in stance_rows.items()}
                add_fire(at)
        synthesised = device and not len(by_index[at].node["nodes"])
        mapped, missing = bake_map(at, graphs[at], by_index[mt].node["nodes"], identity=synthesised)
        add(key, mapped)
        label = by_index[mt].path + (f" (hands for {key & 0xFFFFFF})" if key & ARMS_KEY else "")
        report[label] = {"model_tag": mt, "antr_tag": at, "unmapped_nodes": missing}
        print(f"  map   {label:48} {len(by_index[mt].node['nodes']):3} nodes, {missing} without a graph node")
        if device and at not in device_done:
            device_done.add(at)
            _, anims = al.load_antr(pak[at][1], model_nodes=by_index[mt].node["nodes"])
            index = usable_index(anims)
            position, power = al.device_animations(by_index[at].node)
            add(DEVICE_KEY | at, bake_devices(position, power, index))
            clips = device_report(anims, index)
            p_new, w_new = (index.get(x, -1) if x >= 0 else -1 for x in (position, power))
            report[f"device {by_index[at].path}"] = {"antr_tag": at, "model_tag": mt, "synthesised_nodes": synthesised,
                                                     "position_anim": p_new, "power_anim": w_new, "clips": clips}
            dropped = [c["name"] for c in clips if not c["baked"]]
            moved = [c["name"] for c in clips if c.get("frame0_identity") is False]
            print(f"  device {by_index[at].path:47} position {p_new} power {w_new}"
                  + (f" DROPPED {dropped}" if dropped else "") + (f" FRAME0 NOT IDENTITY {moved}" if moved else ""))

    for at in sorted(damage_graphs):
        if at not in pak or not len(by_index[at].node["unit damage"]):
            continue
        node = by_index[at].node
        if at not in graphs and at not in player_graphs:
            continue   # a graph no model chose above (the wounded marines' poses share the marine model): that model draws with the marine graph
        if at not in graphs:   # the player's graph, lost by the model->graph map above: bake it for its death clips and stance table
            blob, count, names = bake_graph(pak[at][1])
            graphs[at] = names
            add(GRAPH_KEY | at, blob)
            report[f"graph {by_index[at].path}"] = {"antr_tag": at, "nodes": len(names), "animations": count, "bytes": len(blob),
                                                    "note": "biped graph without a model map in this pak (damage animations only)"}
            print(f"  graph {by_index[at].path:48} {len(names):3} nodes {count:4} anims {len(blob) / 1024:8.1f} KB  (no model map)")
            if node["units"]:
                stance, stance_rows = bake_stances(node, usable_index(clips_of(at)))
                add(STANCE_KEY | at, stance)
                report[f"stances {by_index[at].path}"] = {label or "unarmed": list(v) for label, v in stance_rows.items()}
                add_fire(at)
        anims = clips_of(at)
        index = usable_index(anims)
        table = [x["animation"] for x in node["unit damage"]]
        variants = [damage_variant(t.index, t.node) for t in bipeds_of.get(at, [])]
        if not variants:
            continue
        blob, rep = bake_damage(table, stand_seat(node), anims, clip_fields(pak[at][1]), index, variants)
        if not rep["table_populated"] and rep["airborne_dead"] < 0 and rep["landing_dead"] < 0:
            print(f"  damage {by_index[at].path:47} no death or ping clip at all: no DCDA (the runtime keeps its old behaviour)")
            continue
        add(DAMAGE_KEY | at, blob)
        report[f"damage {by_index[at].path}"] = dict(rep, antr_tag=at, bipeds=[by_index[v["tag"]].path for v in rep["variants"]])
        print(f"  damage {by_index[at].path:47} {rep['table_populated']:3}/176 table, {rep['damage_clips']:2} clips, {rep['bytes'] / 1024:5.1f} KB, "
              f"{len(rep['variants'])} biped(s)" + ("" if rep["variants_identical"] else "  THRESHOLDS DIFFER between the bipeds (per-tag rows)")
              + (f"  DROPPED {rep['dropped']}" if rep["dropped"] else "") + (f"  BAD FRAME INFO {rep['bad_frame_info']}" if rep["bad_frame_info"] else ""))
    hdr =(8 + 12 * len(rows) + 31) & ~31
    out = bytearray(b"DCAP" + struct.pack("<I", len(rows)))
    for key, off, size in rows:
        out += struct.pack("<III", key, hdr + off, size)
    out += b"\0" * (hdr - len(out)) + blobs
    (root / "anims.pak").write_bytes(out)
    (root / "anims.json").write_text(json.dumps(report, indent=1))
    print(f"anims.pak {len(out) / 1048576:.2f} MB, {len(graphs)} graphs, {len(rows) - len(graphs)} model maps")


if __name__ == "__main__":
    main(sys.argv[1:])
