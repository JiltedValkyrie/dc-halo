#!/usr/bin/env python3
"""Export the footstep tables the runtime needs as footsteps.bin, and the sound block the sfx builder packs.

  python tools/assets/export_footsteps.py --map a10 [--ai | --no-ai]

Run after the collision step (bsp/<name>.materials.json) and the audio step (audio_manifest.json), before the sfx step.
Output: assets_build/<map>/sfx/footsteps.bin (staged on the disc with the other sfx/*.bin), assets_build/<map>/footsteps.json (PC
only report) and the block "footsteps" in assets_build/<map>/sfx/play_blocks.json (merged with the blocks other exporters wrote
there; sfx_areas.py packs it into the "play" group).

OpenCE evidence (docs/AUDIO.md, "Footsteps"):
  units/bipeds.c biped_try_to_make_footsteps (:2021) fires an animation event when the clip's frame equals its left / right foot
  frame index; biped_make_footstep (:1984) looks up the biped tag's `footsteps` (material_effects, class `foot`) tag;
  effects/material_effects.c material_effect_new_from_point (:153) probes the floor under the foot, reads the surface material and
  plays foot.effects[event].materials[material].sound. Events: 0 walk, 1 run, 2 sliding, 3 shuffle, 4 jump, 5 jump land.
  This tool flattens biped -> foot -> sound once so the runtime reads fixed records, the way export_weapons.py does for weapons.

Layout of footsteps.bin ('DCFS', little endian, src/footstep.c reads it):
  0   'DCFS', version u16 (1), foot_count u16, bipd_count u16, snd_count u16, player_foot u8 (255 none), vehicle_foot u8 (255 none), 2 pad
  16  landing f32[5]: minimum soft landing velocity, minimum hard, maximum hard (world units per second), maximum soft landing
      time, maximum hard landing time (seconds) of the player biped (bipeds.c biped_start_landing :893)
  36  player clips: 16 x {frames u8, loop_frame u8, left_foot u8, right_foot u8}; index ((seat * 2 + armed) * 4 + direction),
      seat 0 stand 1 crouch, armed 0 unarmed 1 armed (the pistol, rifle and missile classes share their foot frames: checked),
      direction 0 front 1 back 2 left 3 right: the player's `<seat> <class> move-<direction>` clips of its animation graph
  100 pad to 112
  112 feet   foot_count x 384:  u16 snd_index[6 events][32 materials], 0xFFFF = no sound
      bipds  bipd_count x 8:    model_tag u32, foot u8 (index into feet), flags u8, pad u16   (an AI actor carries the model tag)
      snds   snd_count x 8:     snd tag index u32, gain u8 (255 = 1.0, the scale value at effect scale 0: the zero gain modifier), min distance u8 (0.1 wu),
                                max distance u8 (0.5 wu), gain at effect scale 1 u8 (255 = 1.0, the one gain modifier); the snd!'s own gain modifier is NOT in
                                these bytes: the sfx index entry gain carries it (sfx_areas.py, sfx.c sfx_play_entry), #258; min / max 0 on a biped sound (the runtime uses the foot class's)
  The vehicle foot (vehicle_foot, `vehicles\\vehicle`, appended after the feet, NOT listed in footsteps.json `feet`: export_matfx.py appends
  the same foot to its own table) holds events 9 and 10 of the slip effects as rows 0 and 1 of its table: the materials whose sound this
  exporter keeps (VEHICLE_MATERIALS). Its sounds live in the block "vehfoot", loaded only in the BSPs whose floors use those materials.
Backward compatible: nothing else reads the file; a map without it simply has silent feet.

Departures (all listed in docs/AUDIO.md): the tables hold only the events the port can raise (player: walk, run, shuffle, jump,
land; AI actors: run, because the port keeps every actor in the stand seat), only the materials the map's floors use (at least 1% of
a BSP's walkable area, or sharing a sound with one that is kept), and at most 3 permutations per sound (AICA RAM)."""
import argparse
import json
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import anim_lib as al  # noqa: E402
import halotags as ht  # noqa: E402
from convert_collision import MATERIAL_NONE, read_pak  # noqa: E402

