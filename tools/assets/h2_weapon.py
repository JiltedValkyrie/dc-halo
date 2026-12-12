#!/usr/bin/env python3
"""Reads a Halo 2 weapon out of a Halo 2 map and writes the numbers the multiplayer build needs: the fire data of its trigger, barrel and
magazine, the projectile, the damage effect and what it does to a Spartan's shield and body, the first person animation clips, and the
sounds.

  python tools/assets/h2_weapon.py <map> [weapon tag path ...] [-o out.json]

Without a weapon path it reads every player weapon the map has (the ones with a first person model). The output is one JSON file; the
damage table is shared by all weapons in it. Nothing here is hand typed: every number comes from the map, and the constant offsets below
say how sure we are of each (CONFIRMED: read by code in the Halo 2 decomp; LIKELY: the tag value, no reader found; HYPOTHESIS: a guess
from a pattern). See docs/dce_notes in the Halo 2 notes clone, h2_battle_rifle.md.

Fire modes are derived from the trigger and barrel data and are data in the record, not code: "auto" (the trigger repeats while held),
"semi" (one shot per press), "burst" (one press fires several shots), "charge" (the trigger charges before it fires), "melee" (no barrel
projectile).
"""
import json
import math
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import h2map  # noqa: E402

# ---- weapon tag (weap) layout ----
WEAP_MAGAZINES = 0x2C0   # CONFIRMED: tag block, element 0x68 B (src/weapons.cpp s_weapon_definition)
WEAP_TRIGGERS = 0x2C8    # CONFIRMED: element 0x40 B
WEAP_BARRELS = 0x2D0     # CONFIRMED: element 0xEC B
WEAP_ZOOM_LEVELS = 0x1FE   # CONFIRMED: s16 zoom levels (src/weapons.cpp:138)
WEAP_ZOOM_MAG = 0x200      # CONFIRMED: f32 magnification min, then max at +4 (src/weapons.cpp:139-140)
MAG_BYTES, TRIG_BYTES, BARREL_BYTES = 0x68, 0x40, 0xEC
MAG_LOADED_MAX, MAG_TOTAL_MAX, MAG_RELOADED = 0x0A, 0x0C, 0x14   # CONFIRMED: rounds in the clip, the reserve cap, rounds one reload moves
MAG_INITIAL_TOTAL = 0x06   # LIKELY: the reserve a new weapon carries (no reader in the decomp)
TRIG_INPUT, TRIG_BEHAVIOR, TRIG_PRIMARY, TRIG_SECONDARY = 0x04, 0x06, 0x08, 0x0A   # CONFIRMED (src/weapons.cpp, the trigger loop)
BARREL_FLAGS = 0x00      # CONFIRMED bit 2 (rounds minimum may be ignored); bits 9-11 unknown
BARREL_RPS_MIN, BARREL_RPS_MAX = 0x04, 0x08   # LIKELY: rounds per second
BARREL_SHOTS = 0x1C      # LIKELY: s16 shots per fire, min then max (3 on the battle rifle); no reader in the decomp
BARREL_RECOVERY = 0x20   # LIKELY: seconds between shots or bursts
BARREL_MAGAZINE, BARREL_ROUNDS_MIN = 0x28, 0x2A   # CONFIRMED
BARREL_PROJECTILE = 0x90   # CONFIRMED: the datum of the projectile tag (the group is the dword before)
BARREL_PROJECTILES_PER_SHOT = 0x6A   # LIKELY (#588, tag data): s16, 10 on the shotgun, 1 on every other arena gun
# LIKELY (tag data; the decomp's barrel struct leaves +0x04..+0x1F unnamed): f32 seconds the rate
# of fire takes to climb from its minimum to its maximum while the trigger is held, then to fall
# back after it is let go (the turret gun: 0.35 s and 2.0 s)
BARREL_ACCEL_TIME, BARREL_DECEL_TIME = 0x0C, 0x10
# LIKELY (tag data, no reader in the decomp): the barrel's error. f32 seconds the error takes to
# grow while the trigger is held and to fall back after (+0x38 / +0x3C), the minimum error angle
# (+0x70) and the error angle's lower and upper bound (+0x74 / +0x78), radians. The turret gun
# reads 0.35 s, 2.0 s, 0.2, 0.5 and 1.0 degrees
BARREL_ERROR_TIMES = 0x38
BARREL_MIN_ERROR = 0x70
BARREL_ERROR_ANGLES = 0x74

