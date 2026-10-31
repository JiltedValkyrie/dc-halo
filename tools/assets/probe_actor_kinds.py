#!/usr/bin/env python3
"""Evidence for the Flood, sentinel and monitor numbers compiled into src/gameplay.c (kind_defs, melee_flood_*, melee_infection, melee_carrier).

  python tools/assets/probe_actor_kinds.py [MAP...]        (default: c10 c20 c40 d20 d40)

Every number is read from the cache tags of the maps' actor palettes (tools/assets/halotags.py) and printed; tests/test_actor_kinds.py asserts the
constants in gameplay.c against the same functions, so a number that drifts from the tags fails a test.  OpenCE side of each number:

  height, radius, autoaim:  bipd `standing collision height`, `collision radius`, `autoaim width` (units/bipeds.c; export_weapons.py Bodies takes the
                            collision model's top as the reference when the standing height is 0: infection, sentinel, monitor)
  health, shield:           actv `body vitality`, `shield vitality` (ai/actors.c:2400 actor_customize_unit)
  speed:                    the stand seat's move-front clip, units/units.h _unit_weapon_class_animation_moving_front: root motion dx summed over the frames
                            x 30 / frame count, over the marines' (the port walks a marine at 1.0 wu/s)
  turn:                     bipd `moving turning speed` (units/bipeds.c:3428)
  melee jpt:                bipd `melee damage` (units/units.c:8840 unit_cause_melee_damage): `damage lower bound`, `damage upper bound`, `radius`
  melee animation:          units/units.c:1342 unit_get_melee_range_and_ticks: the weapon class' _unit_weapon_class_animation_melee_attack clip, its key
                            frame (private_key_frame_index), frame count and models/model_animations.c:387 animation_get_x_offsets (the sum of dx through the
                            key frame, and over all frames)
  melee actr:               actor definition `melee fudge factor` (berserk.melee_attack_range), `melee charge time` (berserk.melee_attack_charge_timer),
                            `melee attack delay`, `suicide sensing dist`, flags (suicidal_melee_attack, stalking_behavior ...)
  charge rule:              actr flags always_charge / charge_in_attacking_mode (ai/actions.c:2411-2441, actor_perception.c:3365-3379): src/gameplay.c
                            gameplay_actor_charges
  permutations:             the melee attack clip chains of a graph ('next animation' and the cumulative normalized weight of antr, model_animations.c:692
                            animation_choose_random_permutation_internal): melee_chains(); src/gameplay.c melee_sword_b / melee_flood_elite_b
  pop (destroyed after dying): unit flag bit 1 (_unit_is_destroyed_after_dying_bit), bipd `spawned actor` / `spawned actor count` / `spawned velocity`
                            (units.c:1617 unit_test_spawning), the collision model's `body destroyed effect` damage part (objects/damage.c:623
                            object_destroy -> effects.c:1741): pop_facts(); src/gameplay.c carrier_pop / infection_pop
  infection toughness:      matg difficulty `<level> infection forms` (objects/damage.c:2530): infection_toughness(); src/gameplay.c infection_toughness[]
  hover volume:             the biped flags (flying, pill centered at origin, spherical) and the collision model's z extent about the biped origin (bind
                            pose): collision_z(); docs/archive/campaign/CAMPAIGN_RUNTIME.md "Lane C 2026-10-20" item 4
"""
import re
import struct
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(Path(__file__).resolve().parent))
import halotags as ht  # noqa: E402
import anim_lib as al  # noqa: E402
import convert_collision as cc  # noqa: E402

sys.path.append(str(ROOT / "tests"))
from opence_path import opence_source  # noqa: E402   OPENCE_SOURCE (environment or config/config.local)

