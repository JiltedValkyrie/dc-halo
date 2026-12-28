#!/usr/bin/env python3
"""Inspect and export Halo CE Retail PC flamethrower tag specifications.

Reads PC v7 cache maps via pc_map.py and dumps all tags belonging to
weapons\\flamethrower\\flamethrower into a structured JSON specification:
  - FP / TP mod2 geometry, nodes, markers, shaders + FP antr slots & cyborg TP ft anims
  - Magazine (300 initial / 100 loaded / 600 reserve, 3.4 s reload) and eqip ammo pickup
  - Trigger (ROF 12/s, 2 rounds/shot, 2 proj/shot, heat/round 0.072, error, firing effects)
  - Heat / overheat parameters and overheat steam/flame effe
  - Projectile weapons\\flamethrower\\flame (velocity, range, timer, 33 material responses)
  - All 4 pctl particle systems (defoliant, defoliant2, fp_defoliant2, fp_defoliant3)
    plus their 3 pphy point-physics definitions and derived OpenCE drag / jet constants
  - All effe tags (flame thrower jet, flame thrower pilot, defoliant,
    flamethrower_overheated, flame detonation, flame char, steam water flame, burning, empty)
  - lsnd loops (fire_ft, light_ft) and all flamethrower snd! metadata
  - All 6 jpt! damage effects (impact damage, explosion, burning, trigger, melee,
    melee_response) with material modifiers
  - wphi HUD metadata (weapons\\flamethrower\\flame thrower + ui\\hud\\master fuel)
  - Burning dynamic light (ligh), char decal (deca), and key bitmaps (bitm)
  - Cross-map presence and netgame equipment spawn audit across all 6 PC MP maps

Usage:
  python tools/assets/pc_flamethrower.py [--map dangercanyon] [--pc-dir DIR]
                                         [--out assets_build/pc_specs/flamethrower.json]
"""
from __future__ import annotations

import argparse
import json
import math
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
if str(HERE) not in sys.path:
    sys.path.insert(0, str(HERE))
import pc_map  # noqa: E402

TICKS_PER_SECOND = 30.0
GLOBAL_GRAVITY = 0.0035651792 * TICKS_PER_SECOND * TICKS_PER_SECOND
AIR_MASS_OVER_R3 = 0.0011 * 118613.34

WEAP_PATH = r"weapons\flamethrower\flamethrower"
PROJ_PATH = r"weapons\flamethrower\flame"
AMMO_EQIP_PATH = r"powerups\flamethrower ammo\flamethrower ammo"
WPHI_PATH = r"weapons\flamethrower\flame thrower"
WPHI_CHILD_PATH = r"ui\hud\master fuel"
LIGH_BURN_PATH = r"weapons\flamethrower\effects\burning"
DECA_CHAR_PATH = r"effects\decals\bullet holes\flame thrower char"

PCTL_PATHS = (
    r"weapons\flamethrower\effects\defoliant",
    r"weapons\flamethrower\effects\defoliant2",
    r"weapons\flamethrower\effects\fp_defoliant2",
    r"weapons\flamethrower\effects\fp_defoliant3",
)

PPHY_PATHS = (
    r"weapons\flamethrower\effects\hellish burning defoliant",
    r"weapons\flamethrower\effects\liquid fuel",
    r"weapons\flamethrower\effects\hot smoke cloud",
)

EFFE_PATHS = (
    r"weapons\flamethrower\effects\flame thrower jet",
    r"weapons\flamethrower\effects\flame thrower pilot",
    r"weapons\flamethrower\effects\defoliant",
    r"weapons\flamethrower\effects\flamethrower_overheated",
    r"weapons\flamethrower\effects\flame detonation",
    r"weapons\flamethrower\effects\flame char",
    r"weapons\flamethrower\effects\steam water flame",
    r"weapons\flamethrower\effects\burning",
    r"weapons\flamethrower\effects\empty",
)

LSND_PATHS = (
    r"sound\sfx\weapons\flamethrower\fire_ft",
    r"sound\sfx\weapons\flamethrower\light_ft",
)

JPT_PATHS = (
    r"weapons\flamethrower\impact damage",
    r"weapons\flamethrower\explosion",
    r"weapons\flamethrower\burning",
    r"weapons\flamethrower\trigger",
    r"weapons\flamethrower\melee",
    r"weapons\flamethrower\melee_response",
)

BITM_PATHS = (
    r"weapons\flamethrower\bitmaps\cloud fire",
    r"effects\particles\flash\bitmaps\burning flame",
    r"effects\particles\air\bitmaps\smoke warthog gun",
    r"effects\particles\energy\bitmaps\smoke white c generic",
    r"effects\decals\bullet holes\bitmaps\impact flame thrower char",
    r"weapons\flamethrower\bitmaps\flamethrower",
    r"weapons\flamethrower\bitmaps\flamethrower_screen",
    r"weapons\flamethrower\bitmaps\flamethrower_numbers",
    r"weapons\flamethrower\bitmaps\flamethrower_heat_display",
    r"powerups\flamethrower ammo\bitmaps\flamethrower ammo",
    r"ui\hud\bitmaps\combined\hud_reticles",
)

SCHI_PATHS = (
    r"weapons\flamethrower\shaders\ft numbers",
    r"weapons\flamethrower\shaders\ft_numbers",
    r"weapons\flamethrower\shaders\ft heat_display",
)

MATERIAL_NAMES = (
    "dirt", "sand", "stone", "snow", "wood", "metal hollow", "metal thin",
    "metal thick", "rubber", "glass", "force field", "grunt", "hunter armor",
    "hunter skin", "elite", "jackal", "jackal energy shield", "engineer skin",
    "engineer force field", "flood combat form", "flood carrier form",
    "cyborg armor", "cyborg energy shield", "human armor", "human skin",
    "sentinel", "monitor", "plastic", "water", "leaves", "elite energy shield",
    "ice", "hunter shield",
)

WFP_SLOTS = (
    ("reload_empty", 7),
    ("reload_full", 8),
    ("overheated", 9),
    ("ready", 10),
    ("put_away", 11),
    ("overcharged", 12),
    ("melee", 13),
    ("throw_grenade", 16),
    ("throw_overheated", 20),
    ("overheating", 21),
    ("overheating_again", 22),
    ("overheated_exit", 26),
)

PPHY_FLAG_NAMES = (
    "flamethrower_particle_collision",
    "collides_with_structures",
    "collides_with_water_surface",
    "uses_simple_wind",
    "uses_damped_wind",
    "no_gravity",
)

