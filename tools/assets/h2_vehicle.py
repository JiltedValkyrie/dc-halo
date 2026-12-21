#!/usr/bin/env python3
r"""MULTIPLAYER: a Halo 2 vehicle for a hosted Halo 2 arena, read from the arena's own map.

The vehicle-imports step (mp_banshee.py) copies a Halo CE campaign vehicle from a built map folder
(its "donor"). A Halo 2 vehicle has no built folder, so this module makes the same dict
mp_banshee.load_donor returns, from the Halo 2 map: tag rows, one model row, its textures, the
vehicle type with its seat, and the collision parts. mp_banshee's own import and append steps then
run on it unchanged. The gun's weapons.bin records are made by mp_banshee.append_h2_gun from
gun_numbers() below.

What is read from the map (h2map.py readers; offsets cited where they are used):
  model      the render model's nodes, the near and far levels of its first region's first
             permutation, its markers (mode +0x58), its shaders' base maps with the bump baked in
             (h2_weapon_model.shader_picture), VQ coded at MAX_SIDE at most;
  seat       the vehi seat block (+0x1C8): flags, marker names, pitch limits and rates;
  collision  the coll bsps of permutation 0 (h2_objects.collision_bsps, groups ("vehi",)), the
             lowest of them as the one mass point, and the coll pathfinding spheres as the hull;
  health     the hlmt damage info: maximum body and shield (h2_weapon.HLMT_DAMAGE_INFO);
  gun        h2_weapon.read_weapon: the fire mode, the rate of fire and its ramp, the error, the
             bullet's speed, range and damage, the firing effect's sound;
  armor      the hlmt damage info's material and its armor type: every Halo 2 damage row holds
             Halo 2's multiplier against it in the turret's hull material column
             (mp_h2_weapons.MAT_TURRET_HULL).

Not read (each a tracker row): the animation graph (the runtime yaws `arm` and pitches `gun` from the gun's aim, src/level.c pose_h2_turret), the
Halo 2 enter clip (the player enters at the seat marker), the seat's yaw fields (the seat turns
freely: +0x88 / +0x8C, +-5 degrees, is the seated AI actor's aiming cone, unknown_050650.cpp
:355-362, not a gunner's limit; +0x9C / +0xA0, 90 and 60 degrees, are the entry cone and facing
angles), the hlmt's fade and detail fields (+0x28 / +0x2C: 25 and 20 wu; +0x34..+0x40: 15, 10,
5, 2, a projected size)."""
import math
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import h2_chief as hc  # noqa: E402
import h2_objects as h2o  # noqa: E402
import h2_weapon  # noqa: E402
import h2_weapon_model as wm  # noqa: E402
import mp_h2_weapons  # noqa: E402

BS = chr(92)
NONE = 0xFFFFFFFF
TURRET = BS.join(("objects", "vehicles", "h_turret_ap", "h_turret_ap"))
TURRET_GUN = BS.join(("objects", "vehicles", "h_turret_ap", "weapon", "h_turret_ap"))
MAX_SIDE = 256                 # texture side cap, the Halo 2 weapon models' (h2_weapon_model)
NEAR_LEVEL = 3                 # Halo 2 level of detail index drawn near (948 vertices)
FAR_LEVEL = 0                  # and far (545 vertices); the 1,262-vertex level is not baked
RUNTIME_MARKERS = ("gunner", "camera", "primary_trigger")
SEAT_LABEL = "W-gunner"        # the player graph's seat clips: it has no Halo 2 seat
TURRET_TYPE = 6                # export_vehicles VEHICLE_TYPES "turret" (src/vehicle.h)
# The Halo CE Warthog's detail cutoffs in wu (bloodgulch vehicles.bin), so the turret changes
# to its far model at the same 50 wu as the host's vehicles (lod_cutoff[1], src/vehicle.c
# vehicle_lod). Halo 2 picks a level by the model's size on screen (hlmt +0x34..+0x40), which
# the port's distance cutoffs cannot hold.
LOD_CUTOFF = (0.0, 50.0, 80.0, 120.0, 250.0)
TICKS = 30.0
DEG = math.pi / 180.0