ROOT = Path(__file__).resolve().parents[2]
MAGIC = b"DCFS"
VERSION = 1
EVENTS, MATERIALS = 6, 32
EV_WALK, EV_RUN, EV_SLIDE, EV_SHUFFLE, EV_JUMP, EV_LAND = range(6)
PLAYER_EVENTS = (EV_WALK, EV_RUN, EV_SHUFFLE, EV_JUMP, EV_LAND)   # sliding: the cyborg's own table is empty outside water
AI_EVENTS = (EV_RUN,)
NO_SND = 0xFFFF
NO_FOOT = 255
HEADER_SIZE, FOOT_SIZE, BIPD_SIZE, SND_SIZE = 112, EVENTS * MATERIALS * 2, 8, 8
SEATS, CLASSES, DIRECTIONS = ("stand", "crouch"), ("unarmed", "rifle"), ("front", "back", "left", "right")
ARMED_CLASSES = ("pistol", "rifle", "missile")   # the cyborg's weapon classes: one table row for all, the foot frames are equal
MIN_SHARE = 0.01        # a material is kept when it is at least this share of some BSP's walkable (non NONE) area ...
MIN_AREA = 4.0          # ... and covers at least this many square world units
SPLIT_BLOCKS = False    # one footsteps block per distinct sound set of the BSPs (lossless, the loader reads footsteps_2 ..): measured 2026-10-30, it frees AICA in BSPs that are not the binding one and recovers no quality step on any map (docs/AUDIO.md), so off
MAX_PERMS = 3           # permutations kept per footstep sound: AICA RAM (1856 KB pool, c40 would need 690 KB with all of them)
BLOCK = "footsteps"
VEHICLE_FOOT = "vehicles\\vehicle"   # the Warthog, Ghost ... `material effects` foot tag (units/vehicles.c create_slipping_effects)
VEHICLE_EVENTS = (9, 10)                 # a slipping mass point without / with the `metallic` flag: rows 0 and 1 of the vehicle foot's table
VEHICLE_BLOCK = "vehfoot"
VEHICLE_DIRT_BLOCK = "vehdirt"             # dirt_skid: its own block, loaded only in the BSPs with dirt or sand floors
VEHICLE_DIRT = frozenset({0, 1})
VEHICLE_DIRT_MAPS = frozenset({"c10"})     # the lead's yes: dirt_skid on c10 only (its exterior a / b), no other map's dirt floors
VEHICLE_MATERIALS = frozenset({28}) | VEHICLE_DIRT   # water (water_tires 28), dirt and sand (dirt_skid 0, 1: the lead's yes on the per-BSP AICA slack, docs/AUDIO.md);
#                                          water_driving is the snow (3) and ice (31) row: no water map has such a floor, so it is never loaded
AI_MAPS = {"a10", "a30", "b30"}   # maps with AI actors whose feet are wired (a30 / b30: CE fidelity plan D2, their water splashes): only they need the AI feet
GAIN_ONE = 255


def clip_index(seat, armed, direction):
    return (seat * 2 + armed) * 4 + direction


