#!/usr/bin/env python3
"""Inspect and export Halo CE Retail PC Fuel Rod Gun (weapons\\plasma_cannon\\plasma_cannon) specs.

Reads PC retail cache (.map, version 7) tags via tools/assets/pc_map.py and exports a complete
structured JSON specification (models, animations, battery/heat/overheat, trigger, projectile
kinematics & ballistic arc, effects, damage & material modifiers, sounds incl. Ogg Vorbis,
HUD wphi metadata, bot AI range/lead specs, and cross-map spawn placements across all 6 PC maps).

Usage:
  python tools/assets/pc_fuelrod.py [--map dangercanyon] [--out assets_build/pc_specs/fuelrod.json]
"""
from __future__ import annotations

import argparse
import json
import math
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
if str(Path(__file__).resolve().parent) not in sys.path:
    sys.path.insert(0, str(Path(__file__).resolve().parent))
import halotags as ht  # noqa: E402
import pc_map  # noqa: E402

TICKS_PER_SECOND = 30.0
GLOBAL_GRAVITY = 0.0035651792  # OpenCE physics.c:287 (wu / tick^2)

WEAP_PATH = "weapons\\plasma_cannon\\plasma_cannon"
PROJ_PATH = "weapons\\plasma_cannon\\plasma_cannon"
ITMC_PATH = "item collections\\single weapons\\plasma_cannon"
CYBORG_ANTR_PATH = "characters\\cyborg\\cyborg"

MATERIAL_NAMES = (
    "dirt", "sand", "stone", "snow", "wood", "metal hollow", "metal thin", "metal thick",
    "rubber", "glass", "force field", "grunt", "hunter armor", "hunter skin", "elite",
    "jackal", "jackal energy shield", "engineer skin", "engineer force field",
    "flood combat form", "flood carrier form", "cyborg armor", "cyborg energy shield",
    "human armor", "human skin", "sentinel", "monitor", "plastic", "water", "leaves",
    "elite energy shield", "ice", "hunter shield",
)

WEAPON_FLAG_BITS = {
    0: "vertical_heat_display",
    1: "mutually_exclusive_triggers",
    2: "attacks_automatically_on_bump",
    3: "must_be_readied",
    4: "doesnt_count_toward_maximum",
    5: "aim_assists_only_when_zoomed",
    6: "prevents_grenade_throwing",
    7: "must_be_picked_up",
    8: "holds_triggers_when_dropped",
    9: "prevents_melee_attack",
    10: "detonates_when_dropped",
    11: "cannot_fire_at_maximum_age",
    12: "secondary_trigger_overrides_grenades",
    13: "obsolete_does_not_depower_active_camo_in_multiplayer",
    14: "enables_integrated_night_vision",
    15: "ais_use_weapon_melee_damage",
}

TRIGGER_FLAG_BITS = {
    0: "tracks_fired_projectile",
    1: "random_firing_effects",
    2: "can_fire_with_partial_ammo",
    3: "does_not_repeat_automatically",
    4: "locks_in_on_off_state",
    5: "projectiles_use_weapon_origin",
    6: "sticks_when_dropped",
    7: "ejects_during_chamber",
    8: "discharging_spews",
    9: "analog_rate_of_fire",
    10: "use_error_when_unzoomed",
    11: "projectile_vector_cannot_be_adjusted",
    12: "projectiles_have_identical_error",
    13: "projectile_is_client_side_only",
    14: "use_original_unit_adjust_projectile_ray",
}

PROJECTILE_FLAG_BITS = {
    0: "oriented_along_velocity",
    1: "ai_must_use_ballistic_aiming",
    2: "detonation_max_time_if_attached",
    3: "has_super_combining_explosion",
    4: "combine_initial_velocity_with_parent_velocity",
    5: "random_attached_detonation_time",
    6: "minimum_unattached_detonation_time",
}

# export_weapons.py FP_SLOTS order (items/weapons.h)
WFP_SLOTS = (
    ("reload_empty", 7),
    ("reload_full", 8),
    ("overheated", 9),
    ("ready", 10),
    ("put_away", 11),
    ("overcharged", 12),
    ("overheating", 21),
    ("overheating_again", 22),
    ("shotgun_enter", 23),
    ("shotgun_exit_empty", 24),
    ("shotgun_exit_full", 25),
    ("overheated_exit", 26),
)


def decode_flags(mask: int, table: dict[int, str]) -> list[str]:
    return [name for bit, name in sorted(table.items()) if (mask >> bit) & 1]


def find_tag(m: pc_map.PCMap, cls: str, path: str):
    path_l = path.lower()
    for t in m.tags:
        if t.cls == cls and t.path.lower() == path_l:
            return t
    return None


def dep_info(dep) -> dict | None:
    if not dep or dep.tag is None:
        return None
    return {"cls": dep.tag.cls, "raw_cls": getattr(dep.tag, "raw_cls", dep.tag.cls),
            "tag": dep.tag.index, "path": dep.tag.path}


def fpair(val) -> list[float]:
    return [float(val[0]), float(val[1])]


def rlist(vals, digits=6) -> list[float]:
    return [round(float(x), digits) for x in vals]


def export_model(m: pc_map.PCMap, path: str) -> dict:
    tag = find_tag(m, "mode", path)
    if tag is None:
        raise ValueError(f"missing model tag {path}")
    n = tag.node
    geoms = list(n["geometries"])
    parts = [p for g in geoms for p in g["parts"]]
    verts = sum(int(p["vertex count"]) for p in parts)
    tris = sum(int(p["triangle count"]) for p in parts)
    markers = []
    for mk in n["markers"]:
        insts = []
        for inst in mk["instances"]:
            insts.append({
                "permutation": int(inst["permutation index"]),
                "node": int(inst["node index"]),
                "translation": rlist(inst["translation"]),
                "rotation": rlist(inst["rotation"]),
            })
        markers.append({"name": mk["name"], "instances": insts})
    return {
        "tag": tag.index,
        "raw_cls": getattr(tag, "raw_cls", tag.cls),
        "path": tag.path,
        "node_count": len(n["nodes"]),
        "nodes": [nd["name"] for nd in n["nodes"]],
        "geometry_count": len(geoms),
        "part_count": len(parts),
        "vertex_count": verts,
        "triangle_count": tris,
        "shaders": [s["shader"].tag.path if s["shader"] else None for s in n["shaders"]],
        "markers": markers,
    }