PCTL_TYPE_FLAG_NAMES = (
    "type_states_loop",
    "forward_backward",
    "particle_states_loop",
    "forward_backward_1",
    "particles_die_in_water",
    "particles_die_in_air",
    "particles_die_on_ground",
    "rotational_sprites_animate_sideways",
    "disabled",
    "tint_by_effect_color",
    "initial_count_scales_with_effect",
    "minimum_count_scales_with_effect",
    "creation_rate_scales_with_effect",
    "scale_scales_with_effect",
    "animation_rate_scales_with_effect",
    "rotation_rate_scales_with_effect",
    "do_not_draw_in_first_person",
    "do_not_draw_in_third_person",
)


def _r(val, digits: int = 6):
    if isinstance(val, float):
        return round(val, digits)
    if isinstance(val, (list, tuple)):
        return [_r(x, digits) for x in val]
    return val


def _dep(d):
    if not d or not d.tag:
        return None
    return {"index": d.tag.index, "class": d.tag.raw_cls, "path": d.tag.path}


def _decode_bits(mask: int, names: tuple[str, ...]) -> list[str]:
    return [name for bit, name in enumerate(names) if (mask >> bit) & 1]


def _find_tag(m: pc_map.PCMap, cls: str, path: str):
    target = path.lower()
    for t in m.tags:
        if t.cls == cls and t.path.lower() == target:
            return t
    return None


def _export_mod2(tag) -> dict | None:
    if tag is None:
        return None
    n = tag.node
    nodes = [
        {
            "index": i,
            "name": nd["name"],
            "parent": int(nd["parent node index"]),
            "translation": _r(list(nd["default translation"]), 5),
            "rotation": _r(list(nd["default rotation"]), 5),
        }
        for i, nd in enumerate(n["nodes"])
    ]
    markers = {}
    for mk in n["markers"]:
        markers[mk["name"]] = [
            {
                "permutation": int(inst["permutation index"]),
                "node": int(inst["node index"]),
                "translation": _r(list(inst["translation"]), 5),
                "rotation": _r(list(inst["rotation"]), 5),
            }
            for inst in mk["instances"]
        ]
    geoms = []
    total_verts = 0
    total_tris = 0
    for gi, g in enumerate(n["geometries"]):
        nv = sum(int(p["vertex count"]) for p in g["parts"])
        nt = sum(int(p["triangle count"]) for p in g["parts"])
        total_verts += nv
        total_tris += nt
        geoms.append({"geometry": gi, "parts": len(g["parts"]), "vertices": nv, "triangles": nt})
    return {
        "index": tag.index,
        "class": tag.raw_cls,
        "path": tag.path,
        "node_count": len(nodes),
        "nodes": nodes,
        "markers": markers,
        "geometry_count": len(geoms),
        "total_vertices": total_verts,
        "total_triangles": total_tris,
        "geometries": geoms,
        "shaders": [_dep(s["shader"]) for s in n["shaders"]],
    }


def _export_fp_antr(tag) -> dict | None:
    if tag is None:
        return None
    n = tag.node
    sound_refs = [_dep(s["sound"]) for s in n["sound references"]]
    anims = []
    for ai, a in enumerate(n["animations"]):
        sidx = int(a["sound"])
        anims.append({
            "index": ai,
            "name": a["name"],
            "type": str(a["type"]),
            "frames": int(a["frame count"]),
            "seconds": _r(int(a["frame count"]) / TICKS_PER_SECOND, 4),
            "key_frame": int(a["key frame index"]),
            "sound_index": sidx,
            "sound_frame": int(a["sound frame index"]),
            "sound": sound_refs[sidx] if 0 <= sidx < len(sound_refs) else None,
        })
    slot_map = {}
    fp_list = n["first person weapons"]
    if fp_list:
        raw_slots = [int(x["animation"]) for x in fp_list[0]["animations"]]
        for label, slot in WFP_SLOTS:
            if slot < len(raw_slots):
                ai = raw_slots[slot]
                entry = anims[ai] if 0 <= ai < len(anims) else None
                slot_map[label] = {
                    "slot": slot,
                    "anim_index": ai,
                    "frames": entry["frames"] if entry else 0,
                    "key_frame": entry["key_frame"] if entry else 0,
                    "sound": entry["sound"] if entry else None,
                }
    return {
        "index": tag.index,
        "path": tag.path,
        "animation_count": len(anims),
        "sound_references": sound_refs,
        "fp_slots": slot_map,
        "animations": anims,
    }


def _export_cyborg_tp_antr(m: pc_map.PCMap) -> dict | None:
    tag = _find_tag(m, "antr", r"characters\cyborg\cyborg")
    if tag is None:
        return None
    n = tag.node
    all_anims = n["animations"]
    matches = []
    for u in n["units"]:
        for wcls in u["weapons"]:
            for wt in wcls["weapon types"]:
                if (wt["label"] or "").lower() == "ft":
                    anim_entries = []
                    for slot, ref in enumerate(wt["animations"]):
                        ai = int(ref["animation"])
                        if 0 <= ai < len(all_anims):
                            anim_entries.append({
                                "slot": slot,
                                "anim_index": ai,
                                "name": all_anims[ai]["name"],
                                "frames": int(all_anims[ai]["frame count"]),
                            })
                    matches.append({
                        "unit_seat": u["label"],
                        "weapon_class": wcls["name"],
                        "weapon_type": wt["label"],
                        "hand_marker": wcls["hand marker"],
                        "grip_marker": wcls["grip marker"],
                        "animations": anim_entries,
                    })
    return {"index": tag.index, "path": tag.path, "ft_bindings": matches}


def _export_pphy(tag) -> dict | None:
    if tag is None:
        return None
    n = tag.node
    flags = int(n["flags"])
    mass = float(n["mass scale"])
    air_friction = float(n["air friction"])
    air_grav = float(n["air gravity scale"])
    no_grav = bool((flags >> 5) & 1)
    drag_k = air_friction / (mass + AIR_MASS_OVER_R3) if (mass + AIR_MASS_OVER_R3) > 0.0 else 0.0
    return {
        "index": tag.index,
        "path": tag.path,
        "flags": flags,
        "flag_names": _decode_bits(flags, PPHY_FLAG_NAMES),
        "mass_scale": _r(mass),
        "density_g_per_ml": _r(float(n["density"])),
        "air_friction": _r(air_friction),
        "water_friction": _r(float(n["water friction"])),
        "surface_friction": _r(float(n["surface friction"])),
        "elasticity": _r(float(n["elasticity"])),
        "air_gravity_scale": _r(air_grav),
        "water_gravity_scale": _r(float(n["water gravity scale"])),
        "derived_drag_k": _r(drag_k),
        "derived_grav_wu_s2": 0.0 if no_grav else _r(-GLOBAL_GRAVITY * air_grav),
    }


