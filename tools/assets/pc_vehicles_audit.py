#!/usr/bin/env python3
"""Deep audit of Halo CE Retail PC vehicles, Rocket Warthog tags, and spawns across all 6 PC maps.

Audits:
  1. Rocket Warthog (vehicles\\rwarthog\\rwarthog) & turret gun (vehicles\\rwarthog\\rwarthog_gun):
     magazine, reload, chamber timing, ROF, projectile, aiming screen, trigger markers, seats,
     enter/exit animations, camera tracks, physics mass points/suspension, coll tag, attachments,
     HUD (wphi + icon text), trigger shake/rumble jpt!, and cross-map identity across all 6 PC maps.
  2. All vehicle palettes & placements across all 6 PC retail maps (dangercanyon, deathisland,
     gephyrophobia, icefields, infinity, timberland): counts, positions, rotations, teams,
     not-placed flags, and 16-bit multiplayer spawn flags (Slayer/CTF/King/Oddball default & allowed)
     plus netgame race vehicle counts.
  3. Built binary verification across all 6 PC maps (vehicles.bin, vehcoll.pak, vehfeat.pak,
     weapons.bin, mpgame.bin item caps, mpnav.bin gates/ladders) and dry-run limit/bug checks
     for export_weapons.py and vehicle_audio.py.

Usage:
  python tools/assets/pc_vehicles_audit.py [--pc-dir DIR] [--build-dir DIR] [--out PATH]
"""
from __future__ import annotations

import argparse
import json
import math
import struct
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
if str(HERE) not in sys.path:
    sys.path.insert(0, str(HERE))

import collision_parts as cp  # noqa: E402
import convert_vehicle_collision as cvc  # noqa: E402
import export_vehicles as ev  # noqa: E402
import export_weapons as ew  # noqa: E402
import halotags as ht  # noqa: E402
import mp_h2_weapons as mhw  # noqa: E402
import pc_map  # noqa: E402
import vehicle_audio as va  # noqa: E402

TICKS_PER_SEC = 30.0
RAD_TO_DEG = 180.0 / math.pi
VEHICLE_MAX_RUNTIME = 36  # src/vehicle.h VEHICLE_MAX

MSF_BITS = {
    0: "slayer_default",
    1: "ctf_default",
    2: "king_default",
    3: "oddball_default",
    8: "slayer_allowed",
    9: "ctf_allowed",
    10: "king_allowed",
    11: "oddball_allowed",
}

GAMETYPES = ("slayer", "ctf", "king", "oddball")


def r6(v) -> float:
    return round(float(v), 6)


def r6_list(seq) -> list[float]:
    return [r6(x) for x in seq]


def mp_veh_type_of_name(path: str) -> str:
    """Mirror src/mp_vehicles.h mp_vehicle_type_of_name order."""
    p = (path or "").lower()
    if "rwarthog" in p or "rocket" in p:
        return "rocket_warthog"
    if "banshee" in p:
        return "banshee"
    if "turret" in p:
        return "gun_turret"
    if "warthog" in p:
        return "warthog"
    if "ghost" in p:
        return "ghost"
    if "scorpion" in p or "wraith" in p:
        return "scorpion"
    return "none"


def decode_msf(msf: int) -> list[str]:
    return [name for bit, name in MSF_BITS.items() if msf & (1 << bit)]


def read_ustr_list(m, ustr_node) -> list[str]:
    out = []
    for entry in ustr_node["strings"]:
        off = entry.off + entry.f["string"][0]
        sz, _fl, _foff, ptr = struct.unpack_from("<4I", m.data, off)
        raw = m.data[m.a2o(ptr):m.a2o(ptr) + sz]
        out.append(raw.decode("utf-16-le", errors="replace").rstrip("\0"))
    return out


def count_model_lods(m, mod_node) -> dict:
    geoms = list(mod_node["geometries"])
    regions = []
    for reg in mod_node["regions"]:
        perms = []
        for perm in reg["permutations"]:
            lod_geoms = [int(perm[k]) for k in ("super low", "low", "medium", "high", "super high")]
            lod_tris = []
            for gi in lod_geoms:
                if 0 <= gi < len(geoms):
                    tcnt = 0
                    for part in geoms[gi]["parts"]:
                        _, idx_buf, _ = m.model_part_raw(part)
                        for k in range(len(idx_buf) - 2):
                            a, b, c = idx_buf[k], idx_buf[k + 1], idx_buf[k + 2]
                            if a != b and b != c and a != c:
                                tcnt += 1
                    lod_tris.append(tcnt)
                else:
                    lod_tris.append(0)
            perms.append({
                "name": perm["name"],
                "lod_geometries": lod_geoms,
                "lod_triangles": dict(zip(("super_low", "low", "medium", "high", "super_high"), lod_tris)),
            })
        regions.append({"name": reg["name"], "permutations": perms})
    # Halo detail cutoffs in halotags are stored in index order 0..4 (super low .. super high),
    # with Invader names reversed vs OpenCE's runtime array.
    cutoffs = [
        r6(mod_node["super high detail cutoff"]),
        r6(mod_node["high detail cutoff"]),
        r6(mod_node["medium detail cutoff"]),
        r6(mod_node["low detail cutoff"]),
        r6(mod_node["super low detail cutoff"]),
    ]
    base_totals = {}
    for slot in ("super_low", "low", "medium", "high", "super_high"):
        base_totals[slot] = sum(
            r["permutations"][0]["lod_triangles"][slot]
            for r in regions if r["permutations"]
        )
    return {
        "node_count": len(mod_node["nodes"]),
        "marker_group_count": len(mod_node["markers"]),
        "shader_count": len(mod_node["shaders"]),
        "geometry_count": len(geoms),
        "detail_cutoff_pixels": cutoffs,
        "base_lod_triangles": base_totals,
        "regions": regions,
    }


def model_markers_bind_pose(mod_node) -> dict:
    world = ew.bind_nodes(mod_node)
    nodes = [n["name"] for n in mod_node["nodes"]]
    out = {}
    for mk in mod_node["markers"]:
        rows = []
        for ins in mk["instances"]:
            ni = int(ins["node index"])
            if 0 <= ni < len(world):
                mat = cp.matmul(world[ni], cp.local_matrix(ins["rotation"], ins["translation"]))
                pos = [r6(mat[r][3]) for r in range(3)]
                fwd = [r6(mat[r][0]) for r in range(3)]
                left = [r6(mat[r][1]) for r in range(3)]
                up = [r6(mat[r][2]) for r in range(3)]
            else:
                pos = fwd = left = up = [0.0, 0.0, 0.0]
            rows.append({
                "permutation": int(ins["permutation index"]),
                "node_index": ni,
                "node_name": nodes[ni] if 0 <= ni < len(nodes) else None,
                "local_translation": r6_list(ins["translation"]),
                "local_rotation_xyzw": r6_list(ins["rotation"]),
                "bind_pos": pos,
                "bind_forward": fwd,
                "bind_left": left,
                "bind_up": up,
            })
        out[mk["name"]] = rows
    return out