def export_fp_antr(m: pc_map.PCMap, tag) -> dict:
    n = tag.node
    snd_refs = [dep_info(sr["sound"]) for sr in n["sound references"]]
    anims = []
    for i, a in enumerate(n["animations"]):
        s_idx = int(a["sound"])
        anims.append({
            "index": i,
            "name": a["name"],
            "frame_count": int(a["frame count"]),
            "duration_s": round(int(a["frame count"]) / TICKS_PER_SECOND, 4),
            "key_frame": int(a["key frame index"]),
            "sound_ref_index": s_idx,
            "sound": snd_refs[s_idx] if 0 <= s_idx < len(snd_refs) else None,
            "sound_frame": int(a["sound frame index"]),
            "flags": int(a["flags"]),
        })
    slots_all = []
    wfp_summary = {}
    if n["first person weapons"]:
        raw_slots = n["first person weapons"][0]["animations"]
        for i, s in enumerate(raw_slots):
            ai = int(s["animation"])
            slots_all.append({
                "slot": i,
                "anim_index": ai,
                "name": anims[ai]["name"] if 0 <= ai < len(anims) else None,
            })
        for wfp_name, slot_idx in WFP_SLOTS:
            ai = int(raw_slots[slot_idx]["animation"]) if slot_idx < len(raw_slots) else -1
            if 0 <= ai < len(anims):
                wfp_summary[wfp_name] = {
                    "slot": slot_idx,
                    "anim": anims[ai]["name"],
                    "ticks": anims[ai]["frame_count"],
                    "sound": anims[ai]["sound"]["path"] if anims[ai]["sound"] else None,
                }
            else:
                wfp_summary[wfp_name] = {"slot": slot_idx, "anim": None, "ticks": 0, "sound": None}
        melee_ai = int(raw_slots[13]["animation"]) if len(raw_slots) > 13 else -1
        if 0 <= melee_ai < len(anims):
            wfp_summary["melee"] = {
                "slot": 13,
                "anim": anims[melee_ai]["name"],
                "ticks": anims[melee_ai]["frame_count"],
                "key_frame": anims[melee_ai]["key_frame"],
                "sound": anims[melee_ai]["sound"]["path"] if anims[melee_ai]["sound"] else None,
                "sound_frame": anims[melee_ai]["sound_frame"],
            }
    return {
        "tag": tag.index,
        "path": tag.path,
        "animation_count": len(anims),
        "sound_references": snd_refs,
        "animations": anims,
        "fp_slots": slots_all,
        "wfp_slots": wfp_summary,
    }


def export_tp_cyborg_class(m: pc_map.PCMap, label: str) -> dict:
    antr = find_tag(m, "antr", CYBORG_ANTR_PATH)
    if antr is None:
        return {"present": False}
    seats = []
    for u in antr.node["units"]:
        for w in u["weapons"]:
            wtypes = [wt["label"] for wt in w["weapon types"]]
            if label in wtypes or w["name"].lower() == "plasmacannon":
                seats.append({
                    "seat": u["label"],
                    "weapon_class": w["name"],
                    "grip_marker": w["grip marker"],
                    "hand_marker": w["hand marker"],
                    "weapon_types": wtypes,
                    "animation_slots": len(w["animations"]),
                })
    return {
        "present": bool(seats),
        "antr_tag": antr.index,
        "antr_path": antr.path,
        "seats": seats,
    }


def export_jpt(m: pc_map.PCMap, tag) -> dict:
    d = tag.node
    mods = {name: round(float(d[name]), 6) for name in MATERIAL_NAMES}
    non_default = {k: v for k, v in mods.items() if abs(v - 1.0) > 1e-6}
    return {
        "tag": tag.index,
        "path": tag.path,
        "radius": rlist(d["radius"]),
        "cutoff_scale": round(float(d["cutoff scale"]), 6),
        "damage_side_effect": str(d["damage side effect"]),
        "damage_category": str(d["damage category"]),
        "damage_flags": int(d["damage flags"]),
        "damage_aoe_core_radius": round(float(d["damage aoe core radius"]), 6),
        "damage_lower_bound": round(float(d["damage lower bound"]), 6),
        "damage_upper_bound": rlist(d["damage upper bound"]),
        "vehicle_passthrough_penalty": round(float(d["damage vehicle passthrough penalty"]), 6),
        "active_camo_damage": round(float(d["damage active camouflage damage"]), 6),
        "stun": round(float(d["damage stun"]), 6),
        "maximum_stun": round(float(d["damage maximum stun"]), 6),
        "stun_time": round(float(d["damage stun time"]), 6),
        "instantaneous_acceleration": round(float(d["damage instantaneous acceleration"][0]), 6),
        "screen_flash": {
            "type": str(d["type"]),
            "priority": str(d["priority"]),
            "duration": round(float(d["duration"]), 6),
            "fade_function": str(d["fade function"]),
            "maximum_intensity": round(float(d["maximum intensity"]), 6),
            "color_argb": rlist(d["color"]),
        },
        "camera_shake": {
            "duration": round(float(d["camera shaking duration"]), 6),
            "falloff": str(d["camera shaking falloff function"]),
            "random_translation": round(float(d["camera shaking random translation"]), 6),
            "random_rotation": round(float(d["camera shaking random rotation"]), 6),
            "wobble_function": str(d["camera shaking wobble function"]),
            "wobble_period": round(float(d["camera shaking wobble period"]), 6),
            "wobble_weight": round(float(d["camera shaking wobble weight"]), 6),
        },
        "camera_impulse": {
            "duration": round(float(d["temporary camera impulse duration"]), 6),
            "rotation": round(float(d["temporary camera impulse rotation"]), 6),
            "pushback": round(float(d["temporary camera impulse pushback"]), 6),
        },
        "vibration": {
            "low_freq": round(float(d["low frequency vibrate frequency"]), 6),
            "low_dur": round(float(d["low frequency vibrate duration"]), 6),
            "high_freq": round(float(d["high frequency vibrate frequency"]), 6),
            "high_dur": round(float(d["high frequency vibrate duration"]), 6),
        },
        "sound": dep_info(d["sound"]),
        "material_modifiers": mods,
        "non_1_material_modifiers": non_default,
    }


def export_pctl(tag) -> dict:
    n = tag.node
    ptypes = []
    for pt in n["particle types"]:
        pstates = []
        for ps in pt["particle states"]:
            pstates.append({
                "name": ps["name"],
                "duration_bounds": rlist(ps["duration bounds"]),
                "transition_time_bounds": rlist(ps["transition time bounds"]),
                "bitmap": dep_info(ps["bitmaps"]),
                "sequence_index": int(ps["sequence index"]),
                "scale": rlist(ps["scale"]),
                "rotation_rate": rlist(ps["rotation rate"]),
                "color_1_argb": rlist(ps["color 1"]),
                "color_2_argb": rlist(ps["color 2"]),
                "blend": str(ps["framebuffer blend function"]),
                "point_physics": dep_info(ps["point physics"]),
            })
        tstates = []
        for ts in pt["states"]:
            tstates.append({
                "name": ts["name"],
                "duration_bounds": rlist(ts["duration bounds"]),
                "transition_time_bounds": rlist(ts["transition time bounds"]),
                "color_multiplier_argb": rlist(ts["color multiplier"]),
                "particle_creation_rate": round(float(ts["particle creation rate"]), 6),
                "minimum_particle_count": round(float(ts["minimum particle count"]), 6),
                "creation_physics": str(ts["particle creation physics"]),
            })
        ptypes.append({
            "name": pt["name"],
            "flags": int(pt["flags"]),
            "initial_particle_count": int(pt["initial particle count"]),
            "render_mode": str(pt["complex sprite render mode"]),
            "radius": round(float(pt["radius"]), 6),
            "creation_physics": str(pt["particle creation physics"]),
            "physics_constants": [round(float(c["k"]), 6) for c in pt["physics constants"]],
            "type_states": tstates,
            "particle_states": pstates,
        })
    return {
        "tag": tag.index,
        "path": tag.path,
        "point_physics": dep_info(n["point physics"]),
        "physics_constants": [round(float(c["k"]), 6) for c in n["physics constants"]],
        "particle_types": ptypes,
    }