def _sprite_half_px(bitm_tag, seq_index: int) -> float:
    if bitm_tag is None:
        return 16.0
    bn = bitm_tag.node
    bds = bn["bitmap data"]
    seqs = bn["bitmap group sequence"]
    if not seqs:
        return float(bds[0]["width"]) * 0.5 if bds else 16.0
    seq = seqs[max(0, min(seq_index, len(seqs) - 1))]
    sprites = seq["sprites"]
    if sprites:
        extents = []
        for sp in sprites:
            bi = int(sp["bitmap index"])
            if 0 <= bi < len(bds):
                w = abs(float(sp["right"]) - float(sp["left"])) * float(bds[bi]["width"])
                h = abs(float(sp["bottom"]) - float(sp["top"])) * float(bds[bi]["height"])
                extents.append(max(w, h))
        if extents:
            return (sum(extents) / len(extents)) * 0.5
    return float(bds[0]["width"]) * 0.5 if bds else 16.0


def _export_pctl(tag) -> dict | None:
    if tag is None:
        return None
    n = tag.node
    types_out = []
    for pt in n["particle types"]:
        tflags = int(pt["flags"])
        radius = float(pt["radius"])
        ks = [float(c["k"]) for c in pt["physics constants"]]
        jet_v_wu_s = (ks[0] / TICKS_PER_SECOND) if ks else 0.0
        tstates = []
        rmult0 = 1.0
        scale_m0 = 1.0
        for idx, ts in enumerate(pt["states"]):
            if idx == 0:
                rmult0 = float(ts["radius multiplier"])
                scale_m0 = float(ts["scale multiplier"])
            tstates.append({
                "name": ts["name"],
                "duration_bounds": _r(list(ts["duration bounds"]), 4),
                "transition_bounds": _r(list(ts["transition time bounds"]), 4),
                "scale_multiplier": _r(float(ts["scale multiplier"]), 4),
                "anim_rate_multiplier": _r(float(ts["animation rate multiplier"]), 4),
                "rot_rate_multiplier": _r(float(ts["rotation rate multiplier"]), 4),
                "color_multiplier_argb": _r(list(ts["color multiplier"]), 4),
                "radius_multiplier": _r(float(ts["radius multiplier"]), 4),
                "min_particle_count": _r(float(ts["minimum particle count"]), 4),
                "creation_rate_per_s": _r(float(ts["particle creation rate"]), 4),
                "creation_physics": str(ts["particle creation physics"]),
                "update_physics": str(ts["particle update physics"]),
            })

        pstates = []
        t0_lo = 0.0
        t0_hi = 0.0
        for ps in pt["particle states"]:
            dur = [float(x) for x in ps["duration bounds"]]
            trans = [float(x) for x in ps["transition time bounds"]]
            t1_lo = t0_lo + dur[0]
            t1_hi = t0_hi + dur[1]
            bitm_dep = ps["bitmaps"]
            half_px = _sprite_half_px(bitm_dep.tag if bitm_dep else None, int(ps["sequence index"]))
            sc = [float(x) for x in ps["scale"]]
            world_half_wu = [sc[0] * half_px * scale_m0, sc[1] * half_px * scale_m0]
            pphy_dep = ps["point physics"]
            r_phys = radius * rmult0 * float(ps["radius multiplier"])
            drag_s = 0.0
            if pphy_dep and pphy_dep.tag:
                pn = pphy_dep.tag.node
                drag_k = float(pn["air friction"]) / (float(pn["mass scale"]) + AIR_MASS_OVER_R3)
                drag_s = drag_k / r_phys if r_phys > 1e-6 else 0.0
            pstates.append({
                "name": ps["name"],
                "t0_bounds": _r([t0_lo, t0_hi], 4),
                "t1_bounds": _r([t1_lo, t1_hi], 4),
                "duration_bounds": _r(dur, 4),
                "transition_bounds": _r(trans, 4),
                "bitmap": _dep(bitm_dep),
                "sequence_index": int(ps["sequence index"]),
                "scale": _r(sc, 6),
                "sprite_half_px": _r(half_px, 3),
                "world_half_size_wu": _r(world_half_wu, 4),
                "animation_rate": _r(list(ps["animation rate"]), 4),
                "rotation_rate_rad_s": _r(list(ps["rotation rate"]), 4),
                "color_1_argb": _r(list(ps["color 1"]), 4),
                "color_2_argb": _r(list(ps["color 2"]), 4),
                "radius_multiplier": _r(float(ps["radius multiplier"]), 4),
                "physics_radius_wu": _r(r_phys, 4),
                "derived_drag_per_s": _r(drag_s, 4),
                "point_physics": _dep(pphy_dep),
                "blend": str(ps["framebuffer blend function"]),
                "shader_flags": int(ps["shader flags"]),
            })
            t0_lo = t1_lo + trans[0]
            t0_hi = t1_hi + trans[1]

        types_out.append({
            "name": pt["name"],
            "flags": tflags,
            "flag_names": _decode_bits(tflags, PCTL_TYPE_FLAG_NAMES),
            "first_person_only": bool((tflags >> 17) & 1),
            "third_person_only": bool((tflags >> 16) & 1),
            "dies_on_ground": bool((tflags >> 6) & 1),
            "initial_particle_count": int(pt["initial particle count"]),
            "render_mode": str(pt["complex sprite render mode"]),
            "radius_wu": _r(radius, 4),
            "creation_physics": str(pt["particle creation physics"]),
            "physics_constants": _r(ks, 4),
            "derived_jet_speed_wu_s": _r(jet_v_wu_s, 4),
            "total_life_bounds_s": _r([t0_lo, t0_hi], 4),
            "type_states": tstates,
            "particle_states": pstates,
        })
    return {
        "index": tag.index,
        "path": tag.path,
        "point_physics": _dep(n["point physics"]),
        "system_update_physics": str(n["system update physics"]),
        "particle_types": types_out,
    }


