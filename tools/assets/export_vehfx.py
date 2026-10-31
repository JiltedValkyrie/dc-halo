#!/usr/bin/env python3
"""Export the vehicle death data as vehfx.bin: what happens when a vehicle's body is depleted (the area damage of its death explosion, its sound, the
size of the flash) and where the smoke of a badly damaged one starts.

  python tools/assets/export_vehfx.py --map b40

Run after export_matfx.py (the particle events of the death effect are matfx recipes: the effect tag's index is a foot of matfx.bin, see below).
Output: assets_build/<map>/sfx/vehfx.bin (staged with the other sfx/*.bin) and assets_build/<map>/vehfx.json (PC only report).
docs/archive/feature/VEHICLES.md "Vehicle death effects" has the OpenCE trace and every departure.

OpenCE evidence (CONFIRMED, source/ and the retail tags read with halotags.py):
  objects/damage.c object_damage_body :1338-1370: body vitality < body_destroyed_threshold (a negative threshold) -> object_destroy; else < 0 and not
  dead -> object_deplete_body :549-602: the collision model's `body depleted effect` plays on the object (damage_effect_new_on_object :2212 ->
  effect_new_from_object), every seated biped is killed (unit_kill), the shield is depleted. object_destroy :623-650 adds the `body destroyed
  effect`. :1366-1376 body_damaged_effect when the body passes `body damaged threshold` (effect on the object).
  effects/effects.c :1739-1759: a DAMAGE_EFFECT part of an effect event -> damage_data_new (scale = the effect's scale, epicentre = the part's world
  point, owner = the effect's owner object) -> area_of_effect_cause_damage (damage.c :1929: objects in the jpt's cutoff radius; :2369 line of sight,
  scale = 1 - (distance - falloff) / (cutoff - falloff), the owner / friends spared only by the jpt flags).
  Retail tags: only the Ghost (body 160), Wraith (450) and Banshee (100) have a `body depleted effect` (vehicles\\wraith\\effects\\death explosion for
  all three; destroyed none). The Pelican has one too (vehicles\\pelican\\effects\\pelican explosion) but its maximum body vitality is 0: it never takes
  body damage. Warthog, Scorpion, gun turret, dropship and lifepod have a maximum body vitality of 0 and NO effect: nothing to play (faithful).

Layout of vehfx.bin ('DCVD', little endian):
  0   'DCVD', version u16 (1), vehicle_count u16, effect_count u16, pad u16 -> 12, pad to 16
  16  vehicles  vehicle_count x 16:  vehi tag u32, depleted effect index u16 (0xFFFF none), destroyed effect index u16 (0xFFFF none),
                                     body damaged threshold f32 (coll `body damaged threshold`; 0 none), damaged effect u8 (1 = the coll names a
                                     `body damaged effect`), pad 3
      effects   effect_count x 48:   effe tag u32 (also the matfx.bin foot key of its particle events: matfx_vehicle_foot(tag)),
                                     the blast = the effect's damage part with the largest cutoff: falloff radius f32, cutoff radius f32, damage lower f32,
                                     damage upper lo f32, hi f32, damage flags u32, instantaneous acceleration f32 (x), has_blast u8, pad u8, pad u16,
                                     sound snd tag u32 (the first sound part, 0xFFFFFFFF none), visual radius f32 (the shock wave part's inner radius, the
                                     size of the flash and the fireball; 0 none), shock outer radius f32 (information)
"""
import argparse
import json
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import halotags as ht  # noqa: E402

ROOT = Path(__file__).resolve().parents[2]
MAGIC = b"DCVD"
VERSION = 1
NONE16, NONE32 = 0xFFFF, 0xFFFFFFFF
HEADER_SIZE, VEHICLE_SIZE, EFFECT_SIZE = 16, 16, 48
EFFECT_KEYS = ("body depleted effect", "body destroyed effect")


def pack_vehfx(vehicles, effects):
    """vehicles: [dict(tag, depleted, destroyed, damaged_threshold, damaged)]; effects: [dict(tag, blast: None or dict(falloff, cutoff, lower, lo, hi, flags, accel),
    sound, visual, shock)]."""
    out = bytearray(MAGIC + struct.pack("<3H", VERSION, len(vehicles), len(effects)))
    out += b"\0" * (HEADER_SIZE - len(out))
    for v in vehicles:
        out += struct.pack("<I2HfB3x", v["tag"], NONE16 if v["depleted"] is None else v["depleted"], NONE16 if v["destroyed"] is None else v["destroyed"],
                           v["damaged_threshold"], v["damaged"])
    for e in effects:
        b = e["blast"]
        f = (b["falloff"], b["cutoff"], b["lower"], b["lo"], b["hi"], b["flags"], b["accel"]) if b else (0.0, 0.0, 0.0, 0.0, 0.0, 0, 0.0)
        out += struct.pack("<I5fIfBBHIff", e["tag"], f[0], f[1], f[2], f[3], f[4], f[5], f[6], 1 if b else 0, 0, 0,
                           NONE32 if e["sound"] is None else e["sound"], e["visual"], e["shock"])
    assert len(out) == HEADER_SIZE + VEHICLE_SIZE * len(vehicles) + EFFECT_SIZE * len(effects)
    return bytes(out)