# mode +0x58: marker groups, 12 B (string id, markers block at +4); a marker is 36 B
MODE_MARKER_GROUPS = 0x58
GROUP_BYTES = 12
MARKER_BYTES = 36
# vehi +0x1C8: seats, 0xB0 B each
VEHI_SEATS = 0x1C8
SEAT_BYTES = 0xB0
SEAT_FLAGS = 0x00              # u32: bit 3 gunner, bit 4 third person camera (0x18 here)
SEAT_LABEL_SID = 0x04          # h_turret_ap_d
SEAT_MARKER_SID = 0x08         # gunner
SEAT_CAMERA_SID = 0x60         # camera
# LIKELY (tag data, no decomp reader): f32 yaw rate, pitch rate (60, 60), degrees a second
SEAT_RATES = 0x44
# LIKELY (tag data, no decomp reader; the camera string id reads at +0x60): f32 pitch minimum,
# maximum, radians (-50, +50 degrees)
SEAT_PITCH = 0x6C
NO_YAW_LIMIT = (0.0, 0.0)      # dcvh_seat_t yaw range 0: no clamp (src/level.c seat view)
DCMD_MARKER = struct.Struct("<32shBB4f3f4x")   # convert_models.py marker row, 68 B
ALWAYS = 0xFF                  # marker region / permutation: always present
# object +0x38: the hlmt datum; hlmt +0x0C: the coll datum (h2_objects, CONFIRMED)
OBJECT_MODEL = 0x38
HLMT_COLL = 0x0C
# coll +0x24: pathfinding spheres, 0x14 B each: node s16, flags u16, centre f32 x3 (node space),
# radius f32. LIKELY from the tag data: the block after the regions (+0x1C, CONFIRMED), one element
# on the turret (node 0, centre z 0.23, radius 0.42), the nodes block 0x14 B later at +0x2C.
COLL_SPHERES = 0x24
SPHERE = struct.Struct("<hH3ff")
# The one mass point: Halo 2 has none (its physics is the hlmt's Havok model, not read). Its radius
# and the ground depth are equal, so the collision's lowest point rests on the floor and the value
# does not move the turret (src/vehicle.c drop_to_ground). The value is the Halo CE campaign gun
# turret's physics `ground depth` (vehicles\c gun turret\c gun turret, a50 vehicles.bin).
GROUND_DEPTH = 0.15
POINT_RADIUS = GROUND_DEPTH

# The virtual donor's tag numbers: rows of its synthetic tagindex
DONOR_VEHI, DONOR_MODE, DONOR_COLL, DONOR_WEAP, DONOR_PROJ = range(5)
DONOR_BITMAPS = 5


class H2VehicleError(ValueError):
    pass


def fourcc(name):
    return name.encode("latin-1")[::-1]


# ---------------------------------------------------------------------------------------- reads
def render_markers(mp, model_path):
    """[dict(name, node, translation, rotation)] of the model's markers, the first instance each"""
    out = []
    groups, at = mp.block(mp.tag_offset("mode", model_path), MODE_MARKER_GROUPS)
    for g in range(groups):
        name = mp.sid(mp.u32(at + GROUP_BYTES * g))
        count, first = mp.block(at + GROUP_BYTES * g, 4)
        if not count:
            continue
        _region, _perm, node, _pad = struct.unpack_from("<4b", mp.m, first)
        translation = struct.unpack_from("<3f", mp.m, first + 4)
        rotation = struct.unpack_from("<4f", mp.m, first + 16)
        out.append(dict(name=name, node=node, translation=translation, rotation=rotation))
    return out