# ---- projectile (proj) layout ----
PROJ_FLAGS = 0xBC        # CONFIRMED
PROJ_RANGE = 0xE0        # CONFIRMED: maximum range, world units
PROJ_GRAVITY = 0x164     # CONFIRMED: gravity scale
PROJ_SPEED_INITIAL, PROJ_SPEED_FINAL = 0x16C, 0x178   # LIKELY: the speed value fields; effect on flight unconfirmed (#588: 0x16C reads as the air damage range's far end)
PROJ_AIR_DAMAGE_RANGE = 0x168   # LIKELY (#588, tag data): f32 lower, upper (wu) over which the damage falls to the damage effect's lower bound; shotgun 5 .. 8, battle rifle 0 .. 40
PROJ_SPEED_START, PROJ_SPEED_END = 0x17C, 0x180       # LIKELY: launch velocity and the speed it ramps to, world units per second
PROJ_REF_FIRST, PROJ_REF_LAST = 0xE8, 0x1A0           # the tag references of a projectile are scanned in this range

# ---- damage effect (jpt!) layout ----
JPT_SIDE_EFFECT, JPT_CATEGORY, JPT_FLAGS = 0x10, 0x12, 0x14   # CONFIRMED (src/damage.cpp s_damage_effect_definition)
JPT_RADIUS = 0x04                                             # CONFIRMED: damage.cpp s_damage_definition radius04, the area damage's outer radius (wu)
JPT_RADIUS_LOWER = 0x00                                       # CONFIRMED: damage.cpp minimum_radius, the full-damage radius the area scale falls from (:1007-1018)
JPT_CORE_RADIUS = 0x18                                        # LIKELY (#588, tag data): the AOE core radius (rocket explosion 1.0, grenades 0.75)
# CONFIRMED: the damage amount. damage.cpp:2797-2802 passes the jpt! data + 0x10 as the
# definition; function_d9b60 (:2307-2316) reads definition + 0xC (minimum), + 0x10 (lower) and
# + 0x14 (upper), which is jpt! + 0x1C / + 0x20 / + 0x24
JPT_DAMAGE_MIN = 0x1C
JPT_DAMAGE_LOWER, JPT_DAMAGE_UPPER = 0x20, 0x24
JPT_GROUP_A, JPT_GROUP_B = 0x50, 0x54                         # CONFIRMED: the damage groups looked up in the armor table
JPT_FLAG_HEADSHOT = 0x2                                       # CONFIRMED: a head hit that reaches the body kills (damage.cpp function_d8cb0)
JPT_FLAG_NO_SHIELD, JPT_FLAG_NO_BODY = 0x200, 0x40            # CONFIRMED
# #582 the camera fields (decomp unknown_153950.cpp :534-545 reads +0x74 and +0x8C; damage.cpp:354-355 names +0x64 / +0x68). Types LIKELY from the tag data.
JPT_PLAYER_RADIUS, JPT_RADIUS68 = 0x64, 0x68   # CONFIRMED: a player inside either is shaken by the blast (damage.cpp:838-878, :1043)
JPT_IMPULSE = 0x74   # CONFIRMED: f32 seconds, s16 fade curve (+0x78), f32 rotation radians (+0x7C), push back wu (+0x80), jitter lo, hi wu (+0x84, +0x88)
JPT_SHAKE = 0x8C     # CONFIRMED: f32 seconds, s16 falloff curve (+0x90), f32 translation wu (+0x94), rotation radians (+0x98), s16 wobble curve (+0x9C), f32 period (+0xA0), weight (+0xA4)
BARREL_FIRING_EFFECTS = 0xE4   # LIKELY (#582, tag data): block, element 0x34: two s16 shot counts, then six tag references (group, datum); the firing damage's datum at +0x20
FIRING_EFFECT_BYTES, FIRING_DAMAGE = 0x34, 0x20
# LIKELY (tag data): the datum of the firing effect, the element's first reference
FIRING_EFFECT = 0x08
SOUND_GROUP = b"!dns"    # 'snd!' as the map stores a group word

# ---- globals (matg) and the model damage info (hlmt) ----
MATG_DAMAGE_TABLE = 0xD0     # CONFIRMED: block of one element holding the damage groups (12 B each: name, armor modifiers 8 B each)
MATG_MATERIALS = 0x150       # CONFIRMED: global materials, 0xB4 B each: name at +0, armor type sid at +0x10 and +0x14
MATERIAL_BYTES = 0xB4
HLMT_DAMAGE_INFO = 0x60      # CONFIRMED: first element of this block holds the vitality (damage.cpp function_d5c90)
DAMAGE_BODY, DAMAGE_SHIELD, DAMAGE_SHIELD_MATERIAL = 0x28, 0x8C, 0xCC   # CONFIRMED
# damage.cpp s_damage_info (CONFIRMED by its readers): body stun threshold +0x2C and time +0x30 (the body damage, line 1817), shield stun time +0x98,
# shield and body recharge per second +0xD0 / +0xD4 and the body's recharge cap (a fraction of the maximum) +0x38 (function_d5de0)
DAMAGE_BODY_STUN_THRESHOLD, DAMAGE_BODY_STUN, DAMAGE_BODY_CAP, DAMAGE_SHIELD_STUN, DAMAGE_SHIELD_RECHARGE, DAMAGE_BODY_RECHARGE = 0x2C, 0x30, 0x38, 0x98, 0xD0, 0xD4
SPARTAN_MODEL = "objects\\characters\\masterchief\\masterchief_mp"
# LIKELY: the armor type a hit on the Spartan's body lands on. The collision model does not name it, the shipped materials have one for the Spartan
# (hard_metal_thin_hum_masterchief); every damage group the battle rifle uses reads 1.0 against both candidates, a later weapon is checked again.
SPARTAN_BODY_MATERIAL = "hard_metal_thin_hum_masterchief"

