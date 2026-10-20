#!/usr/bin/env python3
"""Export the weapon, grenade, actor-variant and pickup tables the runtime needs as weapons.bin.

  python tools/assets/export_weapons.py [--map a10]

Output: assets_build/<map>/weapons.bin, assets_build/<map>/weapons.json (the same values, for review)

The runtime used to hard-code two weapons (src/weapon.c). OpenCE reads every number below from the weapon tags at run time
(items/weapons.c weapon_trigger_fire :2591, weapon_update :3016, weapon_magazine_start_reload :1713); this tool flattens the
tag walk weap -> trigger -> firing effects -> snd!, weap -> trigger -> proj -> jpt!, eqip -> proj -> effe -> jpt!/snd!,
actv -> weap / unit -> antr weapon class (hand marker) / udlg, and the scenario weapon / equipment palettes, so the
Dreamcast reads fixed records instead of walking tags. Tag ids are tag indices (tagindex.bin, tags.pak, models.pak).

Layout (little endian, NONE = 0xFFFFFFFF; sizes are static-asserted in src/weapon.c). Version 5 (v4 + the melee block; v4 was
difficulty + damage data, v3 the weapon expansion, W1; an older file is refused by every reader, src/weapon.c weapon_defs_load):
  header 80B: 'DCWP', version u16, weapon_count u16, trigger_count u16, grenade_count u16, variant_count u16, item_count u16,
              weapon_off, trigger_off, grenade_off, variant_off, item_off u32, projectile_count u16, response_count u16,
              projectile_off, response_off u32 (these first 48 bytes are the v3 header, unchanged), then
              difficulty_off, aifire_off, damage_off, projdmg_off, body_off u32, damage_count u16, body_count u16,
              player_body u16 (index into the body block, 0xFFFF none), pad u16, melee_off u32 (version 5).
              The blocks follow each other in that order: weapons, triggers, grenades, variants, items, projectiles, responses,
              difficulty (1 record), aifire (variant_count records), damage (damage_count), projdmg (projectile_count),
              bodies (body_count), then at melee_off the melee block (version 5, below).
  weapon 200B (wpn_def_t), record index = WPN_* kind (pistol, assault rifle, plasma pistol, plasma rifle, sniper, shotgun,
      rocket launcher, needler). A weapon the map lacks is a zeroed record: tag / fp_model / fp_anims / hud_interface /
      model_tag NONE, trigger_count 0 (weapon_kind_for_tag then never matches it):
      tag u32, label char[4], flags u32, type u8, secondary_mode u8, trigger_count u8, first_trigger u8,
      rounds_recharged, rounds_total_initial, rounds_total_maximum, rounds_loaded_maximum s16,
      rounds_reloaded s16, magazine_flags u16, magazine_count u16, recoil_ticks u16,
      heat_recovery, heat_overheated, heat_detonation, heat_detonation_fraction, heat_loss_per_second f32,
      age_heat_recovery_penalty, age_rof_penalty, age_misfire_start, age_misfire_chance f32, ready_time f32,
      fp_model, fp_anims, hud_interface, pickup_sound, ready_effect, overheated_effect, ammo_equipment u32,
      ammo_rounds s16, pickup_message u16 (item hud_message_index, tag `pickup text index`), fp_ticks u16[12], fp_sound u32[12],
      melee_damage u32 (the `player melee damage` jpt! tag index, the melee block has its numbers), model_tag u32, zoom_levels u8, pad 3, zoom_mag_lo, zoom_mag_hi f32, reserved u32
      (fp slots: reload empty 7, reload full 8, overheated 9, ready 10, put away 11, overcharged 12, overheating 21,
       overheating again 22, shotgun enter 23, shotgun exit empty 24, shotgun exit full 25, overheated exit 26;
       items/weapons.h first person animation slots; ticks = the slot's frame count, 0 when absent)
  trigger 192B (wpn_trigger_def_t): flags u32, rof_initial, rof_final, rof_accel, rof_decel f32 (accel/decel per tick),
      magazine, rounds_per_shot, min_rounds_loaded, projectiles_per_shot s16, error_initial, error_final, error_accel,
      error_decel f32, error_inner, error_lo, error_hi f32 (radians), charging_ticks, charged_ticks u16,
      overcharged_action u8, firing_noise u8, spew_ticks, overload_ticks, effect_count u16, heat_per_round, age_per_round,
      illumination_recovery f32, projectile_def u16 (index into the projectile block, 0xFFFF none), pad 2,
      damage u32 (impact damage, else attached), velocity_initial, velocity_final,
      gravity_scale, guided_angular_velocity, maximum_range f32 (world units per tick, units), projectile_flags u32,
      damage_min, damage_lo, damage_hi f32, hitscan u8 (port: initial velocity >= HITSCAN_VELOCITY), pad 3,
      effects[2] x 32B {fire_effect, misfire_effect, empty_effect, fire_sound, misfire_sound, empty_sound, firing_damage u32,
                        shots_lo, shots_hi u16}
      The player weapons' triggers come first (in kind order), then the triggers of every other weapon an actor variant
      carries (the variant's ai_trigger indexes them).
  grenade 76B (wpn_grenade_def_t), index = grenade type (matg grenades): equipment, projectile u32, grenade_type u8,
      timer_starts u8, projectile_flags u16, arming_time, timer_lo, timer_hi, gravity_scale f32, detonation_effect,
      attached_damage, explosion_damage u32, radius_lo, radius_hi, damage_min, damage_lo, damage_hi f32, explosion_sound u32,
      projectile_def u16, model u16 (the equipment's model tag, the thrown grenade's card; 0xFFFF none),
      throw_sound (matg throwing effect, units.c:4575), pickup_sound (equipment pickup sound, equipment.c:64) u32
  variant 144B (wpn_variant_t), sorted by variant_tag: variant_tag, major_tag, unit_tag, weapon_tag u32, grenade_type,
      grenade_equipment u32 (NONE: no grenades), grenade_min, grenade_max u16, dont_drop_grenades, drop_loaded_lo,
      drop_loaded_hi f32, drop_ammo_lo, drop_ammo_hi u16, body_vitality, shield_vitality f32, dialogue_count u32,
      dialogue u32[6] (udlg of dialogue variant 0, else every entry; released maps use at most 6, unit_dialogue.c:1124),
      ai_trigger u16 (first trigger of the variant's weapon, 0xFFFF unarmed), pad 2, unit_grenade_velocity f32 (the unit tag's
      `grenade velocity`, world units per second: units.c:11870 throws at aim * velocity / 30),
      weapon_label char[24], hand_marker char[32] ("" with a weapon: an integrated weapon, hunter / sentinel: no held card)
      (OpenCE actors.c:2388 actor_customize_unit; units.c:7639 unit_ready_desired_weapon -> the hand marker of the `stand`
       seat's weapon class whose weapon type label matches the weapon label, the last match winning as in units.c:8151)
  item 16B (wpn_item_t), one per weapon / equipment palette object, sorted by model_tag: model_tag, object_tag u32,
      kind u8 (0 health, 1 shield, 2 grenade, 3 weapon, 4 ammo, 5 other powerup), weapon_kind u8 (0xFF), grenade_type u8
      (0xFF), powerup u8 (EquipmentPowerupType), amount u16 (weapon: rounds beyond the first magazine, weapons.c:845
      weapon_new; ammo: magazine object rounds, weapons.c:1084; grenade: 1, players.c:4229; health: 100),
      message u16 (the hud item message string: the object's hud_message_index; ammo: its weapon's + 1, the message_offset of
      hud.c:757 hud_picked_up_ammunition)
  projectile 200B (wpn_projectile_def_t), one per distinct projectile tag the player weapons, matg grenades and actor weapons
      use (items/projectiles.c projectile_new :521, projectile_calculate_deceleration :1165):
      tag, flags (projectile flags: 0 oriented, 1 ballistic aim, 2 max time if attached, 3 super combining, 4 combine with
      parent velocity) u32, v0, vf, vmin, max_range f32 (world units per tick, units; 0 range: unlimited),
      grav_per_tick2 (air gravity scale * 0.0035651792, physics.c:287), decel (v0^2 - vf^2) / (2 * range span),
      decel_timer_delta (air range lo / v0; 0: the timer starts at 1), max_dmg_dist (the WATER upper bound even in air, kept as
      OpenCE :1197), guided_rad_per_tick (the cache stores rad/s; projectile_update :757 divides by 30), collision_radius,
      arming_delta, timer_delta_lo, timer_delta_hi (1 / ticks, 0: none), dmg_dist_lo, dmg_dist_hi (air damage range),
      impact{min, lo, hi f32, flags u32}, attached{min, lo, hi}, area{min, lo, hi, falloff, cutoff, core f32, flags u32} (the
      detonation effect's first damaging jpt!: radius = falloff / cutoff), super{min, lo, hi, falloff, cutoff},
      model_tag, contrail_tag, detonation_sound, started_sound (the detonation started effect) u32, light_rgb565 u16, timer_starts u8, render_class u8 (0 bullet, 1 energy
      bolt, 2 model projectile, 3 grenade), response_index u8[33] (into the response block), pad 3
  response 60B (wpn_response_t), deduplicated; one per material response of a projectile (33 materials each):
      default, potential, potential_flags, scale_by, flags u8, pad 3, skip, angle_lo, angle_hi, velocity_lo, velocity_hi,
      angular_noise, velocity_noise, initial_friction, parallel_friction, perpendicular_friction f32,
      default_sound, potential_sound, detonation_sound u32 (the snd! of the default / potential / detonation effect, 0xFFFFFFFF none)
      (default / potential: 0 disappear, 1 detonate, 2 reflect, 3 overpenetrate, 4 attach; items/projectiles.c :1591-1800)

Version 4 blocks (the data of the difficulty, AI fire and damage model; every number is read from the tags here, none is a literal):
  difficulty 320B (1 record): the matg `difficulty` rows in DIFF_ROWS order, 20 rows x f32[4] (easy, normal, hard, impossible). The
      dead rows (friend damage, target tracking / leading, overcharge chance, special fire delay, infection forms) are left out.
  aifire 192B (wpn_ai_fire_t), one per variant, same index: firing_tag u32 (the actv the ranged combat fields came from), body u16
      (index into the body block, 0xFFFF none), pad u16, gp_kind u8 (gameplay.h GP_* kind, tools/assets/actor_kinds.py unit_kind: the rule convert_campaign.py's spawn rows use), special_fire_mode u8,
      pad 2, then 44 f32: resolved body / shield vitality, maximum firing distance, rate of fire, projectile error, first burst delay
      lo / hi, new target pattern time, target track / lead fraction, weapon damage modifier, damage per second, special damage
      modifier, special projectile error, burst origin radius / angle, burst return lo / hi / angle, burst duration lo / hi, burst
      separation lo / hi, burst maximum angular velocity, the new target / moving / berserk pattern modifiers (burst duration,
      separation, rate of fire, error each), melee range / abort range, berserk melee range / abort range, melee attack delay (the actr's),
      grenade chance / check time / encounter timeout; reserved u32. Which actv: the weapon's `actor firing parameters` when set, else
      the variant (ai/actor_combat.c:441 actor_combat_get_firing_variant_definition) for the ranged combat fields; melee and grenade
      fields are the variant's (actions.c:2089,3378). Vitality: actors.c:2400 actor_customize_unit hands the variant's body AND shield
      to damage.c:414 object_initialize_vitality when either is above zero, else the unit's collision model values stay.
  damage 140B (wpn_damage_def_t), one per distinct jpt! the projectiles use: side effect u8, category u8, pad 2, damage flags u32 (bit 1
      can cause headshots, damage.c:220), material_modifiers f32[33] in MATERIAL_NAMES order (game_globals.h; the tag holds 40 slots, the
      shipped types are 0-32; a type past 32 has no modifier).
  projdmg 4B, one per projectile record, same index: the damage record index (0xFF none) of the projectile's impact damage, attached
      detonation damage, detonation effect's first damaging jpt! and super detonation's.
  bodies 512B (wpn_body_t), one per distinct unit the variants use plus the player's (matg `player information` unit, the cyborg), index
      in `player_body` of the header: coll tag u32, 11 f32 (max body, max shield, shield recharge velocity = the tag's `shield recharge
      rate` = runtime_shield_recharge_velocity per tick, recharge time, stun time, minimum stun damage, shield failure threshold, failing
      shield leak, friendly damage resistance, standing and crouching collision height), resistance flags u32, then shield material
      type, indirect damage material, shield failure function, material count, head material (first material with the head bit,
      0xFF none) u8, pad 3, band count u8[4]; 8 materials x 24B {type u8, flags u8 (bit 0 head, damage.c:181), pad 2, shield leak,
      shield multiplier, body multiplier, z_lo, z_hi f32}; 4 views x 8 bands x 8B {z_lo f32, material u8, pad 3}. z are fractions of
      the unit's standing collision height (the model's top when a unit has none) in the BIND POSE (cp.node_world); z_lo / z_hi per
      material are the exact vertical extent of its collision surfaces (first bsp of each collision node). The bands are a height-only
      estimate per view (front, left, right, back = gameplay.h GP_SIDE_*): rays from that side are sampled across the body, the
      nearest surface owns each ray and the material meeting most rays owns the height slice (height_bands). A material that owns no
      band (arms beside a torso, a jackal shield next to its body) is HYPOTHESIS territory: OpenCE resolves the exact surface
      (collision_models.c collision_model_test_vector), a height cannot.

Version 5 block (the player's melee, OpenCE units/units.c unit_cause_player_melee_damage :8996, units/bipeds.c :4355):
  melee, at melee_off: weapon_count x 40B (wpn_melee_t, same index as the weapon records) then ONE 132B material table.
  wpn_melee_t: damage_sound u32 (the melee jpt!'s `sound`, units.c unit_melee_sound :8821), anim_sound u32 (sound of the fp melee
      animation), then six f32: damage {lower bound, lo, hi} and response {lower bound, lo, hi} (`player melee damage` / `player melee
      response` jpt! damage bounds; response is damage the swinger takes on a hit, :9279), damage u8 and response u8 (damage record
      index of the two jpt!s, 0xFF none), fp_ticks u16 (frame count of fp slot 13, the melee animation; 0 absent), key_frame u16 (that
      animation's `key frame index`: the tick of the swing the blow lands on, weapons.c:1387), sound_frame u16 (that animation's
      `sound frame index`: the tick anim_sound plays on). The prevents-melee flag is
      bit 9 of the weapon's `flags` (weapons.c:821).
  material table: u32[33], snd! tag index of each material's `melee hit sound` (matg materials, units.c:8810), NONE for none.
"""
import json
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import halotags as ht  # noqa: E402
import collision_parts as cp  # noqa: E402   (bind pose matrices of a model's nodes)
import actor_kinds  # noqa: E402   (the campaign actor kind of a unit tag path: one rule with convert_campaign.py)

