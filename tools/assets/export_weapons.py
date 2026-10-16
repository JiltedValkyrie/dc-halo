#!/usr/bin/env python3
"""Export the weapon, grenade, actor-variant and pickup tables the runtime needs as weapons.bin.

  python tools/assets/export_weapons.py [--map a10]

Output: assets_build/<map>/weapons.bin, assets_build/<map>/weapons.json (the same values, for review)

The runtime used to hard-code two weapons (src/weapon.c). OpenCE reads every number below from the weapon tags at run time
(items/weapons.c weapon_trigger_fire :2591, weapon_update :3016, weapon_magazine_start_reload :1713); this tool flattens the
tag walk weap -> trigger -> firing effects -> snd!, weap -> trigger -> proj -> jpt!, eqip -> proj -> effe -> jpt!/snd!,
actv -> weap / unit -> antr weapon class (hand marker) / udlg, and the scenario weapon / equipment palettes, so the
Dreamcast reads fixed records instead of walking tags. Tag ids are tag indices (tagindex.bin, tags.pak, models.pak).

Layout (little endian, NONE = 0xFFFFFFFF; sizes are static-asserted in src/weapon.h):
  header 40B: 'DCWP', version u16, weapon_count u16, trigger_count u16, grenade_count u16, variant_count u16, item_count u16,
              weapon_off, trigger_off, grenade_off, variant_off, item_off u32, pad 4
  weapon 160B (wpn_def_t), record index = WPN_* kind (pistol, assault rifle, plasma pistol, plasma rifle):
      tag u32, label char[4], flags u32, type u8, secondary_mode u8, trigger_count u8, first_trigger u8,
      rounds_recharged, rounds_total_initial, rounds_total_maximum, rounds_loaded_maximum s16,
      rounds_reloaded s16, magazine_flags u16, magazine_count u16, recoil_ticks u16,
      heat_recovery, heat_overheated, heat_detonation, heat_detonation_fraction, heat_loss_per_second f32,
      age_heat_recovery_penalty, age_rof_penalty, age_misfire_start, age_misfire_chance f32, ready_time f32,
      fp_model, fp_anims, hud_interface, pickup_sound, ready_effect, overheated_effect, ammo_equipment u32,
      ammo_rounds s16, pickup_message u16 (item hud_message_index, tag `pickup text index`), fp_ticks u16[8], fp_sound u32[8],
      melee_damage u32, model_tag u32
      (fp slots: reload empty 7, reload full 8, overheated 9, ready 10, overcharged 12, overheating 21, overheating again 22,
       overheated exit 26; items/weapons.h first person animation slots; ticks = the slot's frame count, 0 when absent)
  trigger 192B (wpn_trigger_def_t): flags u32, rof_initial, rof_final, rof_accel, rof_decel f32 (accel/decel per tick),
      magazine, rounds_per_shot, min_rounds_loaded, projectiles_per_shot s16, error_initial, error_final, error_accel,
      error_decel f32, error_inner, error_lo, error_hi f32 (radians), charging_ticks, charged_ticks u16,
      overcharged_action u8, firing_noise u8, spew_ticks, overload_ticks, effect_count u16, heat_per_round, age_per_round,
      illumination_recovery f32, projectile, damage u32 (impact damage, else attached), velocity_initial, velocity_final,
      gravity_scale, guided_angular_velocity, maximum_range f32 (world units per tick, units), projectile_flags u32,
      damage_min, damage_lo, damage_hi f32, hitscan u8 (port: initial velocity >= HITSCAN_VELOCITY), pad 3,
      effects[2] x 32B {fire_effect, misfire_effect, empty_effect, fire_sound, misfire_sound, empty_sound, firing_damage u32,
                        shots_lo, shots_hi u16}
  grenade 64B (wpn_grenade_def_t), index = grenade type (matg grenades): equipment, projectile u32, grenade_type u8,
      timer_starts u8, projectile_flags u16, arming_time, timer_lo, timer_hi, gravity_scale f32, detonation_effect,
      attached_damage, explosion_damage u32, radius_lo, radius_hi, damage_min, damage_lo, damage_hi f32, explosion_sound u32
  variant 144B (wpn_variant_t), sorted by variant_tag: variant_tag, major_tag, unit_tag, weapon_tag u32, grenade_type,
      grenade_equipment u32 (NONE: no grenades), grenade_min, grenade_max u16, dont_drop_grenades, drop_loaded_lo,
      drop_loaded_hi f32, drop_ammo_lo, drop_ammo_hi u16, body_vitality, shield_vitality f32, dialogue_count u32,
      dialogue u32[6] (udlg of dialogue variant 0, else every entry; released maps use at most 6, unit_dialogue.c:1124),
      weapon_label char[32], hand_marker char[32] ("" with a weapon: an integrated weapon, hunter / sentinel: no held card)
      (OpenCE actors.c:2388 actor_customize_unit; units.c:7639 unit_ready_desired_weapon -> the hand marker of the `stand`
       seat's weapon class whose weapon type label matches the weapon label, the last match winning as in units.c:8151)
  item 16B (wpn_item_t), one per weapon / equipment palette object, sorted by model_tag: model_tag, object_tag u32,
      kind u8 (0 health, 1 shield, 2 grenade, 3 weapon, 4 ammo, 5 other powerup), weapon_kind u8 (0xFF), grenade_type u8
      (0xFF), powerup u8 (EquipmentPowerupType), amount u16 (weapon: rounds beyond the first magazine, weapons.c:845
      weapon_new; ammo: magazine object rounds, weapons.c:1084; grenade: 1, players.c:4229; health: 100),
      message u16 (the hud item message string: the object's hud_message_index; ammo: its weapon's + 1, the message_offset of
      hud.c:757 hud_picked_up_ammunition)
"""
import json
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import halotags as ht  # noqa: E402