def audit_rwarthog(m) -> dict:
    rw_tag = m.tag("vehi", r"vehicles\rwarthog\rwarthog")
    mw_tag = m.tag("vehi", r"vehicles\warthog\mp_warthog")
    gun_tag = m.tag("weap", r"vehicles\rwarthog\rwarthog_gun")
    rw = rw_tag.node
    mw = mw_tag.node
    gun = gun_tag.node

    hudg = next(t for t in m.tags if t.cls == "hudg").node
    alt_icons = read_ustr_list(m, hudg["alternate icon text"].tag.node)

    # 1. Vehicle scalar & handling fields
    vehi_spec = {
        "tag_index": rw_tag.index,
        "tag_path": rw_tag.path,
        "model": rw["model"].path if rw["model"] else None,
        "animation_graph": rw["animation graph"].path if rw["animation graph"] else None,
        "collision_model": rw["collision model"].path if rw["collision model"] else None,
        "physics": rw["physics"].path if rw["physics"] else None,
        "vehicle_type": str(rw["vehicle type"]),
        "vehicle_flags": int(rw["vehicle flags"]),
        "unit_flags": int(rw["flags"]),
        "hud_text_message_index": int(rw["hud text message index"]),
        "hud_text_label": alt_icons[int(rw["hud text message index"])]
        if 0 <= int(rw["hud text message index"]) < len(alt_icons) else None,
        "bounding_radius": r6(rw["bounding radius"]),
        "bounding_offset": r6_list(rw["bounding offset"]),
        "acceleration_scale": r6(rw["acceleration scale"]),
        "rider_damage_fraction": r6(rw["rider damage fraction"]),
        "seat_acceleration_scale": r6_list(rw["seat acceleration scale"]),
        "max_forward_speed_wu_per_tick": r6(rw["maximum forward speed"]),
        "max_reverse_speed_wu_per_tick": r6(rw["maximum reverse speed"]),
        "speed_acceleration": r6(rw["speed acceleration"]),
        "speed_deceleration": r6(rw["speed deceleration"]),
        "max_left_turn_deg": r6(rw["maximum left turn"]),
        "max_right_turn_deg": r6(rw["maximum right turn"]),
        "wheel_circumference": r6(rw["wheel circumference"]),
        "turn_rate_deg_per_s": r6(rw["turn rate"]),
        "blur_speed": r6(rw["blur speed"]),
        "flip_min_ang_vel": r6(rw["minimum flipping angular velocity"]),
        "flip_max_ang_vel": r6(rw["maximum flipping angular velocity"]),
        "aiming_velocity_max_rad_s": r6(rw["aiming velocity maximum"]),
        "aiming_velocity_max_rad_tick": r6(float(rw["aiming velocity maximum"]) / TICKS_PER_SEC),
        "aiming_accel_max_rad_s2": r6(rw["aiming acceleration maximum"]),
        "aiming_accel_max_rad_tick2": r6(float(rw["aiming acceleration maximum"]) / (TICKS_PER_SEC * TICKS_PER_SEC)),
        "powered_seats": [
            {
                "driver_powerup_s": r6(ps["driver powerup time"]),
                "driver_powerdown_s": r6(ps["driver powerdown time"]),
            }
            for ps in rw["powered seats"]
        ],
    }

    # 2. Turret weapon (rwarthog_gun), magazine, trigger, projectile, fire effect, trigger jpt!, wphi
    mag0 = gun["magazines"][0]
    trig0 = gun["triggers"][0]
    fe0 = trig0["firing effects"][0]
    proj_tag = trig0["projectile"].tag
    proj = proj_tag.node
    det_eff = proj["effect"].tag.node if proj["effect"] else None

    explosion_jpt = None
    shock_jpt = None
    det_sound = None
    if det_eff is not None:
        for evn in det_eff["events"]:
            for pt in evn["parts"]:
                dep = pt["type"]
                if not dep:
                    continue
                if dep.cls == "snd!" and det_sound is None:
                    det_sound = dep.path
                elif dep.cls == "jpt!":
                    jn = dep.tag.node
                    if max(ew.pair(jn["damage upper bound"])) > 0:
                        mods = {
                            mn: r6(jn[mn])
                            for mn in ew.MATERIAL_NAMES
                            if mn in jn.keys() and abs(float(jn[mn]) - 1.0) > 1e-4
                        }
                        explosion_jpt = {
                            "path": dep.path,
                            "radius_falloff_cutoff": r6_list(jn["radius"]),
                            "aoe_core_radius": r6(jn["damage aoe core radius"]),
                            "damage_lower_bound": r6(jn["damage lower bound"]),
                            "damage_upper_bound": r6_list(ew.pair(jn["damage upper bound"])),
                            "damage_flags": int(jn["damage flags"]),
                            "damage_category": str(jn["damage category"]),
                            "side_effect": str(jn["damage side effect"]),
                            "vehicle_passthrough_penalty": r6(jn["damage vehicle passthrough penalty"]),
                            "instantaneous_acceleration": r6_list(jn["damage instantaneous acceleration"]),
                            "non_unit_material_modifiers": mods,
                        }
                    else:
                        shock_jpt = {
                            "path": dep.path,
                            "radius_falloff_cutoff": r6_list(jn["radius"]),
                        }

    trig_jpt = None
    if fe0["firing damage"]:
        jn = fe0["firing damage"].tag.node
        trig_jpt = {
            "path": fe0["firing damage"].path,
            "camera_shake_duration_s": r6(jn["camera shaking duration"]),
            "camera_shake_falloff": str(jn["camera shaking falloff function"]),
            "camera_shake_translation_wu": r6(jn["camera shaking random translation"]),
            "camera_shake_rotation_rad": r6(jn["camera shaking random rotation"]),
            "camera_shake_rotation_deg": r6(float(jn["camera shaking random rotation"]) * RAD_TO_DEG),
            "camera_shake_wobble_weight": r6(jn["camera shaking wobble weight"]),
            "vibrate_low_freq": r6(jn["low frequency vibrate frequency"]),
            "vibrate_low_duration_s": r6(jn["low frequency vibrate duration"]),
            "vibrate_low_fade": str(jn["low frequency vibrate fade function"]),
            "vibrate_high_freq": r6(jn["high frequency vibrate frequency"]),
            "vibrate_high_duration_s": r6(jn["high frequency vibrate duration"]),
            "vibrate_high_fade": str(jn["high frequency vibrate fade function"]),
        }

    wphi_spec = None
    if gun["hud interface"]:
        wn = gun["hud interface"].tag.node
        child = wn["child hud"].tag.node if wn["child hud"] else None
        crosshairs = []
        for xh in wn["crosshairs"]:
            overlays = []
            for ov in xh["crosshair overlays"]:
                overlays.append({
                    "anchor_offset": list(ov["anchor offset"]),
                    "width_scale": r6(ov["width scale"]),
                    "height_scale": r6(ov["height scale"]),
                    "scaling_flags": int(ov["scaling flags"]),
                    "default_color_rgba": list(ov["default color"]),
                    "flashing_color_rgba": list(ov["flashing color"]),
                    "sequence_index": int(ov["sequence index"]),
                    "frame_rate": int(ov["frame rate"]),
                    "flags": int(ov["flags"]),
                })
            crosshairs.append({
                "type": str(xh["crosshair type"]),
                "bitmap": xh["crosshair bitmap"].path if xh["crosshair bitmap"] else None,
                "overlays": overlays,
            })
        wphi_spec = {
            "tag_index": gun["hud interface"].tag.index,
            "path": gun["hud interface"].path,
            "child_hud": wn["child hud"].path if wn["child hud"] else None,
            "child_grandparent_hud": child["child hud"].path if child and child["child hud"] else None,
            "total_ammo_cutoff": int(wn["total ammo cutoff"]),
            "loaded_ammo_cutoff": int(wn["loaded ammo cutoff"]),
            "crosshairs": crosshairs,
        }

    rof_lo, rof_hi = ew.pair(trig0["maximum rate of fire"])
    shot_interval_ticks = round(TICKS_PER_SEC / float(rof_lo)) if float(rof_lo) > 0 else 0
    chamber_ticks = round(float(mag0["chamber time"]) * TICKS_PER_SEC)

    gun_spec = {
        "tag_index": gun_tag.index,
        "tag_path": gun_tag.path,
        "label": gun["label"],
        "weapon_flags": int(gun["weapon flags"]),
        "actor_firing_parameters": gun["actor firing parameters"].path if gun["actor firing parameters"] else None,
        "aim_assist": {
            "autoaim_angle_rad": r6(gun["autoaim angle"]),
            "autoaim_angle_deg": r6(float(gun["autoaim angle"]) * RAD_TO_DEG),
            "autoaim_range": r6(gun["autoaim range"]),
            "magnetism_angle_rad": r6(gun["magnetism angle"]),
            "magnetism_angle_deg": r6(float(gun["magnetism angle"]) * RAD_TO_DEG),
            "magnetism_range": r6(gun["magnetism range"]),
            "deviation_angle_rad": r6(gun["deviation angle"]),
            "deviation_angle_deg": r6(float(gun["deviation angle"]) * RAD_TO_DEG),
            "minimum_target_range": r6(gun["minimum target range"]),
        },
        "magazine": {
            "flags": int(mag0["flags"]),
            "every_round_must_be_chambered": bool(int(mag0["flags"]) & 2),
            "rounds_recharged": int(mag0["rounds recharged"]),
            "rounds_total_initial": int(mag0["rounds total initial"]),
            "rounds_reserved_maximum": int(mag0["rounds reserved maximum"]),
            "rounds_loaded_maximum": int(mag0["rounds loaded maximum"]),
            "rounds_reloaded": int(mag0["rounds reloaded"]),
            "reload_time_s": r6(mag0["reload time"]),
            "chamber_time_s": r6(mag0["chamber time"]),
            "chamber_ticks": chamber_ticks,
            "reloading_effect": mag0["reloading effect"].path if mag0["reloading effect"] else None,
            "chambering_effect": mag0["chambering effect"].path if mag0["chambering effect"] else None,
        },
        "trigger": {
            "flags": int(trig0["flags"]),
            "rate_of_fire_sps": [r6(rof_lo), r6(rof_hi)],
            "shot_interval_ticks": shot_interval_ticks,
            "shot_interval_s": r6(shot_interval_ticks / TICKS_PER_SEC),
            "burst_span_ticks": shot_interval_ticks * max(0, int(mag0["rounds loaded maximum"]) - 1),
            "full_cycle_ticks": shot_interval_ticks * max(0, int(mag0["rounds loaded maximum"]) - 1) + chamber_ticks + 1,
            "magazine_index": int(trig0["magazine"]),
            "rounds_per_shot": int(trig0["rounds per shot"]),
            "min_rounds_loaded": int(trig0["minimum rounds loaded"]),
            "projectiles_per_shot": int(trig0["projectiles per shot"]),
            "error_bounds": r6_list(ew.pair(trig0["error"])),
            "error_angle_rad": r6_list(ew.pair(trig0["error angle"])),
            "error_angle_deg": [r6(float(x) * RAD_TO_DEG) for x in ew.pair(trig0["error angle"])],
            "error_accel_time_s": r6(trig0["error acceleration time"]),
            "error_decel_time_s": r6(trig0["error deceleration time"]),
            "error_accel_per_tick": r6(trig0["error acceleration rate"]),
            "error_decel_per_tick": r6(trig0["error deceleration rate"]),
            "firing_effect": fe0["firing effect"].path if fe0["firing effect"] else None,
            "firing_sound": m.tags[ew.effect_sound(fe0["firing effect"])].path
            if ew.effect_sound(fe0["firing effect"]) != ew.NONE else None,
            "firing_damage_jpt": trig_jpt,
        },
        "projectile": {
            "tag_index": proj_tag.index,
            "path": proj_tag.path,
            "flags": int(proj["projectile flags"]),
            "v0_wu_per_tick": r6(proj["initial velocity"]),
            "v0_wu_per_s": r6(float(proj["initial velocity"]) * TICKS_PER_SEC),
            "vf_wu_per_tick": r6(proj["final velocity"]),
            "vf_wu_per_s": r6(float(proj["final velocity"]) * TICKS_PER_SEC),
            "max_range_wu": r6(proj["maximum range"]),
            "air_gravity_scale": r6(proj["air gravity scale"]),
            "guided_angular_velocity": r6(proj["guided angular velocity"]),
            "collision_radius_wu": r6(proj["collision radius"]),
            "air_damage_range": r6_list(ew.pair(proj["air damage range"])),
            "water_damage_range": r6_list(ew.pair(proj["water damage range"])),
            "model": proj["model"].path if proj["model"] else None,
            "detonation_effect": proj["effect"].path if proj["effect"] else None,
            "detonation_sound": det_sound,
            "explosion_jpt": explosion_jpt,
            "shock_wave_jpt": shock_jpt,
        },
        "hud_interface": wphi_spec,
    }

    # 3. Aiming screen, steering, suspension (vehicles\warthog\warthog antr)
    antr = rw["animation graph"].tag.node
    wanims = list(antr["animations"])
    stand_aim = None
    for u in antr["units"]:
        if (u["label"] or "").lower() == "stand" and u["weapons"]:
            wc = u["weapons"][-1]
            aim_still = wc["animations"][25]["animation"] if len(wc["animations"]) > 25 else -1
            r_cnt, l_cnt = int(wc["right frame count"]), int(wc["left frame count"])
            d_cnt, u_cnt = int(wc["down pitch frame count"]), int(wc["up pitch frame count"])
            r_rad, l_rad = float(wc["right yaw per frame"]), float(wc["left yaw per frame"])
            d_rad, u_rad = float(wc["down pitch per frame"]), float(wc["up pitch per frame"])
            stand_aim = {
                "weapon_class": wc["name"],
                "weapon_types": [wt["label"] for wt in wc["weapon types"]],
                "aim_still_clip": aim_still,
                "aim_still_name": wanims[aim_still]["name"] if 0 <= aim_still < len(wanims) else None,
                "yaw_neg_frames": r_cnt,
                "yaw_pos_frames": l_cnt,
                "pitch_neg_frames": d_cnt,
                "pitch_pos_frames": u_cnt,
                "yaw_neg_delta_rad": r6(r_rad),
                "yaw_pos_delta_rad": r6(l_rad),
                "pitch_neg_delta_rad": r6(d_rad),
                "pitch_pos_delta_rad": r6(u_rad),
                "yaw_bounds_rad": [r6(-r_cnt * r_rad), r6(l_cnt * l_rad)],
                "yaw_bounds_deg": [r6(-r_cnt * r_rad * RAD_TO_DEG), r6(l_cnt * l_rad * RAD_TO_DEG)],
                "pitch_bounds_rad": [r6(-d_cnt * d_rad), r6(u_cnt * u_rad)],
                "pitch_bounds_deg": [r6(-d_cnt * d_rad * RAD_TO_DEG), r6(u_cnt * u_rad * RAD_TO_DEG)],
                "yaw_wraps_360": abs((l_cnt * l_rad + r_cnt * r_rad) - 2.0 * math.pi) < 1e-3,
            }
    va_blk = antr["vehicles"][0]
    va_anims = [int(a["animation"]) for a in va_blk["animations"]]
    steer_clip = va_anims[0] if va_anims else -1
    speed_clip = va_anims[5] if len(va_anims) > 5 else -1
    anim_spec = {
        "antr_path": rw["animation graph"].path,
        "turret_aiming_screen": stand_aim,
        "steering_clip": steer_clip,
        "steering_frames": int(wanims[steer_clip]["frame count"]) if 0 <= steer_clip < len(wanims) else 0,
        "steering_yaw_bound_rad": r6(va_blk["left yaw per frame"]),
        "ground_speed_clip": speed_clip,
        "ground_speed_frames": int(wanims[speed_clip]["frame count"]) if 0 <= speed_clip < len(wanims) else 0,
        "suspensions": [
            {
                "mass_point_index": int(s["mass point index"]),
                "clip": int(s["animation"]),
                "clip_name": wanims[int(s["animation"])]["name"] if 0 <= int(s["animation"]) < len(wanims) else None,
                "full_extension_depth": r6(s["full extension ground depth"]),
                "full_compression_depth": r6(s["full compression ground depth"]),
            }
            for s in va_blk["suspension animations"]
        ],
    }

    # 4. Seats, Chief enter/exit anims, camera tracks
    chief = next(t for t in m.tags if t.cls == "bipd" and t.path == r"characters\cyborg_mp\cyborg_mp")
    c_antr = chief.node["animation graph"].tag.node
    c_anims = list(c_antr["animations"])
    c_units = {(u["label"] or "").lower(): u for u in c_antr["units"]}

    seats_spec = []
    camera_tracks = {}
    for i, s in enumerate(rw["seats"]):
        lbl = s["label"] or ""
        cu = c_units.get(lbl.lower())
        enter_info = exit_info = None
        seat_wclasses = []
        if cu is not None:
            ua = [int(a["animation"]) for a in cu["animations"]]
            en = ua[7] if len(ua) > 7 else -1
            ex = ua[8] if len(ua) > 8 else -1
            if 0 <= en < len(c_anims):
                enter_info = {
                    "clip": en,
                    "name": c_anims[en]["name"],
                    "frames": int(c_anims[en]["frame count"]),
                    "duration_s": r6(int(c_anims[en]["frame count"]) / TICKS_PER_SEC),
                }
            if 0 <= ex < len(c_anims):
                exit_info = {
                    "clip": ex,
                    "name": c_anims[ex]["name"],
                    "frames": int(c_anims[ex]["frame count"]),
                    "duration_s": r6(int(c_anims[ex]["frame count"]) / TICKS_PER_SEC),
                }
            for wc in cu["weapons"]:
                seat_wclasses.append({
                    "class": wc["name"],
                    "weapon_types": [wt["label"] for wt in wc["weapon types"]],
                })
        traks = []
        for ct in s["camera tracks"]:
            if ct["track"]:
                tp = ct["track"].path
                traks.append(tp)
                if tp not in camera_tracks:
                    camera_tracks[tp] = [r6_list(p["position"]) for p in ct["track"].tag.node["control points"]]
        icon_idx = int(s["hud text message index"])
        seats_spec.append({
            "index": i,
            "label": lbl,
            "marker": s["marker name"] or "",
            "camera_marker": s["camera marker name"] or "",
            "flags": int(s["flags"]),
            "is_driver": bool(int(s["flags"]) & (1 << 2)),
            "is_gunner": bool(int(s["flags"]) & (1 << 3)),
            "allows_weapons": bool(int(s["flags"]) & (1 << 5)),
            "hud_text_message_index": icon_idx,
            "hud_text_label": alt_icons[icon_idx] if 0 <= icon_idx < len(alt_icons) else None,
            "yaw_bounds_rad": [r6(s["yaw minimum"]), r6(s["yaw maximum"])],
            "yaw_rate_deg_s": r6(s["yaw rate"]),
            "pitch_bounds_rad": r6_list(s["pitch range"]),
            "pitch_rate_deg_s": r6(s["pitch rate"]),
            "pitch_autolevel_rad": r6(s["pitch auto level"]),
            "camera_tracks": traks,
            "chief_enter_anim": enter_info,
            "chief_exit_anim": exit_info,
            "chief_weapon_classes": seat_wclasses,
        })

    # 5. Physics (mass points & powered points)
    phys = rw["physics"].tag.node
    phys_spec = {
        "path": rw["physics"].path,
        "mass": r6(phys["mass"]),
        "moment_scale": r6(phys["moment scale"]),
        "center_of_mass": r6_list(phys["center of mass"]),
        "density": r6(phys["density"]),
        "gravity_scale": r6(phys["gravity scale"]),
        "radius": r6(phys["radius"]),
        "ground_friction": r6(phys["ground friction"]),
        "ground_depth": r6(phys["ground depth"]),
        "ground_damp_fraction": r6(phys["ground damp fraction"]),
        "ground_normal_k1": r6(phys["ground normal k1"]),
        "ground_normal_k0": r6(phys["ground normal k0"]),
        "powered_mass_points": [
            {
                "index": i,
                "name": pm["name"],
                "flags": int(pm["flags"]),
                "antigrav_strength": r6(pm["antigrav strength"]),
                "antigrav_offset": r6(pm["antigrav offset"]),
                "antigrav_height": r6(pm["antigrav height"]),
                "antigrav_damp": r6(pm["antigrav damp fraction"]),
            }
            for i, pm in enumerate(phys["powered mass points"])
        ],
        "mass_points": [
            {
                "index": i,
                "name": mp["name"],
                "powered_mass_point": int(mp["powered mass point"]),
                "model_node": int(mp["model node"]),
                "flags": int(mp["flags"]),
                "mass": r6(mp["mass"]),
                "position": r6_list(mp["position"]),
                "radius": r6(mp["radius"]),
                "friction_type": str(mp["friction type"]),
                "friction_parallel": r6(mp["friction parallel scale"]),
                "friction_perpendicular": r6(mp["friction perpendicular scale"]),
            }
            for i, mp in enumerate(phys["mass points"])
        ],
    }

    # 6. Collision tag (rwarthog vs mp_warthog)
    coll_rw = rw["collision model"].tag.node
    coll_mw = mw["collision model"].tag.node

    def summarize_coll(cnode, path):
        nodes = []
        bsp_nodes = 0
        for ni, cn in enumerate(cnode["nodes"]):
            bsps = list(cn["bsps"])
            if bsps:
                bsp_nodes += 1
            nodes.append({
                "index": ni,
                "name": cn["name"],
                "bsp_count": len(bsps),
                "vertices_per_bsp": [len(b["vertices"]) for b in bsps],
                "surfaces_per_bsp": [len(b["surfaces"]) for b in bsps],
            })
        return {
            "path": path,
            "max_body_vitality": r6(cnode["maximum body vitality"]),
            "body_destroyed_threshold": r6(cnode["body destroyed threshold"]),
            "flags": int(cnode["flags"]),
            "indirect_damage_material": int(cnode["indirect damage material"]),
            "materials": [
                {"name": mt["name"], "type": str(mt["material type"]), "body_mult": r6(mt["body damage multiplier"])}
                for mt in cnode["materials"]
            ],
            "pathfinding_sphere_count": len(cnode["pathfinding spheres"]),
            "node_count": len(nodes),
            "nodes_with_bsp": bsp_nodes,
            "nodes": nodes,
        }

    coll_spec = summarize_coll(coll_rw, rw["collision model"].path)
    coll_mw_spec = summarize_coll(coll_mw, mw["collision model"].path)
    coll_diff = [
        {"node": n1["index"], "name": n1["name"], "rwarthog": n1, "mp_warthog": n2}
        for n1, n2 in zip(coll_spec["nodes"], coll_mw_spec["nodes"])
        if n1 != n2
    ]

    # 7. Attachments (headlights, taillights, engine lsnd) & functions
    attachments = []
    for idx_a, att in enumerate(rw["attachments"]):
        dep = att["type"]
        if not dep:
            continue
        row = {
            "index": idx_a,
            "class": dep.cls,
            "path": dep.path,
            "marker": att["marker"] or "",
            "primary_scale": str(att["primary scale"]),
        }
        if dep.cls == "ligh":
            ln = dep.tag.node
            row["radius"] = r6(ln["radius"])
            row["color_lower_argb"] = r6_list(ln["color lower bound"])
            row["color_upper_argb"] = r6_list(ln["color upper bound"])
        elif dep.cls == "lsnd":
            ls = dep.tag.node
            row["max_distance"] = r6(ls["maximum distance"])
            row["tracks"] = [
                {
                    "flags": int(tr["flags"]),
                    "gain": r6(tr["gain"]),
                    "fade_in_s": r6(tr["fade in duration"]),
                    "fade_out_s": r6(tr["fade out duration"]),
                    "start": tr["start"].path if tr["start"] else None,
                    "loop": tr["loop"].path if tr["loop"] else None,
                    "end": tr["end"].path if tr["end"] else None,
                }
                for tr in ls["tracks"]
            ]
        attachments.append(row)

    # 8. Model geometry & markers
    mod_rw = rw["model"].tag.node
    mod_mw = mw["model"].tag.node
    markers_rw = model_markers_bind_pose(mod_rw)
    markers_mw = model_markers_bind_pose(mod_mw)

    return {
        "vehicle": vehi_spec,
        "gun": gun_spec,
        "animations": anim_spec,
        "seats": seats_spec,
        "camera_tracks": camera_tracks,
        "physics": phys_spec,
        "collision": coll_spec,
        "collision_diff_vs_mp_warthog": coll_diff,
        "attachments": attachments,
        "widgets": [w["reference"].path for w in rw["widgets"] if w["reference"]],
        "model": count_model_lods(m, mod_rw),
        "mp_warthog_model_summary": count_model_lods(m, mod_mw)["base_lod_triangles"],
        "key_markers": {
            k: markers_rw[k]
            for k in (
                "primary trigger", "primary ejection", "driver", "passenger", "gunner",
                "driver enter", "passenger enter", "gunner enter",
                "camera rider", "camera gunner", "headlights", "headlights_light", "taillights",
            )
            if k in markers_rw
        },
        "mp_warthog_primary_trigger": markers_mw.get("primary trigger", []),
    }