# ---- first person animation graph ----
FP_GRAPH = "objects\\characters\\masterchief\\fp\\weapons\\{kind}\\fp_{name}\\fp_{name}"   # {kind}: rifle, pistol ...
HAND_NODES = 37   # the first 37 nodes of the graph are the arms and fingers, the weapon's own nodes follow, the last is camera_control
NO_NODE = "camera_control"   # dropped: the Dreamcast rig has no camera node

# the trigger behaviour values (src/weapons.cpp, the switch in the trigger loop); the names are the Halo 2 tag's
BEHAVIOR_SPEW, BEHAVIOR_LATCH, BEHAVIOR_LATCH_AUTOFIRE, BEHAVIOR_CHARGE, BEHAVIOR_LATCH_ZOOM, BEHAVIOR_LATCH_ROCKET = range(6)

CLIP_FRAME_SECONDS = 1.0 / 30.0   # Halo 2 animations run at 30 frames per second
SOUND_TAIL_SECONDS = 0.2          # a sound longer than its clip keeps the clip's length plus this
SOUND_RATE = 11025                # every Halo 2 weapon sound is mono at this rate (the AICA's 4-bit ADPCM: 5,512.5 bytes a second)
FIRE_TAIL_SECONDS = 1.5           # a fire sound keeps this much of its tail


def hand_node_name(h2: str) -> str:
    """A Halo 2 hand or arm node name -> the Dreamcast cyborg first person rig's name (the rig is the Halo CE one, 37 nodes). Known quirks
    of the CE names: the base is `bone24`, a hand is `wriste`, the left middle finger's low joint has no space (`l middlelow`)."""
    if h2 == "base":
        return "bone24"
    side, _, rest = h2.partition("_")
    if rest == "hand":
        rest = "wriste"
    elif rest == "upperarm" or rest == "forearm":
        pass
    else:
        rest = rest.replace("_", " ")
    name = f"{side} {rest}"
    return "l middlelow" if name == "l middle low" else name


def _s16(mm, o):
    return struct.unpack_from("<h", mm, o)[0]


def _f32(mm, o):
    return struct.unpack_from("<f", mm, o)[0]


def _u32(mm, o):
    return struct.unpack_from("<I", mm, o)[0]


def damage_table(m: h2map.H2Map) -> dict:
    """The globals' armor table as a palette: {groups: [names], armors: [names], palette: [distinct multipliers], index: [[group][armor] -> palette index]}.
    A group has no entry for an armor type: the multiplier 1.0 (damage.cpp function_d5bc0), stored as an explicit palette entry."""
    mm = m.m
    g = next(t for t in m.tags if t[0] == "matg")
    o = m.off(g[2])
    _, table = m.block(o, MATG_DAMAGE_TABLE)
    gn, go = m.block(table, 0)
    groups, rows, armors = [], [], []
    for k in range(gn):
        b = go + 12 * k
        groups.append(m.sid(_u32(mm, b)))
        an, ao = m.block(b, 4)
        row = {m.sid(_u32(mm, ao + 8 * j)): _f32(mm, ao + 8 * j + 4) for j in range(an)}
        rows.append(row)
        for name in row:
            if name not in armors:
                armors.append(name)
    palette = sorted({1.0} | {v for row in rows for v in row.values()})
    index = [[palette.index(row.get(a, 1.0)) for a in armors] for row in rows]
    return dict(groups=groups, armors=armors, palette=palette, index=index)


def global_materials(m: h2map.H2Map) -> list:
    """[(material name, armor type, second armor type)] of the globals."""
    mm = m.m
    g = next(t for t in m.tags if t[0] == "matg")
    n, b = m.block(m.off(g[2]), MATG_MATERIALS)
    return [(m.sid(_u32(mm, b + MATERIAL_BYTES * i)), m.sid(_u32(mm, b + MATERIAL_BYTES * i + 0x10)),
             m.sid(_u32(mm, b + MATERIAL_BYTES * i + 0x14))) for i in range(n)]


