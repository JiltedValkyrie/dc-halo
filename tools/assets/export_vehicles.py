#!/usr/bin/env python3
"""Bake the gameplay vehicles of one map into campaign-independent runtime data: vehicles.bin 'DCVH' (vehicles spec D5, phase P-B1).

  python tools/assets/export_vehicles.py --map a30 [--report-only]

Only a map whose campaign module (tools/assets/campaign_maps/<map>.py) declares VEHICLES = True, or a multiplayer map that places vehicles
(build_map.MP_VEHICLE_MAPS, F15.v), gets a vehicles.bin (a30 first).  a10 and every other map keep the card path of their cutscene vehicles and their models.pak / anims.pak byte for byte; the runtime treats an absent
vehicles.bin as "no gameplay vehicles".

Inputs (all of the SAME map): the cache map through halotags (vehi, phys, trak, matg, scnr), assets_build/<map>/tags.pak (antr blobs),
models.pak (the DCMD marker table the seat marker indices point into, the triangle counts), anims.pak and bitmaps.json (the report), bsp/*.dcb
(the placement-in-BSP test).  Run it after the models, bitmaps, bsp and anims steps (build_map.py "vehicles").  The OpenCE source behind each
field is cited next to it and in docs/plans/vehicles/SPEC.md "OpenCE evidence"; nothing here is read from raw OpenCE structs, the field names
are Invader's (halotags).

Output: assets_build/<map>/vehicles.bin (staged to the disc) and vehicles.json (PC only: every table decoded, the budget report).

vehicles.bin (little endian, NONE = 0xFFFFFFFF, every table 4-byte aligned, offsets from the file start):
  header 64   'DCVH', version u16 (4), material_count u16, type_count u16, placement_count u16, then 13 u32 offsets: types, physics, points,
              powered, suspension, seats, placements, strings, camera_tracks, materials, spheres (v2, CE fidelity F), drivers (v3), aims (v4);
              a v2 header is 56 bytes (11 offsets), a v3 one 60 (12)
  type 184    one per distinct vehicle palette entry in palette order (a placement's `type` is the palette index): vehi_tag, model_tag, antr_tag,
              phys_tag, coll_tag u32; vehicle_type u8 (Invader order 0 tank, 1 jeep, 2 boat, 3 plane, 4 alien scout, 5 alien fighter, 6 turret),
              type_flags u8 (bit 0 VEH_PHYS_OLD: physics radius > 0, the plane / lifepod path of phase C; the v1 runtime refuses to simulate it), 2 pad;
              vehicle_flags, unit_flags u32; max_fwd, max_rev, accel, decel f32 (wu/tick as the tag); turn_left, turn_right f32 RADIANS (the tag
              holds degrees, +30 / -30 on the Warthog, units/vehicles.c vehicle_update clamps with DEGREES_TO_RADIANS); wheel_circumference;
              turn_rate rad/s; blur_speed; slide_max_left, slide_max_right, slide_accel, slide_decel; flip_min, flip_max; bounding_radius;
              bounding_offset[3]; seat_accel_scale[3] (the unit's `seat acceleration scale`); powered_seat_up, powered_seat_down seconds;
              first_point, point_count, first_powered, powered_count, first_susp, susp_count, first_seat, seat_count u16;
              steering_clip, ground_speed_clip s16 (DCN2 indices in the baked vehicle graph, -1 none); steer_yaw_bound f32; steer_frames,
              speed_frames u16; marker_engine, marker_headlight, marker_taillight s16 (DCMD marker table index, -1 none), icon_text s16 (the object's
              `hud text message index`: a string of the globals' alternate icon text, the vehicle's name in the enter prompt; P-B4, was a pad);
              lod_cutoff[5] f32 (the model's detail_cutoff_pixels by INDEX, k = 0 super low .. 4 super high; halotags names them reversed);
              v2 (CE fidelity F, type row 244, docs/VEHICLES.md "Banshee combat and damage"): body_vitality f32 (coll `maximum body vitality`, 0 = never
              hurt: damage.c:1202-1220 inverse maximum 0), body_destroyed_threshold f32 (coll; < 0: object_destroy below it, damage.c:1354),
              child_damage_fraction f32 (the unit's `rider damage fraction`, damage.c:1613 pass-through), coll_flags u32 (the coll resistance flags,
              damage.c:240), hull_body_mult f32 (`body damage multiplier` of the hull material: the indirect damage material, else material 0, else 1),
              hull_material u16 (its OpenCE material type 0..32, 0xFFFF none), first_sphere, sphere_count u16, pad u16; the AI pilot's numbers:
              ai_destination_radius, ai_avoidance_distance, ai_strafing_stop_range (Invader `ai strafing abort range`), ai_charge_repeat_time (s)
              f32 (vehi tag, actors.c:1485, actor_moving.c:1049, actions.c:2378 / :2479), then ai_fire_range, ai_combat_lo, ai_combat_hi,
              ai_melee_range f32 (the first weapon's `actor firing parameters` actv: maximum firing distance, desired combat range, melee range;
              actor_combat.c:441; 0 when the vehicle has no weapon or the weapon no actv)
  physics 152 one per type: mass, moment_scale, com[3], density, gravity_scale, ground_friction, ground_depth, ground_damp, ground_k1,
              ground_k0, water_friction, water_depth, water_density, air_friction, xx, yy, zz, radius (20 f32), inertia[9],
              inertia_inverse[9] (the engine uses the inverse, index 1 of `inertial matrix and inverse`)
  point 60    powered_index s8, node s8, flags u16, mass f32 (the tag's runtime `mass`, physics/physics.c mass_point_definition->mass; the friction
              and gravity terms use it), position[3], forward[3], up[3], radius f32, friction_type u8 (0 point 1 forward 2 left 3 up) + 3 pad,
              friction_par, friction_perp f32
  powered 28  flags u32, antigrav_strength, offset, height, damp, k1, k0 f32
  suspension 12  point_index s16, clip s16 (DCN2 index in the baked vehicle graph), extension, compression f32 (first 8 per type only)
  seat 152    label[32] (EXACT case-insensitive match key), marker[32], camera_marker[32], marker_index s16 (DCMD marker table index of
              `marker`, -1 none), icon_text s16 (the seat's `hud text message index`, the "drive" / "ride" word of the enter prompt; P-B4, was a pad), flags u32 (the Invader seat flags: bit 2 driver, 3 gunner, 4 third person camera, 5 allows weapons,
              6 third person on enter, 7 first person camera slaved to gun, 8 allow vehicle communication animations, 9 NOT VALID WITHOUT DRIVER
              (the requires_driver bit of units.c unit_find_nearby_seat), 10 allow ai noncombatants; bit 31 = NOT ENTERABLE, set by this baker when the
              Chief's antr has no enter clip for the label, mirroring unit_get_seat_entrance_point returning FALSE), yaw_rate, pitch_rate f32
              rad/tick (the tag holds degrees per second), pitch_autolevel, pitch_min, pitch_max, yaw_min, yaw_max f32 radians, camera_track s16
              (index into the camera track table of the seat's FIRST track, -1 none) + pad, weapon_tag u32 (the vehicle's first weapon on a seat with
              the gunner flag, else NONE: HYPOTHESIS, not read in OpenCE, vehicle weapons are D14), enter_offset[3] f32
  placement 44  block_index u16 (scenario vehicle block), type u16 (palette index), name_index s16 (object name, the objects.bin namespace),
              flags u16 (the scenario `not placed` word: bit 0 not placed / script-created, bits 1..3 the difficulty bits; MULTIPLAYER bits 8..11 a Halo 2 spawn's game type, 0 every game:
              export_vehicles_h2.py, src/mp_vehicles.h mp_vehicle_game_type_ok), variant s16,
              team s16, pos[3], rot[3] (yaw, pitch, roll radians), body_vitality f32, bsp_mask u16 (bit i: structure BSP i holds the position;
              0xFFFF when no BSP does, e.g. a flying carrier's start, or an object the map's NEVER_CREATED_VEHICLES names: never made, no model loaded), pad
  strings     the vehi tag path of each type, NUL terminated, in type order (diagnostics; the runtime does not read it)
  camera_track 108  9 x (i, j, k) f32: the control points of the seats' first camera tracks, deduplicated (camera/following_camera.c
              camera_track_splut uses the position only)
  material 20  ground friction, normal k1, normal k0, depth, damp fraction scale f32, one row per matg material index = OpenCE material type
              (coll_trace_t.material); a scale <= 0 means "no scale" exactly as physics/physics.c physics_compute_new
  driver 24   (v3, VEHICLES P4) one per type: the AI driver numbers (dcvh_driver_t)
  aim 24      (v4, 9c AIM) one per type: clip s16 (DCN2 index of the `stand` seat's last armed weapon class' aim-still overlay in the baked vehicle graph, -1 none),
              yaw_neg, yaw_pos, pitch_neg, pitch_pos u8 (the class' right / left / down / up frame counts), 2 pad, yaw_neg_delta, yaw_pos_delta, pitch_neg_delta,
              pitch_pos_delta f32 (radians per frame). OpenCE units.c:2637 + :8151 (the class), :10772-10800 (animations[25] is the idle states' aiming screen),
              :11481-11556 + models/model_animations.c:1756 aiming_screen_apply (the grid). convert_anims.vehicle_aim
  sphere 16   (v2) pos[3] f32 in the vehicle MODEL frame at the bind pose, radius f32: the coll tag's `pathfinding spheres` (node-relative centre
              composed with the model node's bind matrix; coll node index = model node index, as export_weapons.bind_triangles). The runtime's hull
              hit volume (src/vehicle.c vehicle_hull_ray): a DREAMCAST ADAPTATION of collision_test_vector against the coll BSP (CPU), the spheres
              are the tag's own coarse hull

The writer asserts every struct size; the same constants are asserted in tests/test_export_vehicles.py.
"""
import argparse
import json
import math
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import anim_lib as al  # noqa: E402
import convert_anims as ca  # noqa: E402
import halotags as ht  # noqa: E402
import actor_kinds  # noqa: E402