def _export_effe(tag) -> dict | None:
    if tag is None:
        return None
    n = tag.node
    locs = [loc["marker name"] for loc in n["locations"]]
    events = []
    for ei, ev in enumerate(n["events"]):
        parts = []
        for pt in ev["parts"]:
            parts.append({
                "type": _dep(pt["type"]),
                "location_index": int(pt["location"]),
                "location_name": locs[int(pt["location"])] if 0 <= int(pt["location"]) < len(locs) else "",
                "flags": int(pt["flags"]),
                "velocity_bounds": _r(list(pt["velocity bounds"]), 4),
                "radius_modifier_bounds": _r(list(pt["radius modifier bounds"]), 4),
            })
        particles = []
        for pa in ev["particles"]:
            pdep = pa["particle type"]
            pinfo = None
            if pdep and pdep.tag:
                pn = pdep.tag.node
                pinfo = {
                    "index": pdep.tag.index,
                    "path": pdep.tag.path,
                    "bitmap": _dep(pn["bitmap"]),
                    "physics": _dep(pn["physics"]),
                    "lifespan": _r(list(pn["lifespan"]), 4),
                    "fade_in": _r(float(pn["fade in time"]), 4),
                    "fade_out": _r(float(pn["fade out time"]), 4),
                    "blend": str(pn["framebuffer blend function"]),
                    "flags": int(pn["flags"]),
                }
            loc_i = int(pa["location"])
            particles.append({
                "particle": pinfo,
                "location_index": loc_i,
                "location_name": locs[loc_i] if 0 <= loc_i < len(locs) else "",
                "distribution": str(pa["distribution function"]),
                "count": [int(x) for x in pa["count"]],
                "velocity": _r(list(pa["velocity"]), 4),
                "radius": _r(list(pa["radius"]), 4),
                "angular_velocity": _r(list(pa["angular velocity"]), 4),
                "tint_lower_argb": _r(list(pa["tint lower bound"]), 4),
                "tint_upper_argb": _r(list(pa["tint upper bound"]), 4),
            })
        events.append({
            "event_index": ei,
            "skip_fraction": _r(float(ev["skip fraction"]), 4),
            "delay_bounds": _r(list(ev["delay bounds"]), 4),
            "duration_bounds": _r(list(ev["duration bounds"]), 4),
            "parts": parts,
            "particles": particles,
        })
    return {
        "index": tag.index,
        "path": tag.path,
        "flags": int(n["flags"]),
        "loop_start_event": int(n["loop start event"]),
        "loop_stop_event": int(n["loop stop event"]),
        "locations": locs,
        "events": events,
    }


def _export_snd(m: pc_map.PCMap, tag) -> dict | None:
    if tag is None:
        return None
    n = tag.node
    prs = n["pitch ranges"]
    perm_count = 0
    total_bytes = 0
    formats = set()
    for pr in prs:
        for perm in pr["permutations"]:
            perm_count += 1
            formats.add(str(perm["format"]))
            try:
                total_bytes += len(m.sound_bytes(perm))
            except Exception:
                pass
    return {
        "index": tag.index,
        "path": tag.path,
        "sound_class": str(n["sound class"]),
        "sample_rate": str(n["sample rate"]),
        "channel_count": str(n["channel count"]),
        "format": str(n["format"]),
        "permutation_formats": sorted(formats),
        "permutation_count": perm_count,
        "total_sample_bytes": total_bytes,
        "min_distance": _r(float(n["minimum distance"]), 3),
        "max_distance": _r(float(n["maximum distance"]), 3),
        "random_pitch_bounds": _r(list(n["random pitch bounds"]), 4),
        "random_gain_modifier": _r(float(n["random gain modifier"]), 4) if "random gain modifier" in n.f else 0.0,
    }


def _export_lsnd(m: pc_map.PCMap, tag) -> dict | None:
    if tag is None:
        return None
    n = tag.node
    tracks = []
    for tr in n["tracks"]:
        tracks.append({
            "flags": int(tr["flags"]),
            "gain": _r(float(tr["gain"]), 4),
            "fade_in_s": _r(float(tr["fade in duration"]), 4),
            "fade_out_s": _r(float(tr["fade out duration"]), 4),
            "start": _export_snd(m, tr["start"].tag) if tr["start"] else None,
            "loop": _export_snd(m, tr["loop"].tag) if tr["loop"] else None,
            "end": _export_snd(m, tr["end"].tag) if tr["end"] else None,
        })
    return {
        "index": tag.index,
        "path": tag.path,
        "flags": int(n["flags"]),
        "max_distance": _r(float(n["maximum distance"]), 3),
        "tracks": tracks,
    }


def _export_jpt(tag) -> dict | None:
    if tag is None:
        return None
    n = tag.node
    mat_mods = {}
    for mat in MATERIAL_NAMES:
        if mat in n:
            val = float(n[mat])
            if abs(val - 1.0) > 1e-4:
                mat_mods[mat] = _r(val, 4)
    return {
        "index": tag.index,
        "path": tag.path,
        "radius": _r(list(n["radius"]), 4),
        "cutoff_scale": _r(float(n["cutoff scale"]), 4),
        "flags": int(n["flags"]),
        "duration_s": _r(float(n["duration"]), 4),
        "fade_function": str(n["fade function"]),
        "side_effect": str(n["damage side effect"]),
        "category": str(n["damage category"]),
        "damage_flags": int(n["damage flags"]),
        "aoe_core_radius": _r(float(n["damage aoe core radius"]), 4),
        "damage_lower_bound": _r(float(n["damage lower bound"]), 4),
        "damage_upper_bound": _r(list(n["damage upper bound"]), 4),
        "vehicle_passthrough_penalty": _r(float(n["damage vehicle passthrough penalty"]), 4),
        "active_camo_damage": _r(float(n["damage active camouflage damage"]), 4),
        "stun": _r(float(n["damage stun"]), 4),
        "maximum_stun": _r(float(n["damage maximum stun"]), 4),
        "stun_time_s": _r(float(n["damage stun time"]), 4),
        "instantaneous_acceleration": _r(list(n["damage instantaneous acceleration"]), 4),
        "sound": _dep(n["sound"]),
        "non_unit_material_modifiers": mat_mods,
    }