def spartan(m: h2map.H2Map) -> dict:
    """The multiplayer Spartan: body and shield maxima (CONFIRMED) and the armor types of its shield and body."""
    mm = m.m
    t = m.tag("hlmt", SPARTAN_MODEL)
    _, e = m.block(m.off(t[2]), HLMT_DAMAGE_INFO)
    mats = global_materials(m)
    shield = mats[_s16(mm, e + DAMAGE_SHIELD_MATERIAL)]
    body = next(x for x in mats if x[0] == SPARTAN_BODY_MATERIAL)
    return dict(body=_f32(mm, e + DAMAGE_BODY), shield=_f32(mm, e + DAMAGE_SHIELD), shield_armor=shield[1], body_armor=body[1],
                shield_recharge=_f32(mm, e + DAMAGE_SHIELD_RECHARGE), shield_stun=_f32(mm, e + DAMAGE_SHIELD_STUN),
                body_recharge=_f32(mm, e + DAMAGE_BODY_RECHARGE), body_stun=_f32(mm, e + DAMAGE_BODY_STUN),
                body_stun_threshold=_f32(mm, e + DAMAGE_BODY_STUN_THRESHOLD), body_cap=_f32(mm, e + DAMAGE_BODY_CAP))


def _ref(m, base, off):
    group = m.m[base + off - 4:base + off].decode("latin-1")[::-1]
    return group, m.ref_name(_u32(m.m, base + off))


def read_projectile(m: h2map.H2Map, name: str) -> dict:
    mm = m.m
    o = m.off(m.tag("proj", name)[2])
    refs = {}
    for off in range(PROJ_REF_FIRST, PROJ_REF_LAST, 4):
        d = _u32(mm, o + off)
        group = mm[o + off - 4:o + off]
        if group == b"!tpj" and d != 0xFFFFFFFF:   # 'jpt!' is stored byte-reversed
            refs.setdefault("damage_effects", []).append(m.ref_name(d))
    return dict(name=name, flags=_u32(mm, o + PROJ_FLAGS), range=_f32(mm, o + PROJ_RANGE), gravity=_f32(mm, o + PROJ_GRAVITY),
                speed_initial=_f32(mm, o + PROJ_SPEED_INITIAL), speed_final=_f32(mm, o + PROJ_SPEED_FINAL),
                speed_start=_f32(mm, o + PROJ_SPEED_START), speed_end=_f32(mm, o + PROJ_SPEED_END),
                damage_range=(_f32(mm, o + PROJ_AIR_DAMAGE_RANGE), _f32(mm, o + PROJ_AIR_DAMAGE_RANGE + 4)),
                damage_effects=refs.get("damage_effects", []))


def read_camera(mm, o: int) -> dict:
    """#582 a damage effect's camera impulse and shake (the jpt! at file offset o) and the reach of its blast's shake: the largest of its damage radius, +0x64 and +0x68"""
    f = lambda at: _f32(mm, o + at)   # noqa: E731
    return dict(impulse_seconds=f(JPT_IMPULSE), fade=_s16(mm, o + JPT_IMPULSE + 4), impulse_rotation=f(JPT_IMPULSE + 8), pushback=f(JPT_IMPULSE + 12),
                jitter_lo=f(JPT_IMPULSE + 16), jitter_hi=f(JPT_IMPULSE + 20),
                shake_seconds=f(JPT_SHAKE), falloff=_s16(mm, o + JPT_SHAKE + 4), shake_translation=f(JPT_SHAKE + 8), shake_rotation=f(JPT_SHAKE + 12),
                wobble_weight=f(JPT_SHAKE + 24), radius=max(f(JPT_RADIUS), f(JPT_PLAYER_RADIUS), f(JPT_RADIUS68)))


def firing_camera(m: h2map.H2Map, barrel: int):
    """#582 the camera of each of a barrel's firing effects in tag order (None for one without a firing damage effect); Halo 2 takes them in turn (weapons.cpp:3117-3143)"""
    return [read_camera(m.m, o) if o is not None else None for o in _firing_damage(m, barrel)]


def firing_rumble(m: h2map.H2Map, barrel: int):
    """The rumble of each of a barrel's firing effects in tag order, as firing_camera
    (None: no firing damage effect, or one without a rumble for a living player)."""
    return [read_rumble(m, o) if o is not None else None for o in _firing_damage(m, barrel)]


def _firing_damage(m: h2map.H2Map, barrel: int):
    """The file offset of each firing effect's damage effect (jpt!) in tag order, None for none."""
    n, eo = m.block(barrel, BARREL_FIRING_EFFECTS)
    out = []
    for e in range(n):
        datum = _u32(m.m, eo + FIRING_EFFECT_BYTES * e + FIRING_DAMAGE)
        name = m.ref_name(datum) if datum != 0xFFFFFFFF else None
        tag = m.tag("jpt!", name) if name else None
        out.append(m.off(tag[2]) if tag else None)
    return out