def seat_rows(mp, vehi_path):
    """The vehi seats: flags, label, marker, camera marker, rates and limits"""
    out = []
    count, at = mp.block(mp.tag_offset("vehi", vehi_path), VEHI_SEATS)
    for k in range(count):
        s = at + SEAT_BYTES * k
        yaw_rate, pitch_rate = struct.unpack_from("<2f", mp.m, s + SEAT_RATES)
        out.append(dict(flags=mp.u32(s + SEAT_FLAGS),
                        label=mp.sid(mp.u32(s + SEAT_LABEL_SID)),
                        marker=mp.sid(mp.u32(s + SEAT_MARKER_SID)),
                        camera=mp.sid(mp.u32(s + SEAT_CAMERA_SID)),
                        yaw_rate=yaw_rate * DEG / TICKS,
                        pitch_rate=pitch_rate * DEG / TICKS,
                        pitch=struct.unpack_from("<2f", mp.m, s + SEAT_PITCH)))
    return out


def vitality(mp, vehi_path):
    """(maximum body, maximum shield) of the vehicle's hlmt damage info (h2_weapon offsets)."""
    hlmt = mp.ref_name(mp.u32(mp.tag_offset("vehi", vehi_path) + OBJECT_MODEL))
    count, info = mp.block(mp.tag_offset("hlmt", hlmt), h2_weapon.HLMT_DAMAGE_INFO)
    if count < 1:
        raise H2VehicleError(f"{hlmt}: no damage info")
    body = struct.unpack_from("<f", mp.m, info + h2_weapon.DAMAGE_BODY)[0]
    shield = struct.unpack_from("<f", mp.m, info + h2_weapon.DAMAGE_SHIELD)[0]
    return body, shield


# hlmt damage info element: +0x04 the body's material name, a string id of the globals'
# materials (LIKELY from the tag data: hard_metal_thick_hum_turretap on the turret)
DAMAGE_MATERIAL = 0x04


def hull_armor(mp, vehi_path):
    """(material, armor type) of the vehicle's body (the hlmt damage info's material)."""
    hlmt = mp.ref_name(mp.u32(mp.tag_offset("vehi", vehi_path) + OBJECT_MODEL))
    count, info = mp.block(mp.tag_offset("hlmt", hlmt), h2_weapon.HLMT_DAMAGE_INFO)
    if count < 1:
        raise H2VehicleError(f"{hlmt}: no damage info")
    name = mp.sid(mp.u32(info + DAMAGE_MATERIAL))
    armor = next((a for n, a, _b in h2_weapon.global_materials(mp) if n == name), None)
    return name, armor


def fire_sound(gun):
    """The one sound the gun's firing effect plays (h2_weapon.read_weapon 'fire_sounds')."""
    sounds = gun["fire_sounds"]
    if len(sounds) != 1:
        raise H2VehicleError(f"the firing effect plays {len(sounds)} sounds; one is read")
    return sounds[0]


def gun_fire_sound(mp, gun_path):
    """The snd! name of the gun's fire sound, read from its barrel's first firing effect."""
    table = h2_weapon.damage_table(mp)
    gun = h2_weapon.read_weapon(mp, gun_path, table, h2_weapon.spartan(mp))
    return fire_sound(dict(fire_sounds=barrel_fire_sounds(mp, gun["barrels"][0])))


def barrel_fire_sounds(mp, barrel):
    effects = [e for e in barrel["firing_effects"] if e]
    return h2_weapon.effect_sounds(mp, effects[0]) if effects else []


# proj +0xD8: unnamed f32; while it and the maximum range are 0 and both speed fields are set, the
# game removes the bullet once it has flown the air damage range's far end (PROJ_SPEED_INITIAL,
# +0x16C: 80 wu on the turret bullet), projectiles.cpp:244-245 and :1965-1987
PROJ_EXPIRE_GATE = 0xD8


def flight_range(mp, bullet):
    """The distance the bullet flies before the game removes it: the maximum range, else the air
    damage range's far end when the speed ramp removes it there, else 0 (no limit)"""
    if bullet["range"] > 0.0:
        return bullet["range"]
    gate = struct.unpack_from("<f", mp.m, mp.tag_offset("proj", bullet["name"]) + PROJ_EXPIRE_GATE)
    ramped = bullet["speed_start"] != 0.0 and bullet["speed_end"] != 0.0
    if gate[0] == 0.0 and ramped:
        return bullet["speed_initial"]
    return 0.0