def _export_proj(tag) -> dict | None:
    if tag is None:
        return None
    n = tag.node
    v0 = float(n["initial velocity"])
    vf = float(n["final velocity"])
    mrs = n["projectile material response"]
    grouped = {}
    for idx, mr in enumerate(mrs):
        mat_name = MATERIAL_NAMES[idx] if idx < len(MATERIAL_NAMES) else f"mat_{idx}"
        key = (
            str(mr["default response"]),
            mr["default effect"].path if mr["default effect"] else None,
            str(mr["potential response"]),
            round(float(mr["potential skip fraction"]), 4),
            tuple(round(float(x), 4) for x in mr["potential between"]),
            round(float(mr["parallel friction"]), 4),
            round(float(mr["perpendicular friction"]), 4),
            mr["potential effect"].path if mr["potential effect"] else None,
            mr["detonation effect"].path if mr["detonation effect"] else None,
        )
        grouped.setdefault(key, []).append({"index": idx, "material": mat_name})
    response_groups = [
        {
            "materials": mats,
            "default_response": k[0],
            "default_effect": k[1],
            "potential_response": k[2],
            "potential_skip_fraction": k[3],
            "potential_angle_bounds_rad": list(k[4]),
            "parallel_friction": k[5],
            "perpendicular_friction": k[6],
            "potential_effect": k[7],
            "detonation_effect": k[8],
        }
        for k, mats in grouped.items()
    ]
    return {
        "index": tag.index,
        "path": tag.path,
        "projectile_flags": int(n["projectile flags"]),
        "detonation_timer_starts": str(n["detonation timer starts"]),
        "impact_noise": str(n["impact noise"]),
        "detonation_noise": str(n["detonation noise"]),
        "collision_radius_wu": _r(float(n["collision radius"]), 4),
        "danger_radius_wu": _r(float(n["danger radius"]), 4),
        "ai_perception_radius_wu": _r(float(n["ai perception radius"]), 4),
        "arming_time_s": _r(float(n["arming time"]), 4),
        "timer_bounds_s": _r(list(n["timer"]), 4),
        "initial_velocity_wu_tick": _r(v0, 6),
        "initial_velocity_wu_s": _r(v0 * TICKS_PER_SECOND, 4),
        "final_velocity_wu_tick": _r(vf, 6),
        "minimum_velocity_wu_tick": _r(float(n["minimum velocity"]), 6),
        "maximum_range_wu": _r(float(n["maximum range"]), 4),
        "air_gravity_scale": _r(float(n["air gravity scale"]), 4),
        "water_gravity_scale": _r(float(n["water gravity scale"]), 4),
        "detonation_effect": _dep(n["effect"]),
        "impact_damage": _dep(n["impact damage"]),
        "attached_detonation_damage": _dep(n["attached detonation damage"]),
        "material_response_count": len(mrs),
        "material_response_groups": response_groups,
    }


def _export_wphi(m: pc_map.PCMap, tag) -> dict | None:
    if tag is None:
        return None
    n = tag.node
    child_dep = n["child hud"]
    crosshairs = []
    for ch in n["crosshairs"]:
        crosshairs.append({
            "type": str(ch["crosshair type"]),
            "bitmap": _dep(ch["crosshair bitmap"]),
            "overlays": [
                {
                    "anchor_offset": list(ov["anchor offset"]),
                    "sequence_index": int(ov["sequence index"]),
                    "default_color_bgra": list(ov["default color"]),
                    "flashing_color_bgra": list(ov["flashing color"]),
                    "flags": int(ov["flags"]),
                }
                for ov in ch["crosshair overlays"]
            ],
        })
    meters = []
    for mt in n["meter elements"]:
        meters.append({
            "state": str(mt["state attached to"]),
            "anchor_offset": list(mt["anchor offset"]),
            "bitmap": _dep(mt["meter bitmap"]),
            "color_min_bgra": list(mt["color at meter minimum"]),
            "color_max_bgra": list(mt["color at meter maximum"]),
            "flash_color_bgra": list(mt["flash color"]),
        })
    numbers = []
    for nb in n["number elements"]:
        numbers.append({
            "state": str(nb["state attached to"]),
            "anchor_offset": list(nb["anchor offset"]),
            "max_digits": int(nb["maximum number of digits"]),
            "default_color_bgra": list(nb["default color"]),
        })
    return {
        "index": tag.index,
        "path": tag.path,
        "child_hud": _dep(child_dep),
        "flags": int(n["flags"]),
        "total_ammo_cutoff": int(n["total ammo cutoff"]),
        "loaded_ammo_cutoff": int(n["loaded ammo cutoff"]),
        "heat_cutoff": int(n["heat cutoff"]),
        "age_cutoff": int(n["age cutoff"]),
        "anchor": str(n["anchor"]),
        "crosshairs": crosshairs,
        "meters": meters,
        "numbers": numbers,
        "messaging_icon_sequence": int(n["messaging information sequence index"]),
        "messaging_width_offset": int(n["messaging information width offset"]),
        "child_hud_spec": _export_wphi(m, child_dep.tag) if child_dep and child_dep.tag else None,
    }


def _export_ligh(tag) -> dict | None:
    if tag is None:
        return None
    n = tag.node
    return {
        "index": tag.index,
        "path": tag.path,
        "flags": int(n["flags"]),
        "radius_wu": _r(float(n["radius"]), 4),
        "radius_modifier": _r(list(n["radius modifer"]), 4),
        "cos_falloff": _r(float(n["cos falloff angle"]), 4),
        "cos_cutoff": _r(float(n["cos cutoff angle"]), 4),
        "color_lower_argb": _r(list(n["color lower bound"]), 4),
        "color_upper_argb": _r(list(n["color upper bound"]), 4),
        "effect_intensity": _r(float(n["intensity"]), 4),
        "effect_color_rgb": _r(list(n["color"]), 4),
        "effect_duration_s": _r(float(n["duration"]), 4),
        "falloff_function": str(n["falloff function"]),
        "lens_flare": _dep(n["lens flare"]),
    }


def _export_deca(tag) -> dict | None:
    if tag is None:
        return None
    n = tag.node
    return {
        "index": tag.index,
        "path": tag.path,
        "flags": int(n["flags"]),
        "type": str(n["type"]),
        "layer": str(n["layer"]),
        "radius_bounds_wu": _r(list(n["radius"]), 4),
        "intensity_bounds": _r(list(n["intensity"]), 4),
        "lifetime_bounds_s": _r(list(n["lifetime"]), 4),
        "decay_time_bounds_s": _r(list(n["decay time"]), 4),
        "blend": str(n["framebuffer blend function"]),
        "bitmap": _dep(n["map"]),
    }


def _export_schi(tag) -> dict | None:
    if tag is None:
        return None
    n = tag.node
    maps = []
    for mp in n["maps"]:
        maps.append({
            "map": _dep(mp["map"]),
            "color_function": str(mp["color function"]),
            "alpha_function": str(mp["alpha function"]),
            "u_animation_source": str(mp["u animation source"]),
            "u_animation_scale": _r(float(mp["u animation scale"]), 4),
            "v_animation_source": str(mp["v animation source"]),
            "v_animation_scale": _r(float(mp["v animation scale"]), 4),
            "map_u_scale": _r(float(mp["map u scale"]), 4),
            "map_v_scale": _r(float(mp["map v scale"]), 4),
        })
    return {
        "index": tag.index,
        "path": tag.path,
        "numeric_counter_limit": int(n["numeric counter limit"]),
        "blend": str(n["framebuffer blend function"]),
        "extra_flags": int(n["extra flags"]),
        "maps": maps,
    }