OPENCE = opence_source()   # None when OPENCE_SOURCE is not set or not on this machine
UNITS = {   # name -> bipd tag path (a probe of one map reads the units its palette has)
    "floodcombat_elite": "characters\\floodcombat elite\\floodcombat elite",
    "floodcombat_human": "characters\\floodcombat_human\\floodcombat_human",
    "flood_infection": "characters\\flood_infection\\flood_infection",
    "floodcarrier": "characters\\floodcarrier\\floodcarrier",
    "sentinel": "characters\\sentinel\\sentinel",
    "monitor": "characters\\monitor\\monitor",
    "marine": "characters\\marine\\marine",
    "elite": "characters\\elite\\elite",
    "hunter": "characters\\hunter\\hunter",
    "grunt": "characters\\grunt\\grunt",
    "jackal": "characters\\jackal\\jackal",
}
ACTOR_FLAGS = ("can_see_in_darkness", "sneak_uncovering_target", "sneak_uncovering_pursuit_position", "unused", "shoot_at_targets_last_location",
               "crouch_try_not_to_move", "crouch_when_noncombat", "crouch_when_guarding", "unused2", "must_crouch_to_fire", "panic_on_surprise",
               "always_charge", "helps_players_in_vehicles", "start_firing_before_aligned", "standing_must_move_forward", "crouching_must_move_forward",
               "defensive_crouch_while_charging", "stalking_behavior", "stalking_freeze_when_exposed", "always_berserk_in_attacking_mode",
               "berserk_use_panic_movement", "flying", "panicked_by_unopposable_enemy", "crouch_when_hiding_from_unopposable_enemy",
               "charge_in_attacking_mode", "dive_off_ledges", "swarm_actor", "suicidal_melee_attack")   # ai/actor_definitions.h bit order


# units/units.h _unit_weapon_class_animation_* slot indices the probe reads (verify_slots() checks them against the source when it is at hand)
SLOTS = {"idle": 0, "moving_front": 8, "melee_attack": 39, "melee_airborne": 42, "melee_continuous": 46}


def weapon_class_slots():
    return SLOTS


def verify_slots():
    """Compare SLOTS with OpenCE units/units.h; False when the source is not on this machine."""
    if OPENCE is None:
        return False
    path = OPENCE / "units" / "units.h"
    if not path.exists():
        return False
    src = path.read_text(encoding="utf-8", errors="replace")
    i = src.index("_unit_weapon_class_animation_idle = 0")
    j = src.index("NUMBER_OF_UNIT_WEAPON_CLASS_ANIMATIONS", i)
    found = {n: k for k, n in enumerate(re.findall(r"_unit_weapon_class_animation_(\w+)", src[i:j]))}
    assert all(found[n] == k for n, k in SLOTS.items()), (SLOTS, {n: found.get(n) for n in SLOTS})
    return True


def find_tag(m, cls, path):
    path = path.lower()
    return next((t for t in m.tags if t.cls == cls and t.path.lower() == path), None)


def clip_x_offsets(blob, antr_node, animation):
    """(frames, key frame, dx summed through the key frame, dx summed over all frames) of antr animation `animation` (animation_get_x_offsets)."""
    _, ao, _ = struct.unpack_from("<III", blob, al.RF["animations"][0])
    base = ao + al.ANIM_SIZE * animation
    size, _, _, off = struct.unpack_from("<4I", blob, base + al.AF["frame info"][0])
    clip = list(antr_node["animations"])[animation]
    n, per = clip["frame count"], {"none": 0, "dx dy": 2, "dx dy dyaw": 3, "dx dy dz dyaw": 4}.get(clip["frame info type"], 0)
    key = clip["key frame index"]
    values = struct.unpack_from("<%df" % (per * n), blob, off) if per and size >= 4 * per * n else ()
    x, key_x = 0.0, 0.0
    for f in range(n):
        if per:
            x += values[f * per]
        if f == key:
            key_x = x
    return n, key, key_x, x


def class_clip(antr_node, slot, label=""):
    """The antr animation index of `slot` in the `stand` seat's weapon class that holds weapon type `label` ('' = the unarmed class when the graph has one)."""
    first = None
    for seat in antr_node["units"]:
        if (seat["label"] or "").lower() != "stand":
            continue
        for cls in seat["weapons"]:
            slots = [x["animation"] for x in cls["animations"]]
            clip = slots[slot] if slot < len(slots) and slots[slot] is not None and slots[slot] >= 0 else None
            if first is None:
                first = clip
            if any((wt["label"] or "") == label for wt in cls["weapon types"]) and clip is not None:
                return clip
    return first


BIPED_FLAGS = ("turns_without_animating", "uses_player_physics", "flying", "pill_centered_at_origin", "spherical", "passes_through_bipeds", "climbs_anything",
               "immune_to_falling_damage", "rotate_while_airborne", "uses_limp_body_physics", "has_no_dying_airborne", "random_speed_increase",
               "uses_old_player_physics")   # units/biped_definitions.h bit order