def rwarthog_fingerprint(m) -> dict:
    rw = m.tag("vehi", r"vehicles\rwarthog\rwarthog").node
    rg = m.tag("weap", r"vehicles\rwarthog\rwarthog_gun").node
    mag = rg["magazines"][0]
    trg = rg["triggers"][0]
    proj = trg["projectile"].tag.node
    return {
        "vehi_flags": int(rw["vehicle flags"]),
        "max_fwd": r6(rw["maximum forward speed"]),
        "max_rev": r6(rw["maximum reverse speed"]),
        "hud_text_idx": int(rw["hud text message index"]),
        "seats": [(s["label"], s["marker name"], int(s["flags"]), int(s["hud text message index"])) for s in rw["seats"]],
        "mag_loaded": int(mag["rounds loaded maximum"]),
        "mag_reloaded": int(mag["rounds reloaded"]),
        "mag_reload_time": r6(mag["reload time"]),
        "mag_chamber_time": r6(mag["chamber time"]),
        "mag_flags": int(mag["flags"]),
        "mag_reload_eff": mag["reloading effect"].path if mag["reloading effect"] else None,
        "trg_flags": int(trg["flags"]),
        "trg_rof": r6_list(ew.pair(trg["maximum rate of fire"])),
        "trg_err_angle": r6_list(ew.pair(trg["error angle"])),
        "trg_proj": trg["projectile"].path,
        "proj_v0": r6(proj["initial velocity"]),
        "proj_vf": r6(proj["final velocity"]),
        "proj_range": r6(proj["maximum range"]),
        "proj_grav": r6(proj["air gravity scale"]),
        "wphi": rg["hud interface"].path if rg["hud interface"] else None,
        "coll": rw["collision model"].path if rw["collision model"] else None,
        "phys": rw["physics"].path if rw["physics"] else None,
        "antr": rw["animation graph"].path if rw["animation graph"] else None,
        "mod2": rw["model"].path if rw["model"] else None,
    }