NONE = 0xFFFFFFFF
VERSION = 4              # v4 (9c AIM): the aiming screen table after the drivers; v3 (VEHICLES P4): the AI driver table after the spheres; src/vehicle.c still reads v2 and v3
MAGIC = b"DCVH"
HEADER = struct.Struct("<4sHHHH13I")
HEADER_V3 = struct.Struct("<4sHHHH12I")
HEADER_V2 = struct.Struct("<4sHHHH11I")
DRIVER = struct.Struct("<6f")   # dcvh_driver_t: sideslip, steering max, throttle max, oversteer lower / upper bound, pathfinding radius
AIM = struct.Struct("<h4B2x4f")  # dcvh_aim_t (v4): DCN2 clip (-1 none), yaw_neg, yaw_pos, pitch_neg, pitch_pos frame counts, 2 pad, the four deltas (radians per frame)
AIM_KEYS = ("aim_clip", "aim_yaw_neg", "aim_yaw_pos", "aim_pitch_neg", "aim_pitch_pos", "aim_yaw_neg_delta", "aim_yaw_pos_delta", "aim_pitch_neg_delta",
            "aim_pitch_pos_delta")
AIM_DEFAULT = (-1, 0, 0, 0, 0, 0.0, 0.0, 0.0, 0.0)
TYPE = struct.Struct("<5IBBBB2I4f2ffff4f2ff3f3f2f8H2hf2H4h5f" "3fIf4H8f")   # v2 tail: body, destroyed, child, coll flags, hull mult, 4 u16, 8 AI floats
SPHERE = struct.Struct("<4f")
PHYSICS = struct.Struct("<38f")
POINT = struct.Struct("<bbHf9ffB3x2f")
POWERED = struct.Struct("<I6f")
SUSPENSION = struct.Struct("<hhff")
SEAT = struct.Struct("<32s32s32shhI2f5fhHI3f")   # the H after camera_track: ai_kinds (9c P3; a zero pad before)
PLACEMENT = struct.Struct("<HHhHhh3f3ffHH")
CAMERA_TRACK = struct.Struct("<27f")
MATERIAL = struct.Struct("<5f")
SIZES = {"HEADER": (HEADER, 64), "HEADER_V3": (HEADER_V3, 60), "DRIVER": (DRIVER, 24), "AIM": (AIM, 24), "TYPE": (TYPE, 244), "PHYSICS": (PHYSICS, 152), "POINT": (POINT, 60), "POWERED": (POWERED, 28),
         "SUSPENSION": (SUSPENSION, 12), "SEAT": (SEAT, 152), "PLACEMENT": (PLACEMENT, 44), "CAMERA_TRACK": (CAMERA_TRACK, 108),
         "MATERIAL": (MATERIAL, 20), "SPHERE": (SPHERE, 16)}
for _name, (_struct, _size) in SIZES.items():
    assert _struct.size == _size, f"{_name}: {_struct.size} != {_size}"

MAX_POINTS, MAX_POWERED, MAX_SUSPENSION = 32, 32, 8   # physics/physics_definitions.h MAXIMUM_MASS_POINTS_PER_PHYSICS, units/vehicles.c
SEAT_NOT_ENTERABLE = 1 << 31
SEAT_GUNNER = 1 << 3
TYPE_PHYS_OLD = 1
FRICTION_TYPES = ("point", "forward", "left", "up")
VEHICLE_TYPES = ("human tank", "human jeep", "human boat", "human plane", "alien scout", "alien fighter", "turret")
PLAYER_BIPED = "characters\\cyborg\\cyborg"
# Seats the baker must find an enter clip for: a Warthog the Chief cannot enter is an OpenCE impossibility, so the build fails with the labels
# (spec D5) instead of guessing an offset.  The other palette vehicles are flagged not enterable where the Chief has no clip.
# c40 boot 2026-10-29 (no player Banshee): ban_plat1_a / ban_plat2_a stand 1.9 / 2.6 wu outside the small platform BSPs (c40_c2, c40_b1) the player stands in, and a placement exists only
# in the BSPs of its mask (level.c vehicles_reconcile), so the Banshee never appeared on the platform. OpenCE keeps every object alive whatever structure BSP is loaded (objects.c
# objects_disconnect_from_structure_bsp); the smallest adaptation is a per-map margin around each BSP's clusters (campaign_maps VEHICLE_BSP_MARGIN, c40 6.5 wu instead of 0.5): a vehicle parked at the edge of a BSP also exists in its neighbour.
VEHICLE_BSP_MARGIN = 0.5   # the default; a map module may set a larger VEHICLE_BSP_MARGIN (c40: 6.5)
REQUIRED_ENTERABLE = {
    "vehicles\\warthog\\warthog": ("w-driver", "w-passenger", "w-gunner"),
    "vehicles\\warthog\\mp_warthog": ("w-driver", "w-passenger", "w-gunner"),
    "vehicles\\rwarthog\\rwarthog": ("w-driver", "w-passenger", "w-gunner"),
}
# Dreamcast departure (2026-10-21; docs/PROP_REDUCTIONS.md "Vehicle hand cuts"): OpenCE models.c:1059-1064 render_model never leaves the
# near slot of these models, their detail_cutoff_pixels are all 0 and Halo ships ONE geometry in every slot. The port draws a hand cut far mesh
# (tools/assets/blender_cut_vehicle.py, <name>_far.obj in import/3d) below this projected diameter, written as lod_cutoff[VEHICLE_NEAR_SLOT]
# (vehicle.c vehicle_lod, pixels of a 640 wide frame, focal 457). Picked per model radius so the far cut's worst surface error stays near 3 px
# at the switch: dropship radius 5.4 wu, 100 px at about 49 wu (far cut max error 0.36 wu = 3.3 px, p99 2.6 px); Wraith radius 1.7 wu, 60 px at
# about 26 wu (max 0.13 wu = 2.3 px). Only applied while the tag's own cutoff for the slot is 0 (a model with Halo cutoffs keeps them).
# Pelican (2026-10-21): low cutoff 0 too (tag (0, 0, 0, 175, 300)) and super low = low, so OpenCE never switches; radius 5.6 wu, 115 px at about
# 45 wu (far cut max 0.29 wu = 3.0 px, p99 2.5 px). The Scorpion is not here: its tag has a low cutoff of 20 px (OpenCE's own switch, kept;
# the far cut's worst error there is 0.31 wu = 1.4 px).
INVENTED_FAR_PIXELS = {"vehicles\\c_dropship\\c_dropship": 100.0, "vehicles\\wraith\\wraith": 60.0, "vehicles\\pelican\\pelican": 115.0}
VEHICLE_NEAR_SLOT = 1   # src/vehicle.h VEHICLE_NEAR_SLOT: lod_cutoff index the near mesh starts at
# Build-time thresholds of the spec's "Disc, RAM and VRAM budget" table
LIMIT_FILE = 64 * 1024
LIMIT_MODEL_BITMAP = 6 * 1024 * 1024
LIMIT_ANIMS = 256 * 1024
LIMIT_VRAM_PER_BSP = 1024 * 1024
DEG = math.pi / 180.0
TICKS = 30.0