def pop_facts(unit_node):
    """The damage part of the unit's collision model `body destroyed effect` (objects/damage.c:623 object_destroy plays it when the unit is destroyed; the effect's
    jpt! part is area_of_effect_cause_damage at the object origin, effects/effects.c:1741): {effect, jpt, radius (falloff, cutoff), lower, upper (lo, hi), flags}.
    None when the unit has no collision model, no such effect or no damage part."""
    coll = unit_node["collision model"]
    if not coll:
        return None
    effect = coll.tag.node["body destroyed effect"]
    if not effect or not effect.tag:
        return None
    for event in effect.tag.node["events"]:
        for part in event["parts"]:
            dep = part["type"]
            if dep and dep.tag and dep.tag.cls == "jpt!":
                j = dep.tag.node
                return dict(effect=effect.tag.path, jpt=dep.tag.path, radius=tuple(float(x) for x in j["radius"]), lower=float(j["damage lower bound"]),
                            upper=tuple(float(x) for x in j["damage upper bound"]), flags=int(j["damage flags"]))
    return None


def infection_toughness(m):
    """matg difficulty `infection forms` for easy, normal, hard, impossible (game_difficulty_get_value(_game_difficulty_value_infection_forms))."""
    matg = next(t for t in m.tags if t.cls == "matg").node["difficulty"]
    row = list(matg)[0]
    return tuple(float(row[f"{level} infection forms"]) for level in ("easy", "normal", "hard", "imposs"))


def collision_z(unit_node):
    """(lowest, highest) z of the unit's collision model triangles in the bind pose, about the biped origin; None without a collision model."""
    import export_weapons as ex
    coll = unit_node["collision model"]
    if not coll:
        return None
    zs = [p[2] for _, tri in ex.bind_triangles(unit_node, coll.tag.node) for p in tri]
    return (min(zs), max(zs)) if zs else None


def melee_chains(antr_node, blob):
    """{clip name: dict(index, frames, key, key_x, total_x, weight, next)} of every melee attack animation (name holds 'melee', not airborne / continuous) that is
    part of a permutation chain (it has a next animation or is the next of one): the cumulative normalized weight (runtime_normalized_weight) the draw compares with."""
    import convert_anims as ca
    fields = ca.clip_fields(blob)
    clips = list(antr_node["animations"])
    linked = {a["next animation"] for a in clips if a["next animation"] >= 0}
    out = {}
    for i, a in enumerate(clips):
        if "melee" not in a["name"] or a["frame count"] <= 0 or not (a["next animation"] >= 0 or i in linked):
            continue
        frames, key, key_x, total_x = clip_x_offsets(blob, antr_node, i)
        out[a["name"]] = dict(index=i, frames=frames, key=key, key_x=key_x, total_x=total_x, weight=fields[i][0], next=int(a["next animation"]))
    return out


def unit_facts(m, pak, bipd_path):
    """Everything gameplay.c reads of one unit; None when the map's cache has no such unit."""
    tag = find_tag(m, "bipd", bipd_path)
    if tag is None:
        return None
    n = tag.node
    slots = weapon_class_slots()
    graph = n["animation graph"]
    antr = graph.tag.node
    blob = pak[graph.tag.index][1]
    facts = dict(path=tag.path, team=n["default team"], unit_flags=int(n["unit flags"]), standing=float(n["standing collision height"]),
                 crouching=float(n["crouching collision height"]), radius=float(n["collision radius"]), autoaim=float(n["autoaim width"]),
                 turn=float(n["moving turning speed"]), soft_ping=float(n["soft ping threshold"]), hard_ping=float(n["hard ping threshold"]),
                 spawned=n["spawned actor"].tag.path if n["spawned actor"] else None, spawned_count=tuple(n["spawned actor count"]),
                 spawned_velocity=float(n["spawned velocity"]), biped_flags=[BIPED_FLAGS[k] for k in range(len(BIPED_FLAGS)) if int(n["biped flags"]) >> k & 1],
                 destroyed_after_dying=bool(int(n["unit flags"]) >> 1 & 1), pop=pop_facts(n), collision_z=collision_z(n),
                 melee_chains=melee_chains(antr, blob))
    walk = class_clip(antr, slots["moving_front"], "")
    if walk is not None:
        frames, _, _, total = clip_x_offsets(blob, antr, walk)
        facts["move_front"] = (frames, total, total * 30.0 / frames if frames else 0.0)
    for name in ("melee_attack", "melee_airborne", "melee_continuous"):
        clip = class_clip(antr, slots[name], "")
        if clip is not None:
            frames, key, key_x, total_x = clip_x_offsets(blob, antr, clip)
            facts[name] = dict(clip=list(antr["animations"])[clip]["name"], frames=frames, key=key, key_x=key_x, total_x=total_x)
    jpt = n["melee damage"]
    if jpt:
        j = jpt.tag.node
        facts["jpt"] = dict(path=jpt.tag.path, lower=float(j["damage lower bound"]), upper=tuple(float(x) for x in j["damage upper bound"]),
                            radius=tuple(float(x) for x in j["radius"]), flags=int(j["damage flags"]))
    return facts