def _export_bitm(tag) -> dict | None:
    if tag is None:
        return None
    n = tag.node
    return {
        "index": tag.index,
        "path": tag.path,
        "type": str(n["type"]),
        "sub_bitmaps": [
            {
                "width": int(b["width"]),
                "height": int(b["height"]),
                "format": str(b["format"]),
                "mipmaps": int(b["mipmap count"]),
                "external": bool(int(b["flags"]) & pc_map.BITM_EXTERNAL_FLAG),
            }
            for b in n["bitmap data"]
        ],
        "sequences": [
            {
                "index": si,
                "first_bitmap": int(s["first bitmap index"]),
                "bitmap_count": int(s["bitmap count"]),
                "sprite_count": len(s["sprites"]),
            }
            for si, s in enumerate(n["bitmap group sequence"])
        ],
    }


def _audit_all_pc_maps(maps_dir: Path) -> dict:
    out = {}
    for map_name in pc_map.PC_MP_MAPS:
        p = maps_dir / f"{map_name}.map"
        if not p.is_file():
            out[map_name] = {"present": False}
            continue
        mm = pc_map.load_pc_map(map_name, maps_dir)
        try:
            weap = _find_tag(mm, "weap", WEAP_PATH)
            proj = _find_tag(mm, "proj", PROJ_PATH)
            eqip = _find_tag(mm, "eqip", AMMO_EQIP_PATH)
            scnr = mm.find("scnr")[0].node
            spawns = []
            for eq in scnr["netgame equipment"]:
                ic = eq["item collection"]
                if ic and "flame" in ic.path.lower():
                    spawns.append({
                        "item_collection": ic.path,
                        "position": _r(list(eq["position"]), 4),
                        "facing_rad": _r(float(eq["facing"]), 4),
                        "spawn_time_s": int(eq["spawn time"]),
                        "type_0": str(eq["type 0"]),
                        "type_1": str(eq["type 1"]),
                        "type_2": str(eq["type 2"]),
                        "type_3": str(eq["type 3"]),
                    })
            out[map_name] = {
                "present": True,
                "weap_index": weap.index if weap else None,
                "proj_index": proj.index if proj else None,
                "ammo_eqip_index": eqip.index if eqip else None,
                "netgame_spawn_count": len(spawns),
                "netgame_spawns": spawns,
            }
        finally:
            mm.close()
    return out