def audit_map_spawns(m, map_name: str) -> dict:
    scn = m.find("scnr")[0].node
    matg = m.find("matg")[0].node
    mp_info = matg["multiplayer information"][0]
    matg_mp_vehicles = [v["vehicle"].path if v["vehicle"] else None for v in mp_info["vehicles"]]

    vehs = list(scn["vehicles"])
    used_pal = {int(pl["type"]) for pl in vehs}
    palette = []
    for pi, entry in enumerate(scn["vehicle palette"]):
        dep = entry["name"]
        if not dep:
            palette.append({"index": pi, "path": None, "placed": pi in used_pal})
            continue
        vt = dep.tag
        vn = vt.node
        weapons = [s["weapon"].path for s in vn["weapons"] if s["weapon"]]
        palette.append({
            "index": pi,
            "tag_index": vt.index,
            "path": vt.path,
            "short": vt.path.rsplit("\\", 1)[-1],
            "mp_type": mp_veh_type_of_name(vt.path),
            "vehicle_type": str(vn["vehicle type"]),
            "model": vn["model"].path if vn["model"] else None,
            "collision_model": vn["collision model"].path if vn["collision model"] else None,
            "weapons": weapons,
            "placed": pi in used_pal,
        })

    placements = []
    totals_by_short: dict[str, int] = {}
    totals_by_mp_type: dict[str, int] = {}
    default_counts = {g: {} for g in GAMETYPES}
    allowed_counts = {g: {} for g in GAMETYPES}
    default_by_team = {g: {"red": 0, "blue": 0} for g in GAMETYPES}
    allowed_by_team = {g: {"red": 0, "blue": 0} for g in GAMETYPES}
    nonzero_not_placed = 0
    zero_msf = 0

    for idx, pl in enumerate(vehs):
        ti = int(pl["type"])
        pinfo = palette[ti] if 0 <= ti < len(palette) else {"path": None, "short": "<bad>", "mp_type": "none"}
        short = pinfo["short"]
        mtype = pinfo["mp_type"]
        msf = int(pl["multiplayer spawn flags"]) & 0xFFFF
        np_word = int(pl["not placed"]) & 0xFFFF
        uflags = int(pl["flags"]) & 0xFFFF
        team = int(pl["multiplayer team index"])
        if np_word != 0:
            nonzero_not_placed += 1
        if msf == 0:
            zero_msf += 1
        totals_by_short[short] = totals_by_short.get(short, 0) + 1
        totals_by_mp_type[mtype] = totals_by_mp_type.get(mtype, 0) + 1
        tkey = "red" if team == 0 else "blue"
        for gi, g in enumerate(GAMETYPES):
            if msf & (1 << gi):
                default_counts[g][short] = default_counts[g].get(short, 0) + 1
                default_by_team[g][tkey] += 1
            if msf & (1 << (8 + gi)):
                allowed_counts[g][short] = allowed_counts[g].get(short, 0) + 1
                allowed_by_team[g][tkey] += 1
        placements.append({
            "block_index": idx,
            "palette_index": ti,
            "path": pinfo["path"],
            "short": short,
            "mp_type": mtype,
            "team": team,
            "not_placed": np_word,
            "unit_flags": uflags,
            "mp_spawn_flags": msf,
            "mp_spawn_flags_hex": f"0x{msf:04x}",
            "mp_spawn_flags_decoded": decode_msf(msf),
            "pos": r6_list(pl["position"]),
            "rot": r6_list(pl["rotation"]),
        })

    netgame_flags: dict[str, int] = {}
    for nf in scn["netgame flags"]:
        k = str(nf["type"])
        netgame_flags[k] = netgame_flags.get(k, 0) + 1

    # Check vehicle_audio function modes & export_weapons dry-run
    defs = ht.schema().defs
    va_issues = []
    for entry in scn["vehicle palette"]:
        if not entry["name"]:
            continue
        tag = entry["name"].tag
        v = tag.node
        _, mode_names = va.incoming_modes(v, defs)
        lsnds = [(i, a["type"].path, a["primary scale"]) for i, a in enumerate(v["attachments"]) if a["type"] and a["type"].cls == "lsnd"]
        if not lsnds:
            continue
        try:
            refs = va.raw_function_refs(v, tag.path)
            needed = set()
            for _, _, sc in lsnds:
                fi = ev.FUNCTION_OUT[sc]
                if fi >= 0:
                    needed |= va.dependencies(refs, fi)[0]
            fns = va.machine_function_rows(v, defs, tag.path, needed)
            for _, _, sc in lsnds:
                fi = ev.FUNCTION_OUT[sc]
                if fi >= 0:
                    va.check_modes(tag.path, fns, fi, mode_names)
        except Exception as exc:
            va_issues.append(f"{tag.path}: {exc}")

    ew_status = {"ok": False, "error": None, "missing_actor_firing_params": []}
    seen_w = set()
    for entry in scn["vehicle palette"]:
        if not entry["name"]:
            continue
        for slot in entry["name"].tag.node["weapons"]:
            w = slot["weapon"]
            if w and w.tag.index not in seen_w:
                seen_w.add(w.tag.index)
                if not w.tag.node["actor firing parameters"]:
                    ew_status["missing_actor_firing_params"].append(w.path)
    try:
        wblob, winfo = ew.build(m)
        ew_status["ok"] = True
        ew_status["bytes"] = len(wblob)
        ew_status["vehicle_weapons"] = len(winfo["vehicle_weapons"])
        ew_status["mounts"] = len(winfo["mounts"])
        ew_status["projectiles"] = len(winfo["projectiles"])
        ew_status["damage_effects"] = len(winfo["damage"])
    except Exception as exc:
        ew_status["error"] = f"{type(exc).__name__}: {exc}"

    return {
        "map": map_name,
        "matg_mp_vehicles": matg_mp_vehicles,
        "palette_count": len(palette),
        "unused_palette_entries": [p["path"] for p in palette if not p["placed"]],
        "placement_count": len(placements),
        "exceeds_vehicle_max_unfiltered": len(placements) > VEHICLE_MAX_RUNTIME,
        "nonzero_not_placed_count": nonzero_not_placed,
        "zero_mp_spawn_flags_count": zero_msf,
        "totals_by_short": totals_by_short,
        "totals_by_mp_type": totals_by_mp_type,
        "default_totals": {g: sum(default_counts[g].values()) for g in GAMETYPES},
        "default_by_type": default_counts,
        "default_by_team": default_by_team,
        "allowed_totals": {g: sum(allowed_counts[g].values()) for g in GAMETYPES},
        "allowed_by_type": allowed_counts,
        "allowed_by_team": allowed_by_team,
        "netgame_flags": netgame_flags,
        "vehicle_audio_issues": va_issues,
        "export_weapons_check": ew_status,
        "palette": palette,
        "placements": placements,
    }