def firing_effects(m: h2map.H2Map, barrel: int) -> list:
    """The firing effect tag of each of a barrel's firing effects, in tag order (None: none)."""
    n, eo = m.block(barrel, BARREL_FIRING_EFFECTS)
    out = []
    for e in range(n):
        datum = _u32(m.m, eo + FIRING_EFFECT_BYTES * e + FIRING_EFFECT)
        out.append(m.ref_name(datum) if datum != 0xFFFFFFFF else None)
    return out


# The rumble of a damage effect (decomp unknown_2229d0.cpp:35-53, unknown_153950.cpp:527-614,
# unknown_13b390.cpp:35-57 and 141-152). CONFIRMED.
JPT_RESPONSES = 0x6C          # tag block: s32 count, u32 address; element RESPONSE_BYTES
RESPONSE_BYTES = 0x4C
RESPONSE_TYPE = 0x00          # s16: 0 alive only, 1 dead only, 2 both
RESPONSE_DEAD_ONLY = 1
RESPONSE_MOTORS = (0x24, 0x30)   # motor 0 low, 1 high: f32 seconds, s32 blob size, u32 blob
BLOB_TYPE, BLOB_FLAGS, BLOB_CURVE = 0x00, 0x01, 0x02   # u8 each
BLOB_START, BLOB_END = 0x14, 0x18                      # f32 each
BLOB_TRANSITION = 2           # the only function type a motor can play here
BLOB_RANGED = 0x01            # flags bit 0: a second range is blended in
RUMBLE_CURVES = 6             # rumble_fire.h RF_CURVE_* 0..5
SILENT_MOTOR = (0.0, 0.0, 0.0, 0)


def read_rumble(m: h2map.H2Map, o: int):
    """The rumble a damage effect (the jpt! at file offset o) plays on a living player:
    dict(motors=((start, end, seconds, curve) for motor 0 and 1), reach=wu), or None when
    no response element fits a living player. reach is the blast's reach, as read_camera's
    radius. A motor that cannot be played as one start-to-end ramp raises ValueError."""
    mm = m.m
    n, eo = m.block(o, JPT_RESPONSES)
    element = next((eo + RESPONSE_BYTES * e for e in range(n)
                    if _s16(mm, eo + RESPONSE_BYTES * e + RESPONSE_TYPE) != RESPONSE_DEAD_ONLY),
                   None)
    if element is None:
        return None
    motors = tuple(_read_motor(m, element + at, o) for at in RESPONSE_MOTORS)
    reach = max(_f32(mm, o + JPT_RADIUS), _f32(mm, o + JPT_PLAYER_RADIUS),
                _f32(mm, o + JPT_RADIUS68))
    if not math.isfinite(reach) or reach < 0.0:
        raise ValueError(f"damage effect at {o:#x}: rumble reach {reach} is not a distance")
    return dict(motors=motors, reach=reach)


def _read_motor(m: h2map.H2Map, at: int, jpt: int):
    """One motor {f32 seconds, s32 blob size, u32 blob} of the jpt! at jpt
    -> (start, end, seconds, curve)."""
    mm = m.m
    seconds = _f32(mm, at)
    size = struct.unpack_from("<i", mm, at + 4)[0]
    if size <= 0:
        if seconds != 0.0:
            raise ValueError(f"{_tag_name_at(m, jpt)}: a {seconds} s rumble motor has no function")
        return SILENT_MOTOR
    b = m.off(_u32(mm, at + 8))
    kind, flags, curve = mm[b + BLOB_TYPE], mm[b + BLOB_FLAGS], mm[b + BLOB_CURVE]
    if kind != BLOB_TRANSITION:
        raise ValueError(f"{_tag_name_at(m, jpt)}: rumble function type {kind}, not a transition")
    if flags & BLOB_RANGED:
        raise ValueError(f"{_tag_name_at(m, jpt)}: ranged rumble function (flags 0x{flags:02X})")
    if curve >= RUMBLE_CURVES:
        raise ValueError(f"{_tag_name_at(m, jpt)}: rumble curve {curve} has no rf_curve")
    return (_f32(mm, b + BLOB_START), _f32(mm, b + BLOB_END), seconds, curve)


def _tag_name_at(m: h2map.H2Map, o: int) -> str:
    """The name of the tag whose data starts at file offset o (for error messages)."""
    return next((t[4] for t in m.tags if t[0] == "jpt!" and m.off(t[2]) == o), f"jpt! at {o:#x}")