ROOT = Path(__file__).resolve().parents[2]
NONE = 0xFFFFFFFF
VERSION = 2   # 2: six dialogue variants
ORDER = ("weapons\\pistol\\pistol", "weapons\\assault rifle\\assault rifle",
         "weapons\\plasma pistol\\plasma pistol", "weapons\\plasma rifle\\plasma rifle")
FP_SLOTS = (7, 8, 9, 10, 12, 21, 22, 26)
HITSCAN_VELOCITY = 5.0   # world units per tick; bullets (10, 10.8) pass, plasma bolts (<= 1.7) are real projectiles
TICKS = 30

HEADER = "<4s6H5I4x"
WEAPON = "<I4sI4B4hhHHH5f4ff7IhH8H8I2I"
TRIGGER = "<I4f4h4f3f2H2B3H3f2I5fI3fB3x"
EFFECT = "<7I2H"
GRENADE = "<2I2BH4f3I5fI"
VARIANT = "<6I2H3f2H2fI6I32s32s"
ITEM = "<2I4B2H"
SIZES = {HEADER: 40, WEAPON: 160, TRIGGER: 128, EFFECT: 32, GRENADE: 64, VARIANT: 144, ITEM: 16}
for fmt, size in SIZES.items():
    assert struct.calcsize(fmt) == size, (fmt, struct.calcsize(fmt), size)

ITEM_HEALTH, ITEM_SHIELD, ITEM_GRENADE, ITEM_WEAPON, ITEM_AMMO, ITEM_POWERUP = range(6)


def idx(dep):
    return dep.tag.index if dep else NONE


def enum(node, field):
    """halotags decodes enums to their option string; the binary keeps the option index."""
    value = node[field]
    if isinstance(value, int):
        return value
    _, _, f = node.f[field]
    return ht.schema().defs[f["type"]]["options"].index(value)


def pair(value):
    return (value[0], value[1]) if isinstance(value, (tuple, list)) else (value, value)


def effect_sound(dep):
    """The sound an effect plays: the dependency itself when it is a snd!, else the first snd! part of the effe."""
    if not dep:
        return NONE
    if dep.cls == "snd!":
        return dep.tag.index
    if dep.cls != "effe":
        return NONE
    for event in dep.tag.node["events"]:
        for part in event["parts"]:
            if part["type"] and part["type"].cls == "snd!":
                return part["type"].tag.index
    return NONE