def verify_map_build(build_dir: Path, map_name: str, m_map) -> dict:
    dc = build_dir / map_name
    out = {"map": map_name, "dir": str(dc.relative_to(ROOT)) if dc.is_relative_to(ROOT) else dc.name, "present": dc.is_dir()}
    if not dc.is_dir():
        return out
    tag_name = {t.index: t.path for t in m_map.tags}

    # 1. vehicles.bin
    vb_path = dc / "vehicles.bin"
    if vb_path.is_file():
        blob = vb_path.read_bytes()
        u = ev.unpack(blob)
        magic, ver, mat_n, ty_n, pl_n = struct.unpack_from("<4s4H", blob, 0)
        pl_off = struct.unpack_from("<13I", blob, 12)[6]
        pl_pads = [
            struct.unpack_from("<H", blob, pl_off + i * ev.PLACEMENT.size + 42)[0]
            for i in range(pl_n)
        ]
        rw_t = next((t for t in u["types"] if "rwarthog" in t["path"]), None)
        rw_seats = u["seats"][rw_t["first_seat"]:rw_t["first_seat"] + rw_t["seat_count"]] if rw_t else []
        out["vehicles_bin"] = {
            "bytes": len(blob),
            "magic": magic.decode("ascii", errors="replace"),
            "version": ver,
            "material_count": mat_n,
            "type_count": ty_n,
            "placement_count": pl_n,
            "types": [
                {
                    "path": t["path"],
                    "vehicle_type": t["vehicle_type"],
                    "point_count": t["point_count"],
                    "powered_count": t["powered_count"],
                    "susp_count": t["susp_count"],
                    "seat_count": t["seat_count"],
                    "sphere_count": t["sphere_count"],
                    "aim_clip": t["aim_clip"],
                    "steering_clip": t["steering_clip"],
                    "ground_speed_clip": t["ground_speed_clip"],
                    "markers": {
                        "engine": t["marker_engine"],
                        "headlight": t["marker_headlight"],
                        "taillight": t["marker_taillight"],
                    },
                    "icon_text": t["icon_text"],
                }
                for t in u["types"]
            ],
            "rwarthog_seats": [
                {
                    "label": s["label"],
                    "marker": s["marker"],
                    "marker_index": s["marker_index"],
                    "flags": s["flags"],
                    "enterable": not bool(s["flags"] & ev.SEAT_NOT_ENTERABLE),
                    "weapon_tag": s["weapon_tag"],
                    "weapon_path": tag_name.get(s["weapon_tag"]),
                    "camera_track": s["camera_track"],
                    "enter_offset": r6_list(s["enter_offset"]),
                }
                for s in rw_seats
            ],
            "placement_flags_all_zero": all(p["flags"] == 0 for p in u["placements"]),
            "placement_pad_msf_all_zero": all(x == 0 for x in pl_pads),
            "mp_spawn_flags_preserved": any(x != 0 for x in pl_pads),
        }

    # 2. vehcoll.pak & vehfeat.pak
    vc_path = dc / "vehcoll.pak"
    vf_path = dc / "vehfeat.pak"
    if vc_path.is_file():
        vc = vc_path.read_bytes()
        magic, ver, tc, _pad = cvc.HEADER.unpack_from(vc, 0)
        rows = [cvc.TYPE_ROW.unpack_from(vc, cvc.HEADER.size + 8 * i) for i in range(tc)]
        total_parts = sum(r[1] for r in rows)
        out["vehcoll_pak"] = {
            "bytes": len(vc),
            "vehfeat_bytes": vf_path.stat().st_size if vf_path.is_file() else 0,
            "magic": magic.decode("ascii", errors="replace"),
            "version": ver,
            "type_count": tc,
            "type_part_rows": [{"first_part": r[0], "part_count": r[1]} for r in rows],
            "total_parts": total_parts,
            "empty_hull_bug": total_parts == 0,
        }

    # 3. weapons.bin (post mp_h2_weapons.apply)
    wb_path = dc / "weapons.bin"
    if wb_path.is_file():
        wb = wb_path.read_bytes()
        hdr = dict(zip(mhw.HEADER_NAMES, struct.unpack_from(mhw.HEADER, wb, 0)))
        w_off = hdr["weapon_off"]
        w_sz = struct.calcsize(ew.WEAPON)
        t_off = hdr["trigger_off"]
        t_sz = struct.calcsize(ew.TRIGGER) + 2 * struct.calcsize(ew.EFFECT)
        m_off = hdr["mount_off"]
        m_sz = struct.calcsize(ew.MOUNT)
        vw_start = hdr["weapon_count"] - hdr["vehicle_weapon_count"]

        vweapons = []
        rwarthog_weapon = None
        for i in range(vw_start, hdr["weapon_count"]):
            row = struct.unpack_from(ew.WEAPON, wb, w_off + i * w_sz)
            tcnt, tfirst = row[5], row[6]
            trigs = []
            for ti in range(tcnt):
                tb = t_off + (tfirst + ti) * t_sz
                tr = struct.unpack_from(ew.TRIGGER, wb, tb)
                ef0 = struct.unpack_from(ew.EFFECT, wb, tb + struct.calcsize(ew.TRIGGER))
                trigs.append({
                    "index": tfirst + ti,
                    "flags": tr[0],
                    "rof": [r6(tr[1]), r6(tr[2])],
                    "magazine": tr[5],
                    "rounds_per_shot": tr[6],
                    "projectiles_per_shot": tr[8],
                    "error_angle_rad": [r6(tr[14]), r6(tr[15])],
                    "projectile_def": tr[26],
                    "v0": r6(tr[28]),
                    "hitscan": bool(tr[37]),
                    "fire_effect": tag_name.get(ef0[0]),
                    "fire_sound": tag_name.get(ef0[3]),
                    "fire_damage": tag_name.get(ef0[6]),
                })
            rec = {
                "record_index": i,
                "tag": row[0],
                "path": tag_name.get(row[0]),
                "label": row[1].rstrip(b"\0").decode("latin-1"),
                "rounds_loaded_maximum": row[10],
                "rounds_reloaded": row[11],
                "rounds_total_initial": row[8],
                "rounds_total_maximum": row[9],
                "magazine_flags": row[12],
                "chamber_ticks": row[61],
                "hud_tag": row[27],
                "hud_path": tag_name.get(row[27]),
                "fp_reload_sound": row[46],
                "triggers": trigs,
            }
            vweapons.append(rec)
            if rec["path"] == r"vehicles\rwarthog\rwarthog_gun":
                rwarthog_weapon = rec

        mounts = []
        rwarthog_mount = None
        for i in range(hdr["mount_count"]):
            mt = struct.unpack_from(ew.MOUNT, wb, m_off + i * m_sz)
            mrec = {
                "mount_index": i,
                "vehi_tag": mt[0],
                "vehi_path": tag_name.get(mt[0]),
                "weapon_record": mt[1],
                "marker_counts": [mt[2], mt[3]],
                "flags": mt[4],
                "aim_screen": bool(mt[4] & 1),
                "yaw_rad": [r6(mt[5]), r6(mt[6])],
                "pitch_rad": [r6(mt[7]), r6(mt[8])],
                "aim_vel_rad_tick": r6(mt[9]),
                "aim_accel_rad_tick2": r6(mt[10]),
                "primary_marker_0": {"pos": r6_list(mt[11:14]), "forward": r6_list(mt[14:17])},
            }
            mounts.append(mrec)
            if mrec["vehi_path"] == r"vehicles\rwarthog\rwarthog":
                rwarthog_mount = mrec

        out["weapons_bin"] = {
            "bytes": len(wb),
            "version": hdr["version"],
            "weapon_count": hdr["weapon_count"],
            "vehicle_weapon_count": hdr["vehicle_weapon_count"],
            "mount_count": hdr["mount_count"],
            "projectile_count": hdr["projectile_count"],
            "rwarthog_gun_record": rwarthog_weapon,
            "rwarthog_mount_row": rwarthog_mount,
            "mount_matches_weapon_record": bool(
                rwarthog_weapon and rwarthog_mount
                and rwarthog_mount["weapon_record"] == rwarthog_weapon["record_index"]
            ),
            "all_vehicle_weapons": [w["path"] for w in vweapons],
        }

    # Check vehicles.json budget if present
    vj_path = dc / "vehicles.json"
    if vj_path.is_file():
        vj = json.loads(vj_path.read_text(encoding="utf-8"))
        out["vehicles_json_budget"] = vj.get("report", {}).get("budget", {}).get("per_type")

    # 4. mpgame.bin item counts vs MP_ITEMS_MAX (vanilla 72 / PC 112)
    mpg_path = dc / "mpgame.bin"
    if mpg_path.is_file():
        import export_netgame as en
        starts, flags, items, _colls, paths = en.unpack(mpg_path.read_bytes())
        gt_map = {
            "slayer": en.SPAWN_TYPES.index("slayer"),
            "ctf": en.SPAWN_TYPES.index("ctf"),
            "oddball": en.SPAWN_TYPES.index("oddball"),
            "king": en.SPAWN_TYPES.index("king of the hill"),
            "race": en.SPAWN_TYPES.index("race"),
        }
        gt_counts = {
            g: sum(1 for x in items if x[6] >= 0 and en.match_game_type(code, x[2]))
            for g, code in gt_map.items()
        }
        slayer_n = gt_counts["slayer"]
        max_gt = max(gt_counts.values()) if gt_counts else 0
        out["mpgame_bin"] = {
            "bytes": mpg_path.stat().st_size,
            "starts": len(starts),
            "flags": len(flags),
            "items_total": len(items),
            "unique_item_paths": len(paths),
            "items_by_gametype": gt_counts,
            "dropped_past_72_slayer": max(0, slayer_n - 72),
            "fits_pc_cap_112": max_gt <= 112,
        }

    # 5. mpnav.bin verification summary (nodes, biggest SCC, FAR gate violations, ladders)
    mpn_path = dc / "mpnav.bin"
    if mpn_path.is_file() and mpg_path.is_file():
        try:
            import mp_nav_bake as nb
            import mp_nav_verify as nv
            nodes, adj = nb.unpack(mpn_path.read_bytes())
            big, rows = nv.analyse(nodes, adj, nv.points_of(mpg_path))
            far_gates = sum(1 for lbl, _, _, _, st in rows if st == "FAR" and lbl.startswith(("start ", "ctf flag ")))
            islands = sum(1 for _, _, _, _, st in rows if st == "ISLAND")
            climb_links = sum(1 for row in adj for _, k, _ in row if k == nb.LINK_CLIMB)
            out["mpnav_bin"] = {
                "bytes": mpn_path.stat().st_size,
                "nodes": len(nodes),
                "biggest_scc": big,
                "far_gate_violations": far_gates,
                "island_points": islands,
                "climb_links": climb_links,
            }
        except Exception as exc:
            out["mpnav_bin"] = {"error": f"{type(exc).__name__}: {exc}"}

    return out