def read_damage_effect(m: h2map.H2Map, name: str, table: dict) -> dict:
    mm = m.m
    o = m.off(m.tag("jpt!", name)[2])
    side, category = _s16(mm, o + JPT_SIDE_EFFECT), _s16(mm, o + JPT_CATEGORY)
    flags = _u32(mm, o + JPT_FLAGS)
    group_a, group_b = m.sid(_u32(mm, o + JPT_GROUP_A)), m.sid(_u32(mm, o + JPT_GROUP_B))
    return dict(name=name, side_effect=side, category=category, flags=flags, headshot=bool(flags & JPT_FLAG_HEADSHOT),
                skips_shield=bool(flags & JPT_FLAG_NO_SHIELD), skips_body=bool(flags & JPT_FLAG_NO_BODY),
                damage_min=_f32(mm, o + JPT_DAMAGE_MIN), damage_lower=_f32(mm, o + JPT_DAMAGE_LOWER), damage_upper=_f32(mm, o + JPT_DAMAGE_UPPER),
                radius=_f32(mm, o + JPT_RADIUS), radius_lower=_f32(mm, o + JPT_RADIUS_LOWER), core_radius=_f32(mm, o + JPT_CORE_RADIUS),
                group_a=group_a, group_b=group_b, camera=read_camera(mm, o),
                rumble=read_rumble(m, o),
                group_a_index=table["groups"].index(group_a) if group_a in table["groups"] else -1,
                group_b_index=table["groups"].index(group_b) if group_b in table["groups"] else -1)


def multiplier(table: dict, group_a: int, group_b: int, armor: str) -> float:
    """damage.cpp function_d5bc0: the product over the effect's two groups and the armor type; a group or armor the table lacks counts 1.0."""
    r = 1.0
    for g in (group_a, group_b):
        if g >= 0 and armor in table["armors"]:
            r *= table["palette"][table["index"][g][table["armors"].index(armor)]]
    return r


def fire_mode(triggers: list, barrel: dict) -> str:
    if barrel is None or not barrel.get("projectile"):
        return "melee"
    behavior = triggers[0]["behavior"] if triggers else BEHAVIOR_SPEW
    if behavior == BEHAVIOR_CHARGE:
        return "charge"
    if barrel["shots_max"] > 1:
        return "burst"
    if behavior in (BEHAVIOR_LATCH, BEHAVIOR_LATCH_ZOOM, BEHAVIOR_LATCH_ROCKET):
        return "semi"
    return "auto"


def read_weapon(m: h2map.H2Map, path: str, table: dict, sp: dict) -> dict:
    """One weapon: magazines, triggers, barrels, the projectile and damage effect of barrel 0, and the damage it does to the Spartan."""
    mm = m.m
    t = m.tag("weap", path)
    o = m.off(t[2])
    mn, mo = m.block(o, WEAP_MAGAZINES)
    tn, to = m.block(o, WEAP_TRIGGERS)
    bn, bo = m.block(o, WEAP_BARRELS)
    mags = [dict(loaded_max=_s16(mm, mo + MAG_BYTES * k + MAG_LOADED_MAX), total_max=_s16(mm, mo + MAG_BYTES * k + MAG_TOTAL_MAX),
                 reloaded=_s16(mm, mo + MAG_BYTES * k + MAG_RELOADED), initial_total=_s16(mm, mo + MAG_BYTES * k + MAG_INITIAL_TOTAL)) for k in range(mn)]
    trigs = [dict(input=_s16(mm, to + TRIG_BYTES * k + TRIG_INPUT), behavior=_s16(mm, to + TRIG_BYTES * k + TRIG_BEHAVIOR),
                  primary=_s16(mm, to + TRIG_BYTES * k + TRIG_PRIMARY), secondary=_s16(mm, to + TRIG_BYTES * k + TRIG_SECONDARY)) for k in range(tn)]
    barrels = []
    for k in range(bn):
        b = bo + BARREL_BYTES * k
        smin, smax = struct.unpack_from("<2h", mm, b + BARREL_SHOTS)
        proj_datum = _u32(mm, b + BARREL_PROJECTILE)
        barrel = dict(flags=_u32(mm, b + BARREL_FLAGS), rps_min=_f32(mm, b + BARREL_RPS_MIN), rps_max=_f32(mm, b + BARREL_RPS_MAX),
                      shots_min=smin, shots_max=smax, recovery=_f32(mm, b + BARREL_RECOVERY), magazine=_s16(mm, b + BARREL_MAGAZINE),
                      rounds_min=_s16(mm, b + BARREL_ROUNDS_MIN), projectile=m.ref_name(proj_datum),
                      projectiles_per_shot=_s16(mm, b + BARREL_PROJECTILES_PER_SHOT),
                      accel_time=_f32(mm, b + BARREL_ACCEL_TIME),
                      decel_time=_f32(mm, b + BARREL_DECEL_TIME),
                      error_times=struct.unpack_from("<2f", mm, b + BARREL_ERROR_TIMES),
                      min_error=_f32(mm, b + BARREL_MIN_ERROR),
                      error_angles=struct.unpack_from("<2f", mm, b + BARREL_ERROR_ANGLES),
                      firing_effects=firing_effects(m, b),
                      firing_camera=firing_camera(m, b),
                      firing_rumble=firing_rumble(m, b))
        if barrel["projectile"]:
            proj = read_projectile(m, barrel["projectile"])
            barrel["projectile_data"] = proj
            effects = [read_damage_effect(m, n, table) for n in proj["damage_effects"]]
            barrel["damage_effect"] = effects[0] if effects else None
            barrel["effects"] = effects   # every damage effect of the projectile, in tag order (impact, explosion ...)
            if effects:
                e = effects[0]
                barrel["vs_spartan"] = dict(shield=e["damage_lower"] * multiplier(table, e["group_a_index"], e["group_b_index"], sp["shield_armor"]),
                                            body=e["damage_lower"] * multiplier(table, e["group_a_index"], e["group_b_index"], sp["body_armor"]))
        barrels.append(barrel)
    return dict(tag=path, magazines=mags, triggers=trigs, barrels=barrels, mode=fire_mode(trigs, barrels[0] if barrels else None),
                melee_effect=melee_effect(m, o, table), lunge=lunge(m, o, table),
                overheat_camera=overheat_camera(m, o),
                zoom=dict(levels=max(0, _s16(mm, o + WEAP_ZOOM_LEVELS)), lo=_f32(mm, o + WEAP_ZOOM_MAG), hi=_f32(mm, o + WEAP_ZOOM_MAG + 4)))