def effect_damage(dep):
    """The first jpt! of an effe that does damage (a frag explosion also carries a zero-damage shock wave)."""
    if not dep or dep.cls != "effe":
        return None
    for event in dep.tag.node["events"]:
        for part in event["parts"]:
            if part["type"] and part["type"].cls == "jpt!" and max(pair(part["type"].tag.node["damage upper bound"])) > 0:
                return part["type"]
    return None


def damage_values(dep):
    if not dep:
        return 0.0, 0.0, 0.0
    d = dep.tag.node
    lo, hi = pair(d["damage upper bound"])
    return float(d["damage lower bound"]), float(lo), float(hi)


def fp_slots(weap):
    ticks, sounds = [0] * len(FP_SLOTS), [NONE] * len(FP_SLOTS)
    anims = weap["first person animations"]
    if not anims:
        return ticks, sounds
    a = anims.tag.node
    fpw = a["first person weapons"]
    if not fpw:
        return ticks, sounds
    slots = fpw[0]["animations"]
    for k, s in enumerate(FP_SLOTS):
        if s >= len(slots):
            continue
        ai = slots[s]["animation"]
        if ai is None or ai < 0 or ai >= len(a["animations"]):
            continue
        anim = a["animations"][ai]
        ticks[k] = int(anim["frame count"])
        if anim["sound"] is not None and anim["sound"] >= 0:
            sounds[k] = idx(a["sound references"][anim["sound"]]["sound"])
    return ticks, sounds


def recoil_ticks(weap):
    graph = weap["animation graph"]
    if not graph:
        return 0
    g = graph.tag.node
    if not g["weapons"]:
        return 0
    slots = g["weapons"][0]["animations"]
    if len(slots) <= 9 or slots[9]["animation"] is None or slots[9]["animation"] < 0:
        return 0
    return int(g["animations"][slots[9]["animation"]]["frame count"])


def trigger_record(t):
    proj = t["projectile"]
    p = proj.tag.node if proj else None
    damage = (p["impact damage"] or p["attached detonation damage"]) if p else None
    effects = []
    for e in list(t["firing effects"])[:2]:
        effects.append((idx(e["firing effect"]), idx(e["misfire effect"]), idx(e["empty effect"]),
                        effect_sound(e["firing effect"]), effect_sound(e["misfire effect"]), effect_sound(e["empty effect"]),
                        idx(e["firing damage"]), int(e["shot count lower bound"]), int(e["shot count upper bound"])))
    while len(effects) < 2:
        effects.append((NONE,) * 7 + (0, 0))
    rof, error, angle = pair(t["maximum rate of fire"]), pair(t["error"]), pair(t["error angle"])
    v0 = float(p["initial velocity"]) if p else 0.0
    head = struct.pack(TRIGGER, int(t["flags"]),
                       float(rof[0]), float(rof[1]), float(t["firing acceleration rate"]), float(t["firing deceleration rate"]),
                       int(t["magazine"]), int(t["rounds per shot"]), int(t["minimum rounds loaded"]), int(t["projectiles per shot"]),
                       float(error[0]), float(error[1]), float(t["error acceleration rate"]), float(t["error deceleration rate"]),
                       float(t["minimum error"]), float(angle[0]), float(angle[1]),
                       int(float(t["charging time"]) * TICKS), int(float(t["charged time"]) * TICKS),
                       enum(t, "overcharged action"), enum(t, "firing noise"),
                       int(float(t["spew time"]) * TICKS), int(float(t["overload time"]) * TICKS), len(t["firing effects"]),
                       float(t["heat generated per round"]), float(t["age generated per round"]), float(t["illumination recovery rate"]),
                       idx(proj), idx(damage),
                       v0, float(p["final velocity"]) if p else 0.0, float(p["air gravity scale"]) if p else 0.0,
                       float(p["guided angular velocity"]) if p else 0.0, float(p["maximum range"]) if p else 0.0,
                       int(p["projectile flags"]) if p else 0,
                       *damage_values(damage), int(v0 >= HITSCAN_VELOCITY))
    out = head + b"".join(struct.pack(EFFECT, *e) for e in effects)
    info = dict(rate_of_fire=rof, error_angle=angle, projectile=idx(proj), damage=idx(damage), velocity=v0,
                hitscan=v0 >= HITSCAN_VELOCITY, heat=float(t["heat generated per round"]), age=float(t["age generated per round"]),
                charging_ticks=int(float(t["charging time"]) * TICKS), effects=[dict(fire=e[3], misfire=e[4], empty=e[5]) for e in effects])
    return out, info