def invented_far_cutoff(model_path, cutoffs):
    """The tag's detail_cutoff_pixels by index, with INVENTED_FAR_PIXELS as the near slot's cutoff where the tag has 0 there."""
    cutoffs = list(cutoffs)
    if model_path in INVENTED_FAR_PIXELS and not cutoffs[VEHICLE_NEAR_SLOT]:
        cutoffs[VEHICLE_NEAR_SLOT] = INVENTED_FAR_PIXELS[model_path]
    return tuple(cutoffs)


def cstr(raw, what):
    b = raw.encode("latin-1")
    if len(b) >= 32:
        raise ValueError(f"{what}: {raw!r} does not fit 32 bytes")
    return b.ljust(32, b"\0")


def fpad(values, n):
    return tuple(float(x) for x in values) + (0.0,) * (n - len(values))


# ---------------------------------------------------------------------------------------------------------------------------------------
# the baked file: pack / unpack on plain dicts (testable without any tag)


def pack(model):
    """model dict (see collect) -> vehicles.bin bytes.  Every table is checked against its struct size and the spec limits."""
    types, physics, points, powered, susp, seats = model["types"], model["physics"], model["points"], model["powered"], model["suspension"], model["seats"]
    if len(types) != len(physics):
        raise ValueError("one physics row per type")
    out = bytearray(HEADER.size)
    offsets = []

    def table(rows, struct_):
        while len(out) % 4:
            out.append(0)
        offsets.append(len(out))
        for r in rows:
            out.extend(struct_.pack(*r))

    table((_type_row(t) for t in types), TYPE)
    table((_physics_row(p) for p in physics), PHYSICS)
    table((_point_row(p) for p in points), POINT)
    table((_powered_row(p) for p in powered), POWERED)
    table((_susp_row(s) for s in susp), SUSPENSION)
    table((_seat_row(s) for s in seats), SEAT)
    table((_placement_row(p) for p in model["placements"]), PLACEMENT)
    while len(out) % 4:
        out.append(0)
    offsets.append(len(out))
    for t in types:
        out.extend(t["path"].encode("latin-1") + b"\0")
    while len(out) % 4:
        out.append(0)
    table(([c for point in track for c in point] for track in model["camera_tracks"]), CAMERA_TRACK)
    table(((*m,) for m in model["materials"]), MATERIAL)
    table(((*fpad(s["pos"], 3), s["radius"]) for s in model.get("spheres", [])), SPHERE)
    table((tuple(t.get(k, 0.0) for k in DRIVER_KEYS) for t in types), DRIVER)
    table((tuple(t.get(k, d) for k, d in zip(AIM_KEYS, AIM_DEFAULT)) for t in types), AIM)
    out[:HEADER.size] = HEADER.pack(MAGIC, VERSION, len(model["materials"]), len(types), len(model["placements"]), *offsets)
    return bytes(out)


def _type_row(t):
    return (t["vehi_tag"], t["model_tag"], t["antr_tag"], t["phys_tag"], t["coll_tag"], t["vehicle_type"], t["type_flags"], t.get("door_open", 0), t.get("door_close", 0),
            t["vehicle_flags"], t["unit_flags"], t["max_fwd"], t["max_rev"], t["accel"], t["decel"], t["turn_left"], t["turn_right"],
            t["wheel_circumference"], t["turn_rate"], t["blur_speed"], t["slide_max_left"], t["slide_max_right"], t["slide_accel"], t["slide_decel"],
            t["flip_min"], t["flip_max"], t["bounding_radius"], *fpad(t["bounding_offset"], 3), *fpad(t["seat_accel_scale"], 3),
            t["powered_seat_up"], t["powered_seat_down"], t["first_point"], t["point_count"], t["first_powered"], t["powered_count"],
            t["first_susp"], t["susp_count"], t["first_seat"], t["seat_count"], t["steering_clip"], t["ground_speed_clip"], t["steer_yaw_bound"],
            t["steer_frames"], t["speed_frames"], t["marker_engine"], t["marker_headlight"], t["marker_taillight"], t.get("icon_text", 0), *fpad(t["lod_cutoff"], 5),
            *(t.get(k, 0.0) for k in V2_BODY_KEYS), t.get("coll_flags", 0), t.get("hull_body_mult", 1.0), t.get("hull_material", 0xFFFF),
            t.get("first_sphere", 0), t.get("sphere_count", 0), t.get("accel_milli", 0), *(t.get(k, 0.0) for k in V2_AI_KEYS))


V2_BODY_KEYS = ("body_vitality", "body_destroyed_threshold", "child_damage_fraction")
DRIVER_KEYS = ("ai_sideslip_distance", "ai_steering_max_angle", "ai_throttle_max", "ai_oversteer_lo", "ai_oversteer_hi", "ai_pathfinding_radius")
V2_AI_KEYS = ("ai_destination_radius", "ai_avoidance_distance", "ai_strafing_stop_range", "ai_charge_repeat_time", "ai_fire_range", "ai_combat_lo",
              "ai_combat_hi", "ai_melee_range")


def _physics_row(p):
    return (p["mass"], p["moment_scale"], *fpad(p["com"], 3), p["density"], p["gravity_scale"], p["ground_friction"], p["ground_depth"],
            p["ground_damp"], p["ground_k1"], p["ground_k0"], p["water_friction"], p["water_depth"], p["water_density"], p["air_friction"],
            p["xx"], p["yy"], p["zz"], p["radius"], *fpad(p["inertia"], 9), *fpad(p["inertia_inverse"], 9))


def _point_row(p):
    return (p["powered_index"], p["node"], p["flags"], p["mass"], *fpad(p["position"], 3), *fpad(p["forward"], 3), *fpad(p["up"], 3),
            p["radius"], p["friction_type"], p["friction_par"], p["friction_perp"])


def _powered_row(p):
    return (p["flags"], p["antigrav_strength"], p["offset"], p["height"], p["damp"], p["k1"], p["k0"])


def _susp_row(s):
    return (s["point_index"], s["clip"], s["extension"], s["compression"])


def _seat_row(s):
    return (cstr(s["label"], "seat label"), cstr(s["marker"], "seat marker"), cstr(s["camera_marker"], "seat camera marker"), s["marker_index"], s.get("icon_text", 0),
            s["flags"], s["yaw_rate"], s["pitch_rate"], s["pitch_autolevel"], s["pitch_min"], s["pitch_max"], s["yaw_min"], s["yaw_max"],
            s["camera_track"], s.get("ai_kinds", 0), s["weapon_tag"], *fpad(s["enter_offset"], 3))


def _placement_row(p):
    return (p["block_index"], p["type"], p["name_index"], p["flags"], p["variant"], p["team"], *fpad(p["pos"], 3), *fpad(p["rot"], 3),
            p["body_vitality"], p["bsp_mask"], p.get("mp_spawn_flags", 0))