def gun_numbers(mp, gun_path, hull_armor=None):
    """The gun's numbers from its tags: fire mode, rate of fire and its ramp, the error, the
    bullet's speed (h2_weapon PROJ_SPEED_START / _END, wu a second, CONFIRMED: projectiles.cpp
    :305-312 and :1965-1972 read them as a speed) and range (flight_range), the fire sound and the
    damage effect the bullet applies on impact (projectile +0x14C, decomp projectiles.cpp:2277;
    the amount is min / lower / upper at jpt +0x1C / +0x20 / +0x24: damage.cpp:2797-2802 passes
    jpt + 0x10, :2307-2316 reads it + 0xC / + 0x10 / + 0x14). hull_armor: an armor type whose
    multiplier the damage groups get ('hull'), 1.0 without one."""
    table = h2_weapon.damage_table(mp)
    spartan = h2_weapon.spartan(mp)
    gun = h2_weapon.read_weapon(mp, gun_path, table, spartan)
    if len(gun["barrels"]) != 1:
        raise H2VehicleError(f"{gun_path}: {len(gun['barrels'])} barrels, one is read")
    barrel = gun["barrels"][0]
    if len(barrel["effects"]) != 1:
        raise H2VehicleError(f"{gun_path}: the bullet names {len(barrel['effects'])} damage "
                             "effects; only an impact damage alone is read")
    eff = barrel["damage_effect"]
    bullet = barrel["projectile_data"]
    groups = (eff["group_a_index"], eff["group_b_index"])
    body_armor = spartan["body_armor"] or mp_h2_weapons.SPARTAN_BODY_ARMOR_FALLBACK
    hull = h2_weapon.multiplier(table, *groups, hull_armor) if hull_armor else 1.0
    return dict(mode=gun["mode"], rps=(barrel["rps_min"], barrel["rps_max"]),
                rps_seconds=(barrel["accel_time"], barrel["decel_time"]),
                error_seconds=barrel["error_times"], min_error=barrel["min_error"],
                error_angles=barrel["error_angles"],
                fire_sounds=barrel_fire_sounds(mp, barrel),
                magazines=len(gun["magazines"]), range=flight_range(mp, bullet),
                tag_range=bullet["range"],
                speed=(bullet["speed_start"], bullet["speed_end"]),
                projectile=barrel["projectile"], effect=eff["name"],
                damage=(eff["damage_min"], eff["damage_lower"], eff["damage_upper"]),
                headshot=eff["headshot"], groups=groups,
                shield=h2_weapon.multiplier(table, *groups, spartan["shield_armor"]),
                body=h2_weapon.multiplier(table, *groups, body_armor), hull=hull)


# ---------------------------------------------------------------------------------------- model
def level_sections(rm, level):
    """The sections one level of detail draws: each region's first permutation"""
    picked = {r["permutations"][0]["sections"][level] for r in rm["regions"] if r["permutations"]}
    return sorted(picked - {-1})


def marker_rows(markers):
    """The DCMD marker section of the runtime markers, in RUNTIME_MARKERS order"""
    by_name = {m["name"]: m for m in markers}
    missing = [n for n in RUNTIME_MARKERS if n not in by_name]
    if missing:
        raise H2VehicleError(f"the model has no marker {missing}")
    rows = b""
    for name in RUNTIME_MARKERS:
        m = by_name[name]
        rows += DCMD_MARKER.pack(name.encode("latin-1"), m["node"], ALWAYS, ALWAYS,
                                 *hc.stored(m["rotation"]), *m["translation"])
    return rows