def export_effe(tag) -> dict:
    n = tag.node
    locs = [loc["marker name"] for loc in n["locations"]]
    events = []
    for ev in n["events"]:
        parts = []
        for p in ev["parts"]:
            parts.append({
                "location": int(p["location"]),
                "marker": locs[int(p["location"])] if 0 <= int(p["location"]) < len(locs) else "",
                "type": dep_info(p["type"]),
                "velocity_bounds": rlist(p["velocity bounds"]),
                "radius_modifier_bounds": rlist(p["radius modifier bounds"]),
            })
        particles = []
        for pe in ev["particles"]:
            pt = pe["particle type"]
            part_meta = None
            if pt and pt.tag:
                pn = pt.tag.node
                part_meta = {
                    "tag": pt.tag.index,
                    "path": pt.tag.path,
                    "lifespan": rlist(pn["lifespan"]),
                    "fade_in": round(float(pn["fade in time"]), 6),
                    "fade_out": round(float(pn["fade out time"]), 6),
                    "blend": str(pn["framebuffer blend function"]),
                    "orientation": str(pn["orientation"]),
                    "bitmap": dep_info(pn["bitmap"]),
                }
            particles.append({
                "create_mode": str(pe["create"]),
                "location": int(pe["location"]),
                "marker": locs[int(pe["location"])] if 0 <= int(pe["location"]) < len(locs) else "",
                "distribution": str(pe["distribution function"]),
                "count": [int(pe["count"][0]), int(pe["count"][1])],
                "velocity": rlist(pe["velocity"]),
                "velocity_cone_rad": round(float(pe["velocity cone angle"]), 6),
                "radius": rlist(pe["radius"]),
                "tint_lower_argb": rlist(pe["tint lower bound"]),
                "tint_upper_argb": rlist(pe["tint upper bound"]),
                "particle_type": part_meta,
            })
        events.append({
            "skip_fraction": round(float(ev["skip fraction"]), 6),
            "delay_bounds": rlist(ev["delay bounds"]),
            "duration_bounds": rlist(ev["duration bounds"]),
            "parts": parts,
            "particles": particles,
        })
    return {
        "tag": tag.index,
        "path": tag.path,
        "flags": int(n["flags"]),
        "loop_start_event": int(n["loop start event"]),
        "loop_stop_event": int(n["loop stop event"]),
        "maximum_damage_radius": round(float(n["maximum damage radius"]), 6),
        "locations": locs,
        "events": events,
    }


def export_sound(m: pc_map.PCMap, tag) -> dict:
    sn = tag.node
    perms = []
    for pr in sn["pitch ranges"]:
        for pm in pr["permutations"]:
            raw = m.sound_bytes(pm)
            perms.append({
                "name": pm["name"],
                "format": str(pm["format"]),
                "byte_size": len(raw),
                "magic_hex": raw[:4].hex(),
                "is_ogg_vorbis": str(pm["format"]) == "ogg vorbis" and raw[:4] == b"OggS",
            })
    pitch_bounds = rlist(sn["random pitch bounds"]) if "random pitch bounds" in sn.f else [1.0, 1.0]
    rand_gain = round(float(sn["random gain modifier"]), 6) if "random gain modifier" in sn.f else 0.0
    return {
        "tag": tag.index,
        "path": tag.path,
        "sound_class": str(sn["sound class"]),
        "sample_rate": str(sn["sample rate"]),
        "channel_count": str(sn["channel count"]),
        "format": str(sn["format"]),
        "min_distance": round(float(sn["minimum distance"]), 6),
        "max_distance": round(float(sn["maximum distance"]), 6),
        "random_gain_modifier": rand_gain,
        "random_pitch_bounds": pitch_bounds,
        "permutation_count": len(perms),
        "permutations": perms,
    }


def export_bitmap_seq(m: pc_map.PCMap, bitm_dep, seq_idx: int) -> dict | None:
    if not bitm_dep or bitm_dep.tag is None:
        return None
    n = bitm_dep.tag.node
    seqs = list(n["bitmap group sequence"])
    bdata = list(n["bitmap data"])
    if seq_idx < 0 or seq_idx >= len(seqs):
        return {"tag": bitm_dep.tag.index, "path": bitm_dep.tag.path, "sequence_index": seq_idx, "missing": True}
    s = seqs[seq_idx]
    sprites = []
    for sp in s["sprites"]:
        bi = int(sp["bitmap index"])
        bd = bdata[bi] if 0 <= bi < len(bdata) else None
        sprites.append({
            "bitmap_index": bi,
            "sheet_size": [int(bd["width"]), int(bd["height"])] if bd else None,
            "uv": [round(float(sp["left"]), 6), round(float(sp["top"]), 6),
                   round(float(sp["right"]), 6), round(float(sp["bottom"]), 6)],
        })
    return {
        "tag": bitm_dep.tag.index,
        "path": bitm_dep.tag.path,
        "sequence_index": seq_idx,
        "first_bitmap_index": int(s["first bitmap index"]),
        "bitmap_count": int(s["bitmap count"]),
        "sprites": sprites,
    }