WEAP_MELEE_EFFECT = 0x1C0   # CONFIRMED on every gun of the arenas: the first jpt! reference of the weapon tag is its player melee damage (strike_melee, smash_melee, slice_melee)


def melee_effect(m: h2map.H2Map, o: int, table: dict):
    """the damage effect of the gun's first melee swing (weapon tag +0x1C0), None when the tag has none"""
    mm = m.m
    if mm[o + WEAP_MELEE_EFFECT - 4:o + WEAP_MELEE_EFFECT] != b"!tpj" or _u32(mm, o + WEAP_MELEE_EFFECT) == 0xFFFFFFFF:
        return None
    return read_damage_effect(m, m.ref_name(_u32(mm, o + WEAP_MELEE_EFFECT)), table)


# The effect a battery gun plays on its holder when it overheats (plasma rifle, plasma pistol,
# beam rifle). CONFIRMED by the tag data on Zanzibar: a tag reference, group 'effe' at +0x16C.
WEAP_OVERHEATED_EFFECT = 0x170
EFFE_EVENTS = 0x14        # tag block of events, element EVENT_BYTES
EVENT_BYTES = 0x38
EVENT_PARTS = 0x18        # tag block of parts, element PART_BYTES
PART_BYTES = 0x38
PART_TYPE = 0x0C          # the part's tag reference: group fourcc, then datum at +0x10


def effect_cameras(m: h2map.H2Map, datum: int) -> list:
    """The camera of every damage effect (jpt!) part of the effect (effe) `datum`, in tag order"""
    mm = m.m
    out = []
    en, eo = m.block(m.off(m.tag("effe", m.ref_name(datum))[2]), EFFE_EVENTS)
    for e in range(en):
        pn, po = m.block(eo + EVENT_BYTES * e, EVENT_PARTS)
        for k in range(pn):
            at = po + PART_BYTES * k + PART_TYPE
            part = _u32(mm, at + 4)
            if mm[at:at + 4] == b"!tpj" and part != 0xFFFFFFFF:
                out.append(read_camera(mm, m.off(m.tag("jpt!", m.ref_name(part))[2])))
    return out


def effect_sounds(m: h2map.H2Map, name: str) -> list:
    """The snd! tag names the parts of the effect (effe) `name` play, in event and part order"""
    mm = m.m
    out = []
    en, eo = m.block(m.off(m.tag("effe", name)[2]), EFFE_EVENTS)
    for e in range(en):
        pn, po = m.block(eo + EVENT_BYTES * e, EVENT_PARTS)
        for k in range(pn):
            at = po + PART_BYTES * k + PART_TYPE
            part = _u32(mm, at + 4)
            if mm[at:at + 4] == SOUND_GROUP and part != 0xFFFFFFFF:
                out.append(m.ref_name(part))
    return out