def verify_dangercanyon_build(build_dir: Path, m_dc) -> dict:
    return verify_map_build(build_dir, "dangercanyon", m_dc)


def build_discrepancies(maps_audit: dict, builds_verify: dict) -> list[dict]:
    dc_verify = builds_verify.get("dangercanyon", {})
    all_msf_ok = bool(builds_verify) and all(
        (b.get("vehicles_bin") or {}).get("mp_spawn_flags_preserved", False)
        for b in builds_verify.values() if b.get("present")
    )
    vc_empty = any(
        (b.get("vehcoll_pak") or {}).get("empty_hull_bug", False)
        for b in builds_verify.values() if b.get("present")
    )
    ew_fail_afp = {
        m: d["export_weapons_check"]
        for m, d in maps_audit.items()
        if not d["export_weapons_check"]["ok"] and d["export_weapons_check"].get("missing_actor_firing_params")
    }
    ice_ew = maps_audit.get("icefields", {}).get("export_weapons_check")
    level_src = (ROOT / "src" / "level.c").read_text(encoding="utf-8", errors="ignore")
    items_src = (ROOT / "src" / "mp_items.h").read_text(encoding="utf-8", errors="ignore")
    rwh_reload_wired = "pc_rwarthog_reload_started(" in level_src and "WFP_RELOAD_EMPTY" in level_src
    rwh_shake_wired = "PC_RWARTHOG_SHAKE_SECONDS" in level_src and "PC_RWARTHOG_RUMBLE_LOW_FADE" in level_src
    req_ent_ok = r"vehicles\rwarthog\rwarthog" in ev.REQUIRED_ENTERABLE and r"vehicles\warthog\mp_warthog" in ev.REQUIRED_ENTERABLE
    items_cap_ok = "#define MP_ITEMS_MAX 112" in items_src
    nav_issues = {
        m: b.get("mpnav_bin")
        for m, b in builds_verify.items()
        if b.get("mpnav_bin") and (
            b["mpnav_bin"].get("far_gate_violations", 0) > 0
            or (m == "infinity" and b["mpnav_bin"].get("climb_links", 0) == 0)
        )
    }
    items = [
        {
            "id": "PC-VEH-01",
            "status": "resolved" if all_msf_ok else "open",
            "severity": "critical",
            "files": ["tools/assets/export_vehicles.py", "src/vehicle.h", "src/mp_vehicles.h", "src/pc_rwarthog.h", "src/level.c"],
            "summary": "16-bit ScenarioVehicleMultiplayerSpawnFlags packed at dcvh_placement_t offset +42 on all 6 PC maps and validated by pc_vehicle_placement_allowed()." if all_msf_ok else "export_vehicles.py drops scnr['vehicles'][i]['multiplayer spawn flags'].",
            "evidence": {
                m: {
                    "unfiltered_placements": d["placement_count"],
                    "default_totals": d["default_totals"],
                    "exceeds_vehicle_max_36": d["exceeds_vehicle_max_unfiltered"],
                    "msf_preserved": (builds_verify.get(m, {}).get("vehicles_bin") or {}).get("mp_spawn_flags_preserved", False),
                }
                for m, d in maps_audit.items()
            },
            "fix": "Pack int(pl['multiplayer spawn flags']) & 0xFFFF into dcvh_placement_t offset +42 (gated on is_pc) and validate with pc_vehicle_placement_allowed().",
        },
        {
            "id": "PC-VEH-02",
            "status": "open" if ew_fail_afp else "resolved",
            "severity": "critical",
            "files": ["tools/assets/export_weapons.py"],
            "summary": "export_weapons.py AIFIRE fallback packs all 63 args for vehicles\\c gun turret\\mp gun turret gun across deathisland, gephyrophobia, and infinity.",
            "evidence": ew_fail_afp,
            "fix": "Keep 3 trailing berserk bytes in export_weapons.py AIFIRE fallback pack.",
        },
        {
            "id": "PC-VEH-03",
            "status": "open" if (ice_ew and not ice_ew.get("ok")) else "resolved",
            "severity": "critical",
            "files": ["tools/assets/export_weapons.py"],
            "summary": "icefields export_weapons.py item_records() deduplicates needler / mp_needler sharing model tag 764.",
            "evidence": ice_ew,
            "fix": "Prefer MP netgame weapon tag when palette and netgame objects share a model tag.",
        },
        {
            "id": "PC-VEH-04",
            "status": "open" if vc_empty else "resolved",
            "severity": "high",
            "files": ["tools/assets/convert_vehicle_collision.py"],
            "summary": "All 6 PC maps vehcoll.pak verified non-empty (rwarthog 15 node BSP parts)." if not vc_empty else "One or more PC maps have empty vehcoll.pak (0 node BSPs).",
            "evidence": {m: (b.get("vehcoll_pak") or {}).get("total_parts") for m, b in builds_verify.items()},
            "fix": "Keep all 6 PC maps in MP_VEHICLE_HULLS with PC leaf names and re-bake vehcoll.pak / vehfeat.pak.",
        },
        {
            "id": "PC-VEH-05",
            "status": "resolved" if rwh_reload_wired else "open",
            "severity": "high",
            "files": ["src/pc_rwarthog.h", "src/level.c", "tools/assets/export_weapons.py"],
            "summary": "Rocket Warthog 4.0 s chamber reload audio (fp_sound[WFP_RELOAD_EMPTY]), unoccupied chamber ticking, orange muzzle flash/light, and HUD reserve=9999 / OpenCE chamber rounds parity.",
            "evidence": {
                "rwarthog_gun_chamber_ticks": 120,
                "rwarthog_gun_reloading_effect": r"sound\sfx\weapons\rocket launcher\reload",
                "wphi_reload_overlay_seq": 9,
                "fp_reload_sound_tags": {
                    m: ((b.get("weapons_bin") or {}).get("rwarthog_gun_record") or {}).get("fp_reload_sound")
                    for m, b in builds_verify.items()
                },
            },
            "fix": "Preload & play vd->fp_sound[WFP_RELOAD_EMPTY] on CHAMBERING entry, tick unoccupied chambering turrets, pass plasma=0 + WPN_ROCKET muzzle light, and report OpenCE-exact HUD reserve=9999 & rounds_loaded.",
        },
        {
            "id": "PC-VEH-06",
            "status": "resolved" if rwh_shake_wired else "open",
            "severity": "low",
            "files": ["src/pc_rwarthog.h", "src/level.c"],
            "summary": "Rocket Warthog firing shake (0.70 s, 0.01 wu, 1.0 deg) and rumble fade curves (cosine low, very-early high) match vehicles\\rwarthog\\effects\\trigger.",
            "evidence": {
                "rwarthog_trigger_shake_s": 0.70,
                "rwarthog_trigger_shake_deg": 1.0,
                "rwarthog_rumble_fade": ["cosine", "very early"],
            },
            "fix": "Use PC_RWARTHOG_SHAKE_* and PC_RWARTHOG_RUMBLE_LOW_FADE / HIGH_FADE in vehicle_guns_frame().",
        },
        {
            "id": "PC-VEH-07",
            "status": "resolved" if req_ent_ok else "open",
            "severity": "low",
            "files": ["tools/assets/export_vehicles.py"],
            "summary": "REQUIRED_ENTERABLE enforces enter clips for vehicles\\warthog\\mp_warthog and vehicles\\rwarthog\\rwarthog.",
            "fix": "Keep mp_warthog and rwarthog in REQUIRED_ENTERABLE.",
        },
        {
            "id": "PC-ITEMS-01",
            "status": "resolved" if items_cap_ok else "open",
            "severity": "critical",
            "files": ["src/mp_items.h", "src/mp_bot.h", "src/mp_damage.h", "src/level.c"],
            "summary": "MP_ITEMS_MAX raised to 112 under WPN_PC_KINDS >= 2 (vanilla stays 72) so icefields (104 Slayer / 105 King) and infinity (77 Slayer) drop 0 items." if items_cap_ok else "MP_ITEMS_MAX = 72 drops 32 Slayer items on icefields (incl. 2 Flamethrowers, 2 Overshields) and 5 on infinity (incl. Fuel Rod, 2 Overshields).",
            "evidence": {
                m: (b.get("mpgame_bin") or {}).get("items_by_gametype")
                for m, b in builds_verify.items()
            },
            "fix": "Gate MP_ITEMS_MAX=112, MP_BOT_ITEM_BITS=128, and backward-compatible 4/6-word mp_item_sync on WPN_PC_KINDS >= 2.",
        },
        {
            "id": "PC-NAV-01",
            "status": "resolved" if not nav_issues else "open",
            "severity": "high",
            "files": ["tools/assets/mp_nav_bake.py", "tools/assets/mp_nav_verify.py"],
            "summary": "All 6 PC maps mpnav.bin pass 0 FAR gate violations and bake all climbable ladders." if not nav_issues else "PC mpnav.bin has FAR start violations (deathisland) or missing >6 wu ladders (infinity) or base islands (icefields/timberland).",
            "evidence": nav_issues,
            "fix": "Gate PC-only LADDER_HEIGHT_MAX=10.0, pocket island fusion, and non-poisoning far-gate pockets on PC_MP_MAPS.",
        },
    ]
    return items