def export_wphi(m: pc_map.PCMap, tag) -> dict:
    n = tag.node
    crosshairs = []
    for ch in n["crosshairs"]:
        overlays = []
        for ov in ch["crosshair overlays"]:
            seq = int(ov["sequence index"])
            overlays.append({
                "anchor_offset": [int(ov["anchor offset"][0]), int(ov["anchor offset"][1])],
                "width_scale": round(float(ov["width scale"]), 6),
                "height_scale": round(float(ov["height scale"]), 6),
                "default_color_raw": [int(x) for x in ov["default color"]],
                "flashing_color_raw": [int(x) for x in ov["flashing color"]],
                "flash_period": round(float(ov["flash period"]), 6),
                "sequence_index": seq,
                "flags": int(ov["flags"]),
                "sprite": export_bitmap_seq(m, ch["crosshair bitmap"], seq),
            })
        crosshairs.append({
            "type": str(ch["crosshair type"]),
            "allowed_view": str(ch["allowed view type"]),
            "bitmap": dep_info(ch["crosshair bitmap"]),
            "overlays": overlays,
        })
    child = None
    if n["child hud"] and n["child hud"].tag:
        cn = n["child hud"].tag.node
        meters = []
        for me in cn["meter elements"]:
            meters.append({
                "anchor_offset": [int(me["anchor offset"][0]), int(me["anchor offset"][1])],
                "width_scale": round(float(me["width scale"]), 6),
                "height_scale": round(float(me["height scale"]), 6),
                "bitmap": dep_info(me["meter bitmap"]),
                "sequence_index": int(me["sequence index"]),
                "flags": int(me["flags"]),
                "color_min_raw": [int(x) for x in me["color at meter minimum"]],
                "color_max_raw": [int(x) for x in me["color at meter maximum"]],
            })
        statics = []
        for se in cn["static elements"]:
            statics.append({
                "anchor_offset": [int(se["anchor offset"][0]), int(se["anchor offset"][1])],
                "bitmap": dep_info(se["interface bitmap"]),
                "sequence_index": int(se["sequence index"]),
                "default_color_raw": [int(x) for x in se["default color"]],
            })
        child = {
            "tag": n["child hud"].tag.index,
            "path": n["child hud"].tag.path,
            "anchor": str(cn["anchor"]),
            "heat_cutoff": int(cn["heat cutoff"]),
            "age_cutoff": int(cn["age cutoff"]),
            "meters": meters,
            "statics": statics,
        }
    msg_icon_tag = find_tag(m, "bitm", "ui\\hud\\bitmaps\\combined\\hud_msg_icons")
    msg_seq = int(n["messaging information sequence index"])
    msg_sprite = None
    if msg_icon_tag is not None:
        msg_sprite = export_bitmap_seq(m, ht.Dep("bitm", msg_icon_tag.path, msg_icon_tag.id, msg_icon_tag), msg_seq)
    return {
        "tag": tag.index,
        "path": tag.path,
        "anchor": str(n["anchor"]),
        "heat_cutoff_pct": int(n["heat cutoff"]),
        "age_cutoff_pct": int(n["age cutoff"]),
        "crosshair_types_mask": int(n["crosshair types"]),
        "crosshairs": crosshairs,
        "messaging_icon": {
            "sequence_index": msg_seq,
            "width_offset": int(n["messaging information width offset"]),
            "sprite": msg_sprite,
        },
        "child_hud": child,
    }


def simulate_ballistic_arcs(v0_tick: float, vf_tick: float, grav_tick2: float, decel_tick2: float) -> list[dict]:
    """Simulate Halo PC Fuel Rod arcs at reference elevation angles (flat ground z=0)."""
    rows = []
    for deg in (0, 10, 20, 30, 45):
        rad = math.radians(deg)
        # Analytical no-decel range from eye height z0 = 0.62 wu
        z0 = 0.62
        vx_p = v0_tick * math.cos(rad)
        vz_p = v0_tick * math.sin(rad)
        t_pure = (vz_p + math.sqrt(vz_p * vz_p + 2.0 * grav_tick2 * z0)) / grav_tick2
        range_pure = vx_p * t_pure

        # Tick-exact OpenCE plan_step simulation (with deceleration v0 -> vf and gravity)
        x, z = 0.0, z0
        vx, vz = vx_p, vz_p
        apex = z0
        ticks = 0
        while z >= 0.0 and ticks < 600:
            speed = math.hypot(vx, vz)
            if speed > vf_tick and decel_tick2 > 0.0:
                new_speed = max(vf_tick, speed - decel_tick2)
                scale = new_speed / speed
                nvx, nvz = vx * scale, vz * scale
                avx, avz = 0.5 * (vx + nvx), 0.5 * (vz + nvz)
            else:
                nvx, nvz = vx, vz
                avx, avz = vx, vz
            nvz -= grav_tick2
            avz -= 0.5 * grav_tick2
            nx, nz = x + avx, z + avz
            if nz < 0.0 and z >= 0.0 and (z - nz) > 1e-9:
                frac = z / (z - nz)
                x += avx * frac
                z = 0.0
                ticks += 1
                break
            x, z = nx, nz
            vx, vz = nvx, nvz
            if z > apex:
                apex = z
            ticks += 1
        rows.append({
            "pitch_deg": deg,
            "range_pure_wu": round(range_pure, 3),
            "range_with_decel_wu": round(x, 3),
            "apex_wu": round(apex, 3),
            "flight_ticks": ticks,
            "flight_s": round(ticks / TICKS_PER_SECOND, 3),
        })
    return rows


def audit_all_pc_maps(maps_dir: Path | None) -> dict:
    """Audit Fuel Rod Gun tag parity and netgame equipment spawns across all 6 PC maps."""
    per_map = {}
    ref_sig = None
    identical = True
    total_spawns = 0
    for name in pc_map.PC_MP_MAPS:
        mp = pc_map.load_pc_map(name, maps_dir)
        try:
            w = find_tag(mp, "weap", WEAP_PATH)
            p = find_tag(mp, "proj", PROJ_PATH)
            if w is None or p is None:
                per_map[name] = {"present": False, "spawns": []}
                identical = False
                continue
            wn = w.node
            tn = wn["triggers"][0]
            pn = p.node
            sig = (
                round(float(wn["heat recovery threshold"]), 5),
                round(float(wn["overheated threshold"]), 5),
                round(float(wn["heat loss rate"]), 5),
                round(float(tn["maximum rate of fire"][0]), 5),
                round(float(tn["heat generated per round"]), 5),
                round(float(tn["age generated per round"]), 5),
                round(float(pn["initial velocity"]), 6),
                round(float(pn["final velocity"]), 6),
                round(float(pn["air gravity scale"]), 5),
                round(float(pn["air damage range"][1]), 3),
            )
            if ref_sig is None:
                ref_sig = sig
            elif sig != ref_sig:
                identical = False

            scnr = mp.find("scnr")[0].node
            spawns = []
            for eq in scnr["netgame equipment"]:
                it = eq["item collection"]
                if not it or not it.tag:
                    continue
                perms = it.tag.node["permutations"]
                has_pc = any(
                    pm["item"] and pm["item"].tag and pm["item"].tag.path.lower() == WEAP_PATH
                    for pm in perms
                )
                if has_pc:
                    own_t = int(eq["spawn time"])
                    def_t = int(it.tag.node["default spawn time"])
                    spawns.append({
                        "itmc": it.tag.path,
                        "pos": rlist(eq["position"], 4),
                        "facing_rad": round(float(eq["facing"]), 5),
                        "spawn_time_override_s": own_t,
                        "effective_respawn_s": own_t if own_t > 0 else def_t,
                        "gametypes": [str(eq["type 0"]), str(eq["type 1"]),
                                      str(eq["type 2"]), str(eq["type 3"])],
                        "team_index": int(eq["team index"]),
                    })
            total_spawns += len(spawns)
            per_map[name] = {
                "present": True,
                "weap_tag": w.index,
                "proj_tag": p.index,
                "spawn_count": len(spawns),
                "spawns": spawns,
            }
        finally:
            mp.close()
    return {
        "maps_checked": list(pc_map.PC_MP_MAPS),
        "identical_tag_params_across_all_pc_maps": identical,
        "total_spawns": total_spawns,
        "maps": per_map,
    }