def export_flamethrower_spec(map_name: str, maps_dir: Path, audit_all_maps: bool = True) -> dict:
    m = pc_map.load_pc_map(map_name, maps_dir)
    try:
        weap_tag = _find_tag(m, "weap", WEAP_PATH)
        if weap_tag is None:
            raise KeyError(f"{map_name}: missing weap tag {WEAP_PATH}")
        wn = weap_tag.node
        mag = wn["magazines"][0]
        trig = wn["triggers"][0]
        fe = trig["firing effects"][0]
        ammo_obj = mag["magazine objects"][0] if mag["magazine objects"] else None
        eqip_tag = _find_tag(m, "eqip", AMMO_EQIP_PATH)
        eqip_n = eqip_tag.node if eqip_tag else None

        attachments = [
            {
                "type": _dep(a["type"]),
                "marker": a["marker"],
                "primary_scale": str(a["primary scale"]),
                "secondary_scale": str(a["secondary scale"]),
                "change_color": str(a["change color"]),
            }
            for a in wn["attachments"]
        ]
        functions = [
            {
                "index": i,
                "usage": f["usage"],
                "scale_by": str(f["scale function by"]),
                "bounds": _r(list(f["bounds"]), 4),
                "flags": int(f["flags"]),
            }
            for i, f in enumerate(wn["functions"])
        ]

        fp_mod2 = wn["first person model"].tag if wn["first person model"] else None
        tp_mod2 = wn["model"].tag if wn["model"] else None
        fp_antr = wn["first person animations"].tag if wn["first person animations"] else None
        ammo_mod2 = eqip_n["model"].tag if (eqip_n and eqip_n["model"]) else None

        pctl_specs = {Path(p).name: _export_pctl(_find_tag(m, "pctl", p)) for p in PCTL_PATHS}
        pphy_specs = {Path(p).name: _export_pphy(_find_tag(m, "pphy", p)) for p in PPHY_PATHS}
        effe_specs = {Path(p).name: _export_effe(_find_tag(m, "effe", p)) for p in EFFE_PATHS}
        lsnd_specs = {Path(p).name: _export_lsnd(m, _find_tag(m, "lsnd", p)) for p in LSND_PATHS}
        jpt_specs = {Path(p).name: _export_jpt(_find_tag(m, "jpt!", p)) for p in JPT_PATHS}
        bitm_specs = {Path(p).name: _export_bitm(_find_tag(m, "bitm", p)) for p in BITM_PATHS}
        schi_specs = {Path(p).name: _export_schi(_find_tag(m, "schi", p)) for p in SCHI_PATHS}

        all_ft_snds = []
        for t in m.tags:
            if t.cls == "snd!" and ("flamethrower" in t.path.lower() or "flame_impact" in t.path.lower()):
                all_ft_snds.append(_export_snd(m, t))

        spec = {
            "source_map": m.name,
            "source_build": m.build,
            "cache_version": m.version,
            "weapon": {
                "index": weap_tag.index,
                "path": weap_tag.path,
                "label": wn["label"],
                "flags": int(wn["flags"]),
                "item_flags": int(wn["item flags"]),
                "pickup_text_index": int(wn["pickup text index"]),
                "hud_message_value_scale": int(wn["hud message value scale"]),
                "bounding_radius_wu": _r(float(wn["bounding radius"]), 4),
                "autoaim_angle_rad": _r(float(wn["autoaim angle"]), 6),
                "autoaim_range_wu": _r(float(wn["autoaim range"]), 4),
                "magnetism_angle_rad": _r(float(wn["magnetism angle"]), 6),
                "magnetism_range_wu": _r(float(wn["magnetism range"]), 4),
                "deviation_angle_rad": _r(float(wn["deviation angle"]), 6),
                "zoom_levels": int(wn["zoom levels"]),
                "weapon_inputs": {
                    "a_in": str(wn["weapon a in"]),
                    "b_in": str(wn["weapon b in"]),
                    "c_in": str(wn["weapon c in"]),
                    "d_in": str(wn["weapon d in"]),
                },
                "heat": {
                    "recovery_threshold": _r(float(wn["heat recovery threshold"]), 4),
                    "overheated_threshold": _r(float(wn["overheated threshold"]), 4),
                    "detonation_threshold": _r(float(wn["heat detonation threshold"]), 4),
                    "loss_rate_per_s": _r(float(wn["heat loss rate"]), 4),
                    "illumination": _r(float(wn["heat illumination"]), 4),
                    "overheated_effect": _dep(wn["overheated"]),
                },
                "magazine": {
                    "flags": int(mag["flags"]),
                    "rounds_recharged": int(mag["rounds recharged"]),
                    "rounds_total_initial": int(mag["rounds total initial"]),
                    "rounds_reserved_maximum": int(mag["rounds reserved maximum"]),
                    "rounds_loaded_maximum": int(mag["rounds loaded maximum"]),
                    "rounds_reloaded": int(mag["rounds reloaded"]),
                    "reload_time_s": _r(float(mag["reload time"]), 4),
                    "chamber_time_s": _r(float(mag["chamber time"]), 4),
                    "ammo_equipment": _dep(ammo_obj["equipment"]) if ammo_obj else None,
                    "ammo_pickup_rounds": int(ammo_obj["rounds"]) if ammo_obj else 0,
                },
                "trigger": {
                    "flags": int(trig["flags"]),
                    "rof_bounds_per_s": _r(list(trig["maximum rate of fire"]), 4),
                    "rounds_per_shot": int(trig["rounds per shot"]),
                    "projectiles_per_shot": int(trig["projectiles per shot"]),
                    "min_rounds_loaded": int(trig["minimum rounds loaded"]),
                    "firing_noise": str(trig["firing noise"]),
                    "error_bounds": _r(list(trig["error"]), 4),
                    "error_angle_rad": _r(list(trig["error angle"]), 6),
                    "error_angle_deg": _r([math.degrees(x) for x in trig["error angle"]], 3),
                    "heat_per_round": _r(float(trig["heat generated per round"]), 5),
                    "age_per_round": _r(float(trig["age generated per round"]), 5),
                    "seconds_to_overheat_est": _r(
                        float(wn["overheated threshold"])
                        / max(
                            1e-6,
                            float(trig["maximum rate of fire"][0])
                            * float(trig["heat generated per round"])
                            - float(wn["heat loss rate"]),
                        ),
                        3,
                    ),
                    "projectile": _dep(trig["projectile"]),
                    "firing_effect": _dep(fe["firing effect"]),
                    "empty_effect": _dep(fe["empty effect"]),
                    "firing_damage": _dep(fe["firing damage"]),
                },
                "pickup_sound": _dep(wn["pickup sound"]),
                "collision_sound": _dep(wn["collision sound"]),
                "melee_damage": _dep(wn["player melee damage"]),
                "melee_response": _dep(wn["player melee response"]),
                "attachments": attachments,
                "functions": functions,
            },
            "models": {
                "tp_mod2": _export_mod2(tp_mod2),
                "fp_mod2": _export_mod2(fp_mod2),
                "ammo_mod2": _export_mod2(ammo_mod2),
            },
            "animations": {
                "fp_antr": _export_fp_antr(fp_antr),
                "cyborg_tp_antr": _export_cyborg_tp_antr(m),
            },
            "ammo_equipment": {
                "index": eqip_tag.index,
                "path": eqip_tag.path,
                "bounding_radius_wu": _r(float(eqip_n["bounding radius"]), 4),
                "rounds_granted": int(ammo_obj["rounds"]) if ammo_obj else 0,
                "model": _dep(eqip_n["model"]),
                "collision_model": _dep(eqip_n["collision model"]),
                "pickup_sound": _dep(eqip_n["pickup sound"]),
            } if eqip_tag else None,
            "projectile": _export_proj(_find_tag(m, "proj", PROJ_PATH)),
            "particle_systems": pctl_specs,
            "point_physics": pphy_specs,
            "effects": effe_specs,
            "looping_sounds": lsnd_specs,
            "sounds": all_ft_snds,
            "damage_effects": jpt_specs,
            "hud": _export_wphi(m, _find_tag(m, "wphi", WPHI_PATH)),
            "burning_light": _export_ligh(_find_tag(m, "ligh", LIGH_BURN_PATH)),
            "char_decal": _export_deca(_find_tag(m, "deca", DECA_CHAR_PATH)),
            "shaders_chicago": schi_specs,
            "bitmaps": bitm_specs,
            "opence_viewmodel_fov": {
                "cyborg_mp_fov_deg": 70.0,
                "adjusted_4x3_half_tan": _r(math.tan(math.radians(35.0)) * 0.85, 6),
                "adjusted_4x3_hfov_deg": _r(math.degrees(2.0 * math.atan(math.tan(math.radians(35.0)) * 0.85)), 3),
                "adjusted_4x3_focal_px": _r(320.0 / (math.tan(math.radians(35.0)) * 0.85), 3),
            },
        }
    finally:
        m.close()

    if audit_all_maps:
        spec["pc_maps_audit"] = _audit_all_pc_maps(maps_dir)
    return spec