def read_vehfx(data):
    """The inverse of pack_vehfx (tests)."""
    if data[:4] != MAGIC:
        raise ValueError("not a DCVD file")
    version, nv, ne = struct.unpack_from("<3H", data, 4)
    if version != VERSION or len(data) != HEADER_SIZE + VEHICLE_SIZE * nv + EFFECT_SIZE * ne:
        raise ValueError("DCVD size or version does not match")
    vehicles, effects = [], []
    for i in range(nv):
        tag, dep, des, thr, dam = struct.unpack_from("<I2HfB", data, HEADER_SIZE + VEHICLE_SIZE * i)
        vehicles.append(dict(tag=tag, depleted=None if dep == NONE16 else dep, destroyed=None if des == NONE16 else des, damaged_threshold=thr, damaged=dam))
    base = HEADER_SIZE + VEHICLE_SIZE * nv
    for i in range(ne):
        tag, fo, cu, lo_, lo, hi, flags, acc, has, _, _, snd, vis, shock = struct.unpack_from("<I5fIfBBHIff", data, base + EFFECT_SIZE * i)
        blast = dict(falloff=fo, cutoff=cu, lower=lo_, lo=lo, hi=hi, flags=flags, accel=acc) if has else None
        effects.append(dict(tag=tag, blast=blast, sound=None if snd == NONE32 else snd, visual=vis, shock=shock))
    return dict(vehicles=vehicles, effects=effects)


def _node_get(node, *keys, default=0):
    for k in keys:
        try:
            return node[k]
        except Exception:
            continue
    return default


def effect_blast(dep):
    """(blast dict or None, sound tag index or None, visual radius, shock outer radius) of an `effe` tag reference, over every event's parts
    (effects.c :1739 damage parts, the sound parts). The blast is the damage part with the largest cutoff radius that actually hurts (damage upper > 0)."""
    blast, sound, visual, shock = None, None, 0.0, 0.0
    for ev in dep.tag.node["events"]:
        for p in ev["parts"]:
            ref = p["type"]
            tag = ref.tag if ref else None
            if tag is None:
                continue
            if tag.cls == "snd!" and sound is None:
                sound = tag.index
            elif tag.cls == "jpt!":
                n = tag.node
                falloff, cutoff = (float(x) for x in n["radius"])
                hi_pair = [float(x) for x in n["damage upper bound"]]
                if hi_pair[1] > 0.0 and cutoff > 0.0:
                    if blast is None or cutoff > blast["cutoff"]:
                        blast = dict(falloff=falloff, cutoff=cutoff, lower=float(n["damage lower bound"]), lo=hi_pair[0], hi=hi_pair[1],
                                     flags=int(_node_get(n, "damage flags", default=0)), accel=float(n["damage instantaneous acceleration"][0]))
                elif cutoff > 0.0 and visual == 0.0:
                    visual, shock = falloff, cutoff   # the shock wave: radius 3.5 / 8.0, damage 0 (a push and a camera shake)
    return blast, sound, visual, shock


def export(name):
    root = ROOT / "assets_build" / name
    m = ht.load_map(name)
    effect_index, effects, vehicles, report = {}, [], [], {"map": name, "vehicles": {}, "effects": {}}

    def add_effect(dep):
        if not dep or not dep.tag:
            return None
        idx = dep.tag.index
        if idx not in effect_index:
            blast, sound, visual, shock = effect_blast(dep)
            effect_index[idx] = len(effects)
            effects.append(dict(tag=idx, blast=blast, sound=sound, visual=visual, shock=shock, path=dep.path))
            report["effects"][dep.path] = dict(blast=blast, sound=sound, visual=visual, shock=shock)
        return effect_index[idx]

    for t in sorted(m.find("vehi"), key=lambda x: x.index):
        dep = t.node["collision model"]
        coll = dep.tag.node if dep and dep.tag else None
        if coll is None:
            continue
        depleted, destroyed = (add_effect(coll[k]) for k in EFFECT_KEYS)
        damaged = coll["body damaged effect"]
        damaged_on = 1 if damaged and damaged.tag else 0
        if depleted is None and destroyed is None and not damaged_on:
            continue
        vehicles.append(dict(tag=t.index, depleted=depleted, destroyed=destroyed, damaged_threshold=float(coll["body damaged threshold"]) if damaged_on else 0.0,
                             damaged=damaged_on))
        report["vehicles"][t.path] = dict(max_body=float(coll["maximum body vitality"]), depleted=coll["body depleted effect"].path if depleted is not None else None,
                                          destroyed=coll["body destroyed effect"].path if destroyed is not None else None, damaged=damaged.path if damaged_on else None)
    data = pack_vehfx(vehicles, effects)
    (root / "sfx").mkdir(parents=True, exist_ok=True)
    (root / "sfx" / "vehfx.bin").write_bytes(data)
    (root / "vehfx.json").write_text(json.dumps(report, indent=1), encoding="utf-8")
    print(f"vehfx.bin {len(data)} B: {len(vehicles)} vehicle(s) with a death or damage effect, {len(effects)} effect(s)")
    return report


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--map", default="a10")
    args = parser.parse_args(argv)
    export(args.map)


if __name__ == "__main__":
    main()