def pack_footsteps(feet, bipds, snds, player_foot, landing, clips, vehicle_foot=NO_FOOT):
    """feet: [table[6][32] of snd indices]; bipds: [(model tag, foot index)]; snds: [(snd tag, gain 0..255)] or [(snd tag, gain, min distance
    0.1 wu, max distance 0.5 wu, gain at scale 1)]; landing: 5 floats; clips: 16 (frames, loop, left, right)."""
    assert len(landing) == 5 and len(clips) == 16
    out = bytearray(MAGIC + struct.pack("<4HBB2x", VERSION, len(feet), len(bipds), len(snds), player_foot, vehicle_foot))
    out += struct.pack("<5f", *landing)
    for frames, loop, left, right in clips:
        out += struct.pack("<4B", frames, loop, left, right)
    out += b"\0" * (HEADER_SIZE - len(out))
    for table in feet:
        assert len(table) == EVENTS and all(len(row) == MATERIALS for row in table)
        for row in table:
            out += struct.pack(f"<{MATERIALS}H", *row)
    for model, foot in bipds:
        out += struct.pack("<IBBH", model, foot, 0, 0)
    for row in snds:
        tag, gain = row[:2]
        near, far, gain_one = row[2:] if len(row) > 2 else (0, 0, gain)
        out += struct.pack("<I4B", tag, gain, near, far, gain_one)
    return bytes(out)


def read_footsteps(data):
    """The inverse of pack_footsteps (tests): dict(feet, bipds, snds, player_foot, landing, clips)."""
    magic, version, nf, nb, ns, player, vehicle = struct.unpack_from("<4s4HBB", data)
    if magic != MAGIC or version != VERSION:
        raise ValueError("not a DCFS version 1 file")
    if len(data) != HEADER_SIZE + nf * FOOT_SIZE + nb * BIPD_SIZE + ns * SND_SIZE:
        raise ValueError("DCFS size does not match its counts")
    at = HEADER_SIZE
    feet = []
    for _ in range(nf):
        feet.append([list(struct.unpack_from(f"<{MATERIALS}H", data, at + 2 * MATERIALS * e)) for e in range(EVENTS)])
        at += FOOT_SIZE
    bipds = [struct.unpack_from("<IBxH", data, at + BIPD_SIZE * i)[:2] for i in range(nb)]
    at += nb * BIPD_SIZE
    snds = [struct.unpack_from("<IB", data, at + SND_SIZE * i) for i in range(ns)]
    snd_ext = [struct.unpack_from("<BBB", data, at + SND_SIZE * i + 5) for i in range(ns)]   # (min distance 0.1 wu, max distance 0.5 wu, gain at scale 1)
    return dict(feet=feet, bipds=bipds, snds=snds, snd_ext=snd_ext, player_foot=player, vehicle_foot=vehicle, landing=struct.unpack_from("<5f", data, 16),
                clips=[struct.unpack_from("<4B", data, 36 + 4 * i) for i in range(16)])


def antr_clips(blob):
    """name -> (frames, loop frame, left foot, right foot) for every clip of an antr tag, without decoding the frames."""
    count, off, _ = struct.unpack_from("<III", blob, al.RF["animations"][0])
    rows = {}
    for k in range(count):
        b = off + al.ANIM_SIZE * k
        name = al.cstr(blob[b:b + 32])
        frames, loop = (struct.unpack_from("<H", blob, b + al.AF[f][0])[0] for f in ("frame count", "loop frame index"))
        left, right = (struct.unpack_from("<B", blob, b + al.AF[f][0])[0] for f in ("left foot frame index", "right foot frame index"))
        rows[name] = (frames, loop, left, right)
    return rows


def player_clips(rows):
    """The 16 move clips of the player table from antr clip rows; (clips, problems, notes). A missing clip is (0, 0, 0, 0): no
    footsteps. The armed weapon classes should agree; where they differ (a crouch pistol clip is one frame off) the rifle row wins."""
    clips, problems, notes = [], [], []
    for seat, seat_name in enumerate(SEATS):
        for armed in (0, 1):
            for d, direction in enumerate(DIRECTIONS):
                classes = ("unarmed",) if not armed else ARMED_CLASSES
                found = {c: rows.get(f"{seat_name} {c} move-{direction}") for c in classes}
                present = {c: v for c, v in found.items() if v}
                if not present:
                    clips.append((0, 0, 0, 0))
                    problems.append(f"no clip '{seat_name} {classes[0]} move-{direction}'")
                    continue
                if len(set(present.values())) > 1:
                    notes.append(f"{seat_name} {'/'.join(present)} move-{direction} differ: {present}; the rifle row is used")
                clips.append(present.get("rifle") or next(iter(present.values())))
    return clips, problems, notes