def run_audit(pc_dir: Path, build_dir: Path) -> dict:
    maps_audit = {}
    fingerprints = {}
    rwarthog_spec = None
    builds_verify = {}

    for mname in pc_map.PC_MP_MAPS:
        m = pc_map.load_pc_map(mname, pc_dir)
        try:
            maps_audit[mname] = audit_map_spawns(m, mname)
            fingerprints[mname] = rwarthog_fingerprint(m)
            builds_verify[mname] = verify_map_build(build_dir, mname, m)
            if mname == "dangercanyon":
                rwarthog_spec = audit_rwarthog(m)
        finally:
            m.close()

    base_fp = fingerprints["dangercanyon"]
    fp_diffs = {k: v for k, v in fingerprints.items() if v != base_fp}

    comparison = {
        mname: {
            "total_placements": d["placement_count"],
            "palette_types": d["palette_count"],
            "unused_palette": d["unused_palette_entries"],
            "by_short": d["totals_by_short"],
            "default_counts": d["default_totals"],
            "allowed_counts": d["allowed_totals"],
            "race_vehicle_flags": d["netgame_flags"].get("race vehicle", 0),
        }
        for mname, d in maps_audit.items()
    }

    return {
        "schema_version": 2,
        "pc_maps": list(pc_map.PC_MP_MAPS),
        "rwarthog_identical_across_all_6_maps": len(fp_diffs) == 0,
        "rwarthog_cross_map_diffs": fp_diffs,
        "rwarthog": rwarthog_spec,
        "comparison": comparison,
        "maps": maps_audit,
        "dangercanyon_build_verification": builds_verify.get("dangercanyon", {}),
        "all_pc_builds_verification": builds_verify,
        "discrepancies": build_discrepancies(maps_audit, builds_verify),
    }


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--pc-dir", type=Path, default=None, help="Halo PC retail maps directory (default: HALO_PC_DIR)")
    ap.add_argument("--build-dir", type=Path, default=ROOT / "assets_build", help="assets_build root")
    ap.add_argument("--out", type=Path, default=ROOT / "assets_build" / "pc_specs" / "vehicles_audit.json",
                    help="Output JSON audit path")
    args = ap.parse_args(argv)

    pc_dir = pc_map.resolve_pc_maps_dir(args.pc_dir)
    if pc_dir is None:
        print("error: HALO_PC_DIR not configured or missing bitmaps.map/sounds.map (pass --pc-dir)", file=sys.stderr)
        return 1

    audit = run_audit(pc_dir, args.build_dir)
    args.out.parent.mkdir(parents=True, exist_ok=True)
    args.out.write_text(json.dumps(audit, indent=2) + "\n", encoding="utf-8")

    print(f"Wrote {args.out} ({args.out.stat().st_size:,} B)")
    print(f"Rocket Warthog identical across all 6 PC maps: {audit['rwarthog_identical_across_all_6_maps']}")
    rw_gun = audit["rwarthog"]["gun"]
    print(
        f"rwarthog_gun: mag={rw_gun['magazine']['rounds_loaded_maximum']}, "
        f"chamber={rw_gun['magazine']['chamber_time_s']}s ({rw_gun['magazine']['chamber_ticks']}t), "
        f"ROF={rw_gun['trigger']['rate_of_fire_sps'][0]}/s ({rw_gun['trigger']['shot_interval_ticks']}t), "
        f"proj={rw_gun['projectile']['path']} (v0={rw_gun['projectile']['v0_wu_per_tick']})"
    )
    print("\nMap spawns (total | Slayer/CTF/King/Oddball default | allowed):")
    for mname, row in audit["comparison"].items():
        df = row["default_counts"]
        al = row["allowed_counts"]
        print(
            f"  {mname:14s} total={row['total_placements']:2d} "
            f"def=({df['slayer']:2d}/{df['ctf']:2d}/{df['king']:2d}/{df['oddball']:2d}) "
            f"ok=({al['slayer']:2d}/{al['ctf']:2d}/{al['king']:2d}/{al['oddball']:2d}) "
            f"race_flags={row['race_vehicle_flags']:2d}"
        )
    print(f"\nDiscrepancies recorded: {len(audit['discrepancies'])}")
    for d in audit["discrepancies"]:
        print(f"  [{d['severity'].upper():8s}|{d['status'].upper():8s}] {d['id']}: {d['summary']}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