def actor_facts(m, bipd_path):
    """The actv / actr numbers of the first actor palette variant that uses `bipd_path` (all variants of one unit share the actr)."""
    scn = m.by_id[m.scenario_id].node
    for entry in scn["actor palette"]:
        dep = entry["reference"]
        if not dep or not dep.tag.node["unit"] or dep.tag.node["unit"].tag.path.lower() != bipd_path.lower():
            continue
        v = dep.tag.node
        actr = v["actor definition"].tag.node
        flags = int(actr["flags"])
        return dict(variant=dep.tag.path, body_vitality=float(v["body vitality"]), shield_vitality=float(v["shield vitality"]),
                    actor_path=v["actor definition"].tag.path, actor_type=actr["type"], flags=[ACTOR_FLAGS[k] for k in range(len(ACTOR_FLAGS)) if flags >> k & 1],
                    fudge=float(actr["melee fudge factor"]), charge_time=float(actr["melee charge time"]), attack_delay=float(actr["melee attack delay"]),
                    suicide_sensing=float(actr["suicide sensing dist"]), leap_range=tuple(actr["melee leap range"]),
                    melee_range=float(v["melee range"]), berserk_melee_range=float(v["berserk melee range"]))
    return None


def probe(name):
    """{unit key: facts + actor facts} for the units of `name`'s actor palette that the Flood / sentinel / monitor kinds use (and the marine)."""
    m = ht.load_map(name)
    pak = cc.read_pak(ROOT / "assets_build" / name)
    out = {}
    for key, path in UNITS.items():
        facts = unit_facts(m, pak, path)
        if facts is not None:
            facts["actor"] = actor_facts(m, path)
            out[key] = facts
    return out


def main(argv):
    for name in argv or ["c10", "c20", "c40", "d20", "d40"]:
        print("==", name)
        for key, f in probe(name).items():
            print(f"  {key}: {f['path']}  team {f['team']}  unit flags {f['unit_flags']:#x}")
            print(f"      standing {f['standing']:.4f} crouching {f['crouching']:.4f} radius {f['radius']:.4f} autoaim {f['autoaim']:.4f} turn {f['turn']:.4f}")
            if "move_front" in f:
                print("      move-front: %d frames, root motion %.4f -> %.4f wu/s" % f["move_front"])
            for k in ("melee_attack", "melee_continuous"):
                if k in f:
                    print(f"      {k}: {f[k]}")
            if "jpt" in f:
                print(f"      melee jpt: {f['jpt']}")
            if f["spawned"]:
                print(f"      spawned actor on destroy: {f['spawned']} x {f['spawned_count']} thrown at {f['spawned_velocity']}")
            print(f"      destroyed after dying {f['destroyed_after_dying']}  biped flags {f['biped_flags']}  collision z {f['collision_z']}")
            if f["pop"]:
                print(f"      pop: {f['pop']}")
            for name, c in f["melee_chains"].items():
                print(f"      melee chain {name}: {c}")
            a = f["actor"]
            if a:
                print(f"      actv {a['variant']}: body {a['body_vitality']} shield {a['shield_vitality']}  melee range {a['melee_range']} berserk {a['berserk_melee_range']}")
                print(f"      actr {a['actor_path']} ({a['actor_type']}): fudge {a['fudge']} charge time {a['charge_time']} delay {a['attack_delay']} suicide sensing {a['suicide_sensing']} leap {a['leap_range']}")
                print(f"      actr flags {a['flags']}")


if __name__ == "__main__":
    main(sys.argv[1:])