def overheat_camera(m: h2map.H2Map, o: int):
    """The camera the gun's overheated effect plays on its holder (weapon tag +0x170), None when
    it has no effect or none of its damage effects moves the view; two that move it raise"""
    mm = m.m
    at = o + WEAP_OVERHEATED_EFFECT
    if mm[at - 4:at] != b"effe" or _u32(mm, at) == 0xFFFFFFFF:
        return None
    moving = [c for c in effect_cameras(m, _u32(mm, at))
              if c["impulse_seconds"] > 0.0 or c["shake_seconds"] > 0.0]
    if len(moving) > 1:
        raise ValueError(f"weapon tag at {o:#x}: {len(moving)} overheat cameras, "
                         "the port plays one")
    return moving[0] if moving else None


# #583 the lunge values (Halo 2 decomp, docs/dce_notes h2_sword_lunge.md): the aim assist the lunge test reads (unit_object_type.cpp +0x1c8 / +0x1e4 is the
# player's aim-assist pick, unknown_1a58b0.cpp 1729: the primary score pairs +0x208 with the angle, +0x20C with the distance; +0x210 / +0x214 the magnetism), the
# strike's ray length (unit_object_type.cpp 7144-7176) and the lunge strikes' damage effect (the fourth melee block, unit_object_type.cpp 7221-7256). CONFIRMED.
WEAP_AUTOAIM = 0x208
WEAP_MELEE_LENGTH = 0x1B8
WEAP_LUNGE_EFFECT = 0x1F0


def lunge(m: h2map.H2Map, o: int, table: dict):
    """the gun's aim assist (autoaim angle, range, magnetism angle, range: radians, wu), melee ray length (wu) and lunge strike damage effect (None: the tag has none)"""
    mm = m.m
    eff = None
    if mm[o + WEAP_LUNGE_EFFECT - 4:o + WEAP_LUNGE_EFFECT] == b"!tpj" and _u32(mm, o + WEAP_LUNGE_EFFECT) != 0xFFFFFFFF:
        eff = read_damage_effect(m, m.ref_name(_u32(mm, o + WEAP_LUNGE_EFFECT)), table)
    return dict(aim=[_f32(mm, o + WEAP_AUTOAIM + 4 * i) for i in range(4)], length=_f32(mm, o + WEAP_MELEE_LENGTH), effect=eff)


GRENADE_EFFECTS = dict(frag=r"objects\weapons\grenade\frag_grenade\damage_effects\frag_grenade_explosion",
                       plasma=r"objects\weapons\grenade\plasma_grenade\damage_effects\plasma_grenade_explosion",
                       plasma_attached=r"objects\weapons\grenade\plasma_grenade\damage_effects\plasma_grenade_attached_explosion")


def grenades(m: h2map.H2Map, table: dict) -> dict:
    """the explosions of the two grenades and the plasma grenade's stuck blast: {key: damage effect}"""
    return {k: read_damage_effect(m, name, table) for k, name in GRENADE_EFFECTS.items()}


def clips(m: h2map.H2Map, kind: str, name: str) -> dict:
    """The first person graph of a weapon: the arm and finger node names mapped to the cyborg rig, the weapon's own nodes, and the clips."""
    g = m.animation_graph(FP_GRAPH.format(kind=kind, name=name))
    nodes = g["nodes"]
    hands = nodes[:HAND_NODES]
    return dict(hand_nodes={h: hand_node_name(h) for h in hands}, weapon_nodes=[n for n in nodes[HAND_NODES:] if n != NO_NODE],
                clips=[dict(name=a["name"], frames=a["frames"], seconds=round(a["frames"] * CLIP_FRAME_SECONDS, 4),
                            bytes=a["default_size"] + a["data_size"]) for a in g["animations"]])


def sound_bytes(seconds: float) -> int:
    return round(seconds * SOUND_RATE / 2)


def main(argv):
    out = None
    if "-o" in argv:
        i = argv.index("-o")
        out = Path(argv[i + 1])
        del argv[i:i + 2]
    if not argv:
        print(__doc__)
        return 2
    path = h2map.find_map(argv[0])
    paths = argv[1:]
    with h2map.H2Map(path) as m:
        table = damage_table(m)
        sp = spartan(m)
        if not paths:
            paths = sorted(t[4] for t in m.tags if t[0] == "weap" and t[4].startswith("objects\\weapons\\") and "\\multiplayer\\" not in t[4]
                           and not t[4].endswith("energy_blade_useless"))
        weapons = [read_weapon(m, p, table, sp) for p in paths]
    result = dict(map=Path(str(path)).stem, spartan=sp, weapons=weapons, damage_table=table)
    text = json.dumps(result, indent=1)
    if out:
        out.parent.mkdir(parents=True, exist_ok=True)
        out.write_text(text, encoding="utf-8")
    else:
        print(text)
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