ROOT = Path(__file__).resolve().parents[2]
NONE = 0xFFFFFFFF
VERSION = 5   # 2: six dialogue variants; 3: eight weapons, projectile + response tables, 12 first person slots;
              # 4: difficulty rows, actor firing parameters, damage material modifiers, collision bodies;
              # 5: the player's melee block (this file's docstring)
# WPN_* kind order (src/weapon.h): the four a10 weapons first, then the sniper, shotgun, rocket launcher and needler
ORDER = ("weapons\\pistol\\pistol", "weapons\\assault rifle\\assault rifle",
         "weapons\\plasma pistol\\plasma pistol", "weapons\\plasma rifle\\plasma rifle",
         "weapons\\sniper rifle\\sniper rifle", "weapons\\shotgun\\shotgun",
         "weapons\\rocket launcher\\rocket launcher", "weapons\\needler\\needler")
# first person animation slots (items/weapons.h), in WFP_* order (src/weapon.h)
FP_SLOTS = (7, 8, 9, 10, 11, 12, 21, 22, 23, 24, 25, 26)
FP_COUNT = len(FP_SLOTS)
# world units per tick; bullets (pistol 10, AR 10.8, sniper 33.3) and shotgun pellets (4.667) pass, plasma bolts (<= 1.7),
# needles, rockets and grenades are real projectiles
HITSCAN_VELOCITY = 4.0
TICKS = 30
GLOBAL_GRAVITY = 0.0035651792   # physics.c:287, world units per tick^2
NO_DEF = 0xFFFF
RESPONSES = 33                  # materials per projectile
MAX_TRIGGERS = 32               # src/weapon.c table sizes
MAX_PROJECTILES = 24
MAX_RESPONSES = 96