def unpack(blob):
    """vehicles.bin bytes -> the same dict pack() takes, plus 'path' per type from the string table.  The Python mirror of the runtime reader
    (src/vehicle.c vehicles_load, P-B2): refuses another magic or version and any table outside the file."""
    if len(blob) < HEADER_V2.size:
        raise ValueError("vehicles.bin: truncated header")
    version = struct.unpack_from("<H", blob, 4)[0]
    head = HEADER if version >= 4 else HEADER_V3 if version == 3 else HEADER_V2
    if blob[:4] != MAGIC or version not in (2, 3, VERSION) or len(blob) < head.size:
        raise ValueError(f"vehicles.bin: bad magic or version {blob[:4]!r} {version}")
    magic, version, material_count, type_count, placement_count, *offsets = head.unpack_from(blob, 0)
    names = ("types", "physics", "points", "powered", "suspension", "seats", "placements", "strings", "camera_tracks", "materials", "spheres", "drivers", "aims")
    off = dict(zip(names, offsets))
    if any(o < head.size or o > len(blob) or o % 4 for o in offsets) or offsets != sorted(offsets):
        raise ValueError("vehicles.bin: table offsets out of order or outside the file")

    def rows(name, struct_, count):
        at = off[name]
        if at + struct_.size * count > len(blob):
            raise ValueError(f"vehicles.bin: {name} runs past the end of the file")
        return [struct_.unpack_from(blob, at + struct_.size * i) for i in range(count)]

    types = [_type_from(r) for r in rows("types", TYPE, type_count)]
    if "drivers" in off:
        for t, r in zip(types, rows("drivers", DRIVER, type_count)):
            t.update(zip(DRIVER_KEYS, r))
    if "aims" in off:
        for t, r in zip(types, rows("aims", AIM, type_count)):
            t.update(zip(AIM_KEYS, r))
    physics = [_physics_from(r) for r in rows("physics", PHYSICS, type_count)]
    npoints = max([t["first_point"] + t["point_count"] for t in types] + [0])
    npowered = max([t["first_powered"] + t["powered_count"] for t in types] + [0])
    nsusp = max([t["first_susp"] + t["susp_count"] for t in types] + [0])
    nseats = max([t["first_seat"] + t["seat_count"] for t in types] + [0])
    paths = blob[off["strings"]:off["camera_tracks"]].split(b"\0")[:type_count]
    for t, p in zip(types, paths):
        t["path"] = p.decode("latin-1")
    seats = [_seat_from(r) for r in rows("seats", SEAT, nseats)]
    ntracks = max([s["camera_track"] for s in seats] + [-1]) + 1
    return {"types": types, "physics": physics, "points": [_point_from(r) for r in rows("points", POINT, npoints)],
            "powered": [_powered_from(r) for r in rows("powered", POWERED, npowered)],
            "suspension": [_susp_from(r) for r in rows("suspension", SUSPENSION, nsusp)], "seats": seats,
            "placements": [_placement_from(r) for r in rows("placements", PLACEMENT, placement_count)],
            "camera_tracks": [[tuple(r[i:i + 3]) for i in range(0, 27, 3)] for r in rows("camera_tracks", CAMERA_TRACK, ntracks)],
            "materials": rows("materials", MATERIAL, material_count),
            "spheres": [{"pos": tuple(r[:3]), "radius": r[3]}
                        for r in rows("spheres", SPHERE, max([t["first_sphere"] + t["sphere_count"] for t in types] + [0]))]}


_TYPE_KEYS = ("vehi_tag", "model_tag", "antr_tag", "phys_tag", "coll_tag", "vehicle_type", "type_flags", "door_open", "door_close", "vehicle_flags", "unit_flags", "max_fwd", "max_rev",
              "accel", "decel", "turn_left", "turn_right", "wheel_circumference", "turn_rate", "blur_speed", "slide_max_left", "slide_max_right",
              "slide_accel", "slide_decel", "flip_min", "flip_max", "bounding_radius")


def _type_from(r):
    t = dict(zip(_TYPE_KEYS, r[:27]))
    t["bounding_offset"], t["seat_accel_scale"] = tuple(r[27:30]), tuple(r[30:33])
    (t["powered_seat_up"], t["powered_seat_down"], t["first_point"], t["point_count"], t["first_powered"], t["powered_count"], t["first_susp"],
     t["susp_count"], t["first_seat"], t["seat_count"], t["steering_clip"], t["ground_speed_clip"], t["steer_yaw_bound"], t["steer_frames"],
     t["speed_frames"], t["marker_engine"], t["marker_headlight"], t["marker_taillight"], t["icon_text"]) = r[33:52]
    t["lod_cutoff"] = tuple(r[52:57])
    t.update(zip(V2_BODY_KEYS, r[57:60]))
    t["coll_flags"], t["hull_body_mult"], t["hull_material"], t["first_sphere"], t["sphere_count"], t["accel_milli"] = r[60:66]
    t.update(zip(V2_AI_KEYS, r[66:74]))
    return t


def _physics_from(r):
    keys = ("mass", "moment_scale", "com0", "com1", "com2", "density", "gravity_scale", "ground_friction", "ground_depth", "ground_damp", "ground_k1",
            "ground_k0", "water_friction", "water_depth", "water_density", "air_friction", "xx", "yy", "zz", "radius")
    p = dict(zip(keys, r[:20]))
    p["com"] = (p.pop("com0"), p.pop("com1"), p.pop("com2"))
    p["inertia"], p["inertia_inverse"] = tuple(r[20:29]), tuple(r[29:38])
    return p


def _point_from(r):
    return {"powered_index": r[0], "node": r[1], "flags": r[2], "mass": r[3], "position": tuple(r[4:7]), "forward": tuple(r[7:10]), "up": tuple(r[10:13]),
            "radius": r[13], "friction_type": r[14], "friction_par": r[15], "friction_perp": r[16]}


def _powered_from(r):
    return dict(zip(("flags", "antigrav_strength", "offset", "height", "damp", "k1", "k0"), r))


def _susp_from(r):
    return dict(zip(("point_index", "clip", "extension", "compression"), r))


def _seat_from(r):
    s = {"label": r[0].rstrip(b"\0").decode("latin-1"), "marker": r[1].rstrip(b"\0").decode("latin-1"),
         "camera_marker": r[2].rstrip(b"\0").decode("latin-1"), "marker_index": r[3], "icon_text": r[4], "flags": r[5]}
    s.update(zip(("yaw_rate", "pitch_rate", "pitch_autolevel", "pitch_min", "pitch_max", "yaw_min", "yaw_max"), r[6:13]))
    s["camera_track"], s["ai_kinds"], s["weapon_tag"], s["enter_offset"] = r[13], r[14], r[15], tuple(r[16:19])
    return s


def _placement_from(r):
    p = dict(zip(("block_index", "type", "name_index", "flags", "variant", "team"), r[:6]))
    p["pos"], p["rot"] = tuple(r[6:9]), tuple(r[9:12])
    p["body_vitality"], p["bsp_mask"], p["mp_spawn_flags"] = r[12], r[13], r[14]
    return p


# ---------------------------------------------------------------------------------------------------------------------------------------
# collecting the data from the tags


def actor_seat_kinds(m):
    """9c P3: {lower case seat label: bit mask of the port actor kinds (actor_kinds.unit_kind, gameplay.h GP_*)} whose actor biped can enter a seat of that label: OpenCE
    units/units.c:2962 unit_has_animation_to_enter_seat -> unit_set_or_test_seat_and_weapon_label (:8151) asks the unit's animation graph for a `units` entry of the seat's label (_stricmp).
    The bipeds are the `unit` of the map's actor variants (actv), the ones campaign spawns are made of; a kind is set when ANY of its bipeds has the label (the port keys the rule by kind)."""
    masks = {}
    for t in m.tags:
        if t.cls != "actv" or not t.node["unit"]:
            continue
        unit = t.node["unit"].tag
        if unit.cls != "bipd" or not unit.node["animation graph"]:
            continue
        kind = actor_kinds.unit_kind(unit.path)
        for entry in unit.node["animation graph"].tag.node["units"]:
            label = (entry["label"] or "").lower()
            if label:
                masks[label] = masks.get(label, 0) | 1 << kind
    return masks