def verify_spec(spec: dict) -> list[str]:
    """Validate exported PC retail flamethrower numbers against expected bounds."""
    errors = []
    w = spec["weapon"]
    mag = w["magazine"]
    trig = w["trigger"]
    heat = w["heat"]
    proj = spec["projectile"]

    if mag["rounds_total_initial"] != 300:
        errors.append(f"expected rounds_total_initial=300, got {mag['rounds_total_initial']}")
    if mag["rounds_loaded_maximum"] != 100:
        errors.append(f"expected rounds_loaded_maximum=100, got {mag['rounds_loaded_maximum']}")
    if mag["rounds_reserved_maximum"] != 600:
        errors.append(f"expected rounds_reserved_maximum=600, got {mag['rounds_reserved_maximum']}")
    if abs(mag["reload_time_s"] - 3.4) > 0.05:
        errors.append(f"expected reload_time_s~3.4, got {mag['reload_time_s']}")
    if abs(trig["rof_bounds_per_s"][0] - 12.0) > 0.01:
        errors.append(f"expected ROF=12.0, got {trig['rof_bounds_per_s']}")
    if trig["rounds_per_shot"] != 2 or trig["projectiles_per_shot"] != 2:
        errors.append(f"expected 2 rounds/2 proj per shot, got {trig['rounds_per_shot']}/{trig['projectiles_per_shot']}")
    if abs(trig["heat_per_round"] - 0.072) > 0.002:
        errors.append(f"expected heat_per_round~0.072, got {trig['heat_per_round']}")
    if abs(heat["recovery_threshold"] - 0.3) > 0.01 or abs(heat["loss_rate_per_s"] - 0.44) > 0.01:
        errors.append(f"unexpected heat thresholds: {heat}")
    if proj is None or abs(proj["initial_velocity_wu_s"] - 3.6) > 0.05 or abs(proj["maximum_range_wu"] - 16.0) > 0.1:
        errors.append(f"unexpected projectile spec: {proj}")
    for name in ("defoliant", "defoliant2", "fp_defoliant2", "fp_defoliant3"):
        if spec["particle_systems"].get(name) is None:
            errors.append(f"missing pctl {name}")
    for name in ("flame thrower jet", "flame thrower pilot", "defoliant", "flamethrower_overheated", "burning"):
        if spec["effects"].get(name) is None:
            errors.append(f"missing effe {name}")
    for name in ("fire_ft", "light_ft"):
        if spec["looping_sounds"].get(name) is None:
            errors.append(f"missing lsnd {name}")
    for name in ("impact damage", "explosion", "burning", "melee", "melee_response", "trigger"):
        if spec["damage_effects"].get(name) is None:
            errors.append(f"missing jpt! {name}")
    if spec["ammo_equipment"] is None or spec["ammo_equipment"]["rounds_granted"] != 100:
        errors.append(f"unexpected ammo_equipment: {spec['ammo_equipment']}")
    if spec["hud"] is None or spec["hud"]["total_ammo_cutoff"] != 100:
        errors.append(f"unexpected hud wphi: {spec['hud']}")
    return errors


def print_summary(spec: dict) -> None:
    w = spec["weapon"]
    mag = w["magazine"]
    trig = w["trigger"]
    heat = w["heat"]
    proj = spec["projectile"]
    fp_m = spec["models"]["fp_mod2"]
    tp_m = spec["models"]["tp_mod2"]
    fp_a = spec["animations"]["fp_antr"]
    print(f"Flamethrower spec from {spec['source_map']}.map (v{spec['cache_version']}, {spec['source_build']}):")
    print(f"  weap[{w['index']}] label={w['label']!r} mag={mag['rounds_total_initial']}/{mag['rounds_loaded_maximum']} "
          f"(max_res={mag['rounds_reserved_maximum']}, reload={mag['reload_time_s']}s, ammo_eqip={mag['ammo_pickup_rounds']})")
    print(f"  trigger: rof={trig['rof_bounds_per_s']} rps={trig['rounds_per_shot']} pps={trig['projectiles_per_shot']} "
          f"heat/shot={trig['heat_per_round']} err={trig['error_angle_deg']} deg")
    print(f"  heat: recovery={heat['recovery_threshold']} overheat={heat['overheated_threshold']} "
          f"loss={heat['loss_rate_per_s']}/s est_overheat={trig['seconds_to_overheat_est']}s")
    print(f"  proj[{proj['index']}]: v0={proj['initial_velocity_wu_tick']} wu/tick ({proj['initial_velocity_wu_s']} wu/s) "
          f"max_range={proj['maximum_range_wu']} wu r={proj['collision_radius_wu']} wu timer={proj['timer_bounds_s']}s "
          f"responses={proj['material_response_count']}")
    print(f"  models: FP {fp_m['total_vertices']}v/{fp_m['total_triangles']}t ({len(fp_m['markers'])} markers), "
          f"TP {tp_m['total_vertices']}v/{tp_m['total_triangles']}t ({len(tp_m['markers'])} markers), "
          f"FP antr {fp_a['animation_count']} anims")
    print("  pctl:")
    for name, p in spec["particle_systems"].items():
        pt = p["particle_types"][0]
        ts = pt["type_states"][0]
        side = "FP" if pt["first_person_only"] else ("TP" if pt["third_person_only"] else "BOTH")
        print(f"    {name:14s} [{p['index']:4d}] {side:4s} rate={ts['creation_rate_per_s']:4.1f}/s "
              f"jet={pt['derived_jet_speed_wu_s']:5.2f} wu/s states={len(pt['particle_states'])} "
              f"life={pt['total_life_bounds_s']}s die_gnd={pt['dies_on_ground']}")
    print("  jpt!:")
    for name, j in spec["damage_effects"].items():
        print(f"    {name:15s} [{j['index']:4d}] min={j['damage_lower_bound']:4.1f} bounds={j['damage_upper_bound']} "
              f"r={j['radius']} dur={j['duration_s']}s cat={j['category']}")
    if "pc_maps_audit" in spec:
        present = [f"{k}({v['netgame_spawn_count']})" for k, v in spec["pc_maps_audit"].items() if v.get("present")]
        print(f"  PC maps spawns: {', '.join(present)}")


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--map", default="dangercanyon", help="PC retail map stem (default: dangercanyon)")
    ap.add_argument("--pc-dir", default=None, help="Directory with PC *.map, bitmaps.map, sounds.map (defaults to HALO_PC_DIR)")
    ap.add_argument("--out", default=str(ROOT / "assets_build" / "pc_specs" / "flamethrower.json"), help="Output JSON path")
    ap.add_argument("--no-all-maps", action="store_true", help="Skip auditing netgame spawns across all 6 PC maps")
    ap.add_argument("--verify", action="store_true", help="Fail with non-zero exit if any retail invariant fails")
    args = ap.parse_args(argv)

    maps_dir = pc_map.resolve_pc_maps_dir(args.pc_dir)
    if maps_dir is None:
        print("pc_flamethrower: PC maps not found (configure HALO_PC_DIR in config/config.local or pass --pc-dir)", file=sys.stderr)
        return 1

    spec = export_flamethrower_spec(args.map, maps_dir, audit_all_maps=not args.no_all_maps)
    errors = verify_spec(spec)
    out_path = Path(args.out)
    out_path.parent.mkdir(parents=True, exist_ok=True)
    out_path.write_text(json.dumps(spec, indent=2) + "\n", encoding="utf-8")
    print_summary(spec)
    print(f"  wrote {out_path} ({out_path.stat().st_size:,} B)")
    if errors:
        for e in errors:
            print(f"VERIFY ERROR: {e}", file=sys.stderr)
        return 2 if args.verify else 0
    print("  verify: OK (all PC retail flamethrower invariants passed)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