HEADER = "<4s6H5I2H2I5I4HI"
WEAPON = "<I4sI4B4hhHHH5f4ff7IhH%dH%dI2IB3x2fI" % (FP_COUNT, FP_COUNT)
TRIGGER = "<I4f4h4f3f2H2B3H3fH2xI5fI3fB3x"
EFFECT = "<7I2H"
GRENADE = "<2I2BH4f3I5fI2H2I"
VARIANT = "<6I2H3f2H2fI6IH2xf24s32s"
ITEM = "<2I4B2H"
PROJECTILE = "<2I8f2f3f2f3fI3f6fI5f4I" + "HBB" + "33B3x"
RESPONSE = "<5B3x10f3I"
MELEE_SLOT = 13                 # items/weapons.h first person animation slot: melee
BODY_MATERIALS = 8              # src/weapon.h WPN_BODY_MATERIALS / WPN_BODY_BANDS
BODY_BANDS = 8
MAX_DAMAGES = 32                # src/weapon.c MAX_DAMAGES / MAX_BODIES
MAX_BODIES = 16
DIFFICULTY = "<%df" % (4 * 20)  # 20 rows (DIFF_ROWS) x [easy, normal, hard, impossible]
AIFIRE = "<I2H4B44fI"
DAMAGE = "<2B2xI33f"
PROJDMG = "<4B"
BODY_VIEWS = 4                  # front, left, right, back
MELEE = "<2I6f2B3H"
MELEE_MATERIALS = "<33I"
BODY = "<I11fI5B3x4B" + "2B2x5f" * BODY_MATERIALS + "fB3x" * (BODY_BANDS * BODY_VIEWS)
SIZES = {HEADER: 80, WEAPON: 200, TRIGGER: 128, EFFECT: 32, GRENADE: 76, VARIANT: 144, ITEM: 16, PROJECTILE: 200, RESPONSE: 60,
         DIFFICULTY: 320, AIFIRE: 192, DAMAGE: 140, PROJDMG: 4, BODY: 512, MELEE: 40, MELEE_MATERIALS: 132}
for fmt, size in SIZES.items():
    assert struct.calcsize(fmt) == size, (fmt, struct.calcsize(fmt), size)

ITEM_HEALTH, ITEM_SHIELD, ITEM_GRENADE, ITEM_WEAPON, ITEM_AMMO, ITEM_POWERUP = range(6)

# matg `difficulty` rows the runtime needs, in src/weapon.h WPN_DIFF_* order; each is a tag row `<level> <name>` for the levels
# easy / normal / hard / imposs (game/game_globals.c game_difficulty_get_value_by_difficulty reads values[type][level]).
# Consumers (OpenCE): enemy damage damage.c:1513; vitality / shield damage.c:457,470 via game_difficulty_get_team_value; recharge
# damage.c:2087; rate of fire actor_combat.c:2390; projectile error :1270; burst error :1400,1406; new target delay :1231; burst
# separation :603; guidance vs player projectiles.c:769; grenade chance actions.c:3379; grenade timer :2090; melee delay actions.c:2299,2301;
# major upgrade ai.c:608,613,618. NOT exported, dead or unused in OpenCE: friend damage (never read: damage.c:1513 tests the attacker's
# team only), target tracking / target leading (only gate a fraction that is then used unmodified, actor_combat.c:2169-2212), overcharge
# chance and special fire delay (computed, never read: actor_combat.c:1771,1780), infection forms (flood only).
DIFF_ROWS = ("enemy damage", "enemy vitality", "enemy shield", "enemy recharge", "friend vitality", "friend shield", "friend recharge",
             "rate of fire", "projectile error", "burst error", "new target delay", "burst separation", "guidance vs player",
             "grenade chance scale", "grenade timer scale", "melee delay base", "melee delay scale",
             "major upgrade", "major upgrade 1", "major upgrade 2")
DIFF_LEVELS = ("easy", "normal", "hard", "imposs")

# the 33 material types of the damage modifier table, in OpenCE order (game/game_globals.h _material_dirt ..
# _material_hunter_shield; objects/damage_effect_definitions.h material_modifiers[]); also the collision material `material type`
MATERIAL_NAMES = ("dirt", "sand", "stone", "snow", "wood", "metal hollow", "metal thin", "metal thick", "rubber", "glass", "force field",
                  "grunt", "hunter armor", "hunter skin", "elite", "jackal", "jackal energy shield", "engineer skin",
                  "engineer force field", "flood combat form", "flood carrier form", "cyborg armor", "cyborg energy shield",
                  "human armor", "human skin", "sentinel", "monitor", "plastic", "water", "leaves", "elite energy shield", "ice",
                  "hunter shield")
assert len(MATERIAL_NAMES) == RESPONSES
NO_DAMAGE = 0xFF
SLICES = 64          # height slices of the body band derivation
MIN_BAND_SLICES = 3  # a run shorter than this many slices is noise and merges into its neighbour
# the campaign actor kind (gameplay.h GP_*): first token found in the lower-cased unit path, tools/assets/actor_kinds.py (the Flood, sentinel and
# monitor tokens first: "floodcombat elite" also holds "elite"). Kept under this name for the tests that read it.
GP_KINDS = actor_kinds.KIND_TOKENS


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