def material_set(bsp_dir):
    """Material types (0..31) the map's floors use: at least MIN_SHARE of some BSP's walkable non NONE area and MIN_AREA in size.
    Reads bsp/<name>.materials.json (convert_collision.py)."""
    files = sorted(Path(bsp_dir).glob("*.materials.json"))
    if not files:
        raise SystemExit(f"no *.materials.json in {bsp_dir}: run convert_collision.py first")
    kept, share = set(), {}
    for f in files:
        area = {int(k): v for k, v in json.loads(f.read_text(encoding="utf-8"))["walkable_area"].items() if int(k) != MATERIAL_NONE}
        total = sum(area.values())
        for t, a in area.items():
            if t < MATERIALS and total > 0:
                share[t] = max(share.get(t, 0.0), a / total)
                if a / total >= MIN_SHARE and a >= MIN_AREA:
                    kept.add(t)
    return kept, share


def material_sets(bsp_dir):
    """{bsp name: kept material set} by the same rule as material_set, per BSP (the vehicle block loads only where its floors are)."""
    sets = {}
    for f in sorted(Path(bsp_dir).glob("*.materials.json")):
        area = {int(k): v for k, v in json.loads(f.read_text(encoding="utf-8"))["walkable_area"].items() if int(k) != MATERIAL_NONE}
        total = sum(area.values())
        sets[f.name[:-len(".materials.json")]] = {t for t, a in area.items() if t < MATERIALS and total > 0 and a / total >= MIN_SHARE and a >= MIN_AREA}
    return sets


def area_material_sets(bsp_dir):
    """{bsp name: kept-by-the-map materials that have ANY walkable area in that BSP}: a floor material nobody can stand on in a BSP needs no sound there (the lossless per-BSP split;
    material_sets above is the 1 % rule of the vehicle blocks)."""
    kept, _ = material_set(bsp_dir)
    sets = {}
    for f in sorted(Path(bsp_dir).glob("*.materials.json")):
        area = {int(k): v for k, v in json.loads(f.read_text(encoding="utf-8"))["walkable_area"].items() if int(k) != MATERIAL_NONE}
        sets[f.name[:-len(".materials.json")]] = {t for t, a in area.items() if t < MATERIALS and a > 0} & kept
    return sets


def vehicle_table(foot_node, kept):
    """table[6][32] of snd TAG indices for the vehicle foot: row 0 event 9, row 1 event 10, only the VEHICLE_MATERIALS that `kept` has."""
    table = [[None] * MATERIALS for _ in range(EVENTS)]
    effects = foot_node["effects"]
    for row, e in enumerate(VEHICLE_EVENTS):
        if e >= len(effects):
            continue
        for m in sorted(kept & VEHICLE_MATERIALS):
            dep = effects[e]["materials"][m]["sound"] if m < len(effects[e]["materials"]) else None
            if dep:
                table[row][m] = dep.tag.index
    return table


def snd_gains(node):
    """(gain at effect scale 0, gain at scale 1) as bytes (255 = 1.0) of a snd! row: the scale value only, sound_scale_value's zero / one gain modifier.
    #258 (her b12: "I often don't hear my footsteps"): OpenCE plays permutation gain x the snd!'s gain modifier x the scale value ONCE (sound_manager.c
    :2332-2392). The gain modifier ("random gain modifier", 0.5 on every cyborg step) is in the sfx index entry gain already (sfx_areas.py, applied by
    sfx.c sfx_play_entry); multiplied in here too, every step and slip sound played at 0.25, not 0.5."""
    def byte(v):
        return max(0, min(GAIN_ONE, round(float(v) * GAIN_ONE)))
    return byte(node["zero gain modifier"]), byte(node["one gain modifier"])