def shader_textures(mp, rm, sections, first_tag):
    """-> (shader rows [(bitmap tag, kind)], shader of each material, {bitmap tag: (name, row)})"""
    import convert_bitmaps as cbm
    used = sorted({int(x) for s in sections for x in rm["sections"][s]["materials"]})
    rows, shader_of, textures = [], {}, {}
    for material in used:
        pic = wm.shader_picture(mp, rm["materials"][material], MAX_SIDE)
        tag = first_tag + len(textures)
        textures[tag] = (pic["base"], hc.encode_vq_small(cbm, pic["image"]))
        shader_of[material] = len(rows)
        rows.append((tag, pic["kind"]))
    return rows, shader_of, textures


def build_model(mp, model_path, first_bitmap_tag):
    """-> dict(blob, textures, markers, nodes, report): one DCMD, geometry 0 near, 1 far"""
    import convert_models as cm
    rm = mp.render_model(model_path)
    near = level_sections(rm, NEAR_LEVEL)
    far = level_sections(rm, FAR_LEVEL)
    rows, shader_of, textures = shader_textures(mp, rm, near + far, first_bitmap_tag)
    names = [nd["name"] for nd in rm["nodes"]]
    model = hc.Model(cm, None, hc.node_rows(rm["nodes"]), len(names), 1.0, 1.0)
    model.shaders = [(tag, tag, kind) for tag, kind in rows]
    model.details = [cm.DETAIL_EMPTY for _ in rows]
    model.envs = [None for _ in rows]
    levels = [wm.level_parts(rm, wm.level_cut(rm, near), shader_of),
              wm.level_parts(rm, wm.level_cut(rm, far), shader_of)]
    uvs = [p[1]["uvs"] for lv in levels for p in lv]
    model.us = max(1.0, max(math.ceil(float(abs(u[:, 0]).max())) for u in uvs))
    model.vs = max(1.0, max(math.ceil(float(abs(u[:, 1]).max())) for u in uvs))
    geoms, counts = [], []
    for lv in levels:
        first = len(model.parts)
        vertices = 0
        for sh, v, tris in lv:
            n0, n1, w16, _ = hc.two_bones(v["bones"], v["weights"])
            vtx = hc.vout(cm, v["positions"], v["normals"], v["uvs"], n0, n1, w16,
                          model.us, model.vs)
            model.part(sh, vtx, tris)
            vertices += len(vtx)
        geoms.append((first, len(model.parts) - first))
        counts.append(dict(vertices=vertices, triangles=sum(len(p[2]) for p in lv)))
    markers = render_markers(mp, model_path)
    section = marker_rows(markers)
    blob = model.blob(geoms, lods=(0, 1), markers=(section, len(RUNTIME_MARKERS)))
    near_points = levels[0]
    radius = max(float((p[1]["positions"] ** 2).sum(axis=1).max()) for p in near_points) ** 0.5
    report = dict(nodes=names, near=counts[0], far=counts[1], dcmd_bytes=len(blob),
                  shaders=len(rows), radius=round(radius, 4))
    return dict(blob=blob, textures=textures, markers=markers, nodes=rm["nodes"],
                radius=radius, report=report)


# ---------------------------------------------------------------------------------------- collision
def collision_parts(mp, vehi_path, dcmd_blob):
    """[(to_node, DCCB blob, node, 0, lo3, hi3)] and the DCMF of each part: the coll bsps of
    permutation 0, each in its node's space (the bind pose of the model row)"""
    import collision_parts as cparts
    import convert_collision as cc
    import convert_object_collision as coc
    import h2_collision as h2c
    world = cparts.node_world(dcmd_blob)
    parts, feats = [], []
    for node, tables in h2o.collision_bsps(mp, vehi_path, groups=("vehi",)):
        raw = h2c.pack(tables)
        blob, bsp_nodes, _planes = cc.convert_bsp(raw, 0)
        if not bsp_nodes:
            continue
        points = [cparts.apply(world[node], row[:3]) for row in tables["vert"]]
        lo, hi = cparts.points_bounds(points)
        parts.append((cparts.inverse(world[node]), blob, node, 0, *lo, *hi))
        feats.append(coc.object_features(raw, 0))
    return parts, feats