def dcmd_tables(models_pak, model_tag):
    """models.pak -> (marker names in DCMD order, shaders [(shader tag, permutation, base bitmap tag)], detail bitmap tags of the eligible entries,
    blob size) of one model.  The header layout is convert_models.py's: 4s, 8 u16, 2 u32, 2 f32, 9 u32 offsets, detail offset + count."""
    count = struct.unpack_from("<I", models_pak, 4)[0]
    for i in range(count):
        tag, offset, size = struct.unpack_from("<III", models_pak, 8 + 12 * i)
        if tag != model_tag:
            continue
        blob = models_pak[offset:offset + size]
        nodes, nmarkers, regions, perms, nshaders, geoms, parts, version = struct.unpack_from("<8H", blob, 4)
        offs = struct.unpack_from("<9I", blob, 36)
        markers_at, shaders_at = offs[3], offs[4]
        names = [blob[markers_at + 68 * k:markers_at + 68 * k + 32].split(b"\0")[0].decode("latin-1") for k in range(nmarkers)]
        shaders = [struct.unpack_from("<IHHI", blob, shaders_at + 16 * k) for k in range(nshaders)]
        shaders = [(s[0], s[1], s[3]) for s in shaders]
        detail = []
        if version >= 2:
            detail_at, detail_count = struct.unpack_from("<II", blob, 72)
            for k in range(detail_count):
                bitmap, su, sv, far, func, mask, flags = struct.unpack_from("<I3fBBH", blob, detail_at + 20 * k)
                if flags & 1:
                    detail.append(bitmap)
        return names, shaders, detail, size
    raise KeyError(f"model tag {model_tag} is not in models.pak")


def marker_index(names, marker):
    """first DCMD marker with that name, -1 none (convert_models.py writes permutation markers first, then the model-level ones)"""
    if not marker:
        return -1
    low = [n.lower() for n in names]   # OpenCE models.c compares marker names with _stricmp
    return low.index(marker.lower()) if marker.lower() in low else -1


FUNCTION_OUT = {"none": -1, "a out": 0, "b out": 1, "c out": 2, "d out": 3}   # attachment primary_scale_function_reference - 1 (objects.c attachments_new)


def sound_attachments(v, names):
    """The looping sound (lsnd) attachments of one object tag in the order of OpenCE objects.c attachments_new :3272-3370, which makes one
    game_looping_sound_new per lsnd attachment (game_sound.c :357-395: marker lookup, function index = primary scale function reference - 1).
    Each row: attachment index in the tag, lsnd tag index and path, marker name, its DCMD marker index (-1: none or '' = the model's node 0
    origin, objects.c object_get_marker_by_name :1979-1996 returns marker 1 at node 0 for an empty name), function (-1 none = always audible
    at scale 1, objects.c object_get_function_value :1556-1560; 0..3 = the object's `a out`..`d out`).  names: the DCMD marker names of the
    model (dcmd_tables).  The sound baker (tools/assets/vehicle_audio.py) turns these into vehsfx.bin; vehicles.json keeps them for review."""
    out = []
    for index, att in enumerate(v["attachments"]):
        if not att["type"] or att["type"].cls != "lsnd":
            continue
        function = att["primary scale"]
        if function not in FUNCTION_OUT:
            raise ValueError(f"{att['type'].path}: attachment function {function!r} is not a/b/c/d out or none")
        out.append({"index": index, "lsnd": att["type"].tag.index, "path": att["type"].path, "marker": att["marker"] or "",
                    "marker_index": marker_index(names, att["marker"]), "function": FUNCTION_OUT[function]})
    return out


def physics_of(node):
    """halotags phys node -> (physics dict, points, powered).  physics/physics_definitions.h physics_definition / mass_point_definition."""
    inertia = node["inertial matrix and inverse"]
    if len(inertia) != 2:
        raise ValueError("a phys tag has an inertia matrix and its inverse")
    p = {"mass": node["mass"], "moment_scale": node["moment scale"], "com": tuple(node["center of mass"]), "density": node["density"],
         "gravity_scale": node["gravity scale"], "ground_friction": node["ground friction"], "ground_depth": node["ground depth"],
         "ground_damp": node["ground damp fraction"], "ground_k1": node["ground normal k1"], "ground_k0": node["ground normal k0"],
         "water_friction": node["water friction"], "water_depth": node["water depth"], "water_density": node["water density"],
         "air_friction": node["air friction"], "xx": node["xx moment"], "yy": node["yy moment"], "zz": node["zz moment"], "radius": node["radius"],
         "inertia": tuple(inertia[0]["matrix"]), "inertia_inverse": tuple(inertia[1]["matrix"])}
    points = []
    for mp in node["mass points"]:
        friction = mp["friction type"]
        points.append({"powered_index": int(mp["powered mass point"]), "node": int(mp["model node"]), "flags": int(mp["flags"]), "mass": mp["mass"],
                       "position": tuple(mp["position"]), "forward": tuple(mp["forward"]), "up": tuple(mp["up"]), "radius": mp["radius"],
                       "friction_type": FRICTION_TYPES.index(friction) if friction in FRICTION_TYPES else int(friction),
                       "friction_par": mp["friction parallel scale"], "friction_perp": mp["friction perpendicular scale"]})
    powered = [{"flags": int(pm["flags"]), "antigrav_strength": pm["antigrav strength"], "offset": pm["antigrav offset"], "height": pm["antigrav height"],
                "damp": pm["antigrav damp fraction"], "k1": pm["antigrav normal k1"], "k0": pm["antigrav normal k0"]}
               for pm in node["powered mass points"]]
    if len(points) > MAX_POINTS or len(powered) > MAX_POWERED:
        raise ValueError(f"{len(points)} mass points / {len(powered)} powered exceed the OpenCE limits {MAX_POINTS} / {MAX_POWERED}")
    return p, points, powered


def damage_and_ai(v, coll, model, spheres):
    """DCVH v2 (CE fidelity F): the vehicle's body damage numbers (coll resistance, the unit's rider damage fraction), its hull spheres (the coll
    `pathfinding spheres` in the model frame, appended to `spheres`) and the AI pilot's numbers (vehi ai fields, the first weapon's actor firing
    parameters).  OpenCE: objects/damage.c object_damage_body :1158-1222 (maximum body vitality, body damage multiplier of the struck material,
    material modifier), :1338 body destroyed threshold, :1597-1630 child_damage_fraction pass-through, :234 resistance flags; ai/actors.c :1485
    ai_destination_radius, ai/actor_moving.c :1061 ai_avoidance_distance, ai/actions.c :2378 ai_charge_repeat_time, :2479 ai_strafing_stop_range,
    ai/actor_combat.c :441 the firing variant (the weapon's actor firing parameters)."""
    import collision_parts as cp
    out = {k: 0.0 for k in V2_BODY_KEYS + V2_AI_KEYS + DRIVER_KEYS}
    out.update(coll_flags=0, hull_body_mult=1.0, hull_material=0xFFFF, first_sphere=len(spheres), sphere_count=0)
    out["accel_milli"] = max(0, min(65535, round(float(v["acceleration scale"]) * 1000.0)))   # the object's `acceleration scale` (damage.c:1049-1117 vehicle_accelerate), in thousandths; 0 (the ships) takes no knock
    out["child_damage_fraction"] = float(v["rider damage fraction"])
    out["ai_destination_radius"] = float(v["ai destination radius"])
    out["ai_avoidance_distance"] = float(v["ai avoidance distance"])
    out["ai_strafing_stop_range"] = float(v["ai strafing abort range"])
    out["ai_charge_repeat_time"] = float(v["ai charge repeat timeout"])
    # v3 (VEHICLES P4): the ground driver's numbers (ai/actor_moving.c actor_move_update :3184-3248, actor_path_input_new :543-552)
    out["ai_sideslip_distance"] = float(v["ai sideslip distance"])
    out["ai_steering_max_angle"] = float(v["ai steering maximum"])
    out["ai_throttle_max"] = float(v["ai throttle maximum"])
    out["ai_oversteer_lo"], out["ai_oversteer_hi"] = (float(x) for x in v["ai oversteering bounds"])
    out["ai_pathfinding_radius"] = float(v["ai pathfinding radius"])
    weapon = v["weapons"][0]["weapon"] if len(v["weapons"]) else None
    actv = weapon.tag.node["actor firing parameters"] if weapon else None
    if actv:
        a = actv.tag.node
        out["ai_fire_range"] = float(a["maximum firing distance"])
        out["ai_combat_lo"], out["ai_combat_hi"] = (float(x) for x in a["desired combat range"])
        out["ai_melee_range"] = float(a["melee range"])
    if coll is None:
        return out
    c = coll.node
    names = ht.schema().defs["MaterialType"]["options"]
    out["body_vitality"] = float(c["maximum body vitality"])
    out["body_destroyed_threshold"] = float(c["body destroyed threshold"])
    out["coll_flags"] = int(c["flags"])
    mats = c["materials"]
    hull = int(c["indirect damage material"])
    hull = hull if 0 <= hull < len(mats) else (0 if len(mats) else -1)
    if hull >= 0:
        mt = mats[hull]["material type"]
        out["hull_body_mult"] = float(mats[hull]["body damage multiplier"])
        out["hull_material"] = names.index(mt) if isinstance(mt, str) else int(mt)
    world = []
    for n in model.node["nodes"]:
        local = cp.local_matrix(n["default rotation"], n["default translation"])
        parent = n["parent node index"]
        world.append(local if parent < 0 else cp.matmul(world[parent], local))
    for s in c["pathfinding spheres"]:
        node = int(s["node"])
        centre = cp.apply(world[node], s["center"]) if 0 <= node < len(world) else list(s["center"])
        spheres.append({"pos": tuple(float(x) for x in centre), "radius": float(s["radius"])})
    out["sphere_count"] = len(spheres) - out["first_sphere"]
    return out