def foot_table(foot_node, events, kept, gain_of):
    """table[6][32] of snd TAG indices (None = no sound) for the events, for the kept materials and for any material whose sound
    another kept material of this map already brings (a free addition: grating for hollow and thin metal, marble for ice ...)."""
    table = [[None] * MATERIALS for _ in range(EVENTS)]
    chosen = set()
    effects = foot_node["effects"]
    for e in events:
        if e >= len(effects):
            continue
        for m in kept:
            dep = effects[e]["materials"][m]["sound"] if m < len(effects[e]["materials"]) else None
            if dep:
                table[e][m] = dep.tag.index
                chosen.add(dep.tag.index)
    for e in events:
        if e >= len(effects):
            continue
        for m in range(len(effects[e]["materials"])):
            dep = effects[e]["materials"][m]["sound"]
            if table[e][m] is None and dep and dep.tag.index in chosen:
                table[e][m] = dep.tag.index
    return table


def merge_blocks(path, block):
    """Write `block` into play_blocks.json, replacing a block of the same name and keeping the others (ambient, vocals ...)."""
    data = {"blocks": []}
    if path.exists():
        data = json.loads(path.read_text(encoding="utf-8"))
    data["blocks"] = sorted([b for b in data.get("blocks", []) if b["name"] != block["name"]] + [block], key=lambda b: b["name"])
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(json.dumps(data, indent=1), encoding="utf-8")


def drop_block(path, name):
    """Remove the block `name` from play_blocks.json (a map whose footsteps export no sound must not keep last build's block
    resident). Other exporters' blocks stay; no file means nothing to drop."""
    if path.exists():
        data = json.loads(path.read_text(encoding="utf-8"))
        data["blocks"] = [b for b in data.get("blocks", []) if b["name"] != name]
        path.write_text(json.dumps(data, indent=1), encoding="utf-8")