def hull_spheres(mp, vehi_path, dcmd_blob):
    """[dict(pos, radius)]: the coll pathfinding spheres in the model frame at the bind pose (the
    hull a shot strikes, src/vehicle.c vehicle_hittable; export_vehicles.damage_and_ai)"""
    import collision_parts as cparts
    world = cparts.node_world(dcmd_blob)
    hlmt = mp.ref_name(mp.u32(mp.tag_offset("vehi", vehi_path) + OBJECT_MODEL))
    coll = mp.ref_name(mp.u32(mp.tag_offset("hlmt", hlmt) + HLMT_COLL))
    count, at = mp.block(mp.tag_offset("coll", coll), COLL_SPHERES)
    out = []
    for k in range(count):
        node, _flags, x, y, z, radius = SPHERE.unpack_from(mp.m, at + SPHERE.size * k)
        centre = cparts.apply(world[node], (x, y, z)) if 0 <= node < len(world) else (x, y, z)
        out.append(dict(pos=tuple(float(c) for c in centre), radius=radius))
    return out


def mass_point(parts):
    """The one mass point: the centre of the lowest collision part's floor (model frame)."""
    lowest = min(parts, key=lambda p: p[6])
    lo_x, lo_y, lo_z, hi_x, hi_y = lowest[4], lowest[5], lowest[6], lowest[7], lowest[8]
    position = ((lo_x + hi_x) / 2.0, (lo_y + hi_y) / 2.0, lo_z)
    return dict(powered_index=-1, node=lowest[2], flags=0, mass=0.0, position=position,
                forward=(1.0, 0.0, 0.0), up=(0.0, 0.0, 1.0), radius=POINT_RADIUS,
                friction_type=0, friction_par=0.0, friction_perp=0.0)


def resting_lift(point, physics):
    """How far above the floor the collision's lowest point (the mass point's centre) rests:
    drop_to_ground's arithmetic (src/vehicle.c) for an upright vehicle with this one mass point.
    It puts the centre of mass at floor - low - ground depth; the model origin is the centre of
    mass less physics com."""
    com_z = physics["com"][2]
    low = point["position"][2] - com_z - point["radius"]
    com_above_floor = -low - physics["ground_depth"]
    origin_above_floor = com_above_floor - com_z
    return origin_above_floor + point["position"][2]


def coll_files(parts, feats):
    """vehcoll.pak / vehfeat.pak bytes with one vehicle type row holding every part"""
    import mp_banshee as mb
    return mb.write_coll([(0, len(parts))], parts, feats)


# ---------------------------------------------------------------------------------------- vehicle
def type_row(seat_count, radius, body, sphere_count, icon_text=-1):
    """The vehicle type (export_vehicles TYPE): fixed, no motion, no graph; one mass point, the
    Halo 2 maximum body and its hull spheres, the vehicle's word in the enter prompt. The hull
    material is the column every damage row keeps for the turret's Halo 2 armor
    (mp_h2_weapons.MAT_TURRET_HULL)."""
    t = {k: 0.0 for k in ("max_fwd", "max_rev", "accel", "decel", "turn_left", "turn_right",
                          "wheel_circumference", "turn_rate", "blur_speed", "slide_max_left",
                          "slide_max_right", "slide_accel", "slide_decel", "flip_min",
                          "flip_max", "powered_seat_up", "powered_seat_down", "steer_yaw_bound")}
    t.update(vehi_tag=DONOR_VEHI, model_tag=DONOR_MODE, antr_tag=NONE, phys_tag=NONE,
             coll_tag=DONOR_COLL, vehicle_type=TURRET_TYPE, type_flags=0, vehicle_flags=0,
             unit_flags=0, bounding_radius=radius, bounding_offset=(0.0, 0.0, 0.0),
             seat_accel_scale=(0.0, 0.0, 0.0), first_point=0, point_count=1, first_powered=0,
             powered_count=0, first_susp=0, susp_count=0, first_seat=0, seat_count=seat_count,
             steering_clip=-1, ground_speed_clip=-1, steer_frames=0, speed_frames=0,
             marker_engine=-1, marker_headlight=-1, marker_taillight=-1, icon_text=icon_text,
             lod_cutoff=LOD_CUTOFF, body_vitality=body, hull_body_mult=1.0,
             hull_material=mp_h2_weapons.MAT_TURRET_HULL, first_sphere=0,
             sphere_count=sphere_count, path=TURRET)
    return t