def weapon_records(m, ammo_rounds):
    weapons, triggers, infos = [], [], []
    for path in ORDER:
        tag = m.tag("weap", path)
        w = tag.node
        mags = list(w["magazines"])
        mag = mags[0] if mags else None
        ammo_eq, ammo_n = NONE, 0
        if mag is not None and mag["magazine objects"]:
            obj = mag["magazine objects"][0]
            ammo_eq, ammo_n = idx(obj["equipment"]), int(obj["rounds"])
            ammo_rounds[ammo_eq] = (len(weapons), ammo_n)
        ticks, sounds = fp_slots(w)
        trig = list(w["triggers"])
        first = len(triggers)
        tinfo = []
        for t in trig:
            rec, info = trigger_record(t)
            triggers.append(rec)
            tinfo.append(info)
        label = (w["label"] or "").encode("latin-1")[:4]
        ri = lambda f: int(mag[f]) if mag is not None else 0
        weapons.append(struct.pack(WEAPON, tag.index, label, int(w["weapon flags"]),
                                   enum(w, "weapon type"), enum(w, "secondary trigger mode"), len(trig), first,
                                   ri("rounds recharged"), ri("rounds total initial"), ri("rounds reserved maximum"), ri("rounds loaded maximum"),
                                   ri("rounds reloaded"), int(mag["flags"]) if mag is not None else 0, len(mags), recoil_ticks(w),
                                   float(w["heat recovery threshold"]), float(w["overheated threshold"]), float(w["heat detonation threshold"]),
                                   float(w["heat detonation fraction"]), float(w["heat loss rate"]),
                                   float(w["age heat recovery penalty"]), float(w["age rate of fire penalty"]),
                                   float(w["age misfire start"]), float(w["age misfire chance"]), float(w["ready time"]),
                                   idx(w["first person model"]), idx(w["first person animations"]), idx(w["hud interface"]),
                                   idx(w["pickup sound"]), idx(w["ready effect"]), idx(w["overheated"]), ammo_eq,
                                   ammo_n, int(w["pickup text index"]) & 0xFFFF, *ticks, *sounds, idx(w["player melee damage"]),
                                   idx(w["model"])))
        infos.append(dict(tag=tag.index, path=path, label=label.decode(), model=idx(w["model"]), fp_model=idx(w["first person model"]),
                          hud=idx(w["hud interface"]), magazine=[ri("rounds loaded maximum"), ri("rounds total initial"),
                          ri("rounds reserved maximum")], ammo=[ammo_eq, ammo_n], recoil_ticks=recoil_ticks(w),
                          fp_ticks=dict(zip(FP_SLOTS, ticks)), fp_sound=dict(zip(FP_SLOTS, sounds)), triggers=tinfo))
    return weapons, triggers, infos


def grenade_records(m):
    out, infos = [], []
    matg = m.find("matg")[0].node
    for gtype, g in enumerate(matg["grenades"]):
        proj = g["projectile"]
        p = proj.tag.node
        timer = pair(p["timer"])
        explosion = effect_damage(p["effect"])
        lo_r, hi_r = pair(explosion.tag.node["radius"]) if explosion else (0.0, 0.0)
        out.append(struct.pack(GRENADE, idx(g["equipment"]), idx(proj), gtype, enum(p, "detonation timer starts"),
                               int(p["projectile flags"]) & 0xFFFF, float(p["arming time"]), float(timer[0]), float(timer[1]),
                               float(p["air gravity scale"]), idx(p["detonation started"]), idx(p["attached detonation damage"]),
                               idx(explosion), float(lo_r), float(hi_r), *damage_values(explosion), effect_sound(p["effect"])))
        infos.append(dict(type=gtype, equipment=idx(g["equipment"]), projectile=idx(proj), maximum=int(g["maximum count"]),
                          arming=float(p["arming time"]), timer=timer, explosion=idx(explosion), radius=(lo_r, hi_r),
                          attached=idx(p["attached detonation damage"]), sound=effect_sound(p["effect"])))
    return out, infos