def melee_animation(weap):
    """(frame count, key frame index, sound tag, sound frame) of the first person melee animation (slot 13), zeros / NONE when the weapon has none.
    OpenCE weapons.c:1351 weapon_get_first_person_animation_time: the frame count and the animation's private_key_frame_index."""
    anims = weap["first person animations"]
    if not anims:
        return 0, 0, NONE, 0
    a = anims.tag.node
    fpw = a["first person weapons"]
    if not fpw:
        return 0, 0, NONE, 0
    slots = fpw[0]["animations"]
    if MELEE_SLOT >= len(slots):
        return 0, 0, NONE, 0
    ai = slots[MELEE_SLOT]["animation"]
    if ai is None or ai < 0 or ai >= len(a["animations"]):
        return 0, 0, NONE, 0
    anim = a["animations"][ai]
    sound, frame = NONE, 0
    if anim["sound"] is not None and anim["sound"] >= 0:
        sound = idx(a["sound references"][anim["sound"]]["sound"])
        frame = max(int(anim["sound frame index"]), 0)
    return int(anim["frame count"]), max(int(anim["key frame index"]), 0), sound, frame


def melee_record(weap, reg):
    """One wpn_melee_t: the `player melee damage` / `player melee response` jpt!s (units.c:9153-9156) and the melee animation."""
    dmg, resp = weap["player melee damage"], weap["player melee response"]
    ticks, key, anim_sound, sound_frame = melee_animation(weap)
    sound = NONE
    if dmg and dmg.tag.node["sound"]:
        sound = idx(dmg.tag.node["sound"])
    return struct.pack(MELEE, sound, anim_sound, *damage_values(dmg), *damage_values(resp), reg.damage.add(dmg), reg.damage.add(resp),
                       ticks, key, sound_frame)


def missing_melee():
    return struct.pack(MELEE, NONE, NONE, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, NO_DAMAGE, NO_DAMAGE, 0, 0, 0)


def melee_materials(m):
    """matg materials[type].melee hit sound -> u32[33] (units.c:8810 unit_melee_sound); NONE for a material without one."""
    mats = m.find("matg")[0].node["materials"]
    return struct.pack(MELEE_MATERIALS, *[idx(mats[t]["melee hit sound"]) if t < len(mats) else NONE for t in range(RESPONSES)])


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


def rgb565(color):
    r, g, b = (min(1.0, max(0.0, float(c))) for c in color)
    return (int(r * 31 + 0.5) << 11) | (int(g * 63 + 0.5) << 5) | int(b * 31 + 0.5)


def tick_delta(seconds):
    """projectile_new :556-562: 1 / ticks when the time is at least one tick, else the timer stays off (0)."""
    ticks = float(seconds) * TICKS
    return 1.0 / ticks if ticks >= 1.0 else 0.0


def area_damage(effect):
    """(min, lo, hi, falloff, cutoff, core, flags) of an effect's first damaging jpt!, zeros when it has none."""
    jpt = effect_damage(effect)
    if jpt is None:
        return (0.0,) * 6 + (0,)
    d = jpt.tag.node
    falloff, cutoff = pair(d["radius"])
    return (*damage_values(jpt), float(falloff), float(cutoff), float(d["damage aoe core radius"]), int(d["damage flags"]))


class Damages:
    """The damage effects (jpt!) the projectiles use, deduplicated: damage flags + the 33 material modifiers.

    OpenCE objects/damage.c object_damage_shield :918 scales the shield part by material_modifiers[the unit's shield material type]
    and object_damage_body :1222 the body part by material_modifiers[the struck collision material's type]; a type past the table
    has no modifier. The flags carry bit 1 `can cause headshots` (damage.c:220 _damage_can_cause_headshots_bit)."""

    def __init__(self):
        self.records, self.infos, self.by_tag = [], [], {}

    def add(self, dep):
        """Index of the jpt! record (NO_DAMAGE for none), building it on first use."""
        if not dep:
            return NO_DAMAGE
        if dep.tag.index in self.by_tag:
            return self.by_tag[dep.tag.index]
        d = dep.tag.node
        mods = [float(d[name]) for name in MATERIAL_NAMES]
        side, category, flags = enum(d, "damage side effect"), enum(d, "damage category"), int(d["damage flags"])
        self.by_tag[dep.tag.index] = len(self.records)
        self.records.append(struct.pack(DAMAGE, side, category, flags, *mods))
        self.infos.append(dict(tag=dep.tag.index, path=dep.tag.path, side_effect=side, category=category, flags=flags,
                               can_cause_headshots=bool(flags & 2),
                               modifiers={n: v for n, v in zip(MATERIAL_NAMES, mods) if v != 1.0}))
        return self.by_tag[dep.tag.index]


class Projectiles:
    """The projectile and material response blocks, shared by every trigger / grenade that names a projectile tag."""

    def __init__(self):
        self.records, self.infos, self.responses = [], [], []
        self.by_tag, self.by_response = {}, {}
        self.damage = Damages()
        self.damage_rows = []   # projdmg block: per projectile record, the damage indices of its impact / attached / area / super jpt!

    def response(self, r):
        low, high = pair(r["potential between"])
        vlo, vhi = pair(r["potential and"])
        packed = struct.pack(RESPONSE, enum(r, "default response"), enum(r, "potential response"),
                             int(r["potential flags"]) & 0xFF, enum(r, "scale effects by"), int(r["flags"]) & 0xFF,
                             float(r["potential skip fraction"]), float(low), float(high), float(vlo), float(vhi),
                             float(r["angular noise"]), float(r["velocity noise"]), float(r["initial friction"]),
                             float(r["parallel friction"]), float(r["perpendicular friction"]),
                             effect_sound(r["default effect"]), effect_sound(r["potential effect"]), effect_sound(r["detonation effect"]))
        if packed not in self.by_response:
            self.by_response[packed] = len(self.responses)
            self.responses.append(packed)
        return self.by_response[packed]

    def zero_response(self):
        packed = struct.pack(RESPONSE, 0, 0, 0, 0, 0, *[0.0] * 10, NONE, NONE, NONE)   # items/projectile_definitions.c:26: all zero, no effect
        if packed not in self.by_response:
            self.by_response[packed] = len(self.responses)
            self.responses.append(packed)
        return self.by_response[packed]

    def add(self, dep):
        """Index of the dependency's projectile record, building it on first use."""
        if not dep:
            return NO_DEF
        if dep.tag.index in self.by_tag:
            return self.by_tag[dep.tag.index]
        p = dep.tag.node
        v0, vf = float(p["initial velocity"]), float(p["final velocity"])
        lo, hi = pair(p["air damage range"])
        wlo, whi = pair(p["water damage range"])
        # projectile_calculate_deceleration_from_distances :1110 and projectile_calculate_deceleration :1165
        decel = (v0 * v0 - vf * vf) / (2.0 * (hi - lo)) if v0 != vf and hi != lo else 0.0
        decel_delta = lo / v0 if lo > 0.0 and v0 != 0.0 else 0.0
        timer = pair(p["timer"])
        impact, attached, area, sup = p["impact damage"], p["attached detonation damage"], area_damage(p["effect"]), area_damage(p["super detonation"])
        contrail, light = NONE, None
        for a in p["attachments"]:
            kind = a["type"]
            if kind and kind.cls == "cont" and contrail == NONE:
                contrail = idx(kind)
            elif kind and kind.cls == "ligh" and light is None:
                light = kind.tag.node["color lower bound"][1:4]   # a, r, g, b
        gravity = float(p["air gravity scale"]) * GLOBAL_GRAVITY
        model = idx(p["model"])
        # thrown grenades have no initial velocity: the thrower gives it (units.c:11870)
        render = 3 if v0 < 0.01 and model != NONE else 1 if light is not None else 2 if model != NONE else 0
        responses = [self.response(r) for r in p["projectile material response"]]
        if len(responses) > RESPONSES:
            raise ValueError(f"{dep.tag.path}: {len(responses)} material responses")
        # a material past the block's count uses default_projectile_material_response (projectiles.c:1579-1589,
        # projectile_definitions.c:26): all zero, disappear
        responses += [self.zero_response()] * (RESPONSES - len(responses))
        if max(responses) > 255:
            raise ValueError("too many distinct material responses")
        record = struct.pack(PROJECTILE, dep.tag.index, int(p["projectile flags"]),
                             v0, vf, float(p["minimum velocity"]), float(p["maximum range"]), gravity, decel, decel_delta, float(whi),
                             float(p["guided angular velocity"]) / TICKS, float(p["collision radius"]),
                             tick_delta(p["arming time"]), tick_delta(timer[0]), tick_delta(timer[1]), float(lo), float(hi),
                             *damage_values(impact), int(impact.tag.node["damage flags"]) if impact else 0,
                             *damage_values(attached), *area, *sup[:5],
                             idx(p["model"]), contrail, effect_sound(p["effect"]), effect_sound(p["detonation started"]),
                             rgb565(light) if light is not None else 0, enum(p, "detonation timer starts"), render, *responses)
        self.by_tag[dep.tag.index] = len(self.records)
        self.records.append(record)
        # area = the detonation effect's first damaging jpt!, super = the same for the super detonation (area_damage / effect_damage)
        slots = (self.damage.add(impact), self.damage.add(attached),
                 self.damage.add(effect_damage(p["effect"])), self.damage.add(effect_damage(p["super detonation"])))
        self.damage_rows.append(struct.pack(PROJDMG, *slots))
        self.infos.append(dict(tag=dep.tag.index, path=dep.tag.path, damage_effects=slots, v0=v0, vf=vf, vmin=float(p["minimum velocity"]),
                               max_range=float(p["maximum range"]), decel=decel, damage_range=(float(lo), float(hi)),
                               impact=damage_values(impact), attached=damage_values(attached), area=area[:7], super=sup[:5],
                               arming=float(p["arming time"]), timer=timer, model=model, contrail=contrail, render=render,
                               light=rgb565(light) if light is not None else 0, responses=len(set(responses))))
        return self.by_tag[dep.tag.index]