def seat_row(seat, icon_text):
    """One dcvh_seat_t: the Halo 2 seat's pitch limits, rates and markers, the player's W-gunner
    clips. The yaw is not limited: the seat's yaw fields are the seated AI actor's aiming cone
    and the entry cone, not a gunner's limit. The entry point is the seat marker itself
    (enter_offset 0): no Halo 2 enter clip is baked."""
    marker_index = RUNTIME_MARKERS.index(seat["marker"])
    yaw_min, yaw_max = NO_YAW_LIMIT
    return dict(label=SEAT_LABEL, marker=seat["marker"], camera_marker=seat["camera"],
                marker_index=marker_index, icon_text=icon_text, flags=seat["flags"],
                yaw_rate=seat["yaw_rate"], pitch_rate=seat["pitch_rate"], pitch_autolevel=0.0,
                pitch_min=seat["pitch"][0], pitch_max=seat["pitch"][1],
                yaw_min=yaw_min, yaw_max=yaw_max, camera_track=-1, ai_kinds=0,
                weapon_tag=DONOR_WEAP, enter_offset=(0.0, 0.0, 0.0))


PHYSICS_KEYS = ("mass", "moment_scale", "density", "gravity_scale", "ground_friction",
                "ground_depth", "ground_damp", "ground_k1", "ground_k0", "water_friction",
                "water_depth", "water_density", "air_friction", "xx", "yy", "zz", "radius")


def physics_row():
    """A fixed vehicle is never simulated (src/vehicle.c): every physics number 0 but the ground
    depth its one mass point settles with (drop_to_ground)"""
    row = {k: 0.0 for k in PHYSICS_KEYS}
    row.update(com=(0.0, 0.0, 0.0), inertia=(0.0,) * 9, inertia_inverse=(0.0,) * 9,
               ground_depth=GROUND_DEPTH)
    return row


def vehicle_model(seats, radius, icon_text, body, spheres, point, type_icon_text=-1):
    """ev.pack input: one type, its physics row, mass point, hull and seats, nothing placed"""
    return {"types": [type_row(len(seats), radius, body, len(spheres), type_icon_text)],
            "physics": [physics_row()], "points": [point], "powered": [], "suspension": [],
            "seats": [seat_row(s, icon_text) for s in seats], "placements": [],
            "camera_tracks": [], "materials": [], "spheres": spheres}


def mount_markers(dcmd_blob, markers):
    """primary_trigger in the model frame at the bind pose: [(pos, forward)]"""
    import collision_parts as cparts
    world = cparts.node_world(dcmd_blob)
    trig = next(m for m in markers if m["name"] == "primary_trigger")
    local = cparts.local_matrix(hc.stored(trig["rotation"]), trig["translation"])
    m = cparts.matmul(world[trig["node"]], local)
    pos = tuple(round(m[r][3], 6) for r in range(3))
    forward = tuple(round(m[r][0], 6) for r in range(3))
    return [(pos, forward)]


# ---------------------------------------------------------------------------------------- donor
def bitmap_rows(tag, encoded):
    """encode_vq_small's row -> custom_models.read_bitmaps rows of one bitmap tag"""
    ow, oh, side, height, fmt, flags, mips, blob = encoded
    return [(tag, 0, ow, oh, side, fmt, flags, mips, blob, height)]


def bitmap_json(tag, name, encoded):
    """The bitmaps.json row of one baked texture (convert_bitmaps' keys)"""
    ow, oh, side, height, fmt, flags, mips, blob = encoded
    data = dict(w=ow, h=oh, format="h2", side=side, height=height, fmt=fmt, flags=flags,
                mips=mips, bytes=len(blob), cat="default")
    sequence = dict(name="", first=0, count=1, sprites=[])
    return dict(tag=tag, name=name, type="2d textures", usage="default", sequences=[sequence],
                data=[data])