def ship_extra_masks(scn, map_name):
    """{scenario object name index: extra BSP mask bits} from the map module's SHIP_EXTRA_BSPS {object name: (BSP indices)}.  Work item J2b (a50): OpenCE keeps an object wherever a script
    puts it (hs object_teleport, a recording): the Pelican that is placed in the exterior is teleported to the hangar flags (pelican_hangar_a / _b, which lie under the exterior and outside every
    BSP box) and flies into the hangar BSP, which is the one loaded while that script runs. The port creates a vehicle only in the BSPs its mask names, so these BSPs are added to the mask of the
    named ship's placements (here and in vehicle_audio.py, which wants the ship's loops in the same areas). a30 has none: its vehicles.bin is unchanged. b30 has none either (a first pass added b30b for its shaft A ships; they fly while b30a is loaded, campaign_maps/b30.py "No SHIP_EXTRA_BSPS")."""
    import campaign_maps
    object_names = [str(n["name"]) for n in scn["object names"]]
    return {object_names.index(name): sum(1 << b for b in bsps) for name, bsps in dict(getattr(campaign_maps.load(map_name), "SHIP_EXTRA_BSPS", {})).items()}


def never_created_names(scn, map_name):
    """{scenario object name index} from the map module's NEVER_CREATED_VEHICLES (object names). Work item K2 (b30): a placement that is `not placed` and that no script creates (b30's
    seven falling boxes are only object_teleport'ed, hs_library_external.c hs_object_teleport :1037 does nothing for an object that is not there) can never exist, so it gets no BSP
    (bsp_mask 0xFFFF: src/level.c vehicle_models_load loads no model for it and vehicles_reconcile never creates it). tests/test_b30_ships.py proves from the compiled scripts that nothing
    creates the named objects. A map without the attribute (a30, a50) is unchanged."""
    import campaign_maps
    names = {str(n["name"]): i for i, n in enumerate(scn["object names"])}
    return {names[name] for name in tuple(getattr(campaign_maps.load(map_name), "NEVER_CREATED_VEHICLES", ()))}