def hand_marker(unit, label):
    """units.c:8151 unit_set_or_test_seat_and_weapon_label for the unseated `stand` seat: the weapon class whose weapon types
    hold the label (case-insensitive; no label = 'unarmed'); the last matching class wins (the break leaves only the type loop).
    -> the class's hand marker ("" for an integrated weapon: a class without one), or None when no class takes the label:
    then unit_can_use_weapon fails and units.c:8443 unit_add_weapon_to_inventory refuses the weapon (the actor is unarmed)."""
    graph = unit["animation graph"]
    if not graph:
        return None
    want = (label or "unarmed").lower()
    found = None
    for seat in graph.tag.node["units"]:
        if seat["label"].lower() != "stand":
            continue
        for cls in seat["weapons"]:
            if any((wt["label"] or "unarmed").lower() == want for wt in cls["weapon types"]):
                found = cls["hand marker"] or ""
    return found


def model_marker_names(unit):
    model = unit["model"]
    return {mk["name"] for mk in (model.tag.node.get("markers") or [])} if model else set()


def variant_records(m, grenade_equipment):
    scn = m.by_id[m.scenario_id].node
    tags = []
    for entry in scn["actor palette"]:
        dep = entry["reference"]
        if dep and dep.tag.index not in tags:
            tags.append(dep.tag.index)
            major = dep.tag.node["major variant"]
            if major and major.tag.index not in tags:
                tags.append(major.tag.index)
    rows, infos = [], []
    for tag_index in sorted(tags):
        a = m.tags[tag_index].node
        unit = a["unit"].tag.node if a["unit"] else None
        weap = a["weapon"]
        label = (weap.tag.node["label"] or "") if weap else ""
        hand = hand_marker(unit, label) if (unit is not None and weap) else ""
        if weap and hand is None:   # no stand class takes it: the unit cannot use the weapon, the actor is unarmed
            print(f"  {m.tags[tag_index].path}: no stand weapon class for {label!r}: unarmed (units.c:8443)")
            weap, label, hand = None, "", ""
        if hand and unit is not None and hand not in model_marker_names(unit):
            raise ValueError(f"{m.tags[tag_index].path}: hand marker {hand!r} not in the unit model")
        try:
            gtype = enum(a, "grenade type")
        except ValueError:
            gtype = NONE
        if gtype != NONE and gtype >= len(grenade_equipment):
            gtype = NONE
        gmin, gmax = (int(v) for v in pair(a["grenade count"]))
        variants = list(unit["dialogue variants"]) if unit is not None else []
        dialogue = [idx(d["dialogue"]) for d in variants if d["variant number"] == 0] or [idx(d["dialogue"]) for d in variants]
        if len(dialogue) > 6:
            raise ValueError(f"{m.tags[tag_index].path}: {len(dialogue)} dialogue variants (max 6)")
        loaded, ammo = pair(a["drop weapon loaded"]), pair(a["drop weapon ammo"])
        if len(label) >= 32 or len(hand) >= 32:
            raise ValueError("label or hand marker too long")
        rows.append(struct.pack(VARIANT, tag_index, idx(a["major variant"]), idx(a["unit"]), idx(weap), gtype,
                                grenade_equipment[gtype] if gtype != NONE else NONE, gmin, gmax,
                                float(a["don't drop grenades chance"]), float(loaded[0]), float(loaded[1]),
                                int(ammo[0]), int(ammo[1]), float(a["body vitality"]), float(a["shield vitality"]),
                                len(dialogue), *(dialogue + [NONE] * (6 - len(dialogue))),
                                label.encode("latin-1"), hand.encode("latin-1")))
        infos.append(dict(tag=tag_index, path=m.tags[tag_index].path, weapon=idx(weap), label=label, hand=hand, grenade=gtype,
                          grenades=(gmin, gmax), dont_drop=float(a["don't drop grenades chance"]), drop_loaded=loaded,
                          drop_ammo=ammo, dialogue=dialogue))
    return rows, infos