def trigger_record(t, reg):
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
                       reg.add(proj), idx(damage),
                       v0, float(p["final velocity"]) if p else 0.0, float(p["air gravity scale"]) if p else 0.0,
                       float(p["guided angular velocity"]) if p else 0.0, float(p["maximum range"]) if p else 0.0,
                       int(p["projectile flags"]) if p else 0,
                       *damage_values(damage), int(v0 >= HITSCAN_VELOCITY))
    out = head + b"".join(struct.pack(EFFECT, *e) for e in effects)
    info = dict(rate_of_fire=rof, error_angle=angle, projectile=idx(proj), projectile_def=reg.add(proj), damage=idx(damage), velocity=v0,
                hitscan=v0 >= HITSCAN_VELOCITY, heat=float(t["heat generated per round"]), age=float(t["age generated per round"]),
                charging_ticks=int(float(t["charging time"]) * TICKS), effects=[dict(fire=e[3], misfire=e[4], empty=e[5]) for e in effects])
    return out, info


def missing_weapon():
    """A kind the map does not carry: weapon_kind_for_tag never matches it and it has no triggers."""
    return struct.pack(WEAPON, NONE, b"", 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
                       *([0.0] * 10), NONE, NONE, NONE, NONE, NONE, NONE, NONE, 0, 0,
                       *([0] * FP_COUNT), *([NONE] * FP_COUNT), NONE, NONE, 0, 0.0, 0.0, 0)


def weapon_records(m, ammo_rounds, reg):
    weapons, triggers, infos, melees = [], [], [], []
    for path in ORDER:
        try:
            tag = m.tag("weap", path)
        except KeyError:
            weapons.append(missing_weapon())
            melees.append(missing_melee())
            infos.append(dict(tag=NONE, path=path, missing=True))
            continue
        w = tag.node
        melees.append(melee_record(w, reg))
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
            rec, info = trigger_record(t, reg)
            triggers.append(rec)
            tinfo.append(info)
        zoom = pair(w["zoom magnification range"])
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
                                   idx(w["model"]), int(w["zoom levels"]) & 0xFF, float(zoom[0]), float(zoom[1]), 0))
        infos.append(dict(tag=tag.index, path=path, label=label.decode(), model=idx(w["model"]), fp_model=idx(w["first person model"]),
                          hud=idx(w["hud interface"]), magazine=[ri("rounds loaded maximum"), ri("rounds total initial"),
                          ri("rounds reserved maximum")], ammo=[ammo_eq, ammo_n], recoil_ticks=recoil_ticks(w),
                          fp_ticks=dict(zip(FP_SLOTS, ticks)), fp_sound=dict(zip(FP_SLOTS, sounds)), triggers=tinfo))
    return weapons, triggers, infos, melees