def collect(m, root):
    """cache map (halotags) + assets_build/<map> -> (model dict for pack(), report dict).  Raises on anything the spec calls a build failure."""
    from convert_collision import read_pak
    import sfx_areas as sa
    scn = m.find("scnr")[0].node
    by_index = {t.index: t for t in m.tags}
    pak = read_pak(root)
    models_pak = (root / "models.pak").read_bytes()
    anims_pak = (root / "anims.pak").read_bytes() if (root / "anims.pak").exists() else b""
    chief = next((t for t in m.tags if t.cls == "bipd" and t.path == PLAYER_BIPED), None)
    if chief is None or not chief.node["animation graph"]:
        raise ValueError(f"the map has no {PLAYER_BIPED} biped: no rider graph to bake enter offsets from")
    chief_antr = chief.node["animation graph"].tag
    chief_anims = al.load_antr(pak[chief_antr.index][1])[1]
    chief_index = ca.usable_index(chief_anims)
    chief_seats = {(s["label"] or "").lower(): s for s in chief_antr.node["units"]}

    seat_kinds = actor_seat_kinds(m)   # 9c P3: which actor kinds have each seat's enter animation (dcvh_seat_t.ai_kinds)
    types, physics, points, powered, susp, seats = [], [], [], [], [], []
    spheres = []   # DCVH v2: the hull spheres of every type (damage_and_ai)
    tracks, track_of = [], {}
    report = {"types": [], "chief_antr": chief_antr.path}
    missing = []
    for k, entry in enumerate(scn["vehicle palette"]):
        tag = entry["name"].tag
        v = tag.node
        model = v["model"].tag
        antr = v["animation graph"].tag if v["animation graph"] else None
        phys = v["physics"].tag if v["physics"] else None
        coll = v["collision model"].tag if v["collision model"] else None
        if antr is None or phys is None or antr.index not in pak:
            raise ValueError(f"{tag.path}: needs an animation graph and a physics tag in tags.pak")
        names, shaders, detail, model_bytes = dcmd_tables(models_pak, model.index)
        p, pts, pw = physics_of(phys.node)
        vtype = v["vehicle type"]
        vtype = VEHICLE_TYPES.index(vtype) if vtype in VEHICLE_TYPES else int(vtype)
        _, anims = al.load_antr(pak[antr.index][1], model_nodes=model.node["nodes"])
        index = ca.usable_index(anims)
        _, vinfo = ca.bake_vehicle(antr.node, anims, index)
        aim = ca.vehicle_aim(antr.node, anims, index)   # 9c AIM: the turret's aiming screen (DCVH v4)
        vinfo["aim"] = aim
        sus = vinfo["suspensions"]
        # attachments: the light markers the engine blinks (vehicle functions headlights / taillights) and the engine sound's marker
        headlight = taillight = engine = -1
        for att in v["attachments"]:
            if not att["type"]:
                continue
            marker, cls, path = att["marker"], att["type"].cls, att["type"].path.lower()
            if cls == "ligh" and "headlight" in path and headlight < 0:
                headlight = marker_index(names, marker)
            elif cls == "ligh" and "taillight" in path and taillight < 0:
                taillight = marker_index(names, marker)
            elif cls == "lsnd" and engine < 0:
                engine = marker_index(names, marker)
        sounds = sound_attachments(v, names)
        cutoffs = (model.node["super high detail cutoff"], model.node["high detail cutoff"], model.node["medium detail cutoff"],
                   model.node["low detail cutoff"], model.node["super low detail cutoff"])   # halotags names are reversed vs index (spec D9)
        cutoffs = invented_far_cutoff(model.path, cutoffs)
        first_seat = len(seats)
        weapon = v["weapons"][0]["weapon"].tag.index if len(v["weapons"]) and v["weapons"][0]["weapon"] else NONE
        enterable = []
        for s in v["seats"]:
            label = s["label"] or ""
            row = {"label": label, "marker": s["marker name"] or "", "camera_marker": s["camera marker name"] or "",
                   "marker_index": marker_index(names, s["marker name"]), "icon_text": int(s["hud text message index"]), "flags": int(s["flags"]),
                   "yaw_rate": s["yaw rate"] * DEG / TICKS, "pitch_rate": s["pitch rate"] * DEG / TICKS, "pitch_autolevel": s["pitch auto level"],
                   "pitch_min": s["pitch range"][0], "pitch_max": s["pitch range"][1], "yaw_min": s["yaw minimum"], "yaw_max": s["yaw maximum"],
                   "camera_track": -1, "weapon_tag": weapon if int(s["flags"]) & SEAT_GUNNER else NONE, "enter_offset": (0.0, 0.0, 0.0),
                   "ai_kinds": seat_kinds.get(label.lower(), 0)}
            if len(s["camera tracks"]):
                trak = s["camera tracks"][0]["track"].tag   # camera/following_camera.c: MIN(0, count - 1), the first track only
                if trak.index not in track_of:
                    pts_ = [tuple(c["position"]) for c in trak.node["control points"]]
                    if len(pts_) != 9:
                        raise ValueError(f"{trak.path}: {len(pts_)} control points, the table holds 9")
                    track_of[trak.index] = len(tracks)
                    tracks.append(pts_)
                    report.setdefault("camera_tracks", []).append(trak.path)
                row["camera_track"] = track_of[trak.index]
            cseat = chief_seats.get(label.lower())
            root_offset = None
            if cseat is not None:
                _, enter_clip = ca.seat_clips(cseat, chief_index)
                root_offset = ca.seat_enter_root(chief_anims, enter_clip)
            if root_offset is None:
                row["flags"] |= SEAT_NOT_ENTERABLE
            else:
                row["enter_offset"] = root_offset
            enterable.append(root_offset is not None)
            seats.append(row)
        need = REQUIRED_ENTERABLE.get(tag.path, ())
        lost = [s["label"] for s, ok in zip(v["seats"], enterable) if (s["label"] or "").lower() in need and not ok]
        if lost:
            missing.append((tag.path, lost))
        types.append({
            "path": tag.path, "vehi_tag": tag.index, "model_tag": model.index, "antr_tag": antr.index, "phys_tag": phys.index,
            "coll_tag": coll.index if coll else NONE, "vehicle_type": vtype, "type_flags": TYPE_PHYS_OLD if p["radius"] > 0 else 0,
            "vehicle_flags": int(v["vehicle flags"]), "unit_flags": int(v["unit flags"]), "max_fwd": v["maximum forward speed"],
            "max_rev": v["maximum reverse speed"], "accel": v["speed acceleration"], "decel": v["speed deceleration"],
            "turn_left": v["maximum left turn"] * DEG, "turn_right": v["maximum right turn"] * DEG, "wheel_circumference": v["wheel circumference"],
            "turn_rate": v["turn rate"] * DEG, "blur_speed": v["blur speed"], "slide_max_left": v["maximum left slide"],
            "slide_max_right": v["maximum right slide"], "slide_accel": v["slide acceleration"], "slide_decel": v["slide deceleration"],
            "flip_min": v["minimum flipping angular velocity"], "flip_max": v["maximum flipping angular velocity"],
            "bounding_radius": v["bounding radius"], "bounding_offset": tuple(v["bounding offset"]), "seat_accel_scale": tuple(v["seat acceleration scale"]),
            "powered_seat_up": v["powered seats"][0]["driver powerup time"] if len(v["powered seats"]) else 0.0,
            "powered_seat_down": v["powered seats"][0]["driver powerdown time"] if len(v["powered seats"]) else 0.0,
            "first_point": len(points), "point_count": len(pts), "first_powered": len(powered), "powered_count": len(pw),
            "first_susp": len(susp), "susp_count": len(sus), "first_seat": first_seat, "seat_count": len(v["seats"]),
            "steering_clip": vinfo["steering"], "ground_speed_clip": vinfo["ground_speed"], "steer_yaw_bound": vinfo["yaw_bound"],
            "door_open": vinfo["door_open"], "door_close": vinfo["door_close"],   # unit_open / unit_close clips (DCN2 index + 1, 0 none), work item F
            "steer_frames": vinfo["steering_frames"], "speed_frames": vinfo["ground_speed_frames"], "marker_engine": engine,
            "marker_headlight": headlight, "marker_taillight": taillight, "icon_text": int(v["hud text message index"]), "lod_cutoff": tuple(cutoffs),
            **{k: aim[k[4:] if k != "aim_clip" else "clip"] for k in AIM_KEYS},
            **damage_and_ai(v, coll, model, spheres)})
        physics.append(p)
        points.extend(pts)
        powered.extend(pw)
        susp.extend({"point_index": x["point"], "clip": x["clip"], "extension": x["extension"], "compression": x["compression"]} for x in sus)
        report["types"].append({"path": tag.path, "model_tag": model.index, "antr_tag": antr.index, "seats": len(v["seats"]),
                                "enterable": [s["label"] for s, ok in zip(v["seats"], enterable) if ok],
                                "not_enterable": [s["label"] for s, ok in zip(v["seats"], enterable) if not ok], "vehicle": vinfo,
                                "shaders": shaders, "detail_bitmaps": detail, "model_bytes": model_bytes, "physics_old": p["radius"] > 0,
                                "sound_attachments": sounds})
    if missing:
        raise ValueError("the Chief's antr has no enter clip for these vehicle seats (OpenCE could not enter either, so the baker will not guess "
                         f"an offset): {missing}")

    boxes = []
    for e in scn["structure bsps"]:
        short = e["structure bsp"].path.split("\\")[-1]
        path = root / "bsp" / f"{short}.dcb"
        boxes.append(sa.chunk_boxes(path) if path.exists() else None)
    import campaign_maps
    margin = float(getattr(campaign_maps.load(root.name), "VEHICLE_BSP_MARGIN", VEHICLE_BSP_MARGIN))
    def bsp_mask_of(pos):
        mask = 0
        for b, box in enumerate(boxes):
            if box is not None and ((box[0] - margin <= pos) & (pos <= box[1] + margin)).all(1).any():
                mask |= 1 << b
        return mask

    flight_mask = ship_extra_masks(scn, root.name)   # work item J2b, see ship_extra_masks
    inert = never_created_names(scn, root.name)      # work item K2, see never_created_names
    placements, outside = [], 0
    for block, pl in enumerate(scn["vehicles"]):
        pos = tuple(pl["position"])
        mask = bsp_mask_of(pos)
        outside += mask == 0
        mask |= flight_mask.get(int(pl["name"]), 0)
        never = int(pl["name"]) in inert
        if never and not int(pl["not placed"]) & 1:
            raise ValueError(f"vehicle placement {block}: NEVER_CREATED_VEHICLES names an object that is placed from the start (it exists without any script)")
        placements.append({"block_index": block, "type": int(pl["type"]), "name_index": int(pl["name"]), "flags": int(pl["not placed"]) & 0xFFFF,
                           "variant": int(pl["desired permutation"]), "team": int(pl["multiplayer team index"]), "pos": pos,
                           "rot": tuple(pl["rotation"]), "body_vitality": pl["body vitality"], "bsp_mask": 0xFFFF if never else mask or 0xFFFF,
                           "mp_spawn_flags": (int(pl["multiplayer spawn flags"]) & 0xFFFF) if getattr(m, "is_pc", False) else 0})
        if never: placements[-1]["never_created"] = True   # not packed: the budget leaves it out of every BSP
        if not 0 <= placements[-1]["type"] < len(types):
            raise ValueError(f"vehicle placement {block}: palette index {placements[-1]['type']} outside the palette")
    report["placements_outside_every_bsp"] = outside
    report["placements_never_created"] = sum(1 for p in placements if p.get("never_created"))

    matg = m.find("matg")[0].node
    names = ht.schema().defs["MaterialType"]["options"]
    materials = []
    for k, mat in enumerate(matg["materials"]):
        materials.append((mat["ground friction scale"], mat["ground friction normal k1 scale"], mat["ground friction normal k0 scale"],
                          mat["ground depth scale"], mat["ground damp fraction scale"]))
    report["materials"] = {names[k] if k < len(names) else str(k): list(row) for k, row in enumerate(materials)}

    model = {"types": types, "physics": physics, "points": points, "powered": powered, "suspension": susp, "seats": seats, "placements": placements,
             "camera_tracks": tracks, "materials": materials, "spheres": spheres}
    report["anims_pak_bytes"] = len(anims_pak)
    return model, report


# ---------------------------------------------------------------------------------------------------------------------------------------
# the budget report (spec "Disc, RAM and VRAM budget"): every limit fails the build


def bitmap_bytes(root):
    """tag -> list of the DC byte size of each bitmap data (bitmaps.json)"""
    path = root / "bitmaps.json"
    if not path.exists():
        return {}
    return {b["tag"]: [d.get("bytes", 0) for d in b["data"]] for b in json.loads(path.read_text()) if "data" in b}


