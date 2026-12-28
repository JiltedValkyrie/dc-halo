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
  header (80 B in version 5, the first fields below; 164 B now, HEADER at the end of the version notes): 'DCWP', version u16, weapon_count u16, trigger_count u16, grenade_count u16, variant_count u16, item_count u16,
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
      melee_damage u32 (the `player melee damage` jpt! tag index, the melee block has its numbers), model_tag u32, zoom_levels u8, pad 3, zoom_mag_lo, zoom_mag_hi f32, charge_sound u32,
      zoom_in_sound, zoom_out_sound u32 (v10: the tag's `zoom in sound` / `zoom out sound` snd!, items/weapon_definitions.h:216-217; NONE; 200 -> 208 bytes)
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
      damage_min, damage_lo, damage_hi f32, hitscan u8 (port: initial velocity >= HITSCAN_VELOCITY), rounds_between_tracers u8 (#172: the tag's `projectiles between contrails`, 0..255; 0 in an older file), pad 2,
      effects[2] x 32B {fire_effect, misfire_effect, empty_effect, fire_sound, misfire_sound, empty_sound, firing_damage u32,
                        shots_lo, shots_hi u16}
      The player weapons' triggers come first (in kind order), then the triggers of every other weapon an actor variant
      carries (the variant's ai_trigger indexes them).
  grenade 76B (wpn_grenade_def_t), index = grenade type (matg grenades): equipment, projectile u32, grenade_type u8,
      timer_starts u8, projectile_flags u16, arming_time, timer_lo, timer_hi, gravity_scale f32, detonation_effect,
      attached_damage, explosion_damage u32, radius_lo, radius_hi, damage_min, damage_lo, damage_hi f32, explosion_sound u32,
      projectile_def u16, model u16 (the equipment's model tag, the thrown grenade's card; 0xFFFF none),
      throw_sound (matg throwing effect, units.c:4613), pickup_sound (equipment pickup sound, equipment.c:64) u32
  variant 144B (wpn_variant_t), sorted by variant_tag: variant_tag, major_tag, unit_tag, weapon_tag u32, grenade_type,
      grenade_equipment u32 (NONE: no grenades), grenade_min, grenade_max u16, dont_drop_grenades, drop_loaded_lo,
      drop_loaded_hi f32, drop_ammo_lo, drop_ammo_hi u16, body_vitality, shield_vitality f32, dialogue_count u16,
      actor_flags u16 (#140: the actv `flags`, bit 4 active camouflage, bit 5 super; was the high half of a u32 count, so 0 in an older file), dialogue u32[6] (udlg of dialogue variant 0, else every entry; released maps use at most 6, unit_dialogue.c:1124),
      ai_trigger u16 (first trigger of the variant's weapon, 0xFFFF unarmed), held_model u16 (the weapon's third person model tag
      when it goes in a hand marker, 0xFFFF none: held_model_of; was pad, so 0 in an older file is none too), unit_grenade_velocity f32 (the unit tag's
      `grenade velocity`, world units per second: units.c:11917 throws at aim * velocity / 30),
      weapon_label char[24], hand_marker char[32] ("" with a weapon: an integrated weapon, hunter / sentinel: no held card)
      (OpenCE actors.c:2388 actor_customize_unit; units.c:7675 unit_ready_desired_weapon -> the hand marker of the `stand`
       seat's weapon class whose weapon type label matches the weapon label, the last match winning as in units.c:8192)
  item 16B (wpn_item_t), one per weapon / equipment palette object, sorted by model_tag: model_tag, object_tag u32,
      kind u8 (0 health, 1 shield, 2 grenade, 3 weapon, 4 ammo, 5 other powerup), weapon_kind u8 (0xFF), grenade_type u8
      (0xFF), powerup u8 (EquipmentPowerupType), amount u16 (weapon: rounds beyond the first magazine, weapons.c:852
      weapon_new; ammo: magazine object rounds, weapons.c:1096; grenade: 1, players.c:4330; health: 100),
      message u16 (the hud item message string: the object's hud_message_index; ammo: its weapon's + 1, the message_offset of
      hud.c:759 hud_picked_up_ammunition)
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
      model_tag, contrail_tag, detonation_sound, started_sound (the detonation started effect) u32, light_rgb565 u16, timer_starts u8, render_class u8 (0 bullet, 4 tracer: a model-less explosive shell drawn as a streak (53 VF2), 1 energy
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
      grenade chance / check time / encounter timeout; defense u32 (v7: the low byte is the actr's defense row, 0xFF none; was reserved). Which actv: the weapon's `actor firing parameters` when set, else
      the variant (ai/actor_combat.c:441 actor_combat_get_firing_variant_definition) for the ranged combat fields; melee and grenade
      fields are the variant's (actions.c:2089,3378). Vitality: actors.c:2400 actor_customize_unit hands the variant's body AND shield
      to damage.c:420 object_initialize_vitality when either is above zero, else the unit's collision model values stay.
  damage 140B (wpn_damage_def_t), one per distinct jpt! the projectiles use: side effect u8, category u8, pad 2, damage flags u32 (bit 1
      can cause headshots, damage.c:226), material_modifiers f32[33] in MATERIAL_NAMES order (game_globals.h; the tag holds 40 slots, the
      shipped types are 0-32; a type past 32 has no modifier).
  projdmg 4B, one per projectile record, same index: the damage record index (0xFF none) of the projectile's impact damage, attached
      detonation damage, detonation effect's first damaging jpt! and super detonation's.
  bodies 512B (wpn_body_t), one per distinct unit the variants use plus the player's (matg `player information` unit, the cyborg), index
      in `player_body` of the header: coll tag u32, 11 f32 (max body, max shield, shield recharge velocity = the tag's `shield recharge
      rate` = runtime_shield_recharge_velocity per tick, recharge time, stun time, minimum stun damage, shield failure threshold, failing
      shield leak, friendly damage resistance, standing and crouching collision height), resistance flags u32, then shield material
      type, indirect damage material, shield failure function, material count, head material (first material with the head bit,
      0xFF none) u8, pad 3, band count u8[4]; 8 materials x 24B {type u8, flags u8 (bit 0 head, damage.c:187), pad 2, shield leak,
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
      animation's `key frame index`: the tick of the swing the blow lands on, weapons.c:1399), sound_frame u16 (that animation's
      `sound frame index`: the tick anim_sound plays on). The prevents-melee flag is
      bit 9 of the weapon's `flags` (weapons.c:828).
  material table: u32[33], snd! tag index of each material's `melee hit sound` (matg materials, units.c:8851), NONE for none.
  The melee block has the eight player kinds only (WPN_TYPES rows), also in version 6.

Version 6 (CE fidelity G / V1, the vehicle weapons; docs/WEAPON_AUDIT.md "Vehicle weapons"):
  header 112B: the v5 80 bytes, then vehicle_weapon_count u16, mount_count u16, vfire_off, mount_off, sound_off u32, vehicle_collision u16 (the
      damage block index of matg `falling damage` `vehicle collision damage`, physics.c:1150 the run-over; 0xFFFF none), pad u16, and that jpt!'s
      damage lower bound, lo, hi f32 (a30: 1000 / 1000 / 1000, category vehicle). v7 (header 120B): + defense_off u32, defense_count u16, pad u16:
      the defense block (DEFENSE rows, MAX_DEFENSES) after the sounds block.
  weapon block: weapon_count = 8 + vehicle_weapon_count. Records 8.. are the vehicle weapons (every `weapons` entry of every vehicle palette
      entry, palette order, one record per weap tag), packed like a player weapon; their triggers follow the AI variant triggers in the trigger
      block. wpn_def_t's last u32 (reserved before v6) is charge_sound: the start snd! of the weapon's lsnd attachment whose primary scale is
      an object function fed by `primary charged` / `secondary charged` (the plasma pistol's `plasma rifle\\charging`: objects.c attachments_new,
      weapons.c:1061 weapon_export_function_values; no shipped trigger has a `charging effect`, weapons.c:2972 reads a null tag), NONE none.
  damage 144B: the v5 140 bytes + vehicle passthrough penalty f32 (jpt! `damage vehicle passthrough penalty`, damage.c:1613).
  vfire, at vfire_off: vehicle_weapon_count x 192B wpn_ai_fire_t (same layout as the aifire block): the weapon's `actor firing parameters`
      actv (ai/actor_combat.c:441 actor_combat_get_firing_variant_definition: a gunner fires with its vehicle weapon's firing variant);
      firing_tag NONE and zeros when the weapon has none (the gunner's own variant applies).
  mounts, at mount_off: mount_count x 228B (wpn_mount_t), one per vehicle palette type that has a weapon, sorted by vehi tag:
      vehi_tag u32, weapon u16 (weapon record index, 8..), marker_count u8[2] (primary / secondary trigger), flags u32 (bit 0 the weapon class
      has an aiming screen: units.c:11544 aiming_with_euler_screen; bit 1 vehi `ai weapon cannot rotate` (actor_combat.c:424); bit 2 unit `has no
      aiming`; bit 3 unit `fires from camera`), yaw_lo, yaw_hi, pitch_lo, pitch_hi f32 (radians, units.c:11586: -(right frames x right delta),
      left frames x left delta, -(down frames x down delta), up frames x up delta of the vehicle antr's `stand` seat weapon class whose weapon types
      hold the weapon label), aim_velocity f32 (unit `aiming velocity maximum` / 30, rad per tick), aim_accel f32 (`aiming acceleration maximum`
      / 900, rad per tick^2), then 2 triggers x 4 markers x {pos[3], forward[3]} f32: the vehicle model's `primary trigger` / `secondary
      trigger` markers (permutation 0, duplicates dropped) at the bind pose in the model frame (weapons.c:2452 trigger_create_projectiles:
      an invisible vehicle weapon's effect object is the vehicle, weapon_get_effect_object_index :1885).
  sounds, at sound_off: trigger_count x u32 (the trigger's `charging effect` snd!, NONE)
      then projectile_count x u32 (the projectile's `super detonation` effect snd!,
      projectiles.c:1413; NONE); v18: then projectile_count x SHOCK (the detonation effect's
      shock wave: the jpt! part that does no damage, effects.c:1739-1759; NONE and 0 0 none);
      v19: then trigger_count x CARD (the firing effect's first additive particle: the muzzle
      flash) and projectile_count x 2 CARD (the first effe attachment's first particle that is
      not smoke, then its first smoke particle). CARD 12B: bitmap tag u16 (0xFFFF none),
      bitmap data index u8, flags u8 (bit 0 additive), left, top, right, bottom u16 (1/4096).

Version 8 (docs/ENEMY_BEHAVIOUR.md "Jackal shield colour, P2"): header 132B = the v7 120 bytes + appear_off, tint_off u32, tint_count u16, pad u16;
  after the defense block:
  appear 16B (wpn_appear_t), one per variant, same index: change colours 4 x rgb888 (objects.c:3121-3175: the unit's first permutation,
      (lower + upper) / 2, else white; actors.c:2415-2437: the actv's change colours replace them, (lower + upper) / 2), tint_first u8 (0xFF none),
      tint_count u8, pad 2.
  tint 72B (wpn_tint_t), MAX_TINTS rows, shared by the variants of one unit model: model_tag u32, shader u8 (model shader index), source u8
      (change colour 0-3), input u8 (TINT_INPUTS), map u8 (transition function), bounds u8 (TINT_BOUNDS), pad 3, lower, upper, color1 f32[4]
      (a r g b), fn_lower, fn_upper, fn_scale f32. One row per additive sotr stage of the unit's model whose color0 source is a change colour and
      whose combiner is (1 - c0.a) x c0 + c0.a x c1 (TINT_PATTERN), with the unit function A out (functions[0]) feeding it when the stage flag
      "A out controls color0 animation" is set (rasterizer_xbox_transparent_geometry.c:2328-2384, objects.c:5456-5507). A stage, function or
      change colour the runtime cannot evaluate (src/actor_tint.h) gives no row and is printed.

Version 9 (docs/ENEMY_BEHAVIOUR.md "Change colours, step 1"): header 144B = the v8 132 bytes + pick_off, palette_off u32, palette_count u16,
  pad u16; after the tint block (every v8 block byte-identical):
  pick 8B (wpn_ccpick_t), one per variant, same index: per change colour 0-3 the first palette row u8 (0xFF none: white) and its row count u8.
  palette 8B (wpn_palette_t), MAX_PALETTE rows: weight u16 (x 65535), lower rgb888, upper rgb888. A change colour the actv sets is one row
      (weight 1, the actv's bounds: actors.c:2415-2437, its random pick between them); else the unit's permutations (objects.c:3121-3175: the
      first whose weight is at least the object's hash, then a random point between its bounds). Rows are shared by equal sequences.

Version 11 (the blood an impact puts on a character, OpenCE items/projectiles.c :1578-1613 material responses, effects/effects.c :1706-1735
the particle and decal parts): header 156B = the v10 144 bytes (HEADER_V10) + spatter_link_off,
  spatter_off u32, spatter_count u16, pad u16. A v10 file is still read (src/weapon.c): it has no spatter, every accessor returns NULL.
  spatter link, at spatter_link_off: one row per projectile record x body column, 2B a row: default_spatter u8, potential_spatter u8 (the
      spatter record index of that material response's default / potential effe; NO_SPATTER 0xFF: none). Row = projectile index x 13 + column.
      The 13 columns are the body materials the runtime produces (SPATTER_COLUMN_MATERIALS; src/weapon.c wpn_spatter_column, pinned equal by
      tests/test_weapons.py): a hit on any other material makes no blood, so it has no column, no link and no record.
  spatter 12B (wpn_spatter_row_t), deduplicated after quantising, at spatter_off, at most MAX_SPATTER (128) rows: tint565 u16 (the blood colour:
      the rgb mean of the bounds of the particle entry with the largest max count among the non-white entries (white: all three means at least
      0.98), ties: larger radius, RGB565; 0xFFFF when every entry is white; 0 when there is no particle entry), burst_count u8 (sum of the max
      counts of the event particle entries with a max count of 1 or 2, capped at 2),
      trail_count u8 (the largest max count among the entries above 2, the engineer trails and bits, capped at 12; 0 none),
      decal_marker u8 (the first deca part's location marker: 0 incident, 1 negative incident, 2 gravity, 3 normal, 4 reflection; 0xFF none;
      any other name 3), burst_radius, trail_radius, decal_radius u8 (wu in 1/100 steps: round(v x 100), a non-zero value at least 1; a value
      past 255 = 2.55 wu raises ValueError, never a silent clamp), trail_speed u8 (1/20 wu/s, 255 = 12.75), trail_life, decal_reach u8 (1/50 s, 1/50 wu; 255 = 5.1), pad u8.
      The sources: burst radius = the mean radius of the burst entries; trail radius, speed and life = the trail entry's mean radius, mean
      velocity and the particle tag's lifespan mean; decal radius = the first deca tag's radius bounds mean x the part's radius modifier mean
      (a zero mean counts as 1: effects/decals.c:1744-1747); decal reach = the first deca part's velocity upper bound (OpenCE decals.c:2305-2313).
      Not kept (exporter data the engine never read, so no v11 file carries them): the deca count, the decal blend, the sound flag.
      An effect gets a record when it has any particle entry or deca part; a body column whose default / potential effect has none gets NO_SPATTER.
"""
import json
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import halotags as ht  # noqa: E402
import collision_parts as cp  # noqa: E402   (bind pose matrices of a model's nodes)
import actor_kinds  # noqa: E402   (the campaign actor kind of a unit tag path: one rule with convert_campaign.py)
import projectile_effects  # noqa: E402   (projectiles with a detonation effect the runtime starts)

ROOT = Path(__file__).resolve().parents[2]
NONE = 0xFFFFFFFF
VERSION = 20   # 20: then one detonation effect tag per projectile (u32, NONE for the projectiles
              # projectile_effects.py does not list, and for a projectile with no effect);
              # 19: then one muzzle flash card per trigger and a glow and smoke card per
              # projectile (CARD);
              # 18: the sounds block ends with one shock wave row per projectile (SHOCK);
              # 17: the trigger's rounds_between_tracers byte (#172, was pad);
              # 16: the decal size bounds (F-DECAL-SIZES): the response record's 2 pad bytes =
              # the default effect's first decal radius lo / hi, the projectile record's = its
              # detonation effect's (1/1000 wu, 0 none);
              # 15: the perception row + the actr's `dive from grenade chance` + the unit's
              # `distance of dive anim` (52 -> 60 B); 2: six dialogue variants;
              # 3: eight weapons, projectile + response tables, 12 first person slots;
              # 4: difficulty rows, actor firing parameters, damage material modifiers, collision bodies;
              # 5: the player's melee block; 6: vehicle weapons, mounts, charge / super detonation sounds (this file's docstring);
              # 7: the actors' defense block (Defenses: the actr defensive block of the kinds the runtime models; header + defense_off, count);
              # 8: the actors' change colours and shader tints (Tints, appear rows; header + appear_off, tint_off, tint_count);
              # 9: the change colour palettes (pick rows per variant, palette rows; header + pick_off, palette_off, palette_count)
              # 10: wpn_def_t + zoom_in_sound, zoom_out_sound (200 -> 208 bytes);
              # 11: the spatter link and spatter blocks (the blood of each impact effect; this file's docstring)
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
MAX_TRIGGERS = 48               # src/weapon.c table sizes (v6: + the vehicle weapons' triggers)
MAX_PROJECTILES = 24   # src/weapon.c (F-DECAL-SIZES: 32 -> 24)
MAX_RESPONSES = 116   # src/weapon.c (F-DECAL-SIZES: 96 -> 116, c40 110)

HEADER_V10 = "<4s6H5I2H2I5I4HI2H3I2H3fI2H2I2H2I2H"   # v10 (144 B); v9: + pick_off, palette_off u32, palette_count u16, pad u16; v8: + appear_off, tint_off u32, tint_count u16, pad u16; v6: + vehicle_weapon_count, mount_count, vfire_off, mount_off, sound_off, vehicle_collision u16, pad u16, its damage min / lo / hi; v7: + defense_off u32, defense_count u16, pad u16
WEAPON = "<I4sI4B4hhHHH5f4ff7IhH%dH%dI2I2B2x2fI2I" % (FP_COUNT, FP_COUNT)   # v10: + zoom_in_sound, zoom_out_sound u32; v6: zoom_levels u8, chamber_ticks u8, pad 2; the last u32 is charge_sound
TRIGGER = "<I4f4h4f3f2H2B3H3fH2xI5fI3fBB2x"
EFFECT = "<7I2H"
GRENADE = "<2I2BH4f3I5fI2H2I"
VARIANT = "<6I2H3f2H2f2H6IHHf24s32s"
ITEM = "<2I4B2H"
PROJECTILE = "<2I8f2f3f2f3fI3f6fI5f4I" + "HBB" + "33B3x"
RESPONSE = "<5B3x10f3I"
# v18, per projectile: its detonation's shock wave jpt! (NONE none), falloff and cutoff radius
SHOCK = "<I2f"
CARD = "<HBB4H"   # v19: bitmap tag u16 (0xFFFF none), bitmap u8, flags u8, uv u16[4] in 1/4096
PROJECTILE_DECAL_AT = 197   # v16: the first 2 pad bytes = the detonation effect's decal radius lo / hi (decal_bounds; src/weapon.h decal_lo / decal_hi)
RESPONSE_DECAL_AT = 5      # v16: the first 2 pad bytes = the default effect's decal radius lo / hi
MELEE_SLOT = 13                 # items/weapons.h first person animation slot: melee
BODY_MATERIALS = 8              # src/weapon.h WPN_BODY_MATERIALS / WPN_BODY_BANDS
BODY_BANDS = 8
MAX_DAMAGES = 48                # src/weapon.c MAX_DAMAGES / MAX_BODIES
MAX_BODIES = 16
DIFFICULTY = "<%df" % (4 * 20)  # 20 rows (DIFF_ROWS) x [easy, normal, hard, impossible]
AIFIRE = "<I2H4B52f4B"   # v13: + 8 grenade floats (stimulus, trajectory, minimum enemy count, enemy radius, velocity wu/tick, range lo, hi, collateral radius)
DAMAGE = "<2B2xI33ff5f"        # v6: + vehicle passthrough penalty; v12: + camo damage, stun, maximum stun, stun time, instantaneous acceleration
PROJDMG = "<4B"
BODY_VIEWS = 4                  # front, left, right, back
MELEE = "<2I6f2B3H"
MELEE_MATERIALS = "<33I"
# v7 defense row (src/weapon.h wpn_defense_t, 76 B): the actr `defensive` block and the crouch flags (OpenCE ai/actor_definitions.h:28-59, :165-205).
# u8 crouch type (actor_definitions.h _defensive_crouch_*), u8 flags (DEFENSE_FLAG_*), u8 leader kind + 1 (J2c: the actr `leader type` as a
# src/gameplay.h GP_* kind, 0 none; a v7 file from before J2c has 0 there), pad 1, then 18 f32 in DEFENSE_FIELDS order (times in seconds,
# angles in radians). Only the actr kinds the runtime models get a row (DEFENSE_TYPES: the Jackal's `hide behind shield`, docs/ENEMY_BEHAVIOUR.md J2a).
DEFENSE = "<4B18f"   # crouch type, flags, leader kind, attacking evasion threshold in hundredths (F-GRUNT-GRENADE; was a pad byte), 18 floats
MAX_DEFENSES = 8                # src/weapon.c MAX_DEFENSES (WPN_MAX_DEFENSES): c40 / d20 carry 8 (3 Jackal / Grunt / Elite pairs and the specops)
# v14 perception row (src/weapon.h wpn_percep_t, 52 B; v15: 60 B, + the grenade dive chance and the dive distance), parallel to the variants: the actv's actr `perception` fields (OpenCE ai/actor_definitions.h, read by
# ai/actor_perception.c actor_get_vision_distances :1348, actor_visibility_at_point :2398, actor_audibility_at_point :2582) and the actv's `modified vision range`
# (a value above 0 replaces the maximum vision distance, actor_perception.c:2411-2415). u32 actr flags, then 14 f32: the PERCEP_FIELDS (11), the modified vision range, and (v15) the actr's `dive from grenade chance` and the unit's `distance of dive anim` (units/unit_definitions.h dive_distance)
# (ai/actor_definitions.h moving.grenade_dive_chance; actor_perception.c:6252-6256) (distances in wu, angles in radians, times in seconds). A variant without an actr gets an all zero row (max vision distance 0: the port keeps its flat sensing for it).
PERCEP = "<I14f"
PERCEP_V14 = "<I12f"   # the v14 row (52 B): the readers of an older file
PERCEP_FIELDS = ("max vision distance", "central vision angle", "max vision angle", "peripheral vision angle", "peripheral distance", "hearing distance",
                 "notice projectile chance", "notice vehicle chance", "combat perception time", "guard perception time", "non combat perception time")
APPEAR = "<12B2B2x"             # v8 wpn_appear_t
TINT = "<I5B3x15f"              # v8 wpn_tint_t
MAX_TINTS = 4                   # src/weapon.h WPN_MAX_TINTS
CCPICK = "<8B"                  # v9 wpn_ccpick_t
PALETTE = "<H6B"                # v9 wpn_palette_t
MAX_PALETTE = 64                # src/weapon.h WPN_MAX_PALETTE
# v11 (the spatter blocks, after the palette; spatter_link_off, spatter_off u32, spatter_count u16, pad u16)
HEADER_V13 = HEADER_V10 + "2I2H"   # v11..v13 (156 B)
HEADER = HEADER_V13 + "I2H"         # v14 (164 B): + percep_off u32, pad u16 x 2
SPATTER = "<H10B"               # wpn_spatter_row_t (12 B): tint565 u16; burst, trail, decal marker, burst / trail / decal radius, trail speed, trail life, decal reach u8 (quantised), pad u8
SPATTER_LINK = "<2B"            # one per projectile x body column: default_spatter, potential_spatter (NO_SPATTER 0xFF none)
NO_SPATTER = 0xFF
MAX_SPATTER = 128               # src/weapon.c MAX_SPATTER: the largest shipped map (c40) has 84 records after the quantise + dedupe (13 body columns)
# the body materials that get a blood column (gameplay.c actor_material and the player's MAT_CYBORG_*; OpenCE projectiles.c:1581 material responses)
SPATTER_COLUMN_MATERIALS = (11, 12, 14, 15, 16, 19, 20, 21, 22, 24, 25, 26, 30)
SPATTER_COLUMNS = len(SPATTER_COLUMN_MATERIALS)   # src/weapon.h WPN_SPATTER_COLUMNS
NO_COLUMN = 0xFF
SPATTER_COLUMN = [SPATTER_COLUMN_MATERIALS.index(m) if m in SPATTER_COLUMN_MATERIALS else NO_COLUMN for m in range(RESPONSES)]   # src/weapon.c wpn_spatter_column
SPATTER_BURST_CAP, SPATTER_TRAIL_CAP = 2, 12   # the caps of the record fields (src/weapon.h WPN_SPATTER_BURST_MAX, WPN_SPATTER_TRAIL_MAX)
RADIUS_STEP, SPEED_STEP, TIME_STEP, REACH_STEP = 100, 20, 50, 50   # u8 units: radii in 1/100 wu, trail speed in 1/20 wu/s, life in 1/50 s, decal reach in 1/50 wu (src/weapon.h)
DECAL_MARKERS = ("incident", "negative incident", "gravity", "normal", "reflection")   # OpenCE projectiles.c:333-340 marker names
DECAL_MARKER_UNKNOWN = 3        # a deca whose marker is not one of those names (also the blank marker)
DECAL_MARKER_NONE = 0xFF        # no deca part
CHANGE_COLORS = 4               # objects.h NUMBER_OF_OBJECT_CHANGE_COLORS
TINT_INPUTS = {"recent shield damage": 1, "shield vitality": 2, "recent body damage": 3, "body vitality": 4}   # src/weapon.h WPN_TINT_IN_* (objects.c:2484-2497)
TINT_MAPS = ("linear", "early", "very early", "late", "very late", "cosine")   # periodic_functions.c:175-183 transition functions (src/actor_tint.h)
TINT_BOUNDS = ("clip", "clip and normalize", "scale to fit")                  # WPN_TINT_BOUNDS_*
TINT_PATTERN = ("constant alpha 0", "1 clamp x", "constant color 0", "clamp x", "constant alpha 0", "clamp x", "constant color 1", "clamp x")
DEFENSE_TYPES = ("hide behind shield", "danger", "low shields")   # danger / low shields only for the PANIC_ACTRS (F-GRUNT-PANIC): the panic block, no defensive crouch
PANIC_ACTRS = ("grunt", "elite")     # actr names (path leaf) whose panic block is kept besides the Jackal's; marines, crew, flood and the stealth elites (crouch type never) stay out
PANIC_ROWS_OFF_MAPS = ()           # maps whose weapons.bin keeps the Jackal rows only (none: a10 got the panic rows too, 2026-11-05)
DEFENSE_FLAG_BITS = ((5, 1), (28, 2), (29, 4), (23, 8))   # actr flag bit -> row flag: crouch try not to move, cannot move crouching,
                                                          # fixed crouch facing, crouch when hiding from unopposable enemy
LEADER_KINDS = {"elite": actor_kinds.GP_ELITE, "jackal": actor_kinds.GP_JACKAL, "grunt": actor_kinds.GP_GRUNT, "hunter": actor_kinds.GP_HUNTER, "marine": actor_kinds.GP_MARINE,
                "crew": actor_kinds.GP_CREW, "combat form": actor_kinds.GP_FLOODCOMBAT, "infection form": actor_kinds.GP_INFECTION, "carrier form": actor_kinds.GP_CARRIER,
                "sentinel": actor_kinds.GP_SENTINEL_K, "monitor": actor_kinds.GP_MONITOR}   # actr `leader type` (actor_definitions.h actor types) -> GP kind
DEFENSE_FIELDS = ("attacking crouch threshold", "defending crouch threshold", "min crouch time", "min stand time", "stationary facing angle",
                  "change facing stand time", "hide shield fraction", "attack shield fraction", "pursue shield fraction",
                  ("hide behind cover time", 0), ("hide behind cover time", 1), ("cowering time", 0), ("cowering time", 1),
                  "panic damage threshold", "leader killed panic chance", "friend killed panic chance", "cover damage threshold",
                  "max seek cover distance")
BODY = "<I11fI5B3x4B" + "2B2x5f" * BODY_MATERIALS + "fB3x" * (BODY_BANDS * BODY_VIEWS)
MOUNT_MARKERS = 4               # src/weapon.h WPN_MOUNT_MARKERS: trigger markers kept per trigger (the c gun turret has 3)
MOUNT = "<IH2BI4f2f" + "6f" * (2 * MOUNT_MARKERS)
MAX_VEHICLE_WEAPONS = 8         # src/weapon.h WPN_MAX_VEHICLE_WEAPONS
MAX_MOUNTS = 12                 # src/weapon.h WPN_MAX_MOUNTS (== level.c VEHICLE_TYPES_MAX)
AIM_STILL = 25                  # units/units.h _unit_weapon_class_animation_aiming_still (units.c:10098 the aiming screen of the idle states)
VEHICLE_AI_WEAPON_CANNOT_ROTATE = 1 << 8   # vehi `vehicle flags` (ai/actor_combat.c:178)
UNIT_FIRES_FROM_CAMERA = 1 << 3            # unit flags (units/unit_definitions.h)
UNIT_HAS_NO_AIMING = 1 << 10
SIZES = {HEADER_V10: 144, HEADER_V13: 156, HEADER: 164, SPATTER: 12, CARD: 12, SPATTER_LINK: 2, WEAPON: 208, TRIGGER: 128, EFFECT: 32, GRENADE: 76, VARIANT: 144, ITEM: 16, PROJECTILE: 200, RESPONSE: 60,
         DIFFICULTY: 320, AIFIRE: 224, DAMAGE: 164, PROJDMG: 4, BODY: 512, MELEE: 40, MELEE_MATERIALS: 132, MOUNT: 228, DEFENSE: 76,
         APPEAR: 16, TINT: 72, CCPICK: 8, PALETTE: 8}
for fmt, size in SIZES.items():
    assert struct.calcsize(fmt) == size, (fmt, struct.calcsize(fmt), size)

ITEM_HEALTH, ITEM_SHIELD, ITEM_GRENADE, ITEM_WEAPON, ITEM_AMMO, ITEM_POWERUP = range(6)

# matg `difficulty` rows the runtime needs, in src/weapon.h WPN_DIFF_* order; each is a tag row `<level> <name>` for the levels
# easy / normal / hard / imposs (game/game_globals.c game_difficulty_get_value_by_difficulty reads values[type][level]).
# Consumers (OpenCE): enemy damage damage.c:1529; vitality / shield damage.c:463,470 via game_difficulty_get_team_value; recharge
# damage.c:2103; rate of fire actor_combat.c:2390; projectile error :1270; burst error :1400,1406; new target delay :1231; burst
# separation :603; guidance vs player projectiles.c:772; grenade chance actions.c:3379; grenade timer :2090; melee delay actions.c:2299,2301;
# major upgrade ai.c:608,613,618. NOT exported, dead or unused in OpenCE: friend damage (never read: damage.c:1529 tests the attacker's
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


def grenade_decision(a):
    """v13: (stimulus, trajectory, minimum enemy count, enemy radius, velocity, range lo, range hi, collateral radius) of an actor variant; zeros for a stand-in without the fields (tests)."""
    try:
        lo, hi = pair(a["grenade ranges"])
        return (float(enum(a, "grenade stimulus")), float(enum(a, "trajectory type")), float(a["minimum enemy count"]), float(a["enemy radius"]),
                float(a["grenade velocity"]), float(lo), float(hi), float(a["collateral damage radius"]))
    except (KeyError, TypeError, AttributeError):
        if hasattr(a, "keys") and "grenade stimulus" in a.keys(): raise   # a real actv with the block but a missing or renamed field: never silently turn every AI grenade off
        return (0.0,) * 8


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


CARD_NONE = 0xFFFF
CARD_UV_ONE = 4096          # a sprite edge in 1/4096 of the texture (exact for any baked size)
CARD_ADDITIVE = 1           # card flags bit 0: the particle's own blend is `add`


def particle_card(particle):
    """The CARD row of a prt3 tag: its bitmap, the first sprite of its first sequence (a plain
    sequence uses its first bitmap whole) and whether it is drawn additive."""
    n = particle.tag.node
    bitmap = n["bitmap"]
    if not bitmap:
        return struct.pack(CARD, CARD_NONE, 0, 0, 0, 0, 0, 0)
    if bitmap.tag.index >= CARD_NONE:
        raise ValueError(f"{bitmap.tag.path}: tag index {bitmap.tag.index} does not fit a card row")
    seqs = bitmap.tag.node["bitmap group sequence"]
    index, uv = 0, (0.0, 0.0, 1.0, 1.0)
    if len(seqs):
        seq = seqs[max(0, min(int(n["first sequence index"]), len(seqs) - 1))]
        if len(seq["sprites"]):
            sprite = seq["sprites"][0]
            index = int(sprite["bitmap index"])
            uv = tuple(float(sprite[k]) for k in ("left", "top", "right", "bottom"))
        else:
            index = int(seq["first bitmap index"])
    fixed = [round(v * CARD_UV_ONE) for v in uv]
    if any(abs(f / CARD_UV_ONE - v) > 1e-6 or not 0 <= f <= CARD_UV_ONE for f, v in zip(fixed, uv)):
        raise ValueError(f"{bitmap.tag.path}: sprite {uv} is not on the 1/{CARD_UV_ONE} grid")
    flags = CARD_ADDITIVE if n["framebuffer blend function"] == "add" else 0
    return struct.pack(CARD, bitmap.tag.index, index, flags, *fixed)


def effect_particles(dep):
    """Every particle tag of an effe's events, in tag order."""
    if not dep or dep.cls != "effe":
        return []
    return [p["particle type"] for ev in dep.tag.node["events"] for p in ev["particles"]
            if p["particle type"]]


def flash_card(dep):
    """A firing effect's muzzle flash card: its first additive particle."""
    for particle in effect_particles(dep):
        if particle.tag.node["framebuffer blend function"] == "add":
            return particle_card(particle)
    return struct.pack(CARD, CARD_NONE, 0, 0, 0, 0, 0, 0)


def projectile_cards(p):
    """A projectile's glow and smoke cards from its first effe attachment: the glow is its first
    particle that is not smoke, the smoke its first particle named smoke."""
    none = struct.pack(CARD, CARD_NONE, 0, 0, 0, 0, 0, 0)
    effects = [a["type"] for a in p["attachments"] if a["type"] and a["type"].cls == "effe"]
    if not effects:
        return none, none
    particles = effect_particles(effects[0])
    glow = next((q for q in particles if "smoke" not in q.path), None)
    smoke = next((q for q in particles if "smoke" in q.path), None)
    return (particle_card(glow) if glow else none), (particle_card(smoke) if smoke else none)


def effect_shock(dep):
    """The SHOCK row of an effe: its first jpt! part that does no damage and has a cutoff radius
    (a frag explosion's shock wave: the camera shake and the rumble, effects.c:1739-1759)."""
    if dep and dep.cls == "effe":
        for event in dep.tag.node["events"]:
            for part in event["parts"]:
                ref = part["type"]
                if not ref or ref.cls != "jpt!":
                    continue
                if max(pair(ref.tag.node["damage upper bound"])) > 0:
                    continue
                falloff, cutoff = (float(x) for x in ref.tag.node["radius"])
                if cutoff > 0.0:
                    return struct.pack(SHOCK, ref.tag.index, falloff, cutoff)
    return struct.pack(SHOCK, NONE, 0.0, 0.0)


def damage_values(dep):
    if not dep:
        return 0.0, 0.0, 0.0
    d = dep.tag.node
    lo, hi = pair(d["damage upper bound"])
    return float(d["damage lower bound"]), float(lo), float(hi)


def bounds_mean(value):
    lo, hi = pair(value)
    return (float(lo) + float(hi)) / 2.0


DECAL_STEP = 1000.0   # v16 decal size bytes: 1/1000 wu


def decal_bounds(dep):
    """v16 (F-DECAL-SIZES): the radius bounds of an effe's first deca part, as OpenCE sizes it (effects/effects.c :1720-1735 the part's radius modifier,
    effects/decals.c :1744-1751 radius = random(tag radius lo, hi) x (modifier == 0 ? 1 : modifier)), the modifier taken at its mean. (lo, hi) in
    DECAL_STEP bytes; (0, 0) when the effect has no decal or its radius passes 0.255 wu (a blast scorch: level.c fx_blast sizes those)."""
    if not dep or dep.cls != "effe":
        return 0, 0
    for event in dep.tag.node["events"]:
        for part in event["parts"]:
            t = part["type"]
            if not t or t.tag is None or t.cls != "deca":
                continue
            modifier = bounds_mean(part["radius modifier bounds"]) or 1.0
            lo, hi = (float(v) * modifier for v in pair(t.tag.node["radius"]))
            if hi < lo:
                lo, hi = hi, lo
            if hi <= 0.0 or hi * DECAL_STEP > 255.5:
                return 0, 0
            return max(1, int(round(lo * DECAL_STEP))), max(1, int(round(hi * DECAL_STEP)))
    return 0, 0


def particle_count(entry):
    """The max count of a particle entry (its `count` upper bound)."""
    return int(pair(entry["count"])[1])


def spatter_entry_key(entry):
    """The particle entry that gives the blood colour and the trail: largest max count, ties the larger radius (first wins a full tie)."""
    return (particle_count(entry), bounds_mean(entry["radius"]))


SPATTER_WHITE = 0.98   # a tint whose three means are all at least this is white (the tags' white is OpenCE's colour NULL, effects.c:1565)


def spatter_tint_mean(entry):
    """The mean rgb (0..1) of a particle entry's tint bounds (alpha dropped)."""
    return tuple((float(a) + float(b)) / 2.0 for a, b in zip(entry["tint lower bound"][1:4], entry["tint upper bound"][1:4]))


def spatter_tint565(entries):
    """RGB565 of the blood colour: the rgb mean of the tint bounds of the particle entry with the largest max count among the NON-WHITE entries
    (ties as spatter_entry_key: the first wins), so a white trail does not hide a coloured mist (a plasma pistol's yellow, a Grunt's blue). White
    (0xFFFF) only when every entry is white; 0 when the effect has no particle entry (the engine then uses its default colour)."""
    if not entries:
        return 0
    rgbs = [spatter_tint_mean(e) for e in entries]
    coloured = [i for i in range(len(entries)) if min(rgbs[i]) < SPATTER_WHITE]
    if not coloured:
        return 0xFFFF
    r, g, b = rgbs[max(coloured, key=lambda i: spatter_entry_key(entries[i]))]
    return (round(min(max(r, 0.0), 1.0) * 31) << 11) | (round(min(max(g, 0.0), 1.0) * 63) << 5) | round(min(max(b, 0.0), 1.0) * 31)


def spatter_u8(value, step, field="size"):
    """One u8 of a non-negative size in 1/step units (src/weapon.c decodes it): a non-zero size keeps at least one unit, so it never vanishes.
    A quantised value past 255 raises ValueError (the field and the value named): a silent clamp would shorten the effect without a sign."""
    if value <= 0.0:
        return 0
    q = max(1, round(value * step))
    if q > 255:
        raise ValueError(f"spatter {field} = {value!r} quantises to {q} (step {step}): past the u8 limit of 255")
    return q


def spatter_record(dep):
    """The wpn_spatter_row_t (SPATTER, 12 B) of a response's default / potential effe: the blood its particle entries and decal parts put on a
    character (OpenCE effects/effects.c :1706-1735 spawns the parts; decals.c :2305-2313 the decal ray). Quantised here, before the dedupe, so
    near-identical effects share a row. None when the effect has no particle entry and no decal part (the column then carries NO_SPATTER)."""
    if not dep or dep.cls != "effe":
        return None
    node = dep.tag.node
    locs = [loc["marker name"] for loc in node["locations"]]
    entries, decals = [], []
    for event in node["events"]:
        entries.extend(event["particles"])
        for part in event["parts"]:
            t = part["type"]
            if not t or t.tag is None:
                continue
            if t.cls == "deca":
                decals.append(part)
    if not entries and not decals:
        return None
    bursts = [e for e in entries if 0 < particle_count(e) <= 2]
    trails = [e for e in entries if particle_count(e) > 2]
    burst_count = min(SPATTER_BURST_CAP, sum(particle_count(e) for e in bursts))
    burst_radius = sum(bounds_mean(e["radius"]) for e in bursts) / len(bursts) if bursts else 0.0
    trail_count, trail_radius, trail_speed, trail_life = 0, 0.0, 0.0, 0.0
    if trails:
        trail = trails[max(range(len(trails)), key=lambda i: spatter_entry_key(trails[i]))]
        trail_count = min(SPATTER_TRAIL_CAP, particle_count(trail))
        trail_radius, trail_speed = bounds_mean(trail["radius"]), bounds_mean(trail["velocity"])
        trail_life = bounds_mean(trail["particle type"].tag.node["lifespan"]) if trail["particle type"] else 0.0
    marker, decal_radius, decal_reach = DECAL_MARKER_NONE, 0.0, 0.0
    if decals:
        first = decals[0]
        name = locs[first["location"]] if 0 <= first["location"] < len(locs) else ""
        marker = DECAL_MARKERS.index(name) if name in DECAL_MARKERS else DECAL_MARKER_UNKNOWN
        tag = first["type"].tag.node
        modifier = bounds_mean(first["radius modifier bounds"]) or 1.0   # effects/decals.c:1744-1747: a zero radius modifier is 1
        decal_radius = bounds_mean(tag["radius"]) * modifier
        decal_reach = float(pair(first["velocity bounds"])[1])
    return struct.pack(SPATTER, spatter_tint565(entries), burst_count, trail_count, marker,
                       spatter_u8(burst_radius, RADIUS_STEP, "burst radius"), spatter_u8(trail_radius, RADIUS_STEP, "trail radius"),
                       spatter_u8(decal_radius, RADIUS_STEP, "decal radius"), spatter_u8(trail_speed, SPEED_STEP, "trail speed"),
                       spatter_u8(trail_life, TIME_STEP, "trail life"), spatter_u8(decal_reach, REACH_STEP, "decal reach"), 0)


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
    OpenCE weapons.c:1363 weapon_get_first_person_animation_time: the frame count and the animation's private_key_frame_index."""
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
    """One wpn_melee_t: the `player melee damage` / `player melee response` jpt!s (units.c:9197-9200) and the melee animation."""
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
    """matg materials[type].melee hit sound -> u32[33] (units.c:8851 unit_melee_sound); NONE for a material without one."""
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
    has no modifier. The flags carry bit 1 `can cause headshots` (damage.c:226 _damage_can_cause_headshots_bit)."""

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
        passthrough = float(d["damage vehicle passthrough penalty"])   # v6: damage.c:1613 (1 - penalty) x the vehicle's rider damage fraction
        extra = [float(d[n]) for n in ("damage active camouflage damage", "damage stun", "damage maximum stun", "damage stun time")] + [float(d["damage instantaneous acceleration"][0])]   # v12; the tag reads the acceleration as (acceleration, zero scale factor, unused): damage_effect_definitions.h:57
        self.records.append(struct.pack(DAMAGE, side, category, flags, *mods, passthrough, *extra))
        self.infos.append(dict(tag=dep.tag.index, path=dep.tag.path, side_effect=side, category=category, flags=flags,
                               can_cause_headshots=bool(flags & 2), vehicle_passthrough_penalty=passthrough,
                               modifiers={n: v for n, v in zip(MATERIAL_NAMES, mods) if v != 1.0}))
        return self.by_tag[dep.tag.index]


class Projectiles:
    """The projectile and material response blocks, shared by every trigger / grenade that names a projectile tag."""

    def __init__(self):
        self.records, self.infos, self.responses = [], [], []
        self.by_tag, self.by_response = {}, {}
        self.links, self.spatter, self.spatter_by = [], [], {}   # v11: per projectile x body column (default, potential) spatter index; the spatter records
        self.damage = Damages()
        self.damage_rows = []   # projdmg block: per projectile record, the damage indices of its impact / attached / area / super jpt!
        self.super_sounds = []  # v6 sounds block: per projectile record, the snd! of its `super detonation` effect (projectiles.c:1413)
        self.shocks = []        # v18 sounds block: per projectile, its detonation's shock wave
        self.trigger_sounds = []   # v6 sounds block: per trigger record (in trigger block order), its `charging effect` snd!
        self.trigger_cards = []    # v19 sounds block: per trigger record, its muzzle flash card
        self.projectile_cards = [] # v19 sounds block: per projectile, its glow and smoke cards
        self.effect_tags = []      # v20 sounds block: per projectile, its effect tag (NONE if none)

    def spatter_index(self, dep):
        """Index of the effect's wpn_spatter_t record (v11), NO_SPATTER when it has none."""
        packed = spatter_record(dep)
        if packed is None:
            return NO_SPATTER
        if packed not in self.spatter_by:
            if len(self.spatter) >= MAX_SPATTER:
                raise ValueError(f"more than {MAX_SPATTER} spatter records (src/weapon.c MAX_SPATTER)")
            self.spatter_by[packed] = len(self.spatter)
            self.spatter.append(packed)
        return self.spatter_by[packed]

    def response(self, r):
        low, high = pair(r["potential between"])
        vlo, vhi = pair(r["potential and"])
        packed = struct.pack(RESPONSE, enum(r, "default response"), enum(r, "potential response"),
                             int(r["potential flags"]) & 0xFF, enum(r, "scale effects by"), int(r["flags"]) & 0xFF,
                             float(r["potential skip fraction"]), float(low), float(high), float(vlo), float(vhi),
                             float(r["angular noise"]), float(r["velocity noise"]), float(r["initial friction"]),
                             float(r["parallel friction"]), float(r["perpendicular friction"]),
                             effect_sound(r["default effect"]), effect_sound(r["potential effect"]), effect_sound(r["detonation effect"]))
        packed = packed[:RESPONSE_DECAL_AT] + bytes(decal_bounds(r["default effect"])) + packed[RESPONSE_DECAL_AT + 2:]   # v16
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
        # thrown grenades have no initial velocity: the thrower gives it (units.c:11917)
        render = 3 if v0 < 0.01 and model != NONE else 1 if light is not None else 2 if model != NONE else 0
        # 53 VF2 (render class 4, a tracer): an EXPLOSIVE projectile with no model and no light whose tag draws itself through its attachments only (the Scorpion's tank
        # shell: a `cont` contrail; the Wraith's mortar: an effect, a looping sound and a light volume widget). Halo draws the contrail / effect / widget; the port
        # draws a cheap glowing streak (src/level.c). A bullet (no area damage) stays class 0: hitscan-like and invisible, as before.
        visible = any(a["type"] and a["type"].cls in ("cont", "effe", "pctl", "ligh") for a in p["attachments"]) or len(p["widgets"]) > 0
        if render == 0 and visible and area[4] > 0.0:
            render = 4
        responses = [self.response(r) for r in p["projectile material response"]]
        if len(responses) > RESPONSES:
            raise ValueError(f"{dep.tag.path}: {len(responses)} material responses")
        # a material past the block's count uses default_projectile_material_response (projectiles.c:1582-1592,
        # projectile_definitions.c:26): all zero, disappear
        responses += [self.zero_response()] * (RESPONSES - len(responses))
        if max(responses) > 255:
            raise ValueError("too many distinct material responses")
        # v11 spatter links, one row per body column (SPATTER_COLUMN_MATERIALS) of this projectile: the default and potential effe of that
        # material's response (the response records are shared between effects that differ only in their blood, so the link cannot index them)
        effects = [(r["default effect"], r["potential effect"]) for r in p["projectile material response"]]
        links = []
        for m in SPATTER_COLUMN_MATERIALS:
            d, q = effects[m] if m < len(effects) else (None, None)   # past the block: default_projectile_material_response, no effect
            links.append((self.spatter_index(d), self.spatter_index(q)))
        record = struct.pack(PROJECTILE, dep.tag.index, int(p["projectile flags"]),
                             v0, vf, float(p["minimum velocity"]), float(p["maximum range"]), gravity, decel, decel_delta, float(whi),
                             float(p["guided angular velocity"]) / TICKS, float(p["collision radius"]),
                             tick_delta(p["arming time"]), tick_delta(timer[0]), tick_delta(timer[1]), float(lo), float(hi),
                             *damage_values(impact), int(impact.tag.node["damage flags"]) if impact else 0,
                             *damage_values(attached), *area, *sup[:5],
                             idx(p["model"]), contrail, effect_sound(p["effect"]), effect_sound(p["detonation started"]),
                             rgb565(light) if light is not None else 0, enum(p, "detonation timer starts"), render, *responses)
        record = record[:PROJECTILE_DECAL_AT] + bytes(decal_bounds(p["effect"])) + record[PROJECTILE_DECAL_AT + 2:]   # v16
        self.by_tag[dep.tag.index] = len(self.records)
        self.records.append(record)
        self.links.extend(links)
        # area = the detonation effect's first damaging jpt!, super = the same for the super detonation (area_damage / effect_damage)
        slots = (self.damage.add(impact), self.damage.add(attached),
                 self.damage.add(effect_damage(p["effect"])), self.damage.add(effect_damage(p["super detonation"])))
        self.damage_rows.append(struct.pack(PROJDMG, *slots))
        self.super_sounds.append(effect_sound(p["super detonation"]))
        self.shocks.append(effect_shock(p["effect"]))
        listed = dep.tag.path in projectile_effects.DETONATION_EFFECT_PROJECTILES
        self.effect_tags.append(idx(p["effect"]) if listed else NONE)
        self.projectile_cards.extend(projectile_cards(p))
        self.infos.append(dict(tag=dep.tag.index, path=dep.tag.path, damage_effects=slots, v0=v0, vf=vf, vmin=float(p["minimum velocity"]),
                               max_range=float(p["maximum range"]), decel=decel, damage_range=(float(lo), float(hi)),
                               impact=damage_values(impact), attached=damage_values(attached), area=area[:7], super=sup[:5],
                               arming=float(p["arming time"]), timer=timer, model=model, contrail=contrail, render=render,
                               light=rgb565(light) if light is not None else 0, responses=len(set(responses)), super_sound=self.super_sounds[-1]))
        return self.by_tag[dep.tag.index]


def tracer_gap(t):
    """rounds_between_tracers (#172, OpenCE weapon_definitions.h:124 / items/weapons.c:2582): the tag's `projectiles between contrails`, clamped to a byte."""
    return min(255, max(0, int(t["projectiles between contrails"])))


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
                       *damage_values(damage), int(v0 >= HITSCAN_VELOCITY), tracer_gap(t))
    out = head + b"".join(struct.pack(EFFECT, *e) for e in effects)
    info = dict(rate_of_fire=rof, error_angle=angle, projectile=idx(proj), projectile_def=reg.add(proj), damage=idx(damage), velocity=v0,
                hitscan=v0 >= HITSCAN_VELOCITY, heat=float(t["heat generated per round"]), age=float(t["age generated per round"]),
                charging_ticks=int(float(t["charging time"]) * TICKS), effects=[dict(fire=e[3], misfire=e[4], empty=e[5]) for e in effects],
                charging_sound=effect_sound(t["charging effect"]))
    reg.trigger_sounds.append(info["charging_sound"])   # v6 sounds block, one per trigger record in the order the callers append them
    first = list(t["firing effects"])[:1]
    reg.trigger_cards.append(flash_card(first[0]["firing effect"] if first else None))
    return out, info


def missing_weapon():
    """A kind the map does not carry: weapon_kind_for_tag never matches it and it has no triggers."""
    return struct.pack(WEAPON, NONE, b"", 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
                       *([0.0] * 10), NONE, NONE, NONE, NONE, NONE, NONE, NONE, 0, 0,
                       *([0] * FP_COUNT), *([NONE] * FP_COUNT), NONE, NONE, 0, 0, 0.0, 0.0, NONE, NONE, NONE)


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
        melees.append(melee_record(tag.node, reg))
        record, info = pack_weapon(tag, path, len(weapons), triggers, reg, ammo_rounds)
        weapons.append(record)
        infos.append(info)
    return weapons, triggers, infos, melees


def charge_sound(w):
    """The plasma pistol's charge sound (v6 wpn_def_t.charge_sound). No shipped trigger has a `charging effect` (weapons.c:2972 would start it); the
    sound is an lsnd ATTACHMENT (objects.c attachments_new) whose `primary scale` is an object function (`a out`..`d out`) scaled by an input the
    weapon exports as `primary charged` / `secondary charged` (weapons.c:1061 weapon_export_function_values). -> its first track's start snd!
    (the loop when there is no start), NONE when the weapon has none. The plasma pistol: `sound\\sfx\\weapons\\plasma rifle\\charging`, function d
    (index 3) scaled by `b in` = weapon b in `primary charged`, start `plasma rifle\\startcharge`."""
    functions = list(w["functions"]) if "functions" in w.keys() else []
    for a in w["attachments"]:
        t, scale = a["type"], a["primary scale"]
        if not t or t.cls != "lsnd" or not isinstance(scale, str) or not scale.endswith(" out") or scale[0] not in "abcd":
            continue
        fi = "abcd".index(scale[0])
        if fi >= len(functions):
            continue
        source = functions[fi]["scale function by"]
        if not isinstance(source, str) or not source.endswith(" in") or source[0] not in "abcd":
            continue
        if w[f"weapon {source}"] not in ("primary charged", "secondary charged"):
            continue
        tracks = t.tag.node["tracks"]
        if tracks:
            return idx(tracks[0]["start"] or tracks[0]["loop"])
    return NONE


def pack_weapon(tag, path, kind, triggers, reg, ammo_rounds=None):
    """One wpn_def_t (a player kind, or since v6 a vehicle weapon) with its triggers appended to `triggers`. -> (record, info)."""
    w = tag.node
    mags = list(w["magazines"])
    mag = mags[0] if mags else None
    ammo_eq, ammo_n = NONE, 0
    if mag is not None and mag["magazine objects"]:
        obj = mag["magazine objects"][0]
        ammo_eq, ammo_n = idx(obj["equipment"]), int(obj["rounds"])
        if ammo_rounds is not None:
            ammo_rounds[ammo_eq] = (kind, ammo_n)
    ticks, sounds = fp_slots(w)
    if not w["first person animations"] and mag is not None and "reloading effect" in mag.f and mag["reloading effect"]:
        rel_eff = mag["reloading effect"]
        if rel_eff.tag:
            sounds[0] = effect_sound(rel_eff)
    trig = list(w["triggers"])
    first = len(triggers)
    tinfo = []
    for t in trig:
        rec, info = trigger_record(t, reg)
        triggers.append(rec)
        tinfo.append(info)
    if first + len(trig) > 255:
        raise ValueError(f"{path}: first trigger {first} does not fit the u8 index")
    zoom = pair(w["zoom magnification range"])
    label = (w["label"] or "").encode("latin-1")[:4]
    ri = lambda f: int(mag[f]) if mag is not None else 0
    chamber = int(round(float(mag["chamber time"]) * TICKS)) if mag is not None else 0   # weapons.c:1603 weapon_magazine_start_chamber timer
    if chamber > 255:
        raise ValueError(f"{path}: chamber time {chamber} ticks does not fit u8")
    charge = charge_sound(w)
    record = struct.pack(WEAPON, tag.index, label, int(w["weapon flags"]),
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
                         idx(w["model"]), int(w["zoom levels"]) & 0xFF, chamber, float(zoom[0]), float(zoom[1]), charge, idx(w["zoom in sound"]), idx(w["zoom out sound"]))
    info = dict(tag=tag.index, path=path, label=label.decode(), model=idx(w["model"]), fp_model=idx(w["first person model"]),
                hud=idx(w["hud interface"]), magazine=[ri("rounds loaded maximum"), ri("rounds total initial"),
                ri("rounds reserved maximum")], ammo=[ammo_eq, ammo_n], recoil_ticks=recoil_ticks(w),
                fp_ticks=dict(zip(FP_SLOTS, ticks)), fp_sound=dict(zip(FP_SLOTS, sounds)), triggers=tinfo,
                chamber_ticks=chamber, magazine_flags=int(mag["flags"]) if mag is not None else 0, charge_sound=charge,
                zoom_in_sound=idx(w["zoom in sound"]), zoom_out_sound=idx(w["zoom out sound"]))
    return record, info


def bind_nodes(model):
    """Bind pose of every node of a gbxmodel tag node, model space (the node chain of bind_triangles)."""
    world = []
    for n in model["nodes"]:
        local = cp.local_matrix(n["default rotation"], n["default translation"])
        parent = n["parent node index"]
        world.append(local if parent < 0 else cp.matmul(world[parent], local))
    return world


def trigger_markers(model, name):
    """[(pos, forward)] of a model marker in the bind pose, model frame: permutation 0 (object_get_marker_by_name gives the instances of the
    object's permutation; a placed vehicle is variant 0 here), else every instance; duplicates dropped; at most MOUNT_MARKERS."""
    if model is None:
        return []
    world = bind_nodes(model)
    out = []
    for mk in model["markers"]:
        if mk["name"] != name:
            continue
        instances = list(mk["instances"])
        perm0 = [i for i in instances if i["permutation index"] == 0]
        for ins in perm0 or instances:
            node = ins["node index"]
            if not 0 <= node < len(world):
                continue
            m = cp.matmul(world[node], cp.local_matrix(ins["rotation"], ins["translation"]))
            row = (tuple(round(m[r][3], 6) for r in range(3)), tuple(round(m[r][0], 6) for r in range(3)))
            if row not in out:
                out.append(row)
    if len(out) > MOUNT_MARKERS:
        raise ValueError(f"marker {name!r}: {len(out)} instances (max {MOUNT_MARKERS})")
    return out


def aim_class(vehi, label):
    """The weapon class of the vehicle antr's `stand` seat (units.c unit_animation_set_seat; the vehicle's own seat) whose weapon types hold the
    weapon label, else the first class; None without a graph or a class."""
    graph = vehi["animation graph"]
    if not graph:
        return None
    units = list(graph.tag.node["units"])
    seat = next((u for u in units if (u["label"] or "").lower() == "stand"), units[0] if units else None)
    if seat is None or not seat["weapons"]:
        return None
    want = (label or "").lower()
    for cls in seat["weapons"]:
        if any((wt["label"] or "").lower() == want for wt in cls["weapon types"]):
            return cls
    return seat["weapons"][0]


def mount_record(vehi_tag, weapon_index, weap_tag):
    """One wpn_mount_t: where a vehicle's weapon fires from and how its aim moves (OpenCE units.c :5833-5880 unit_update aiming,
    :7543 unit_clip_to_aiming_bounds, :11497-11550 the aiming screen bounds; weapons.c:2430 trigger_create_projectiles markers)."""
    v = vehi_tag.node
    label = weap_tag.node["label"] or ""
    cls = aim_class(v, label)
    flags = 0
    yaw_lo = yaw_hi = pitch_lo = pitch_hi = 0.0
    if cls is not None:
        anims = cls["animations"]
        still = anims[AIM_STILL]["animation"] if len(anims) > AIM_STILL else None
        if still is not None and still >= 0:
            flags |= 1
        yaw_lo = -float(cls["right frame count"]) * float(cls["right yaw per frame"])
        yaw_hi = float(cls["left frame count"]) * float(cls["left yaw per frame"])
        pitch_lo = -float(cls["down pitch frame count"]) * float(cls["down pitch per frame"])
        pitch_hi = float(cls["up pitch frame count"]) * float(cls["up pitch per frame"])
    if int(v["vehicle flags"]) & VEHICLE_AI_WEAPON_CANNOT_ROTATE:
        flags |= 2
    if int(v["flags"]) & UNIT_HAS_NO_AIMING:
        flags |= 4
    if int(v["flags"]) & UNIT_FIRES_FROM_CAMERA:
        flags |= 8
    model = v["model"].tag.node if v["model"] else None
    markers = [trigger_markers(model, "primary trigger"), trigger_markers(model, "secondary trigger")]
    flat = []
    for rows in markers:
        for k in range(MOUNT_MARKERS):
            pos, fwd = rows[k] if k < len(rows) else ((0.0, 0.0, 0.0), (1.0, 0.0, 0.0))
            flat += [*pos, *fwd]
    record = struct.pack(MOUNT, vehi_tag.index, weapon_index, len(markers[0]), len(markers[1]), flags, yaw_lo, yaw_hi, pitch_lo, pitch_hi,
                         float(v["aiming velocity maximum"]) / TICKS, float(v["aiming acceleration maximum"]) / (TICKS * TICKS), *flat)
    info = dict(vehi=vehi_tag.index, path=vehi_tag.path, weapon=weapon_index, weapon_path=weap_tag.path, flags=flags,
                aim_screen=bool(flags & 1), cannot_rotate=bool(flags & 2), yaw=(yaw_lo, yaw_hi), pitch=(pitch_lo, pitch_hi),
                aim_velocity=float(v["aiming velocity maximum"]), aim_accel=float(v["aiming acceleration maximum"]),
                primary=[dict(pos=p, forward=f) for p, f in markers[0]], secondary=[dict(pos=p, forward=f) for p, f in markers[1]])
    return record, info


def vehicle_weapon_records(m, triggers, reg):
    """v6: the vehicles' weapons (units.c unit_new gives a unit every weapon of its `weapons` block; a vehicle's are invisible, attached to it), the
    AI fire rows of their `actor firing parameters`, and one mount per vehicle palette type that has a weapon. -> (weapons, vfire, mounts, infos)."""
    scn = m.by_id[m.scenario_id].node
    order, owner = [], {}
    vehis = []
    for entry in scn["vehicle palette"]:
        dep = entry["name"]
        if not dep or dep.cls != "vehi" or dep.tag.index in [t.index for t in vehis]:
            continue
        vehis.append(dep.tag)
        for slot in dep.tag.node["weapons"]:
            weap = slot["weapon"]
            if weap and weap.tag.index not in owner:
                owner[weap.tag.index] = weap.tag
                order.append(weap.tag)
    if len(order) > MAX_VEHICLE_WEAPONS:
        raise ValueError(f"{len(order)} vehicle weapons (max {MAX_VEHICLE_WEAPONS}, src/weapon.h)")
    weapons, vfire, infos = [], [], []
    index = {}
    for k, tag in enumerate(order):
        index[tag.index] = len(ORDER) + k
        record, info = pack_weapon(tag, tag.path, len(ORDER) + k, triggers, reg)
        weapons.append(record)
        afp = tag.node["actor firing parameters"]
        if afp:
            row, finfo = ai_fire_record(afp.tag, afp.tag, "", None)
        else:
            row, finfo = struct.pack(AIFIRE, NONE, NO_DEF, 0, 0, 0, 0, 0, *([0.0] * 52), 0xFF, 0, 0, 0), None
        vfire.append(row)
        info["index"] = len(ORDER) + k
        info["firing"] = finfo
        infos.append(info)
    mounts, minfo = [], []
    for vt in sorted(vehis, key=lambda t: t.index):
        slots = [s["weapon"] for s in vt.node["weapons"] if s["weapon"]]
        if not slots:
            continue
        rec, info = mount_record(vt, index[slots[0].tag.index], slots[0].tag)   # units.c: the vehicle's current weapon is its first
        mounts.append(rec)
        minfo.append(info)
    if len(mounts) > MAX_MOUNTS:
        raise ValueError(f"{len(mounts)} vehicle mounts (max {MAX_MOUNTS})")
    return weapons, vfire, mounts, infos, minfo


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
    """units.c:8192 unit_set_or_test_seat_and_weapon_label for the unseated `stand` seat: the weapon class whose weapon types
    hold the label (case-insensitive; no label = 'unarmed'); the last matching class wins (the break leaves only the type loop).
    -> the class's hand marker ("" for an integrated weapon: a class without one), or None when no class takes the label:
    then unit_can_use_weapon fails and units.c:8484 unit_add_weapon_to_inventory refuses the weapon (the actor is unarmed)."""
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
            if flags & 1 and head == 0xFF:   # damage.c:187 _damage_material_head_bit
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


def quantise(value, scale, what):
    """A small non-negative number kept in one byte as value x scale; it must survive exactly (to 1e-4), or the export fails."""
    q = int(round(value * scale))
    if not 0 <= q <= 255 or abs(q / scale - value) > 1e-4:
        raise ValueError(f"{what} {value} does not fit a byte at 1/{scale}")
    return q


def berserk_bytes(actr, firing, gp_kind):
    """H2 (docs/ENEMY_BEHAVIOUR.md "H2"): the Hunter's berserk numbers, in the AI fire row's spare bytes; zeros for every other kind (the runtime
    models the Hunter's berserk only). actr berserk block (OpenCE ai/actor_definitions.h:220-236, actions.c:1281-1303, :1672-1705); the firing
    actv's `berserk firing ranges` (action_charge.c:473-476)."""
    if gp_kind != actor_kinds.GP_HUNTER or actr is None:
        return (0, 0, 0, 0, 0)
    lo, hi = (float(x) for x in pair(firing["berserk firing ranges"]))
    return (quantise(float(actr["berserk damage threshold"]), 100, "berserk damage threshold"),
            quantise(float(actr["berserk grenade chance"]), 100, "berserk grenade chance"),
            quantise(float(actr["berserk damage amount"]), 1000, "berserk damage amount"),
            quantise(lo, 10, "berserk firing range lower bound"), quantise(hi, 10, "berserk firing range upper bound"))


def ai_fire_record(variant, firing, unit_path, body):
    """The AI fire block of one actor variant (the aifire block, parallel to the variant block).

    variant, firing: halotags Tags of actv. body: the unit's Bodies info dict (None: no collision model). firing: the actv whose ranged combat properties apply = the weapon's `actor firing parameters` when set, else the variant itself
    (OpenCE ai/actor_combat.c:441 actor_combat_get_firing_variant_definition). Burst geometry, firing patterns, rate of fire, errors,
    damage modifier, first burst delay and tracking / leading all come from it (actor_start_burst :1196, actor_combat_get_firing_parameters
    :466). Melee and grenade settings stay the variant's own (actions.c:2089,3378 read the actor's variant_definition). Vitality is the
    variant's: actors.c:2400 actor_customize_unit replaces BOTH the unit collision model's maximum body and shield with the variant's
    pair when either is above zero (damage.c:420 object_initialize_vitality), else the collision model's stay."""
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
              float(a["grenade chance"]), float(a["grenade check time"]), float(a["encounter grenade timeout"]),
              # v13: the actor variant's own grenade decision numbers (ai/actions.c :2062-3380, actor_combat.c :805-999): when it throws, how many enemies a throw must reach, what it may hit
              *grenade_decision(a))
    assert len(floats) == 52
    body_index = body["index"] if body is not None else NO_DEF
    try:   # v7: action_fight.c:182 the firing actv's combat range upper bound (a test's stand-in actv may not have the field)
        combat_cwu = min(65535, max(0, int(round(float(pair(f["desired combat range"])[1]) * 100.0))))
    except (KeyError, TypeError):
        combat_cwu = 0
    berserk_b = berserk_bytes(actor.tag.node if actor else None, f, gp_kind)   # H2: (threshold %, grenade %, amount per mille, range lo, range hi in 0.1 wu)
    packed = struct.pack(AIFIRE, firing.index, body_index, combat_cwu, gp_kind, enum(f, "special fire mode"), berserk_b[0], berserk_b[1], *floats,
                         0xFF, berserk_b[2], berserk_b[3], berserk_b[4])   # v7 defense row: none (variant_records sets an actor's)
    info = dict(tag=variant.index, path=variant.path, firing_tag=firing.index, firing_path=firing.path,
                firing_from_weapon=firing.index != variant.index, body=body_index, gp_kind=gp_kind,
                special_fire_mode=enum(f, "special fire mode"),
                body_vitality=bv, shield_vitality=sv, raw_vitality=(float(a["body vitality"]), float(a["shield vitality"])),
                maximum_firing_range=floats[2], rate_of_fire=floats[3], projectile_error=floats[4], first_burst_delay=delay,
                new_target_pattern_time=floats[7], target_track_fraction=floats[8], target_lead_fraction=floats[9],
                weapon_damage_modifier=floats[10], damage_per_second=floats[11], special_damage_modifier=floats[12],
                special_projectile_error=floats[13], burst_origin_radius=floats[14], burst_origin_angle=floats[15], burst_return_length=ret,
                burst_return_angle=floats[18], burst_duration=dur, burst_separation=sep, burst_max_angular_velocity=floats[23],
                new_target=new_target, moving=moving, berserk=berserk, berserk_bytes=berserk_b, melee_range=floats[36], melee_abort_range=floats[37],
                berserk_melee_range=floats[38], berserk_melee_abort_range=floats[39], melee_attack_delay=melee_delay,
                grenade_chance=floats[41], grenade_check_time=floats[42], encounter_grenade_timeout=floats[43])
    return packed, info


class Defenses:
    """The v7 defense block: one row per actr tag of a modelled defensive crouch type (DEFENSE_TYPES), in first-use order."""

    def __init__(self, panic_rows=True):
        self.records, self.infos, self.by_tag = [], [], {}
        self.panic_rows = panic_rows   # False: only the Jackal's hide behind shield row (PANIC_ROWS_OFF_MAPS)

    def add(self, actr):
        """Row index of the actr's defense block, 0xFF when the runtime does not model its kind (or no actr)."""
        if not actr or not actr.tag:
            return 0xFF
        if actr.tag.index in self.by_tag:
            return self.by_tag[actr.tag.index]
        n = actr.tag.node
        kind = n["defensive crouch type"]
        panic_only = kind != DEFENSE_TYPES[0]
        if kind not in DEFENSE_TYPES or (panic_only and not (self.panic_rows and any(w in actr.tag.path.rsplit("\\", 1)[-1] for w in PANIC_ACTRS))):
            self.by_tag[actr.tag.index] = 0xFF
            return 0xFF
        if len(self.records) >= MAX_DEFENSES:
            raise ValueError(f"more than {MAX_DEFENSES} defense rows (src/weapon.c MAX_DEFENSES)")
        flags = sum(bit for src, bit in DEFENSE_FLAG_BITS if int(n["flags"]) >> src & 1)
        values = [float(n[f]) if isinstance(f, str) else float(pair(n[f[0]])[f[1]]) for f in DEFENSE_FIELDS]
        self.by_tag[actr.tag.index] = len(self.records)
        leader = LEADER_KINDS.get(n["leader type"], -1) + 1   # J2c: actor_stimulus.c:698-771 the leader whose death panics this actor
        evasion = max(0, min(255, int(round(float(n["attacking evasion threshold"]) * 100.0))))   # actions.c:4321 handle_evasion: perceived_danger over it
        self.records.append(struct.pack(DEFENSE, enum(n, "defensive crouch type"), flags, leader, evasion, *values))
        self.infos.append(dict(actr=actr.tag.path, crouch_type=n["defensive crouch type"], flags=flags, leader_kind=leader - 1, evasion_attacking=evasion / 100.0,
                               **{(f if isinstance(f, str) else f"{f[0]} {('lo', 'hi')[f[1]]}"): v for f, v in zip(DEFENSE_FIELDS, values)}))
        return self.by_tag[actr.tag.index]


def rgb888(color):
    return [max(0, min(255, int(round(float(c) * 255.0)))) for c in color]


def change_colors(actv, unit):
    """[rgb888] x 4: objects.c:3121-3175 (the unit's permutation: its first, at (lower + upper) / 2; white without one), then actors.c:2415-2437
    (the actv's change colours replace them: (lower + upper) / 2 of OpenCE's random HSV pick). Dreamcast: no per-object random pick."""
    out = [[255, 255, 255] for _ in range(CHANGE_COLORS)]
    if unit is not None:
        for i, cc in enumerate(list(unit["change colors"])[:CHANGE_COLORS]):
            if len(cc["permutations"]):
                p = cc["permutations"][0]
                out[i] = rgb888([(a + b) / 2 for a, b in zip(p["color lower bound"], p["color upper bound"])])
    for i, cc in enumerate(list(actv["change colors"])[:CHANGE_COLORS]):
        out[i] = rgb888([(a + b) / 2 for a, b in zip(cc["color lower bound"], cc["color upper bound"])])
    return out


class Palette:
    """The v9 change colour palette: per variant and change colour the rows the runtime picks from (src/actor_tint.h actor_change_colour)."""

    def __init__(self):
        self.records, self.by_rows = [], {}

    def rows(self, actv, unit, index):
        """(first, count) for change colour `index` of this variant, (0xFF, 0) none (white, objects.c:1277)."""
        actv_ccs = list(actv["change colors"])[:CHANGE_COLORS]
        if index < len(actv_ccs):   # actors.c:2415-2437: the actv's colour replaces the unit's
            cc = actv_ccs[index]
            rows = [(65535, *rgb888(cc["color lower bound"]), *rgb888(cc["color upper bound"]))]
        else:
            ccs = list(unit["change colors"])[:CHANGE_COLORS] if unit is not None else []
            perms = list(ccs[index]["permutations"]) if index < len(ccs) else []
            rows = [(max(0, min(65535, int(round(float(p["weight"]) * 65535.0)))), *rgb888(p["color lower bound"]), *rgb888(p["color upper bound"]))
                    for p in perms]
        if not rows:
            return 0xFF, 0
        key = tuple(rows)
        if key not in self.by_rows:
            if len(self.records) + len(rows) > MAX_PALETTE or len(self.records) + len(rows) > 0xFF:
                raise ValueError(f"more than {MAX_PALETTE} change colour palette rows (src/weapon.h WPN_MAX_PALETTE)")
            self.by_rows[key] = len(self.records)
            self.records.extend(struct.pack(PALETTE, *r) for r in rows)
        return self.by_rows[key], len(rows)

    def pick(self, actv, unit):
        out = []
        for i in range(CHANGE_COLORS):
            out.extend(self.rows(actv, unit, i))
        return struct.pack(CCPICK, *out), out


class Tints:
    """The v8 tint rows: per unit (bipd) the additive sotr stages of its model that take a change colour (src/actor_tint.h); shared by every variant
    of that unit and by units of the same model and function. Prints what it cannot model."""

    def __init__(self):
        self.records, self.infos, self.by_unit, self.keys = [], [], {}, {}

    def rows_of(self, unit_dep):
        """(first, count) of the unit's rows, (0xFF, 0) none."""
        if not unit_dep or not unit_dep.tag:
            return 0xFF, 0
        if unit_dep.tag.index in self.by_unit:
            return self.by_unit[unit_dep.tag.index]
        unit = unit_dep.tag.node
        model = unit["model"]
        rows = []
        if model and model.tag:
            for si, sh in enumerate(model.tag.node["shaders"]):
                dep = sh["shader"]
                if not dep or dep.cls != "sotr" or dep.tag.node["framebuffer blend function"] != "add":
                    continue
                for k, st in enumerate(dep.tag.node["stages"]):
                    if st["color0 source"] == "none":
                        continue
                    row = self.row(unit_dep.tag.path, unit, model.tag.index, si, dep.tag.path, k, st)
                    if row is not None:
                        rows.append(row)
        index = []
        for key, rec, info in rows:
            if key not in self.keys:
                if len(self.records) >= MAX_TINTS:
                    raise ValueError(f"more than {MAX_TINTS} tint rows (src/weapon.h WPN_MAX_TINTS)")
                self.keys[key] = len(self.records)
                self.records.append(rec)
                self.infos.append(info)
            index.append(self.keys[key])
        if index and index != list(range(index[0], index[0] + len(index))):
            raise ValueError(f"{unit_dep.tag.path}: tint rows not contiguous {index}")
        self.by_unit[unit_dep.tag.index] = (index[0], len(index)) if index else (0xFF, 0)
        return self.by_unit[unit_dep.tag.index]

    @staticmethod
    def row(unit_path, unit, model_tag, shader, shader_path, stage, st):
        where = f"  tint {unit_path} shader {shader} {shader_path} stage {stage}"
        pattern = tuple(st[f] for f in ("input a", "input a mapping", "input b", "input b mapping", "input c", "input c mapping", "input d", "input d mapping"))
        if pattern != TINT_PATTERN:
            print(f"{where}: combiner {pattern} not modelled: no tint")
            return None
        source = "abcd".index(st["color0 source"])
        ccs = list(unit["change colors"])
        if source < len(ccs) and (ccs[source]["scale by"] != "none" or ccs[source]["darken by"] != "none"):
            print(f"{where}: change colour {source} is scaled at run time (objects.c:5509-5558): no tint")
            return None
        lower, upper, color1 = list(st["color0 animation lower bound"]), list(st["color0 animation upper bound"]), list(st["color1"])
        if any(not 0.0 <= v <= 1.0 for v in lower + upper + color1):
            print(f"{where}: a colour outside 0..1: no tint")
            return None
        inp, mp, bounds, lo, hi, scale = 0, 0, 0, 0.0, 1.0, 0.0
        if st["flags"] & 4:   # A out controls color0 animation (rasterizer_xbox_transparent_geometry.c:2330-2334): the unit's function 0
            fns = list(unit["functions"])
            f = fns[0] if fns else None
            ok = (f is not None and f["function"] == "one" and int(f["flags"]) == 0 and float(f["wobble magnitude"]) == 0.0 and
                  float(f["square wave threshold"]) == 0.0 and int(f["step count"]) <= 1 and int(f["sawtooth count"]) <= 1 and
                  f["add"] == "none" and f["scale result by"] == "none" and f["scale period by"] == "none" and
                  f["scale function by"] in ("a in", "b in", "c in", "d in") and unit[f["scale function by"]] in TINT_INPUTS and
                  f["map to"] in TINT_MAPS and f["bounds mode"] in TINT_BOUNDS)
            if not ok:
                print(f"{where}: A out {f.to_dict(1) if f is not None else None} not modelled: no tint")
                return None
            inp, mp, bounds = TINT_INPUTS[unit[f["scale function by"]]], TINT_MAPS.index(f["map to"]), TINT_BOUNDS.index(f["bounds mode"])
            lo, hi = (float(v) for v in f["bounds"])
            scale = float(f["scale by"])
        elif st["color0 animation function"] != "one":
            print(f"{where}: stage function {st['color0 animation function']!r} not modelled: no tint")
            return None
        rec = struct.pack(TINT, model_tag, shader, source, inp, mp, bounds, *lower, *upper, *color1, lo, hi, scale)
        info = dict(unit=unit_path, model=model_tag, shader=shader, shader_path=shader_path, stage=stage, source=source, input=inp, map=mp,
                    bounds=bounds, lower=lower, upper=upper, color1=color1, fn_bounds=(lo, hi), fn_scale=scale)
        return (model_tag, shader, source, inp, mp, bounds, *lower, *upper, *color1, lo, hi, scale), rec, info


DROPPED_HELD_WEAPONS = {"weapons\\flamethrower\\flamethrower"}


def held_model_of(weap, hand, allow_pc=False):
    """The third person model tag of the weapon a variant holds in its hand marker (u16, 0xFFFF none): the model the runtime draws at the
    hand for a weapon that is no weapons.bin kind (the energy sword, the flamethrower, a grunt's fuel rod gun; a kind's model is its
    weapon record's model_tag). An integrated weapon (hand "": hunter, sentinel) holds nothing."""
    if not weap or not hand or not weap.tag.node["model"]:
        return 0xFFFF
    if not allow_pc and weap.tag.path in DROPPED_HELD_WEAPONS:   # the flamethrower is not baked on Xbox maps (convert_models.DROPPED_MODELS)
        return 0xFFFF
    model = weap.tag.node["model"].tag.index
    if not 0 < model < 0xFFFF:
        raise ValueError(f"{weap.tag.path}: model tag {model} does not fit the variant's u16 held_model")
    return model


def percep_record(actv_node):
    """The v15 perception row of an actv: its actr's perception block + the actv's modified vision range + the actr's dive from grenade chance + the unit's dive distance (zeros without an actr)."""
    actr = actv_node["actor definition"]
    if not actr or not actr.tag:
        return struct.pack(PERCEP, 0, *([0.0] * 14))
    n = actr.tag.node
    return struct.pack(PERCEP, int(n["flags"]) & 0xFFFFFFFF, *(float(n[f]) for f in PERCEP_FIELDS), float(actv_node["modified vision range"]), float(n["dive from grenade chance"]), float(actv_node["unit"].tag.node["distance of dive anim"]) if actv_node["unit"] else 0.0)


def variant_records(m, grenade_equipment, kind_first, triggers, tinfo, reg, bodies, defenses=None, tints=None, appear=None, palette=None, picks=None, percep=None):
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
            print(f"  {m.tags[tag_index].path}: no stand weapon class for {label!r}: unarmed (units.c:8484)")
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
        held = held_model_of(weap, hand, allow_pc=getattr(m, "is_pc", False))
        body = bodies.info_of(a["unit"])
        variant_tag = m.tags[tag_index]
        ai_row, ai_info = ai_fire_record(variant_tag, firing.tag if firing else variant_tag, a["unit"].tag.path if a["unit"] else "", body)
        defense = defenses.add(a["actor definition"]) if defenses is not None else 0xFF   # v7: the actr's defense row in the reserved word
        ai_row = ai_row[:-4] + bytes((defense,)) + ai_row[-3:]   # the defense byte; the H2 berserk bytes after it stay
        if isinstance(ai_info, dict):
            ai_info["defense"] = defense
        ai_rows.append(ai_row)
        if percep is not None:
            percep.append(percep_record(a))   # v14, v15 + the grenade dive chance
        colours = change_colors(a, unit)
        first, count = tints.rows_of(a["unit"]) if tints is not None else (0xFF, 0)
        if appear is not None:   # v8: the change colours and the unit model's tint rows
            appear.append(struct.pack(APPEAR, *(c for rgb in colours for c in rgb), first, count))
        pick_info = None
        if palette is not None and picks is not None:   # v9: the change colour palette rows
            row, pick_info = palette.pick(a, unit)
            picks.append(row)
        rows.append(struct.pack(VARIANT, tag_index, idx(a["major variant"]), idx(a["unit"]), idx(weap), gtype,
                                grenade_equipment[gtype] if gtype != NONE else NONE, gmin, gmax,
                                float(a["don't drop grenades chance"]), float(loaded[0]), float(loaded[1]),
                                int(ammo[0]), int(ammo[1]), float(a["body vitality"]), float(a["shield vitality"]),
                                len(dialogue), int(a["flags"]) & 0xFFFF, *(dialogue + [NONE] * (6 - len(dialogue))),
                                ai_trigger, held, float(unit["grenade velocity"]) if unit is not None else 0.0,
                                label.encode("latin-1"), hand.encode("latin-1")))
        infos.append(dict(tag=tag_index, path=m.tags[tag_index].path, weapon=idx(weap), ai_trigger=ai_trigger, held_model=held,
                          grenade_velocity=float(unit["grenade velocity"]) if unit is not None else 0.0,
                          label=label, hand=hand, grenade=gtype, actor_flags=int(a["flags"]) & 0xFFFF,
                          grenades=(gmin, gmax), dont_drop=float(a["don't drop grenades chance"]), drop_loaded=loaded,
                          drop_ammo=ammo, dialogue=dialogue, aifire=ai_info, change_colors=colours, tints=(first, count), palette=pick_info))
    return rows, infos, ai_rows


def mp_item_objects(m):
    """MULTIPLAYER netgame items (F15; src/mp_items.h, level.c mp_item_rows): the objects a multiplayer scenario's netgame equipment rows name through their
    item collections (OpenCE game/game_engine.c:9045 game_engine_update_item_spawn, :8802 random_item), as (weapon deps, equipment deps) not in the palettes,
    first-seen order. A CE multiplayer map has empty weapon / equipment palettes (Blood Gulch, Hang 'Em High, ISO 2026-11-03): without these rows the runtime
    finds no item for a spot. A solo scenario returns nothing, so its weapons.bin stays byte for byte."""
    scn = m.by_id[m.scenario_id].node
    if enum(scn, "type") != SCENARIO_MULTIPLAYER:
        return [], []
    have = {e["name"].tag.index for e in list(scn["weapon palette"]) + list(scn["equipment palette"]) if e["name"]}
    weapons, equipment = [], []
    for row in scn["netgame equipment"]:
        coll = row["item collection"]
        if not coll:
            continue
        for perm in coll.tag.node["permutations"]:
            dep = perm["item"]
            if not dep or dep.tag.index in have or dep.cls not in ("weap", "eqip"):
                continue
            have.add(dep.tag.index)
            (weapons if dep.cls == "weap" else equipment).append(dep)
    for tag in mp_hosted_item_tags(m):   # a hosted Halo 2 map's swapped items (MIDSHIP in hangemhigh: its plasma pistol row, bake 2026-11-03)
        if tag.index not in have:
            have.add(tag.index)
            (weapons if tag.cls == "weap" else equipment).append(_TagDep(tag))
    return weapons, equipment


class _TagDep:
    """A dependency stand-in for a tag found by path (the .tag / .cls / .path a palette dependency has)."""

    def __init__(self, tag):
        self.tag, self.cls, self.path = tag, tag.cls, tag.path

    def __bool__(self):
        return True


def mp_hosted_item_tags(m):
    """MULTIPLAYER: the weap / eqip tags of this host map that its hosted Halo 2 maps' items are swapped onto (mp_maps.MP_H2_HOSTED, export_netgame_h2.H2_TO_CE,
    Scholar's swap), in table order. MIDSHIP's rows name CE paths of hangemhigh (mpgame_midship.bin), and the runtime finds each spot's item in weapons.bin by
    its object tag (level.c mp_item_of_object): a CE path no hangemhigh netgame row names (the plasma pistol) had no item, so its spot stayed empty. A map that
    hosts nothing returns []."""
    import mp_maps
    scenario = m.by_id[m.scenario_id].path.rsplit("\\", 1)[-1]
    if scenario not in mp_maps.MP_H2_HOSTED.values():
        return []
    import export_netgame_h2
    by_path = {}
    for t in m.tags:
        if t.cls in ("weap", "eqip"):
            by_path.setdefault(t.path, t)
    out = []
    wanted = []
    for h2, host in mp_maps.MP_H2_HOSTED.items():   # per hosted map (Zanzibar in bloodgulch: its 11 paths, not hangemhigh's table)
        if host == scenario:
            wanted += export_netgame_h2.H2_MAP_TARGETS.get(h2, export_netgame_h2.H2_COMMON_TARGETS)
    for path in dict.fromkeys(wanted):
        if path not in by_path:   # a swap target the host lacks left its spots empty and silent (Lockout rocket ammo, Senior review 2026-11-03)
            raise SystemExit(f"MULTIPLAYER: H2_TO_CE target {path!r} is not a weap / eqip tag of {scenario}")
        out.append(by_path[path])
    return out


def item_records(m, weapon_tags, ammo_rounds):
    scn = m.by_id[m.scenario_id].node
    items = {}
    mp_weapons, mp_equipment = mp_item_objects(m)   # MULTIPLAYER: after the palettes (empty lists in a solo scenario)
    # On Halo PC MP maps (e.g. icefields), weapon palette may list a stock weapon whose model is shared by an MP override in netgame equipment.
    mp_models = {idx(d.tag.node["model"]) for d in mp_weapons + mp_equipment if d}
    pal_weapons = [e["name"] for e in scn["weapon palette"] if e["name"] and not (enum(scn, "type") == SCENARIO_MULTIPLAYER and idx(e["name"].tag.node["model"]) in mp_models)]
    for dep in pal_weapons + mp_weapons:
        if not dep:
            continue
        w = dep.tag.node
        mag = w["magazines"][0] if w["magazines"] else None
        initial = int(mag["rounds total initial"]) if mag is not None else 0
        loaded = int(mag["rounds loaded maximum"]) if mag is not None else 0
        kind = weapon_tags.index(dep.tag.index) if dep.tag.index in weapon_tags else 0xFF
        items[idx(w["model"])] = (idx(w["model"]), dep.tag.index, ITEM_WEAPON, kind, 0xFF, 0xFF, initial - min(initial, loaded),
                                  int(w["pickup text index"]) & 0xFFFF)
    for dep in [entry["name"] for entry in scn["equipment palette"]] + mp_equipment:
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
    objects = {d.tag.index for d in pal_weapons + mp_weapons + mp_equipment if d} | {e["name"].tag.index for e in list(scn["equipment palette"]) if e["name"]}
    if len(items) != len(objects):   # a palette may list one object twice (a30: the AR and its ammo)
        raise ValueError("two palette objects share a model: pickups are matched by model tag")
    rows = [struct.pack(ITEM, *items[k]) for k in sorted(items)]
    infos = [dict(zip(("model", "object", "kind", "weapon_kind", "grenade_type", "powerup", "amount", "message"), items[k]))
             for k in sorted(items)]
    return rows, infos


SCENARIO_MULTIPLAYER = 1   # scenario `type`: singleplayer 0, multiplayer 1, user interface 2 (invader ScenarioType; a30 reads singleplayer, bloodgulch multiplayer)


def mp_player_body(m, bodies):
    """MULTIPLAYER (F15 S5 body alias; docs/archive/multiplayer/MP_PORT_PLAN.md S4 deferred row): in a game engine the player unit is matg `multiplayer
    information` unit (OpenCE game/players.c:1363 player_spawn; characters\\cyborg_mp\\cyborg_mp on Blood Gulch and Hang 'Em High, ISO 2026-11-03), so a
    multiplayer scenario's weapons.bin carries its body too (the human and the bots are hit on it). A solo scenario adds nothing: the campaign's weapons.bin
    stays byte for byte. Returns the body index, NO_DEF for none."""
    scn = m.by_id[m.scenario_id].node
    if enum(scn, "type") != SCENARIO_MULTIPLAYER:
        return NO_DEF
    info = m.find("matg")[0].node["multiplayer information"]
    return bodies.add(info[0]["unit"]) if len(info) and info[0]["unit"] else NO_DEF


MP_BOT_VARIANT_TAG = 0   # the synthetic bot row's variant tag: below every real actv index, so it sorts first (weapon.c: variants ascending by tag) = variant index 0


def mp_bot_rows(mp_body, bodies):
    """MULTIPLAYER bot actor (F15 S5b; Lead ruling 2026-11-03 "A1 as data", Senior + Parity): ONE synthetic actor variant row for the match bots, only in a
    multiplayer scenario (the caller's mp_body gate: a solo weapons.bin stays byte for byte). DEPARTURE, no OpenCE source (OpenCE has no bots); it is data so
    gameplay.c stays as it is: the level spawns a bot actor and links it with gameplay_set_actor_variant(slot, 0), so actor_body is cyborg_mp's (the human's MP
    body, 75 / 75) and the shield recharges on the same path as every actor. No campaign AI: ai_trigger NONE (no actor fire, gameplay.c melee_only / flat
    shot paths need a weapon tag: none here), the level sets GP_AI_BRAINDEAD. Variant tag MP_BOT_VARIANT_TAG; the tag references are NONE (no actv, unit,
    weapon, grenade or dialogue tag: 0 is a real tag index). Returns (variant, aifire, appear, pick, percep) rows and the info dict."""
    body = bodies.infos[mp_body]
    bv, sv = float(body["max_body"]), float(body["max_shield"])
    variant = struct.pack(VARIANT, MP_BOT_VARIANT_TAG, NONE, NONE, NONE, NONE, NONE, 0, 0, 0.0, 0.0, 0.0, 0, 0, bv, sv,
                          0, 0, *([NONE] * 6), NO_DEF, NO_DEF, 0.0, b"", b"")
    floats = (bv, sv) + (0.0,) * 50
    aifire = struct.pack(AIFIRE, MP_BOT_VARIANT_TAG, mp_body, 0, actor_kinds.GP_MARINE, 0, 0, 0, *floats, 0xFF, 0, 0, 0)   # no defense row, no berserk
    appear = struct.pack(APPEAR, *([255] * (3 * CHANGE_COLORS)), 0xFF, 0)
    pick = struct.pack(CCPICK, *([0xFF, 0] * CHANGE_COLORS))
    percep = struct.pack(PERCEP, 0, *([0.0] * 14))   # no actr: the level senses for the bot (src/mp_bot.h)
    info = dict(tag=MP_BOT_VARIANT_TAG, path="(multiplayer bot)", synthetic=True, weapon=NONE, ai_trigger=NO_DEF, held_model=NO_DEF,
                aifire=dict(tag=MP_BOT_VARIANT_TAG, body=mp_body, gp_kind=actor_kinds.GP_MARINE, body_vitality=bv, shield_vitality=sv))
    return (variant, aifire, appear, pick, percep), info


# #577: level.c lets a CTF flag or Oddball ball carrier melee with its own blow (flag_melee, ball_melee) because these tags leave prevents melee clear
# (weapon flags bit 9, items/weapon_definitions.h; read in units/bipeds.c:4360-4362). A map whose flag or ball sets it stops the bake.
CARRIER_TAGS = ("weapons\\flag\\flag", "weapons\\ball\\ball")
PREVENTS_MELEE = 1 << 9


def carrier_melee_check(m):
    for path in CARRIER_TAGS:
        try:
            tag = m.tag("weap", path)
        except KeyError:
            continue   # a map without the flag or ball (every campaign map)
        flags = int(tag.node["weapon flags"])
        if flags & PREVENTS_MELEE:
            raise ValueError(f"{path}: weapon flags 0x{flags:08X} set prevents melee (bit 9); level.c flag_melee / ball_melee no longer match the map")


def build(m):
    carrier_melee_check(m)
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
    defenses = Defenses(m.by_id[m.scenario_id].path.rsplit("\\", 1)[-1] not in PANIC_ROWS_OFF_MAPS)
    tints, appear, palette, picks, percep = Tints(), [], Palette(), [], []
    variants, vinfo, aifire = variant_records(m, grenade_equipment, kind_first, triggers, tinfo, reg, bodies, defenses, tints, appear, palette, picks, percep)
    # the player: matg `player information` unit (the cyborg), a victim like any other (damage.c object_damage_* read its collision model)
    players = m.find("matg")[0].node["player information"]
    player_body = bodies.add(players[0]["unit"]) if len(players) else NO_DEF
    mp_body = mp_player_body(m, bodies)   # MULTIPLAYER: cyborg_mp after the cyborg (NO_DEF, nothing added, in a solo scenario)
    if mp_body != NO_DEF:   # MULTIPLAYER: the bots' variant row first (tag 0 sorts first); a solo scenario adds nothing
        if any(struct.unpack_from("<I", v, 0)[0] == MP_BOT_VARIANT_TAG for v in variants):
            raise ValueError("an actor variant has tag index 0: the bot row needs it")
        rows, binfo = mp_bot_rows(mp_body, bodies)
        variants, aifire, appear[:0], picks[:0], percep[:0] = [rows[0], *variants], [rows[1], *aifire], [rows[2]], [rows[3]], [rows[4]]
        vinfo = [binfo, *vinfo]
    # v6: the vehicle weapons after every player and actor trigger (the trigger and projectile indices of v5 stay as they were)
    vweapons, vfire, mounts, vwinfo, minfo = vehicle_weapon_records(m, triggers, reg)
    # v6 (G / V2 run-over): matg `falling damage` `vehicle collision damage` (physics.c:1150 physics_compute_biped_collision), its jpt! in the damage block
    falling = m.find("matg")[0].node["falling damage"]
    vc_dep = falling[0]["vehicle collision damage"] if len(falling) else None
    vc_index, vc_values = reg.damage.add(vc_dep), damage_values(vc_dep)
    weapons = weapons + vweapons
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
    link_rows = [struct.pack(SPATTER_LINK, d, q) for d, q in reg.links]
    blocks = (weapons, triggers, grenades, variants, items, reg.records, reg.responses,
              [difficulty], aifire, reg.damage.records, reg.damage_rows, bodies.records, [*melees, melee_materials(m)],
              vfire, mounts, [struct.pack("<%dI" % len(reg.trigger_sounds), *reg.trigger_sounds),
                              struct.pack("<%dI" % len(reg.super_sounds), *reg.super_sounds),
                              *reg.shocks, *reg.trigger_cards, *reg.projectile_cards,
                              struct.pack("<%dI" % len(reg.effect_tags), *reg.effect_tags)],
              defenses.records, appear, tints.records, picks, palette.records,
              link_rows, reg.spatter, percep)
    off = struct.calcsize(HEADER)
    offs = []
    for block in blocks:
        offs.append(off)
        off += sum(len(b) for b in block)
    assert len(aifire) == len(variants) == len(appear) == len(picks) == len(percep) and len(reg.damage_rows) == len(reg.records)
    assert len(reg.trigger_sounds) == len(triggers) and len(melees) == len(ORDER)
    assert len(reg.super_sounds) == len(reg.shocks) == len(reg.records)
    assert len(reg.trigger_cards) == len(triggers)
    assert len(reg.projectile_cards) == 2 * len(reg.records)
    assert len(reg.effect_tags) == len(reg.records)
    assert len(link_rows) == len(reg.records) * SPATTER_COLUMNS and len(reg.spatter) <= MAX_SPATTER
    out = struct.pack(HEADER, b"DCWP", VERSION, len(weapons), len(triggers), len(grenades), len(variants), len(items),
                      *offs[:5], len(reg.records), len(reg.responses), offs[5], offs[6],
                      offs[7], offs[8], offs[9], offs[10], offs[11], len(reg.damage.records), len(bodies.records), player_body, 0, offs[12],
                      len(vweapons), len(mounts), offs[13], offs[14], offs[15], vc_index if vc_index != NO_DAMAGE else NO_DEF, 0, *vc_values,
                      offs[16], len(defenses.records), 0, offs[17], offs[18], len(tints.records), 0, offs[19], offs[20], len(palette.records), 0,
                      offs[21], offs[22], len(reg.spatter), 0, offs[23], 0, 0)
    out += b"".join(b"".join(block) for block in blocks)
    return out, dict(weapons=winfo, grenades=ginfo, variants=vinfo, items=iinfo, projectiles=reg.infos, ai_triggers=tinfo,
                     difficulty=dinfo, damage=reg.damage.infos, bodies=bodies.infos, player_body=player_body,
                     vehicle_weapons=vwinfo, mounts=minfo, defenses=defenses.infos, tints=tints.infos,
                     palette=[list(struct.unpack(PALETTE, r)) for r in palette.records],
                     spatter=[list(struct.unpack(SPATTER, r)) for r in reg.spatter],
                     spatter_links=[list(l) for l in reg.links],
                     vehicle_collision=dict(tag=idx(vc_dep), path=vc_dep.tag.path if vc_dep else None, damage=vc_index, values=vc_values),
                     **({"mp_body": mp_body} if mp_body != NO_DEF else {}))


def main(argv):
    name = argv[argv.index("--map") + 1] if "--map" in argv else "a10"
    base = ROOT / "assets_build" / name
    m = ht.load_map(name)
    data, info = build(m)
    base.mkdir(parents=True, exist_ok=True)
    (base / "weapons.bin").write_bytes(data)
    (base / "weapons.json").write_text(json.dumps(info, indent=1), encoding="utf-8")
    import body_mesh   # the actors' collision meshes, in weapons.bin body order (docs/ENEMY_BEHAVIOUR.md J0 / J1 / H1)
    body_mesh.write(name, m)
    present = sum(1 for w in info["weapons"] if not w.get("missing"))
    print(f"weapons.bin: {len(info['weapons'])} weapons ({present} present), {len(info['grenades'])} grenades, "
          f"{len(info['variants'])} variants, {len(info['items'])} items, {len(info['projectiles'])} projectiles, "
          f"{len(info['damage'])} damage effects, {len(info['bodies'])} bodies, {len(info['vehicle_weapons'])} vehicle weapons, {len(info['mounts'])} mounts, {len(data)} bytes")


if __name__ == "__main__":
    main(sys.argv[1:])