def item_records(m, weapon_tags, ammo_rounds):
    scn = m.by_id[m.scenario_id].node
    items = {}
    for entry in scn["weapon palette"]:
        dep = entry["name"]
        if not dep:
            continue
        w = dep.tag.node
        mag = w["magazines"][0] if w["magazines"] else None
        initial = int(mag["rounds total initial"]) if mag is not None else 0
        loaded = int(mag["rounds loaded maximum"]) if mag is not None else 0
        kind = weapon_tags.index(dep.tag.index) if dep.tag.index in weapon_tags else 0xFF
        items[idx(w["model"])] = (idx(w["model"]), dep.tag.index, ITEM_WEAPON, kind, 0xFF, 0xFF, initial - min(initial, loaded),
                                  int(w["pickup text index"]) & 0xFFFF)
    for entry in scn["equipment palette"]:
        dep = entry["name"]
        if not dep:
            continue
        e = dep.tag.node
        powerup = enum(e, "powerup type")
        gtype = 0xFF
        message = int(e["pickup text index"]) & 0xFFFF
        if dep.tag.index in ammo_rounds:
            weapon_kind, rounds = ammo_rounds[dep.tag.index]
            weapon_message = int(m.tags[weapon_tags[weapon_kind]].node["pickup text index"])
            row = (ITEM_AMMO, weapon_kind, 0xFF, powerup, rounds, (weapon_message + 1) & 0xFFFF)
        elif powerup == 6:   # grenade
            gtype = enum(e, "grenade type")
            row = (ITEM_GRENADE, 0xFF, gtype, powerup, 1, message)
        elif powerup == 5:
            row = (ITEM_HEALTH, 0xFF, 0xFF, powerup, 100, message)
        elif powerup == 2:
            row = (ITEM_SHIELD, 0xFF, 0xFF, powerup, 0, message)
        else:
            row = (ITEM_POWERUP, 0xFF, 0xFF, powerup, 0, message)
        items[idx(e["model"])] = (idx(e["model"]), dep.tag.index, *row)
    objects = {e["name"].tag.index for e in list(scn["weapon palette"]) + list(scn["equipment palette"]) if e["name"]}
    if len(items) != len(objects):   # a palette may list one object twice (a30: the AR and its ammo)
        raise ValueError("two palette objects share a model: pickups are matched by model tag")
    rows = [struct.pack(ITEM, *items[k]) for k in sorted(items)]
    infos = [dict(zip(("model", "object", "kind", "weapon_kind", "grenade_type", "powerup", "amount", "message"), items[k]))
             for k in sorted(items)]
    return rows, infos


def build(m):
    ammo_rounds = {}
    weapons, triggers, winfo = weapon_records(m, ammo_rounds)
    weapon_tags = [m.tag("weap", p).index for p in ORDER]
    grenades, ginfo = grenade_records(m)
    grenade_equipment = [struct.unpack_from("<I", g, 0)[0] for g in grenades]
    variants, vinfo = variant_records(m, grenade_equipment)
    items, iinfo = item_records(m, weapon_tags, ammo_rounds)
    off = struct.calcsize(HEADER)
    offs = []
    for block in (weapons, triggers, grenades, variants, items):
        offs.append(off)
        off += sum(len(b) for b in block)
    out = struct.pack(HEADER, b"DCWP", VERSION, len(weapons), len(triggers), len(grenades), len(variants), len(items), *offs)
    out += b"".join(weapons + triggers + grenades + variants + items)
    return out, dict(weapons=winfo, grenades=ginfo, variants=vinfo, items=iinfo)


def main(argv):
    name = argv[argv.index("--map") + 1] if "--map" in argv else "a10"
    base = ROOT / "assets_build" / name
    data, info = build(ht.load_map(name))
    base.mkdir(parents=True, exist_ok=True)
    (base / "weapons.bin").write_bytes(data)
    (base / "weapons.json").write_text(json.dumps(info, indent=1), encoding="utf-8")
    print(f"weapons.bin: {len(info['weapons'])} weapons, {len(info['grenades'])} grenades, {len(info['variants'])} variants, "
          f"{len(info['items'])} items, {len(data)} bytes")


if __name__ == "__main__":
    main(sys.argv[1:])