def budget(model, report, root, blob):
    """Fill report['budget'] and raise on a failed threshold.  VRAM per BSP: the unique base bitmaps (and eligible detail bitmaps) of every shader of every
    vehicle type with a placement in that BSP (0xFFFF counts for each BSP: a script may create it in either), summed from bitmaps.json; it leaves out
    lightmaps and the multipurpose maps the port does not load."""
    sizes = bitmap_bytes(root)
    models_json = {r["tag"]: r for r in json.loads((root / "models.json").read_text())} if (root / "models.json").exists() else {}
    per_type = []
    for t, info in zip(model["types"], report["types"]):
        bitmaps = {}
        for shader_tag, perm, base in info["shaders"]:
            if base != NONE and base in sizes:
                data = sizes[base]
                bitmaps[base] = data[min(perm, len(data) - 1)] if data else 0
        for base in info["detail_bitmaps"]:
            if base != NONE and base in sizes:
                bitmaps[base] = sum(sizes[base][:1])
        lod = models_json.get(t["model_tag"], {}).get("vehicle_lod")
        per_type.append({"path": t["path"], "bitmaps": bitmaps, "bitmap_bytes": sum(bitmaps.values()), "model_bytes": info["model_bytes"],
                         "triangles_total": models_json.get(t["model_tag"], {}).get("triangles"), "lod": lod})
        info["lod"] = lod
    live = [p for p in model["placements"] if not p.get("never_created")]   # K2: a placement no script creates loads nothing
    used = {p["type"] for p in live}
    bsp_count = max([p["bsp_mask"].bit_length() for p in live if p["bsp_mask"] != 0xFFFF] + [1])
    vram = {}
    for b in range(bsp_count):
        unique = {}
        for p in live:
            if p["bsp_mask"] == 0xFFFF or p["bsp_mask"] >> b & 1:
                unique.update(per_type[p["type"]]["bitmaps"])
        vram[b] = sum(unique.values())
    vehicle_models = sum(x["model_bytes"] for x in per_type) + sum(sum(x["bitmaps"].values()) for x in per_type)
    anims = _vehicle_anim_bytes(root, model)
    report["budget"] = {"vehicles_bin_bytes": len(blob), "models_and_bitmaps_bytes": vehicle_models, "anims_bytes": anims, "vram_per_bsp": vram,
                        "per_type": per_type, "types_used_by_a_placement": sorted(used)}
    failed = []
    if len(blob) > LIMIT_FILE:
        failed.append(f"vehicles.bin {len(blob)} B > {LIMIT_FILE}")
    if vehicle_models > LIMIT_MODEL_BITMAP:
        failed.append(f"vehicle models + bitmaps {vehicle_models} B > {LIMIT_MODEL_BITMAP}")
    if anims > LIMIT_ANIMS:
        failed.append(f"vehicle anims growth {anims} B > {LIMIT_ANIMS}")
    over = {b: v for b, v in vram.items() if v > LIMIT_VRAM_PER_BSP}
    if over:
        failed.append(f"vehicle textures per BSP {over} B > {LIMIT_VRAM_PER_BSP}")
    report["budget"]["failed"] = failed
    return failed


def _vehicle_anim_bytes(root, model):
    """bytes anims.pak spends on the vehicles: their DCN2 graphs, DCAR maps and DCVS blobs (vehicle kind), without the biped graphs that were baked
    anyway (the DCVS rider rows are counted, they are the only new data of a rider graph)."""
    path = root / "anims.pak"
    if not path.exists():
        return 0
    d = path.read_bytes()
    count = struct.unpack_from("<I", d, 4)[0]
    rows = {k: (o, s) for k, o, s in (struct.unpack_from("<III", d, 8 + 12 * i) for i in range(count))}
    total = 0
    for t in model["types"]:
        for key in (ca.GRAPH_KEY | t["antr_tag"], t["model_tag"], ca.VEHICLE_KEY | t["antr_tag"]):
            if key in rows:
                total += rows[key][1]
    for key, (o, s) in rows.items():   # rider rows on the biped graphs: DCVS kind 1
        if key & 0xE0000000 == ca.VEHICLE_KEY and d[o:o + 4] == b"DCVS" and struct.unpack_from("<H", d, o + 6)[0] == 1:
            total += s
    return total


def print_report(model, report, blob):
    names = ht.schema().defs["MaterialType"]["options"]
    print(f"vehicles.bin {len(blob)} B: {len(model['types'])} types, {len(model['points'])} points, {len(model['powered'])} powered, "
          f"{len(model['suspension'])} suspension rows, {len(model['seats'])} seats, {len(model['placements'])} placements, "
          f"{len(model['camera_tracks'])} camera tracks, {len(model['materials'])} materials")
    for t, info, b in zip(model["types"], report["types"], report["budget"]["per_type"]):
        lod = info.get("lod")
        slot = f"near {lod['near_tris']} far {lod['far_tris']} (slot {lod['near_slot_name']} -> {lod['far_slot']})" if lod else "not a gameplay-LOD model (no placement)"
        print(f"  type {t['path']:36} {VEHICLE_TYPES[t['vehicle_type']]:11} {'OLD physics' if t['type_flags'] & TYPE_PHYS_OLD else 'mass points':11} "
              f"{t['point_count']:2} pts {t['powered_count']} pw {t['susp_count']} susp {t['seat_count']:2} seats "
              f"({len(info['enterable'])} enterable) cutoffs {tuple(round(c) for c in t['lod_cutoff'])}")
        print(f"       {slot}; model {b['model_bytes'] / 1024:.0f} KB, textures {b['bitmap_bytes'] / 1024:.0f} KB ({len(b['bitmaps'])} bitmaps)")
        print(f"       body {t.get('body_vitality', 0):g} (coll flags {t.get('coll_flags', 0):#x}, hull material {t.get('hull_material', 0xFFFF)} x{t.get('hull_body_mult', 1):g}, "
              f"rider fraction {t.get('child_damage_fraction', 0):g}), {t.get('sphere_count', 0)} hull spheres; ai destination {t.get('ai_destination_radius', 0):g} "
              f"avoid {t.get('ai_avoidance_distance', 0):g} strafe stop {t.get('ai_strafing_stop_range', 0):g} charge {t.get('ai_charge_repeat_time', 0):g} s "
              f"fire {t.get('ai_fire_range', 0):g} combat {t.get('ai_combat_lo', 0):g}-{t.get('ai_combat_hi', 0):g} melee {t.get('ai_melee_range', 0):g}")
    bud = report["budget"]
    print(f"vehicle textures per BSP: " + ", ".join(f"bsp {k} {v / 1024:.0f} KB" for k, v in bud["vram_per_bsp"].items())
          + f" (limit {LIMIT_VRAM_PER_BSP // 1024} KB); models + bitmaps {bud['models_and_bitmaps_bytes'] / 1024:.0f} KB (limit {LIMIT_MODEL_BITMAP // 1024});"
          f" anims {bud['anims_bytes'] / 1024:.0f} KB (limit {LIMIT_ANIMS // 1024})")
    print("ground material scales (friction, k1, k0, depth, damp; 0 = none) that differ from none:")
    for k, row in enumerate(model["materials"]):
        if any(x > 0 for x in row):
            print(f"  {k:2} {names[k] if k < len(names) else k:22} " + " ".join(f"{x:7.3f}" for x in row))


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--map", default="a30")
    parser.add_argument("--report-only", action="store_true", help="collect and print, write nothing")
    args = parser.parse_args(argv)
    import build_map   # the build steps' rule for which maps bake vehicles.bin: a campaign module's VEHICLES, or a multiplayer map that places them (F15.v MP_VEHICLE_MAPS)
    if not build_map.has_vehicles(args.map):
        raise SystemExit(f"{args.map}: neither a campaign module with VEHICLES = True nor a multiplayer vehicle map; vehicles.bin is for a map with gameplay vehicles only")
    root = ht.ROOT / "assets_build" / args.map
    m = ht.load_map(args.map)
    model, report = collect(m, root)
    blob = pack(model)
    again = unpack(blob)
    if pack(again) != blob:
        raise ValueError("vehicles.bin does not read back to the same bytes")
    failed = budget(model, report, root, blob)
    print_report(model, report, blob)
    if failed:
        raise SystemExit("vehicle budget failed: " + "; ".join(failed))
    if not args.report_only:
        (root / "vehicles.bin").write_bytes(blob)
        (root / "vehicles.json").write_text(json.dumps({"model": again, "report": report}, indent=1, default=lambda o: list(o)) + "\n")
        print(f"wrote {root / 'vehicles.bin'} ({len(blob)} bytes) and vehicles.json")


if __name__ == "__main__":
    main()