def extract_spec(map_name: str = "dangercanyon", maps_dir: Path | None = None,
                 all_maps: bool = True) -> dict:
    m = pc_map.load_pc_map(map_name, maps_dir)
    try:
        weap_tag = find_tag(m, "weap", WEAP_PATH)
        proj_tag = find_tag(m, "proj", PROJ_PATH)
        if weap_tag is None or proj_tag is None:
            raise ValueError(f"{map_name}: missing Fuel Rod Gun weap/proj tags")
        wn = weap_tag.node
        tn = wn["triggers"][0]
        pn = proj_tag.node
        itmc_tag = find_tag(m, "itmc", ITMC_PATH)

        # Weapon & battery/heat/overheat
        w_flags = int(wn["weapon flags"])
        t_flags = int(tn["flags"])
        p_flags = int(pn["projectile flags"])
        heat_per_round = float(tn["heat generated per round"])
        age_per_round = float(tn["age generated per round"])
        heat_over = float(wn["overheated threshold"])
        heat_rec = float(wn["heat recovery threshold"])
        heat_loss = float(wn["heat loss rate"])
        rof_lo, rof_hi = fpair(tn["maximum rate of fire"])
        shots_per_battery = int(math.ceil(1.0 / age_per_round)) if age_per_round > 0.0 else 0
        shots_to_overheat = int(math.ceil(heat_over / heat_per_round)) if heat_per_round > 0.0 else 0
        overheat_recovery_s = (heat_over - heat_rec) / heat_loss if heat_loss > 0.0 else 0.0

        # Projectile kinematics (OpenCE items/projectiles.c)
        v0 = float(pn["initial velocity"])
        vf = float(pn["final velocity"])
        vmin = float(pn["minimum velocity"])
        air_lo, air_hi = fpair(pn["air damage range"])
        water_lo, water_hi = fpair(pn["water damage range"])
        air_grav_scale = float(pn["air gravity scale"])
        water_grav_scale = float(pn["water gravity scale"])
        grav_tick2 = air_grav_scale * GLOBAL_GRAVITY
        water_grav_tick2 = water_grav_scale * GLOBAL_GRAVITY
        decel = (v0 * v0 - vf * vf) / (2.0 * (air_hi - air_lo)) if (v0 != vf and air_hi != air_lo) else 0.0
        water_decel = (v0 * v0 - vf * vf) / (2.0 * (water_hi - water_lo)) if (v0 != vf and water_hi != water_lo) else 0.0
        decel_timer_delta = air_lo / v0 if (air_lo > 0.0 and v0 != 0.0) else 0.0

        # Projectile attachments & light volume
        cont_info = None
        ligh_info = None
        tail_effe_info = None
        for att in pn["attachments"]:
            dep = att["type"]
            if not dep or not dep.tag:
                continue
            if dep.tag.cls == "cont":
                cn = dep.tag.node
                cont_info = {
                    "tag": dep.tag.index,
                    "path": dep.tag.path,
                    "marker": att["marker"],
                    "point_generation_rate": round(float(cn["point generation rate"]), 6),
                    "bitmap": dep_info(cn["bitmap"]),
                    "blend": str(cn["framebuffer blend function"]),
                    "point_states": [
                        {
                            "duration": rlist(ps["duration"]),
                            "transition": rlist(ps["transition duration"]),
                            "width": round(float(ps["width"]), 6),
                            "color_lower_argb": rlist(ps["color lower bound"]),
                            "color_upper_argb": rlist(ps["color upper bound"]),
                        }
                        for ps in cn["point states"]
                    ],
                }
            elif dep.tag.cls == "ligh":
                ln = dep.tag.node
                ligh_info = {
                    "tag": dep.tag.index,
                    "path": dep.tag.path,
                    "marker": att["marker"],
                    "flags": int(ln["flags"]),
                    "radius": round(float(ln["radius"]), 6),
                    "radius_modifier": rlist(ln["radius modifer"]),
                    "color_lower_argb": rlist(ln["color lower bound"]),
                    "color_upper_argb": rlist(ln["color upper bound"]),
                    "lens_flare": dep_info(ln["lens flare"]),
                }
            elif dep.tag.cls == "effe":
                tail_effe_info = export_effe(dep.tag)

        mgs2_info = None
        for wd in pn["widgets"]:
            dep = wd["reference"]
            if dep and dep.tag and dep.tag.cls == "mgs2":
                mn = dep.tag.node
                mgs2_info = {
                    "tag": dep.tag.index,
                    "path": dep.tag.path,
                    "marker": mn["attachment marker"],
                    "bitmap": dep_info(mn["map"]),
                    "count": int(mn["count"]),
                    "frames": [
                        {
                            "offset": round(float(fr["offset from marker"]), 6),
                            "length": round(float(fr["length"]), 6),
                            "radius_hither": round(float(fr["radius hither"]), 6),
                            "radius_yon": round(float(fr["radius yon"]), 6),
                            "tint_hither_argb": rlist(fr["tint color hither"]),
                            "tint_yon_argb": rlist(fr["tint color yon"]),
                        }
                        for fr in mn["frames"]
                    ],
                }

        # Material responses (with OpenCE projectiles.c:1603 effective resolution)
        mat_responses = []
        special_responses = {}
        for i, mr in enumerate(pn["projectile material response"]):
            mat_name = MATERIAL_NAMES[i] if i < len(MATERIAL_NAMES) else f"mat_{i}"
            def_resp = str(mr["default response"])
            pot_resp = str(mr["potential response"])
            pot_flags = int(mr["potential flags"])
            skip_frac = round(float(mr["potential skip fraction"]), 6)
            pot_ang = rlist(mr["potential between"])
            pot_vel = rlist(mr["potential and"])
            if pot_resp != "disappear" and pot_flags == 0 and pot_ang[1] == 0.0 and pot_vel[1] == 0.0:
                eff_resp = pot_resp if skip_frac == 0.0 else f"{def_resp} ({int(round(skip_frac * 100))}%) / {pot_resp} ({int(round((1.0 - skip_frac) * 100))}%)"
            else:
                eff_resp = def_resp
            row = {
                "index": i,
                "material": mat_name,
                "default_response": def_resp,
                "potential_response": pot_resp,
                "effective_opence_response": eff_resp,
                "potential_flags": pot_flags,
                "skip_fraction": skip_frac,
                "potential_angle_bounds": pot_ang,
                "potential_velocity_bounds": pot_vel,
                "initial_friction": round(float(mr["initial friction"]), 6),
                "parallel_friction": round(float(mr["parallel friction"]), 6),
                "perpendicular_friction": round(float(mr["perpendicular friction"]), 6),
                "default_effect": mr["default effect"].tag.path if mr["default effect"] else None,
                "potential_effect": mr["potential effect"].tag.path if mr["potential effect"] else None,
            }
            mat_responses.append(row)
            if def_resp != "detonate" or pot_resp != "detonate":
                special_responses[mat_name] = row

        # Effects (fire, overheated, explosion + pctl, tail_sparks, impacts)
        fe0 = tn["firing effects"][0]
        fire_effe = export_effe(fe0["firing effect"].tag) if fe0["firing effect"] else None
        over_effe = export_effe(wn["overheated"].tag) if wn["overheated"] else None
        expl_effe = export_effe(pn["effect"].tag) if pn["effect"] else None
        expl_pctl = None
        shock_jpt_tag = None
        expl_jpt_tag = None
        if pn["effect"] and pn["effect"].tag:
            for ev in pn["effect"].tag.node["events"]:
                for part in ev["parts"]:
                    pt = part["type"]
                    if not pt or not pt.tag:
                        continue
                    if pt.tag.cls == "pctl" and expl_pctl is None:
                        expl_pctl = export_pctl(pt.tag)
                    elif pt.tag.cls == "jpt!":
                        if float(pt.tag.node["damage lower bound"]) > 0.0:
                            expl_jpt_tag = pt.tag
                        else:
                            shock_jpt_tag = pt.tag

        impact_effes = {}
        for suffix in ("dirt", "sand", "stone", "generic", "wood", "metal", "water"):
            et = find_tag(m, "effe", f"weapons\\plasma_cannon\\effects\\plasma_cannon_impact_{suffix}")
            if et:
                impact_effes[suffix] = export_effe(et)

        # Damage effects (jpt!)
        jpt_map = {}
        jpt_sources = [
            ("explosion", expl_jpt_tag),
            ("impact", pn["impact damage"].tag if pn["impact damage"] else None),
            ("trigger", fe0["firing damage"].tag if fe0["firing damage"] else None),
            ("misfire", fe0["misfire damage"].tag if fe0["misfire damage"] else None),
            ("melee", wn["player melee damage"].tag if wn["player melee damage"] else None),
            ("melee_response", wn["player melee response"].tag if wn["player melee response"] else None),
            ("shock_wave", shock_jpt_tag),
        ]
        for key, jt in jpt_sources:
            if jt is not None:
                jpt_map[key] = export_jpt(m, jt)

        # Sounds (collect all referenced snd! tags)
        snd_paths = [
            ("fire", "sound\\sfx\\weapons\\fuel rod gun\\fire"),
            ("explosion", "sound\\sfx\\weapons\\plasma_cannon\\plasma_cannon_explosion"),
            ("overheat_empty", "sound\\sfx\\weapons\\plasma_cannon\\overheat"),
            ("overheat_anim_ogg", "sound\\sfx\\weapons\\weapon_anims\\plasma_cannon_overheat"),
            ("melee_swing", "sound\\sfx\\weapons\\weapon_anims\\fuelrod_melee"),
            ("melee_impact", "sound\\sfx\\impulse\\melee\\fuelrod_impact"),
            ("ready", "sound\\sfx\\weapons\\weapon_anims\\plasrifle_ready"),
            ("pickup", "sound\\sfx\\weapons\\weapon_pickup_ammo\\needle_ammo"),
        ]
        sounds = {}
        for key, spath in snd_paths:
            st = find_tag(m, "snd!", spath)
            if st:
                sounds[key] = export_sound(m, st)

        # HUD wphi
        wphi_info = export_wphi(m, wn["hud interface"].tag) if wn["hud interface"] else None

        # FP/TP models and animations
        models = {
            "third_person": export_model(m, wn["model"].tag.path),
            "first_person": export_model(m, wn["first person model"].tag.path),
            "projectile": export_model(m, pn["model"].tag.path),
        }
        fp_antr = export_fp_antr(m, wn["first person animations"].tag)
        tp_cyborg = export_tp_cyborg_class(m, wn["label"])

        # Bot AI range, ballistic lead, and heat-pacing specs derived directly from PC tag values
        blast_falloff, blast_cutoff = jpt_map["explosion"]["radius"]
        v0_wu_s = v0 * TICKS_PER_SECOND
        vf_wu_s = vf * TICKS_PER_SECOND
        grav_wu_s2 = grav_tick2 * TICKS_PER_SECOND * TICKS_PER_SECOND
        bot_ai = {
            "mp_gun_class": "MP_GUN_PLASMA",
            "bot_tier": "heavy_explosive",
            "battery_mode": True,
            "battery_scale": 1000,
            "age_per_round_m": int(round(age_per_round * 1000.0)),
            "heat_per_round_m": int(round(heat_per_round * 1000.0)),
            "cool_per_tick_m": int(round(heat_loss * (1000.0 / TICKS_PER_SECOND))),
            "overheat_m": int(round(heat_over * 1000.0)),
            "recover_m": int(round(heat_rec * 1000.0)),
            "ballistic_aim_required": bool(p_flags & 2),
            "v0_wu_per_s": round(v0_wu_s, 4),
            "vf_wu_per_s": round(vf_wu_s, 4),
            "effective_lead_speed_wu_s": round(0.5 * (v0_wu_s + max(vf_wu_s, v0_wu_s - 3.0)), 4),
            "gravity_wu_per_s2": round(grav_wu_s2, 6),
            "blast_falloff_wu": blast_falloff,
            "blast_cutoff_wu": blast_cutoff,
            "min_safe_range_wu": 4.5,
            "preferred_min_range_wu": 5.5,
            "optimal_fight_range_wu": 14.0,
            "max_engage_range_wu": 38.0,
            "max_burst_shots_before_overheat": max(1, shots_to_overheat - 1),
            "cooldown_ticks_between_shots": int(math.ceil(TICKS_PER_SECOND / rof_lo)),
            "pacing_cool_wait_s": round((max(1, shots_to_overheat - 1) * heat_per_round - heat_rec) / heat_loss, 3),
            "overheat_lockout_s": round(overheat_recovery_s, 3),
            "persona_standin": "WPN_ROCKET",
        }

        spec = {
            "schema_version": 1,
            "weapon_id": "pc_fuelrod",
            "source_map": map_name,
            "source_build": m.build,
            "pc_cache_version": m.version,
            "itmc": {
                "tag": itmc_tag.index if itmc_tag else None,
                "path": itmc_tag.path if itmc_tag else ITMC_PATH,
                "default_spawn_time_s": int(itmc_tag.node["default spawn time"]) if itmc_tag else 120,
            },
            "models": models,
            "animations": {
                "first_person": fp_antr,
                "third_person_cyborg": tp_cyborg,
            },
            "weapon": {
                "tag": weap_tag.index,
                "path": weap_tag.path,
                "label": wn["label"],
                "weapon_flags": w_flags,
                "weapon_flag_names": decode_flags(w_flags, WEAPON_FLAG_BITS),
                "pickup_text_index": int(wn["pickup text index"]),
                "scale": round(float(wn["scale"]), 6),
                "bounding_radius": round(float(wn["bounding radius"]), 6),
                "acceleration_scale": round(float(wn["acceleration scale"]), 6),
                "ready_time_s": round(float(wn["ready time"]), 6),
                "zoom_levels": int(wn["zoom levels"]),
                "weapon_type": str(wn["weapon type"]),
                "active_camo_ding": round(float(wn["active camo ding"]), 6),
                "active_camo_regrowth_rate": round(float(wn["active camo regrowth rate"]), 6),
                "aim_assist": {
                    "autoaim_angle_rad": round(float(wn["autoaim angle"]), 6),
                    "autoaim_angle_deg": round(math.degrees(float(wn["autoaim angle"])), 3),
                    "autoaim_range_wu": round(float(wn["autoaim range"]), 4),
                    "magnetism_angle_rad": round(float(wn["magnetism angle"]), 6),
                    "magnetism_angle_deg": round(math.degrees(float(wn["magnetism angle"])), 3),
                    "magnetism_range_wu": round(float(wn["magnetism range"]), 4),
                    "deviation_angle_rad": round(float(wn["deviation angle"]), 6),
                    "deviation_angle_deg": round(math.degrees(float(wn["deviation angle"])), 3),
                },
                "heat_and_battery": {
                    "heat_recovery_threshold": round(heat_rec, 6),
                    "overheated_threshold": round(heat_over, 6),
                    "heat_detonation_threshold": round(float(wn["heat detonation threshold"]), 6),
                    "heat_detonation_fraction": round(float(wn["heat detonation fraction"]), 6),
                    "heat_loss_per_second": round(heat_loss, 6),
                    "heat_illumination": round(float(wn["heat illumination"]), 6),
                    "age_heat_recovery_penalty": round(float(wn["age heat recovery penalty"]), 6),
                    "age_rof_penalty": round(float(wn["age rate of fire penalty"]), 6),
                    "age_misfire_start": round(float(wn["age misfire start"]), 6),
                    "age_misfire_chance": round(float(wn["age misfire chance"]), 6),
                    "shots_per_battery": shots_per_battery,
                    "shots_to_overheat": shots_to_overheat,
                    "overheat_recovery_s": round(overheat_recovery_s, 4),
                    "weapon_a_in": str(wn["weapon a in"]),
                    "weapon_b_in": str(wn["weapon b in"]),
                    "functions": [
                        {
                            "usage": fn["usage"],
                            "input": str(fn["scale function by"]),
                            "bounds_mode": str(fn["bounds mode"]),
                            "bounds": rlist(fn["bounds"]),
                            "flags": int(fn["flags"]),
                        }
                        for fn in wn["functions"]
                    ],
                },
                "pickup_sound": dep_info(wn["pickup sound"]),
                "overheated_effect": dep_info(wn["overheated"]),
                "melee_damage": dep_info(wn["player melee damage"]),
                "melee_response": dep_info(wn["player melee response"]),
            },
            "trigger": {
                "flags": t_flags,
                "flag_names": decode_flags(t_flags, TRIGGER_FLAG_BITS),
                "rof_initial": round(rof_lo, 6),
                "rof_final": round(rof_hi, 6),
                "cooldown_ticks_30hz": int(math.ceil(TICKS_PER_SECOND / rof_lo)),
                "firing_noise": str(tn["firing noise"]),
                "projectiles_per_shot": int(tn["projectiles per shot"]),
                "heat_per_round": round(heat_per_round, 6),
                "age_per_round": round(age_per_round, 6),
                "error_bounds": rlist(tn["error"]),
                "error_accel_time_s": round(float(tn["error acceleration time"]), 6),
                "error_decel_time_s": round(float(tn["error deceleration time"]), 6),
                "error_accel_per_tick": round(float(tn["error acceleration rate"]), 6),
                "error_decel_per_tick": round(float(tn["error deceleration rate"]), 6),
                "minimum_error_rad": round(float(tn["minimum error"]), 6),
                "error_angle_rad": rlist(tn["error angle"]),
                "error_angle_deg": [round(math.degrees(float(x)), 3) for x in tn["error angle"]],
                "first_person_offset": rlist(tn["first person offset"]),
                "firing_effects": {
                    "shots_bounds": [int(fe0["shot count lower bound"]), int(fe0["shot count upper bound"])],
                    "fire_effect": dep_info(fe0["firing effect"]),
                    "misfire_effect": dep_info(fe0["misfire effect"]),
                    "empty_effect": dep_info(fe0["empty effect"]),
                    "firing_damage": dep_info(fe0["firing damage"]),
                    "misfire_damage": dep_info(fe0["misfire damage"]),
                },
            },
            "projectile": {
                "tag": proj_tag.index,
                "path": proj_tag.path,
                "flags": p_flags,
                "flag_names": decode_flags(p_flags, PROJECTILE_FLAG_BITS),
                "bounding_radius": round(float(pn["bounding radius"]), 6),
                "collision_radius": round(float(pn["collision radius"]), 6),
                "detonation_timer_starts": str(pn["detonation timer starts"]),
                "detonation_noise": str(pn["detonation noise"]),
                "timer_bounds_s": rlist(pn["timer"]),
                "kinematics": {
                    "v0_wu_per_tick": round(v0, 8),
                    "v0_wu_per_s": round(v0_wu_s, 4),
                    "vf_wu_per_tick": round(vf, 8),
                    "vf_wu_per_s": round(vf_wu_s, 4),
                    "vmin_wu_per_tick": round(vmin, 8),
                    "air_gravity_scale": round(air_grav_scale, 6),
                    "grav_per_tick2": round(grav_tick2, 10),
                    "grav_wu_per_s2": round(grav_wu_s2, 6),
                    "water_gravity_scale": round(water_grav_scale, 6),
                    "water_grav_per_tick2": round(water_grav_tick2, 10),
                    "air_damage_range_wu": [round(air_lo, 4), round(air_hi, 4)],
                    "water_damage_range_wu": [round(water_lo, 4), round(water_hi, 4)],
                    "decel_per_tick2": round(decel, 10),
                    "water_decel_per_tick2": round(water_decel, 10),
                    "decel_timer_delta": round(decel_timer_delta, 8),
                    "maximum_range_wu": round(float(pn["maximum range"]), 4),
                },
                "ballistic_arc_table": simulate_ballistic_arcs(v0, vf, grav_tick2, decel),
                "attachments": {
                    "contrail": cont_info,
                    "exhaust_light": ligh_info,
                    "tail_sparks": tail_effe_info,
                    "light_volume": mgs2_info,
                },
                "material_response_count": len(mat_responses),
                "special_material_responses": special_responses,
                "material_responses": mat_responses,
            },
            "effects": {
                "fire": fire_effe,
                "overheated": over_effe,
                "explosion": expl_effe,
                "explosion_pctl": expl_pctl,
                "tail_sparks": tail_effe_info,
                "impacts": impact_effes,
            },
            "damage_effects": jpt_map,
            "sounds": sounds,
            "hud": wphi_info,
            "bot_ai": bot_ai,
        }
    finally:
        m.close()

    if all_maps:
        spec["pc_map_audit"] = audit_all_pc_maps(maps_dir)
    return spec