def grenade_records(m, reg):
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
                               idx(explosion), float(lo_r), float(hi_r), *damage_values(explosion), effect_sound(p["effect"]),
                               reg.add(proj), idx(g["equipment"].tag.node["model"]) & 0xFFFF,
                               effect_sound(g["throwing effect"]), effect_sound(g["equipment"].tag.node["pickup sound"])))
        infos.append(dict(type=gtype, equipment=idx(g["equipment"]), projectile=idx(proj), projectile_def=reg.add(proj), model=idx(g["equipment"].tag.node["model"]),
                          maximum=int(g["maximum count"]),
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


def ai_trigger_index(weap, kind_first, ai_first, triggers, tinfo, reg):
    """First trigger of an actor's weapon. A player kind reuses that kind's triggers; any other weapon (fuel rod, sentinel beam,
    energy sword ...) gets its triggers appended once after the player ones. NO_DEF when unarmed or the weapon has none."""
    if not weap:
        return NO_DEF
    tag = weap.tag.index
    if tag in kind_first:
        return kind_first[tag]
    if tag not in ai_first:
        node = weap.tag.node
        ai_first[tag] = len(triggers) if node["triggers"] else NO_DEF
        for t in node["triggers"]:
            rec, info = trigger_record(t, reg)
            triggers.append(rec)
            tinfo.append(dict(info, weapon=weap.tag.path))
    return ai_first[tag]


def difficulty_record(m):
    """matg difficulty rows -> (packed block, {row: [easy, normal, hard, imposs]}). The campaign scenarios all use the same
    globals tag content; the export is per map and tests/test_weapons.py asserts the ten maps agree."""
    d = m.find("matg")[0].node["difficulty"][0]
    rows = {name: [float(d[f"{level} {name}"]) for level in DIFF_LEVELS] for name in DIFF_ROWS}
    return struct.pack(DIFFICULTY, *[v for name in DIFF_ROWS for v in rows[name]]), rows


def surface_ring(edges, points, index, first):
    """Vertices of collision surface `index` in ring order (convert_collision.surface_ring on halotags nodes)."""
    ring, edge = [], first
    for _ in range(len(edges)):
        e = edges[edge]
        vertex, edge = (e["start vertex"], e["forward edge"]) if e["left surface"] == index else (e["end vertex"], e["reverse edge"])
        ring.append(points[vertex])
        if edge == first:
            return ring
    raise ValueError("collision surface edge ring does not close")


def bind_triangles(unit, coll):
    """[(collision material index, (a, b, c))] of the unit's collision model in the bind pose, model space (z up, origin at the feet).
    One bsp per node, bsps[0] (collision_parts.node_bsp: OpenCE collision_models.c picks a permutation per region; the biped models
    carry one bsp per node, the census in convert_object_collision.py counts the ones that do not)."""
    model = unit["model"]
    if not model:
        return []
    world = []
    for n in model.tag.node["nodes"]:
        local = cp.local_matrix(n["default rotation"], n["default translation"])
        parent = n["parent node index"]
        world.append(local if parent < 0 else cp.matmul(world[parent], local))
    out = []
    materials = len(coll["materials"])
    for index, node in enumerate(coll["nodes"]):
        bsp = cp.node_bsp(node) if index < len(world) else None
        if bsp is None:
            continue
        points = [cp.apply(world[index], v["point"]) for v in bsp["vertices"]]
        edges = list(bsp["edges"])
        for s, surface in enumerate(bsp["surfaces"]):
            if not 0 <= surface["material"] < materials:   # no collision material: no damage material either
                continue
            ring = surface_ring(edges, points, s, surface["first edge"])
            for i in range(1, len(ring) - 1):
                out.append((surface["material"], (ring[0], ring[i], ring[i + 1])))
    return out


VIEWS = ("front", "left", "right", "back")   # src/weapon.h WPN_VIEW_*; the order of gameplay.h GP_SIDE_FRONT / LEFT / RIGHT / BACK
# (depth axis, sign towards the viewer, lateral axis): Halo model space is x forward, y left, z up (a viewer in front stands at +x)
VIEW_AXES = ((0, 1.0, 1), (1, 1.0, 0), (1, -1.0, 0), (0, -1.0, 1))
LATERAL_CELLS = 32


def view_owners(triangles, view, zlo, step, ulo, ustep):
    """Per z slice, the material a ray from `view` meets most often (cells of the slice x LATERAL_CELLS columns, nearest triangle
    along the depth axis wins the cell); None for a slice nothing covers."""
    depth_axis, sign, lateral = VIEW_AXES[view]
    near = {}   # (row, column) -> (depth towards the viewer, material)
    for mat, tri in triangles:
        pts = [(p[lateral], p[2], sign * p[depth_axis]) for p in tri]
        (ax, az, ad), (bx, bz, bd), (cx, cz, cd) = pts
        det = (bz - cz) * (ax - cx) + (cx - bx) * (az - cz)
        if abs(det) < 1e-12:
            continue
        c0 = max(0, int((min(ax, bx, cx) - ulo) / ustep))
        c1 = min(LATERAL_CELLS - 1, int((max(ax, bx, cx) - ulo) / ustep))
        r0 = max(0, int((min(az, bz, cz) - zlo) / step))
        r1 = min(SLICES - 1, int((max(az, bz, cz) - zlo) / step))
        for r in range(r0, r1 + 1):
            z = zlo + (r + 0.5) * step
            for c in range(c0, c1 + 1):
                u = ulo + (c + 0.5) * ustep
                w0 = ((bz - cz) * (u - cx) + (cx - bx) * (z - cz)) / det
                w1 = ((cz - az) * (u - cx) + (ax - cx) * (z - cz)) / det
                w2 = 1.0 - w0 - w1
                if w0 < -1e-9 or w1 < -1e-9 or w2 < -1e-9:
                    continue
                d = w0 * ad + w1 * bd + w2 * cd
                if (r, c) not in near or d > near[(r, c)][0]:
                    near[(r, c)] = (d, mat)
    counts = [dict() for _ in range(SLICES)]
    for (r, _), (_, mat) in near.items():
        counts[r][mat] = counts[r].get(mat, 0) + 1
    owner = [max(c, key=lambda k: (c[k], -k)) if c else None for c in counts]
    for i in range(SLICES):                       # an empty slice takes the one below it, else the one above
        if owner[i] is None:
            owner[i] = owner[i - 1] if i and owner[i - 1] is not None else next((o for o in owner[i:] if o is not None), None)
    return owner


def merge_runs(owner):
    """Slice owners -> [[material, first slice, slice count]]: runs shorter than MIN_BAND_SLICES merge into a neighbour (the previous
    one, else the next) and the shortest merge first until at most BODY_BANDS remain."""
    runs = []
    for i, o in enumerate(owner):
        if runs and runs[-1][0] == o:
            runs[-1][2] += 1
        else:
            runs.append([o, i, 1])
    while len(runs) > 1:
        short = min(range(len(runs)), key=lambda r: runs[r][2])
        if runs[short][2] >= MIN_BAND_SLICES and len(runs) <= BODY_BANDS:
            break
        into = short - 1 if short else 1
        runs[into][2] += runs[short][2]
        if into > short:
            runs[into][1] = runs[short][1]
        del runs[short]
        k = 1                                      # two neighbours of one material become one
        while k < len(runs):
            if runs[k][0] == runs[k - 1][0]:
                runs[k - 1][2] += runs[k][2]
                del runs[k]
            else:
                k += 1
    return runs


def height_bands(triangles, reference):
    """([bands per view], {material: (z_lo, z_hi) as fractions of `reference`}) from the bind pose collision surfaces.

    Per material the exact vertical extent (any surface of it spans this z range). The bands are a HEIGHT-ONLY estimate, per view
    (VIEWS: the side the shot comes from), of which material a hit lands on: the model is cut into SLICES z slices and rays from
    that side are sampled on a LATERAL_CELLS grid (the nearest triangle owns each ray, as OpenCE's collision_model_test_vector takes
    the first surface hit); the material meeting most rays owns the slice. Runs shorter than MIN_BAND_SLICES merge into a
    neighbour, at most BODY_BANDS survive. A band is (first z fraction, material); the first starts at -1 (everything below). A
    material that never owns a slice has an extent but no band in that view (arms beside a torso from the front); telling those
    apart needs the hit's lateral position (HYPOTHESIS: a runtime may refine it, OpenCE resolves the exact surface)."""
    extent = {}
    for mat, tri in triangles:
        zs = [p[2] for p in tri]
        lo, hi = extent.get(mat, (1e9, -1e9))
        extent[mat] = (min(lo, min(zs)), max(hi, max(zs)))
    if not extent:
        return [[] for _ in VIEWS], {}
    zlo, zhi = min(e[0] for e in extent.values()), max(e[1] for e in extent.values())
    step = (zhi - zlo) / SLICES or 1.0
    views = []
    for view in range(len(VIEWS)):
        lateral = VIEW_AXES[view][2]
        us = [p[lateral] for _, t in triangles for p in t]
        ulo, ustep = min(us), ((max(us) - min(us)) / LATERAL_CELLS or 1.0)
        runs = merge_runs(view_owners(triangles, view, zlo, step, ulo, ustep))
        views.append([((-1.0 if r == 0 else (zlo + runs[r][1] * step) / reference), runs[r][0]) for r in range(len(runs))])
    return views, {mat: (lo / reference, hi / reference) for mat, (lo, hi) in extent.items()}


class Bodies:
    """One collision body per distinct unit: the resistance numbers and materials objects/damage.c reads when the unit is hit, and
    the height bands of its materials. Keyed by unit tag (the bind pose and standing height are the unit's, the collision model
    may be shared: a sitting marine uses the marine's)."""

    def __init__(self):
        self.records, self.infos, self.by_unit = [], [], {}

    def info_of(self, dep):
        """The unit's body info dict (key `index` = its place in the block), None when it has no collision model."""
        index = self.add(dep)
        return self.infos[index] if index != NO_DEF else None

    def add(self, dep):
        """Index of the unit's body, or 0xFFFF when the unit has no collision model."""
        if not dep:
            return NO_DEF
        if dep.tag.index in self.by_unit:
            return self.by_unit[dep.tag.index]
        unit = dep.tag.node
        coll_dep = unit["collision model"]
        if not coll_dep:
            self.by_unit[dep.tag.index] = NO_DEF
            return NO_DEF
        coll = coll_dep.tag.node
        if len(coll["materials"]) > BODY_MATERIALS:
            raise ValueError(f"{coll_dep.tag.path}: {len(coll['materials'])} collision materials (max {BODY_MATERIALS})")
        keys = unit.keys()
        standing = float(unit["standing collision height"]) if "standing collision height" in keys else 0.0
        crouching = float(unit["crouching collision height"]) if "crouching collision height" in keys else 0.0
        triangles = bind_triangles(unit, coll)
        top = max((p[2] for _, t in triangles for p in t), default=0.0)
        reference = standing if standing > 0.0 else top if top > 0.0 else 1.0
        views, extents = height_bands(triangles, reference)
        assert len(views) == len(VIEWS) and all(len(v) <= BODY_BANDS for v in views)
        materials, minfo, head = [], [], 0xFF
        for i, mat in enumerate(coll["materials"]):
            flags = int(mat["flags"]) & 0xFF
            if flags & 1 and head == 0xFF:   # damage.c:181 _damage_material_head_bit
                head = i
            lo, hi = extents.get(i, (1.0, 0.0))   # lo > hi: no surface uses it
            row = (enum(mat, "material type"), flags, float(mat["shield leak percentage"]),
                   float(mat["shield damage multiplier"]), float(mat["body damage multiplier"]), lo, hi)
            materials.append(row)
            minfo.append(dict(name=mat["name"], type=MATERIAL_NAMES[row[0]], flags=flags, shield_leak=row[2], shield_mult=row[3],
                              body_mult=row[4], z_lo=lo, z_hi=hi))
        materials += [(0, 0, 0.0, 0.0, 0.0, 1.0, 0.0)] * (BODY_MATERIALS - len(materials))
        flat_m = [x for row in materials for x in (row[0], row[1], *row[2:])]
        flat_b = [x for bands in views for row in bands + [(0.0, 0)] * (BODY_BANDS - len(bands)) for x in row]
        record = struct.pack(BODY, coll_dep.tag.index,
                             float(coll["maximum body vitality"]), float(coll["maximum shield vitality"]),
                             float(coll["shield recharge rate"]), float(coll["recharge time"]), float(coll["stun time"]),
                             float(coll["minimum stun damage"]), float(coll["shield failure threshold"]),
                             float(coll["failing shield leak fraction"]), float(coll["friendly damage resistance"]), standing, crouching,
                             int(coll["flags"]), enum(coll, "shield material type"), int(coll["indirect damage material"]) & 0xFF,
                             enum(coll, "shield failure function"), len(coll["materials"]), head, *[len(v) for v in views],
                             *flat_m, *flat_b)
        self.by_unit[dep.tag.index] = len(self.records)
        self.records.append(record)
        self.infos.append(dict(index=len(self.records) - 1, unit=dep.tag.index, unit_path=dep.tag.path, coll=coll_dep.tag.index, coll_path=coll_dep.tag.path,
                               max_body=float(coll["maximum body vitality"]), max_shield=float(coll["maximum shield vitality"]),
                               shield_material=MATERIAL_NAMES[enum(coll, "shield material type")],
                               indirect_material=int(coll["indirect damage material"]), shield_recharge_rate=float(coll["shield recharge rate"]),
                               shield_stun_time=float(coll["stun time"]), standing_height=standing, crouching_height=crouching,
                               model_top=top, head_material=head, materials=minfo,
                               bands={VIEWS[v]: [dict(from_z=b[0], material=b[1]) for b in views[v]] for v in range(len(VIEWS))}))
        return self.by_unit[dep.tag.index]


def ai_fire_record(variant, firing, unit_path, body):
    """The AI fire block of one actor variant (the aifire block, parallel to the variant block).

    variant, firing: halotags Tags of actv. body: the unit's Bodies info dict (None: no collision model). firing: the actv whose ranged combat properties apply = the weapon's `actor firing parameters` when set, else the variant itself
    (OpenCE ai/actor_combat.c:441 actor_combat_get_firing_variant_definition). Burst geometry, firing patterns, rate of fire, errors,
    damage modifier, first burst delay and tracking / leading all come from it (actor_start_burst :1196, actor_combat_get_firing_parameters
    :466). Melee and grenade settings stay the variant's own (actions.c:2089,3378 read the actor's variant_definition). Vitality is the
    variant's: actors.c:2400 actor_customize_unit replaces BOTH the unit collision model's maximum body and shield with the variant's
    pair when either is above zero (damage.c:414 object_initialize_vitality), else the collision model's stay."""
    a, f = variant.node, firing.node
    bv, sv = float(a["body vitality"]), float(a["shield vitality"])
    if not (bv > 0.0 or sv > 0.0) and body is not None:
        bv, sv = body["max_body"], body["max_shield"]
    pairf = lambda node, name: tuple(float(x) for x in pair(node[name]))
    pattern = lambda prefix: tuple(float(f[f"{prefix} {s}"]) for s in ("burst duration", "burst separation", "rate of fire", "projectile error"))
    delay, ret = pairf(f, "first burst delay time"), pairf(f, "burst return length")
    dur, sep = pairf(f, "burst duration"), pairf(f, "burst separation")
    actor = a["actor definition"]
    melee_delay = float(actor.tag.node["melee attack delay"]) if actor else 0.0
    new_target, moving, berserk = pattern("new target"), pattern("moving"), pattern("berserk")
    path = unit_path.lower()
    gp_kind = actor_kinds.unit_kind(path)
    floats = (bv, sv,
              float(f["maximum firing distance"]), float(f["rate of fire"]), float(f["projectile error"]),
              delay[0], delay[1], float(f["new target firing pattern time"]),
              float(f["target tracking"]), float(f["target leading"]),
              float(f["weapon damage modifier"]), float(f["damage per second"]), float(f["special damage modifier"]),
              float(f["special projectile error"]),
              float(f["burst origin radius"]), float(f["burst origin angle"]), ret[0], ret[1], float(f["burst return angle"]),
              dur[0], dur[1], sep[0], sep[1], float(f["burst angular velocity"]),
              *new_target, *moving, *berserk,
              float(a["melee range"]), float(a["melee abort range"]), float(a["berserk melee range"]),
              float(a["berserk melee abort range"]), melee_delay,
              float(a["grenade chance"]), float(a["grenade check time"]), float(a["encounter grenade timeout"]))
    assert len(floats) == 44
    body_index = body["index"] if body is not None else NO_DEF
    packed = struct.pack(AIFIRE, firing.index, body_index, 0, gp_kind, enum(f, "special fire mode"), 0, 0, *floats, 0)
    info = dict(tag=variant.index, path=variant.path, firing_tag=firing.index, firing_path=firing.path,
                firing_from_weapon=firing.index != variant.index, body=body_index, gp_kind=gp_kind,
                special_fire_mode=enum(f, "special fire mode"),
                body_vitality=bv, shield_vitality=sv, raw_vitality=(float(a["body vitality"]), float(a["shield vitality"])),
                maximum_firing_range=floats[2], rate_of_fire=floats[3], projectile_error=floats[4], first_burst_delay=delay,
                new_target_pattern_time=floats[7], target_track_fraction=floats[8], target_lead_fraction=floats[9],
                weapon_damage_modifier=floats[10], damage_per_second=floats[11], special_damage_modifier=floats[12],
                special_projectile_error=floats[13], burst_origin_radius=floats[14], burst_origin_angle=floats[15], burst_return_length=ret,
                burst_return_angle=floats[18], burst_duration=dur, burst_separation=sep, burst_max_angular_velocity=floats[23],
                new_target=new_target, moving=moving, berserk=berserk, melee_range=floats[36], melee_abort_range=floats[37],
                berserk_melee_range=floats[38], berserk_melee_abort_range=floats[39], melee_attack_delay=melee_delay,
                grenade_chance=floats[41], grenade_check_time=floats[42], encounter_grenade_timeout=floats[43])
    return packed, info


def variant_records(m, grenade_equipment, kind_first, triggers, tinfo, reg, bodies):
    ai_first = {}
    scn = m.by_id[m.scenario_id].node
    tags = []
    for entry in scn["actor palette"]:
        dep = entry["reference"]
        if dep and dep.tag.index not in tags:
            tags.append(dep.tag.index)
            major = dep.tag.node["major variant"]
            if major and major.tag.index not in tags:
                tags.append(major.tag.index)
    rows, infos, ai_rows = [], [], []
    for tag_index in sorted(tags):
        a = m.tags[tag_index].node
        unit = a["unit"].tag.node if a["unit"] else None
        weap = a["weapon"]
        firing = weap.tag.node["actor firing parameters"] if weap else None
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
        if len(label) >= 24 or len(hand) >= 32:
            raise ValueError("label or hand marker too long")
        ai_trigger = ai_trigger_index(weap, kind_first, ai_first, triggers, tinfo, reg)
        body = bodies.info_of(a["unit"])
        variant_tag = m.tags[tag_index]
        ai_row, ai_info = ai_fire_record(variant_tag, firing.tag if firing else variant_tag, a["unit"].tag.path if a["unit"] else "", body)
        ai_rows.append(ai_row)
        rows.append(struct.pack(VARIANT, tag_index, idx(a["major variant"]), idx(a["unit"]), idx(weap), gtype,
                                grenade_equipment[gtype] if gtype != NONE else NONE, gmin, gmax,
                                float(a["don't drop grenades chance"]), float(loaded[0]), float(loaded[1]),
                                int(ammo[0]), int(ammo[1]), float(a["body vitality"]), float(a["shield vitality"]),
                                len(dialogue), *(dialogue + [NONE] * (6 - len(dialogue))),
                                ai_trigger, float(unit["grenade velocity"]) if unit is not None else 0.0,
                                label.encode("latin-1"), hand.encode("latin-1")))
        infos.append(dict(tag=tag_index, path=m.tags[tag_index].path, weapon=idx(weap), ai_trigger=ai_trigger,
                          grenade_velocity=float(unit["grenade velocity"]) if unit is not None else 0.0,
                          label=label, hand=hand, grenade=gtype,
                          grenades=(gmin, gmax), dont_drop=float(a["don't drop grenades chance"]), drop_loaded=loaded,
                          drop_ammo=ammo, dialogue=dialogue, aifire=ai_info))
    return rows, infos, ai_rows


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
    reg = Projectiles()
    weapons, triggers, winfo, melees = weapon_records(m, ammo_rounds, reg)
    weapon_tags = [i["tag"] for i in winfo]   # NONE for a kind the map lacks
    kind_first = {}   # weapon tag -> first trigger index, for the actor variants that carry a player kind
    for rec, info in zip(weapons, winfo):
        if not info.get("missing"):
            kind_first[info["tag"]] = struct.unpack_from(WEAPON, rec)[6]
    grenades, ginfo = grenade_records(m, reg)
    grenade_equipment = [struct.unpack_from("<I", g, 0)[0] for g in grenades]
    tinfo = []
    bodies = Bodies()
    variants, vinfo, aifire = variant_records(m, grenade_equipment, kind_first, triggers, tinfo, reg, bodies)
    # the player: matg `player information` unit (the cyborg), a victim like any other (damage.c object_damage_* read its collision model)
    players = m.find("matg")[0].node["player information"]
    player_body = bodies.add(players[0]["unit"]) if len(players) else NO_DEF
    if len(reg.damage.records) > MAX_DAMAGES or len(bodies.records) > MAX_BODIES:
        raise ValueError(f"{len(reg.damage.records)} damage effects / {len(bodies.records)} bodies (max {MAX_DAMAGES} / {MAX_BODIES}, src/weapon.c)")
    difficulty, dinfo = difficulty_record(m)
    if len(triggers) > MAX_TRIGGERS:
        raise ValueError(f"{len(triggers)} triggers (max {MAX_TRIGGERS})")
    if len(reg.records) > MAX_PROJECTILES or len(reg.responses) > MAX_RESPONSES:
        raise ValueError(f"{len(reg.records)} projectiles / {len(reg.responses)} responses "
                         f"(max {MAX_PROJECTILES} / {MAX_RESPONSES}, src/weapon.c)")
    items, iinfo = item_records(m, weapon_tags, ammo_rounds)
    for what, n, limit in (("variants", len(variants), 64), ("items", len(items), 64), ("grenades", len(grenades), 4)):
        if n > limit:
            raise ValueError(f"{n} {what} (max {limit}, src/weapon.c)")
    blocks = (weapons, triggers, grenades, variants, items, reg.records, reg.responses,
              [difficulty], aifire, reg.damage.records, reg.damage_rows, bodies.records, [*melees, melee_materials(m)])
    off = struct.calcsize(HEADER)
    offs = []
    for block in blocks:
        offs.append(off)
        off += sum(len(b) for b in block)
    assert len(aifire) == len(variants) and len(reg.damage_rows) == len(reg.records)
    out = struct.pack(HEADER, b"DCWP", VERSION, len(weapons), len(triggers), len(grenades), len(variants), len(items),
                      *offs[:5], len(reg.records), len(reg.responses), offs[5], offs[6],
                      offs[7], offs[8], offs[9], offs[10], offs[11], len(reg.damage.records), len(bodies.records), player_body, 0, offs[12])
    out += b"".join(b"".join(block) for block in blocks)
    return out, dict(weapons=winfo, grenades=ginfo, variants=vinfo, items=iinfo, projectiles=reg.infos, ai_triggers=tinfo,
                     difficulty=dinfo, damage=reg.damage.infos, bodies=bodies.infos, player_body=player_body)


def main(argv):
    name = argv[argv.index("--map") + 1] if "--map" in argv else "a10"
    base = ROOT / "assets_build" / name
    data, info = build(ht.load_map(name))
    base.mkdir(parents=True, exist_ok=True)
    (base / "weapons.bin").write_bytes(data)
    (base / "weapons.json").write_text(json.dumps(info, indent=1), encoding="utf-8")
    present = sum(1 for w in info["weapons"] if not w.get("missing"))
    print(f"weapons.bin: {len(info['weapons'])} weapons ({present} present), {len(info['grenades'])} grenades, "
          f"{len(info['variants'])} variants, {len(info['items'])} items, {len(info['projectiles'])} projectiles, "
          f"{len(info['damage'])} damage effects, {len(info['bodies'])} bodies, {len(data)} bytes")


if __name__ == "__main__":
    main(sys.argv[1:])