def virtual_donor(mp, seat_icon_text=-1, type_icon_text=-1):
    """A dict shaped like mp_banshee.load_donor for the gun turret, plus 'gun' (gun_numbers),
    'mount' (aim limits and trigger markers) and 'report'. The icon texts are the enter
    prompt's seat and vehicle words (the host's icon text list, -1: none)."""
    model = build_model(mp, TURRET, DONOR_BITMAPS)
    seats = seat_rows(mp, TURRET)
    gunners = [s for s in seats if s["marker"] in RUNTIME_MARKERS]
    if len(gunners) != 1 or len(seats) != 1:
        raise H2VehicleError(f"{TURRET}: {len(seats)} seats; one gunner seat is read")
    armor = hull_armor(mp, TURRET)
    gun = gun_numbers(mp, TURRET_GUN, armor[1])
    tagindex = [(fourcc("vehi"), TURRET, 1), (fourcc("mode"), TURRET, 1),
                (fourcc("coll"), TURRET, 1), (fourcc("weap"), TURRET_GUN, 1),
                (fourcc("proj"), gun["projectile"], 1)]
    bitmaps, bitmaps_json = {}, {}
    for tag, (name, encoded) in model["textures"].items():
        tagindex.append((fourcc("bitm"), name, 1))
        bitmaps[tag] = bitmap_rows(tag, encoded)
        bitmaps_json[tag] = bitmap_json(tag, name, encoded)
    parts, feats = collision_parts(mp, TURRET, model["blob"])
    vehcoll, vehfeat = coll_files(parts, feats)
    import export_vehicles as ev
    body, shield = vitality(mp, TURRET)
    if shield > 0.0:
        raise H2VehicleError(f"{TURRET}: a {shield} shield; the port's vehicles have none")
    spheres = hull_spheres(mp, TURRET, model["blob"])
    point = mass_point(parts)
    table = vehicle_model(gunners, model["radius"], seat_icon_text, body, spheres, point,
                          type_icon_text)
    vehicles = ev.unpack(ev.pack(table))
    near = model["report"]["near"]
    models_json = {DONOR_MODE: dict(tag=DONOR_MODE, name=TURRET, nodes=len(model["nodes"]),
                                    markers=len(RUNTIME_MARKERS), vertices=near["vertices"],
                                    triangles=near["triangles"], bytes=len(model["blob"]))}
    mount = dict(primary=mount_markers(model["blob"], model["markers"]))
    report = dict(model=model["report"], collision_parts=len(parts),
                  vehcoll_bytes=len(vehcoll), vehfeat_bytes=len(vehfeat),
                  bitmap_bytes={hex(t): len(r[0][8]) for t, r in bitmaps.items()}, gun=gun,
                  body=body, shield=shield, hull_armor=armor,
                  hull_spheres=spheres, mass_point=point,
                  resting_lift=resting_lift(point, table["physics"][0]))
    return {"dir": None, "tagindex": tagindex, "models": {DONOR_MODE: model["blob"]},
            "bitmaps": bitmaps, "anims": [], "models_json": models_json,
            "bitmaps_json": bitmaps_json, "vehicles": vehicles, "vehcoll": vehcoll,
            "vehfeat": vehfeat, "weapons": None, "gun": gun, "mount": mount, "report": report,
            "gun_tags": dict(vehi=DONOR_VEHI, weap=DONOR_WEAP, proj=DONOR_PROJ)}


def main(argv):
    import json
    import h2map
    if len(argv) != 1:
        print("python tools/assets/h2_vehicle.py <halo 2 map name>   (prints the turret report)")
        return 2
    path = h2map.require_maps(argv[0] + ".map")[argv[0] + ".map"]
    with h2map.H2Map(path) as mp:
        donor = virtual_donor(mp)
    print(json.dumps(donor["report"], indent=1, default=str))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