def verify_spec(spec: dict) -> list[str]:
    """Verify key invariants on the exported PC Fuel Rod Gun spec; return list of error strings."""
    errs = []

    def check(cond: bool, msg: str):
        if not cond:
            errs.append(msg)

    w = spec["weapon"]
    hb = w["heat_and_battery"]
    tr = spec["trigger"]
    pk = spec["projectile"]["kinematics"]
    de = spec["damage_effects"]
    sn = spec["sounds"]

    check(w["label"] == "pc", f"unexpected weapon label {w['label']!r}")
    check((w["weapon_flags"] & (1 << 11)) != 0, "missing cannot_fire_at_maximum_age flag")
    check(abs(hb["heat_recovery_threshold"] - 0.3) < 1e-4, "heat_recovery_threshold != 0.3")
    check(abs(hb["overheated_threshold"] - 1.0) < 1e-4, "overheated_threshold != 1.0")
    check(abs(hb["heat_loss_per_second"] - 0.18) < 1e-4, "heat_loss_per_second != 0.18")
    check(hb["shots_per_battery"] == 28, f"shots_per_battery={hb['shots_per_battery']} != 28")
    check(abs(tr["rof_initial"] - 2.2) < 1e-4, "rof_initial != 2.2")
    check(abs(tr["heat_per_round"] - 0.3) < 1e-4, "heat_per_round != 0.3")
    check(abs(tr["age_per_round"] - 0.036) < 1e-4, "age_per_round != 0.036")
    check((tr["flags"] & (1 << 3)) != 0, "missing trigger latched flag")
    check(abs(pk["v0_wu_per_s"] - 16.0) < 1e-2, f"v0={pk['v0_wu_per_s']} != 16.0")
    check(abs(pk["vf_wu_per_s"] - 10.0) < 1e-2, f"vf={pk['vf_wu_per_s']} != 10.0")
    check(abs(pk["air_gravity_scale"] - 1.1) < 1e-4, "air_gravity_scale != 1.1")
    check(abs(pk["water_decel_per_tick2"] - 0.0086666675) < 1e-5, "water_decel_per_tick2 mismatch")
    check(abs(sn["fire"]["random_gain_modifier"] - 0.5) < 1e-4, "fire random_gain_modifier != 0.5")
    check(abs(sn["overheat_empty"]["random_pitch_bounds"][0] - 0.75) < 1e-4, "overheat pitch != 0.75")
    check((spec["projectile"]["flags"] & 3) == 3, "projectile flags missing oriented+ballistic")
    check(spec["projectile"]["material_response_count"] == 33, "material_response_count != 33")
    check("explosion" in de and de["explosion"]["radius"] == [0.5, 2.0], "explosion radius != [0.5, 2.0]")
    check(de["explosion"]["damage_lower_bound"] == 60.0, "explosion lower damage != 60")
    check(de["explosion"]["damage_upper_bound"] == [85.0, 90.0], "explosion upper damage != [85, 90]")
    check("impact" in de and de["impact"]["damage_lower_bound"] == 20.0, "impact lower damage != 20")
    check("melee" in de and de["melee"]["damage_lower_bound"] == 40.0, "melee lower damage != 40")
    check("trigger" in de and "misfire" in de and "melee_response" in de, "missing jpt! tags")
    ogg = sn.get("overheat_anim_ogg")
    check(ogg is not None and ogg["format"] == "ogg vorbis" and ogg["permutations"][0]["is_ogg_vorbis"],
          "plasma_cannon_overheat Ogg Vorbis verification failed")
    check(spec["hud"] is not None and spec["hud"]["crosshairs"][0]["overlays"][0]["sequence_index"] == 15,
          "wphi crosshair sequence_index != 15")
    check(spec["animations"]["third_person_cyborg"]["present"], "cyborg TP plasmacannon class missing")
    if "pc_map_audit" in spec:
        audit = spec["pc_map_audit"]
        check(audit["identical_tag_params_across_all_pc_maps"], "PC maps do not share identical plasma_cannon params")
        check(audit["total_spawns"] == 15, f"expected 15 spawns across 6 PC maps, got {audit['total_spawns']}")
    return errs


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--map", default="dangercanyon", help="PC retail map stem (default: dangercanyon)")
    ap.add_argument("--pc-dir", default=None, help="Override HALO_PC_DIR")
    ap.add_argument("--out", default=str(ROOT / "assets_build" / "pc_specs" / "fuelrod.json"),
                    help="Output JSON path")
    ap.add_argument("--no-all-maps", action="store_true", help="Skip auditing all 6 PC maps")
    ap.add_argument("--verify", action="store_true", help="Verify exported JSON invariants (default on)")
    args = ap.parse_args(argv)

    maps_dir = pc_map.resolve_pc_maps_dir(args.pc_dir)
    if maps_dir is None:
        print("ERROR: HALO_PC_DIR not set or missing bitmaps.map/sounds.map", file=sys.stderr)
        return 1

    spec = extract_spec(args.map, maps_dir=maps_dir, all_maps=not args.no_all_maps)
    errs = verify_spec(spec)
    out_path = Path(args.out)
    out_path.parent.mkdir(parents=True, exist_ok=True)
    out_path.write_text(json.dumps(spec, indent=2) + "\n", encoding="utf-8")

    # Roundtrip check
    loaded = json.loads(out_path.read_text(encoding="utf-8"))
    errs.extend(verify_spec(loaded))

    w = spec["weapon"]
    tr = spec["trigger"]
    pk = spec["projectile"]["kinematics"]
    ex = spec["damage_effects"]["explosion"]
    im = spec["damage_effects"]["impact"]
    print(f"pc_fuelrod: wrote {out_path} ({out_path.stat().st_size:,} B)")
    print(f"  weap={w['path']} label={w['label']!r} flags=0x{w['weapon_flags']:x} pickup_msg={w['pickup_text_index']}")
    print(f"  battery/heat: rof={tr['rof_initial']}/s heat/rnd={tr['heat_per_round']} age/rnd={tr['age_per_round']} "
          f"(~{w['heat_and_battery']['shots_per_battery']} shots, overheat@4, loss={w['heat_and_battery']['heat_loss_per_second']}/s, rec={w['heat_and_battery']['heat_recovery_threshold']})")
    print(f"  proj: v0={pk['v0_wu_per_s']} wu/s ({pk['v0_wu_per_tick']}/tick) -> vf={pk['vf_wu_per_s']} wu/s, "
          f"grav_scale={pk['air_gravity_scale']} ({pk['grav_per_tick2']}/tick^2), decel={pk['decel_per_tick2']}/tick^2")
    print(f"  blast: r={ex['radius']} wu dmg={ex['damage_lower_bound']}/{ex['damage_upper_bound']} accel={ex['instantaneous_acceleration']}; "
          f"impact dmg={im['damage_lower_bound']}/{im['damage_upper_bound']}")
    print(f"  models: FP={spec['models']['first_person']['triangle_count']} tris, "
          f"TP={spec['models']['third_person']['triangle_count']} tris, "
          f"proj={spec['models']['projectile']['triangle_count']} tris")
    ogg = spec["sounds"]["overheat_anim_ogg"]
    print(f"  sounds: {len(spec['sounds'])} tags (overheat anim: {ogg['format']} {ogg['permutations'][0]['byte_size']} B OggS={ogg['permutations'][0]['is_ogg_vorbis']})")
    if "pc_map_audit" in spec:
        au = spec["pc_map_audit"]
        print(f"  6-map audit: identical={au['identical_tag_params_across_all_pc_maps']} total_spawns={au['total_spawns']}")
    if errs:
        for e in errs:
            print(f"  VERIFY FAIL: {e}", file=sys.stderr)
        return 1
    print("  verify: PASS (0 errors)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