def export(name, ai):
    root = ROOT / "assets_build" / name
    m = ht.load_map(name)
    pak = read_pak(root)
    manifest = json.loads((ht.audio_dir(name) / "audio_manifest.json").read_text())
    perms = {}
    for e in manifest["entries"]:
        if e["pak"] == "sfx":
            perms.setdefault(e["tag"], []).append(e)

    by_index = {t.index: t for t in m.tags}
    matg = m.find("matg")[0].node
    player = matg["player information"][0]["unit"].tag
    pnode = player.node
    if not pnode["footsteps"]:
        raise SystemExit(f"{player.path}: the player biped has no footsteps tag")
    kept, share = material_set(root / "bsp")

    bipd_foot = {}   # model tag -> foot tag (a model shared by several bipeds keeps the one that has a foot)
    if ai:
        for t in m.find("bipd"):
            n = t.node
            if n["footsteps"] and n["model"]:
                bipd_foot.setdefault(n["model"].tag.index, n["footsteps"].tag)
    feet = {}   # foot tag index -> (tag, events)
    foot_tag = pnode["footsteps"].tag
    feet[foot_tag.index] = (foot_tag, set(PLAYER_EVENTS))
    for tag in bipd_foot.values():
        feet.setdefault(tag.index, (tag, set()))[1].update(AI_EVENTS)
    order = [foot_tag.index] + sorted(i for i in feet if i != foot_tag.index)

    tables, snd_tags, problems = [], {}, []
    for idx in order:
        tag, events = feet[idx]
        tables.append(foot_table(tag.node, sorted(events), kept, None))
    for table in tables:
        for row in table:
            for t in row:
                if t is not None:
                    snd_tags.setdefault(t, None)
    vehicle_foot, vehicle_snd_tags, dirt_snd_tags = NO_FOOT, set(), set()
    vfoot = next((t for t in m.find("foot") if t.path == VEHICLE_FOOT), None)
    if vfoot is not None:
        vtable = vehicle_table(vfoot.node, kept if name in VEHICLE_DIRT_MAPS else kept - VEHICLE_DIRT)
        vehicle_snd_tags = {t for row in vtable for t in row if t is not None} - set(snd_tags)
        dirt_snd_tags = {row[m] for row in vtable for m in VEHICLE_DIRT if row[m] is not None} & vehicle_snd_tags
        if vehicle_snd_tags:
            vehicle_foot = len(tables)   # appended after the feet: export_matfx.py's vehicle foot index too
            tables.append(vtable)
            for t in vehicle_snd_tags:
                snd_tags.setdefault(t, None)

    snd_rows, sound_tags = [], []
    for t in sorted(snd_tags):
        if t not in perms:
            problems.append(f"snd tag {t} has no sound in the audio manifest: silent")
            continue
        node = by_index[t].node
        gain, gain_one = snd_gains(node)
        if t not in vehicle_snd_tags and abs(node["zero gain modifier"] - node["one gain modifier"]) > 1e-6 and node["zero gain modifier"] != 1.0:
            problems.append(f"snd tag {t}: zero/one gain modifiers differ ({node['zero gain modifier']}, {node['one gain modifier']})")
        near, far = max(0, min(255, round(node["minimum distance"] * 10))), max(0, min(255, round(node["maximum distance"] * 2)))
        snd_rows.append((t, gain, near, far, gain_one))
        sound_tags.append(t)
    index = {row[0]: i for i, row in enumerate(snd_rows)}
    feet_tables = [[[index.get(t, NO_SND) if t is not None else NO_SND for t in row] for row in table] for table in tables]

    bipds = sorted((model, order.index(tag.index)) for model, tag in bipd_foot.items())
    antr = pnode["animation graph"].tag.index
    clips, clip_problems, clip_notes = player_clips(antr_clips(pak[antr][1]))
    problems += clip_problems
    landing = (pnode["minimum soft landing velocity"], pnode["minimum hard landing velocity"], pnode["maximum hard landing velocity"],
               pnode["maximum soft landing time"], pnode["maximum hard landing time"])
    data = pack_footsteps(feet_tables, bipds, snd_rows, 0, landing, clips, vehicle_foot)
    (root / "sfx").mkdir(parents=True, exist_ok=True)
    (root / "sfx" / "footsteps.bin").write_bytes(data)

    biped_tags = [t for t in sound_tags if t not in vehicle_snd_tags]
    block_entries = [{"tag": t, "max_perms": MAX_PERMS} for t in biped_tags]
    block_bytes = sum(e["size"] for t in biped_tags for e in perms[t][:MAX_PERMS])
    play_json = root / "sfx" / "play_blocks.json"
    for old in range(2, 17):   # blocks of an earlier split
        drop_block(play_json, f"{BLOCK}_{old}")
    if block_entries:
        # one block per distinct sound set of the BSPs (a BSP whose floors lack a material loads none of its sounds: sfx_areas counts what each BSP really holds); a BSP the
        # materials files do not cover, or one set for all, keeps the single block of every BSP
        area_sets = area_material_sets(root / "bsp")
        index_file = root / "bsp" / "bsp_index.json"
        areas = sorted(json.loads(index_file.read_text(encoding="utf-8"))) if index_file.exists() else None
        groups = {}
        if areas and set(areas) <= set(area_sets):
            for a in areas:
                tags = set()
                for idx in order:
                    tag, events = feet[idx]
                    for row in foot_table(tag.node, sorted(events), area_sets[a], None):
                        tags.update(t for t in row if t is not None)
                groups.setdefault(frozenset(tags & set(biped_tags)), []).append(a)
        if SPLIT_BLOCKS and len(groups) > 1 and len(groups) <= 16:
            for k, (tags, bsps) in enumerate(sorted(groups.items(), key=lambda g: (-len(g[0]), g[1]))):
                entries = [e for e in block_entries if e["tag"] in tags]
                if entries:
                    merge_blocks(play_json, {"name": BLOCK if k == 0 else f"{BLOCK}_{k + 1}", "bsps": sorted(bsps), "entries": entries})
                elif k == 0:
                    drop_block(play_json, BLOCK)
        else:
            merge_blocks(play_json, {"name": BLOCK, "bsps": None, "entries": block_entries})
    else:
        drop_block(play_json, BLOCK)
    # the vehicle foot's sounds: every permutation, in the BSPs whose own floors use a material that has one (docs/AUDIO.md "Vehicle foot sounds")
    # two blocks (water_tires, dirt_skid), each loaded only in the BSPs whose floors use its own materials; footstep.c plays a row only when its block is resident
    vehicle_tags = [t for t in sound_tags if t in vehicle_snd_tags]
    vehicle_bsps, vehicle_bytes = [], 0
    sets = material_sets(root / "bsp")
    for block, mats, tags in ((VEHICLE_BLOCK, VEHICLE_MATERIALS - VEHICLE_DIRT, [t for t in vehicle_tags if t not in dirt_snd_tags]),
                              (VEHICLE_DIRT_BLOCK, VEHICLE_DIRT, [t for t in vehicle_tags if t in dirt_snd_tags])):
        bsps = sorted(b for b, ms in sets.items() if ms & mats) if tags else []
        if tags and bsps:
            merge_blocks(root / "sfx" / "play_blocks.json", {"name": block, "bsps": bsps, "entries": [{"tag": t} for t in tags]})
            vehicle_bsps += [f"{block}:{b}" for b in bsps]
            vehicle_bytes += sum(e["size"] for t in tags for e in perms[t])
        else:
            drop_block(root / "sfx" / "play_blocks.json", block)
    report = {"map": name, "ai": ai, "player_biped": player.path, "player_foot": foot_tag.path, "materials_kept": sorted(kept),
              "material_share": {str(k): round(v, 4) for k, v in sorted(share.items())}, "feet": [feet[i][0].path for i in order],
              "sounds": len(sound_tags), "block_bytes": block_bytes, "max_perms": MAX_PERMS, "bipd_models": len(bipds),
              "landing": landing, "problems": problems, "notes": clip_notes, "file_bytes": len(data),
              "vehicle_foot": None if vehicle_foot == NO_FOOT else vehicle_foot, "vehicle_sounds": [by_index[t].path for t in vehicle_tags],
              "vehicle_block_bsps": vehicle_bsps, "vehicle_block_bytes": vehicle_bytes}
    (root / "footsteps.json").write_text(json.dumps(report, indent=1), encoding="utf-8")
    print(f"footsteps.bin {len(data)} B: {len(order)} foot tag(s) {[feet[i][0].path for i in order]}, materials {sorted(kept)}, "
          f"{len(biped_tags)} sounds, block '{BLOCK}' {block_bytes / 1024:.0f} KB at {MAX_PERMS} permutations; vehicle foot "
          f"{'none' if vehicle_foot == NO_FOOT else vehicle_foot}, {len(vehicle_tags)} sound(s), blocks '{VEHICLE_BLOCK}' + '{VEHICLE_DIRT_BLOCK}' {vehicle_bytes / 1024:.0f} KB in {vehicle_bsps}")
    for p in problems:
        print(f"  WARNING {p}")
    return report


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--map", default="a10")
    parser.add_argument("--ai", dest="ai", action="store_true", default=None, help="also the feet of every biped (maps with AI actors)")
    parser.add_argument("--no-ai", dest="ai", action="store_false")
    args = parser.parse_args(argv)
    export(args.map, args.map in AI_MAPS if args.ai is None else args.ai)


if __name__ == "__main__":
    main()
