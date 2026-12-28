/* Player weapon inventory, triggers, reload, heat and BSP impacts, driven by weapons.bin (tools/assets/export_weapons.py: the
 * map's weapon tags flattened). Pointer-free state may be copied for pause/checkpoints. Actor damage belongs to gameplay.c.
 * weapons.bin version 4 also carries the data the difficulty, AI fire and damage model reads (wpn_difficulty, wpn_ai_fire_t,
 * wpn_damage_def_t material modifiers, wpn_body_t collision bodies): the readers are at the end of this file; all of it is the
 * tags' numbers, resolved at export time. Version 6 adds the vehicle weapons, their mounts and the charge / super detonation sounds.
 * Version 12 (the current one) adds the damage record's stun, camo and acceleration floats (164 B); version 11 adds the spatter blocks (wpn_spatter_t, the blood of each impact effect, wpn_projectile_spatter). A version 10
 * file still loads, without spatter; any other version is refused (weapon_defs_load).
 * OpenCE: items/weapons.c weapon_update :3016, weapon_trigger_begin_firing :2864, weapon_trigger_fire :2591,
 * weapon_trigger_can_fire_again :1935, weapon_magazine_start_reload :1713. */
#ifndef WEAPON_H
#define WEAPON_H

#include <stdint.h>

#define WPN_MAG 12        /* a new campaign's pistol: one magazine ... */
#define WPN_RESERVE 48    /* ... and four more (weapons.c:852 weapon_new: rounds total initial 60) */
#define WPN_IMPACTS 8
#define WPN_IMPACT_LIFE 0.35f
#define WPN_NONE 0xFFFFFFFFu
#define WPN_NO_RANGE 1000.0f   /* projectile maximum range 0: no limit */

enum { WPN_MELEE_HIT = 1, WPN_MELEE_SOUND = 2 };   /* weapon_melee_update events: the blow lands now, the swing's sound plays now */
enum { WPN_EV_FIRE = 1, WPN_EV_DRY = 2, WPN_EV_RELOAD = 4, WPN_EV_HIT = 8,
       WPN_EV_MISFIRE = 16, WPN_EV_OVERHEAT = 32, WPN_EV_CHARGED = 64, WPN_EV_FIRE2 = 128,
       WPN_EV_CHARGING = 256 };   /* v6: a charge began (weapons.c:2972 the charging effect; the plasma pistol's sound is its charge attachment: weapon_charge_sound) */
/* Record order of weapons.bin: every map writes all eight; a weapon the map lacks has tag NONE and no triggers. */
enum { WPN_PISTOL, WPN_RIFLE, WPN_PLASMA_PISTOL, WPN_PLASMA_RIFLE, WPN_SNIPER, WPN_SHOTGUN, WPN_ROCKET, WPN_NEEDLER, WPN_CE_TYPES };
/* The Halo 2 weapons (#530) are kinds after the eight Halo CE ones, in weapons.bin order: the
 * multiplayer ELF has twelve; the campaign has one, the sword an Elite drops
 * (DCE_CAMPAIGN_SWORD). */
#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
enum { WPN_H2_BATTLE_RIFLE = WPN_CE_TYPES, WPN_H2_MAGNUM, WPN_H2_SMG, WPN_H2_SHOTGUN, WPN_H2_SNIPER_RIFLE, WPN_H2_PLASMA_RIFLE, WPN_H2_NEEDLER, WPN_H2_PLASMA_PISTOL, WPN_H2_CARBINE, WPN_H2_ROCKET_LAUNCHER, WPN_H2_BEAM_RIFLE, WPN_H2_ENERGY_SWORD };   /* the Halo 2 kinds, in the order of tools/assets/mp_h2_guns.py GUNS; more follow */   /* #530 */
#else
/* The campaign's one Halo 2 kind: the sword an Elite drops, kind 8. */
enum { WPN_H2_ENERGY_SWORD = WPN_CE_TYPES };
#endif
#ifndef WPN_H2_ON
#define WPN_H2_ON 1   /* 1 once the multiplayer bake writes the Halo 2 kinds (tools/assets/mp_h2_weapons.py): the ELF and every MP weapons.bin switch together */
#endif
#ifndef DCE_CAMPAIGN_SWORD
#define DCE_CAMPAIGN_SWORD 1   /* 1: the campaign has the sword kind the player can pick up */
#endif
#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER && WPN_H2_ON
#define WPN_H2_KINDS 12
#elif DCE_CAMPAIGN_SWORD
#define WPN_H2_KINDS 1
#else
#define WPN_H2_KINDS 0
#endif
#define WPN_BASE_TYPES (WPN_CE_TYPES + WPN_H2_KINDS)
/* Optional Halo CE Retail PC exclusive weapon kinds (MP ELF only; loaded via optional PCW1 trailer so vanilla weapons.bin files stay byte-identical). */
#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER && WPN_H2_ON
#define WPN_PC_KINDS 2
enum { WPN_PC_FLAMETHROWER = WPN_BASE_TYPES, WPN_PC_FUELROD };
#else
#define WPN_PC_KINDS 0
#endif
#define WPN_TYPES (WPN_BASE_TYPES + WPN_PC_KINDS)
/* The Halo 2 gun features the campaign sword never uses (dual wield, camera kicks, rumble rows,
 * bursts): multiplayer only. */
#if WPN_H2_KINDS && defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
#define WPN_H2_FULL 1
#else
#define WPN_H2_FULL 0
#endif
#if WPN_H2_KINDS
/* #572: the Halo CE gun whose firing kick (rumble.c) and camera shake (level.c weapon_shake_fire) a Halo 2 kind borrows: no Halo 2 trigger effect is read (DEPARTURE).
 * WPN_TYPES: none, the energy sword swings and never fires a round. A Halo CE kind is its own. */
static inline unsigned weapon_h2_standin(unsigned kind) {
#if WPN_H2_FULL
    static const uint8_t standin[WPN_H2_KINDS] = { WPN_PISTOL, WPN_PISTOL, WPN_RIFLE, WPN_SHOTGUN, WPN_SNIPER, WPN_PLASMA_RIFLE, WPN_NEEDLER, WPN_PLASMA_PISTOL, WPN_PISTOL,
                                                   WPN_ROCKET, WPN_SNIPER, WPN_TYPES };   /* BR, Magnum, SMG, shotgun, sniper, plasma rifle, needler, plasma pistol, carbine, rocket, beam rifle, sword */
#else
    static const uint8_t standin[WPN_H2_KINDS] = { WPN_TYPES };   /* the sword */
#endif
    if (kind >= WPN_CE_TYPES && kind < WPN_BASE_TYPES) return standin[kind - WPN_CE_TYPES];
#if WPN_PC_KINDS
    if (kind == WPN_PC_FLAMETHROWER) return WPN_RIFLE;
    if (kind == WPN_PC_FUELROD) return WPN_ROCKET;
#endif
    return kind;
}
#endif
/* First person animation slots kept per weapon (items/weapons.h: 7, 8, 9, 10, 11, 12, 21, 22, 23, 24, 25, 26). */
enum { WFP_RELOAD_EMPTY, WFP_RELOAD_FULL, WFP_OVERHEATED, WFP_READY, WFP_PUT_AWAY, WFP_OVERCHARGED,
       WFP_OVERHEATING, WFP_OVERHEATING_AGAIN, WFP_SHOTGUN_ENTER, WFP_SHOTGUN_EXIT_EMPTY, WFP_SHOTGUN_EXIT_FULL,
       WFP_OVERHEATED_EXIT, WFP_COUNT };
enum { WPN_ITEM_HEALTH, WPN_ITEM_SHIELD, WPN_ITEM_GRENADE, WPN_ITEM_WEAPON, WPN_ITEM_AMMO, WPN_ITEM_POWERUP };
enum { WPN_TRIGGER_IDLE, WPN_TRIGGER_CHARGING, WPN_TRIGGER_CHARGED, WPN_TRIGGER_LOCKED };
#define WPN_FLAG_PREVENTS_MELEE (1u << 9)                /* weapon flags (weapons.c:828 weapon_prevents_melee_attack) */
#define WPN_FLAG_MUST_BE_READIED (1u << 3)                 /* players.c :4309: with a trigger held, a weapon with this flag is not picked up automatically */
#define WPN_FLAG_PREVENTS_GRENADES (1u << 6)               /* weapons.c:810 weapon_prevents_grenade_throwing (the sword) */
#define WPN_FLAG_CANNOT_FIRE_AT_MAXIMUM_AGE (1u << 11)
#define WPN_TRIGGER_RANDOM_EFFECTS (1u << 1)              /* trigger flags (weapon_definitions.h:49) */
#define WPN_TRIGGER_PARTIAL_AMMUNITION (1u << 2)
#define WPN_TRIGGER_LATCHED (1u << 3)
#define WPN_TRIGGER_USE_ERROR_WHEN_UNZOOMED (1u << 10)
#define WPN_NO_PROJECTILE 0xFFFFu   /* projectile_def: no projectile (also the built-in hitscan fallback: flat damage) */
#define WPN_HELD_NONE 0xFFFFu       /* wpn_variant_t.held_model: nothing in the hand (unarmed, an integrated weapon) */
#define WPN_NO_TRIGGER 0xFFFFu      /* wpn_variant_t.ai_trigger: the actor is unarmed or its weapon has no trigger */
#define WPN_MATERIALS 33           /* material responses per projectile (the shipped tags: up to 33) */
#define WPN_DECAL_STEP 1000.0f     /* v16 decal size bytes: 1/1000 wu (export_weapons.py DECAL_STEP) */
/* projectile_def.render_class. TRACER (53 VF2): an explosive projectile with no model and no light that its tag draws through attachments only (the Scorpion's tank shell: a
 * `cont` contrail, drawn as a glowing streak; the Wraith's mortar: an effect, a looping sound, a light volume, its effect run by level.c proj_att_update); a bullet stays WPN_RENDER_BULLET, invisible. */
enum { WPN_RENDER_BULLET, WPN_RENDER_BOLT, WPN_RENDER_MODEL, WPN_RENDER_GRENADE, WPN_RENDER_TRACER };
/* wpn_response_t default / potential actions (items/projectiles.c :1591-1800) */
enum { WPN_RESP_DISAPPEAR, WPN_RESP_DETONATE, WPN_RESP_REFLECT, WPN_RESP_OVERPENETRATE, WPN_RESP_ATTACH };

/* ---- weapons.bin v11: spatter (the blood of an impact on a character) ---- */
#define WPN_NO_SPATTER 0xFFu        /* a link: the material response's default / potential effect has no particle entry and no decal */
#define WPN_NO_COLUMN 0xFFu         /* wpn_spatter_column: a material with no blood column (not a body material) */
#define WPN_SPATTER_COLUMNS 13      /* the body materials with a blood column (weapon.c wpn_spatter_column; export_weapons.py SPATTER_COLUMN_MATERIALS) */
#define WPN_MAX_SPATTER 128         /* distinct spatter rows per map (weapon.c MAX_SPATTER; export_weapons.py MAX_SPATTER; the largest shipped map, c40, has 84) */
#define WPN_SPATTER_BURST_MAX 2     /* the exporter's caps on a row (export_weapons.py SPATTER_BURST_CAP, SPATTER_TRAIL_CAP) */
#define WPN_SPATTER_TRAIL_MAX 12
#define WPN_SPATTER_RADIUS_STEP 100.0f  /* the burst, trail and decal radius bytes are 1/100 wu */
#define WPN_SPATTER_SPEED_STEP 20.0f    /* the trail speed byte is 1/20 wu/s */
#define WPN_SPATTER_TIME_STEP 50.0f     /* the trail life byte is 1/50 s */
#define WPN_SPATTER_REACH_STEP 50.0f    /* the decal reach byte is 1/50 wu */
/* wpn_spatter_row_t.decal_marker: the location marker of the effect's first decal (OpenCE projectiles.c:333-340 marker names); WPN_MARK_NONE no decal */
enum { WPN_MARK_INCIDENT, WPN_MARK_NEGATIVE_INCIDENT, WPN_MARK_GRAVITY, WPN_MARK_NORMAL, WPN_MARK_REFLECTION, WPN_MARK_NONE = 0xFF };

/* weapons.bin v11 spatter row (tools/assets/export_weapons.py spatter_record), 12 bytes on disk and in the table: the blood an impact effect puts
 * on a character, from the effe's particle entries (effects/effects.c :1706-1735 spawns them) and its decal part (OpenCE places decals on structure
 * only, decals.c; the splat on a character is the port's own draw, sized by decal_radius and decal_reach). One per projectile x body column x
 * (default, potential) effect, deduplicated after quantising; a link (WPN_NO_SPATTER: none) names it. The sizes are u8 steps (the constants above):
 * the exporter raises past 255 (no shipped map reaches it: the largest radius is 2.19 wu, the largest trail speed 10.25 wu/s). Read with
 * wpn_projectile_spatter, which decodes it into wpn_spatter_t. */
typedef struct {
    uint16_t tint565;        /* the blood colour, RGB565 (the largest max count among the non-white particle entries); 0xFFFF every entry white; 0: no particle entry, the engine's default */
    uint8_t burst_count;     /* bursts and mists (max count 1 or 2): the sum of their max counts, at most WPN_SPATTER_BURST_MAX */
    uint8_t trail_count;     /* engineer trails and bits: the largest max count above 2, at most WPN_SPATTER_TRAIL_MAX; 0 none */
    uint8_t decal_marker;    /* WPN_MARK_*: the first deca part's location marker; WPN_MARK_NONE no decal (a marker that is not none draws one splat) */
    uint8_t burst_radius;    /* wu / WPN_SPATTER_RADIUS_STEP: mean radius of the bursts; 0 none */
    uint8_t trail_radius;    /* wu / WPN_SPATTER_RADIUS_STEP: the trail entry's mean radius */
    uint8_t decal_radius;    /* wu / WPN_SPATTER_RADIUS_STEP: the first deca tag's mean radius x the part's mean radius modifier (effects/decals.c:1744) */
    uint8_t trail_speed;     /* wu/s / WPN_SPATTER_SPEED_STEP: the trail entry's mean velocity */
    uint8_t trail_life;      /* s / WPN_SPATTER_TIME_STEP: the trail particle tag's mean lifespan */
    uint8_t decal_reach;     /* wu / WPN_SPATTER_REACH_STEP: the first deca part's velocity upper bound (the decal ray, decals.c:2305-2313) */
    uint8_t pad;
} wpn_spatter_row_t;

/* wpn_projectile_spatter's decoded record: the row's counts, marker and tint as they are, the sizes in wu, wu/s and s. The accessor returns one
 * static copy, overwritten by the next call. */
typedef struct {
    uint16_t tint565;
    uint8_t burst_count, trail_count, decal_marker;
    float burst_radius, trail_radius, trail_speed, trail_life, decal_radius, decal_reach;
} wpn_spatter_t;

/* ---- weapons.bin v4: difficulty, AI fire, damage materials, bodies ---- */
#define WPN_DIFFICULTIES 4   /* easy, normal, hard, impossible: the matg difficulty columns (game_difficulty_level_get 0..3) */
/* matg `difficulty` rows (game/game_globals.c game_difficulty_get_value_by_difficulty reads values[row][level]); the order of the
 * export (export_weapons.py DIFF_ROWS). The tag's `friend damage` (never read in OpenCE: damage.c:1529 tests the attacker's team
 * only), `target tracking` / `target leading` (only gate the actv fractions, actor_combat.c:2169-2212), `overcharge chance` and
 * `special fire delay` (computed, never read: actor_combat.c:1771,1780) and `infection forms` rows are not exported. */
enum { WPN_DIFF_ENEMY_DAMAGE,       /* x on total damage whose owner team is an enemy of the player (damage.c:1529) */
       WPN_DIFF_ENEMY_VITALITY,     /* x on max body of enemy-team objects (damage.c:463 via game_difficulty_get_team_value) */
       WPN_DIFF_ENEMY_SHIELD,       /* x on max shield (damage.c:476) */
       WPN_DIFF_ENEMY_RECHARGE,     /* x on shield recharge velocity (damage.c:2103) */
       WPN_DIFF_FRIEND_VITALITY,    /* the same three for the player's team and its allies */
       WPN_DIFF_FRIEND_SHIELD,
       WPN_DIFF_FRIEND_RECHARGE,
       WPN_DIFF_RATE_OF_FIRE,       /* actor_combat.c:2390 */
       WPN_DIFF_PROJECTILE_ERROR,   /* :1270 */
       WPN_DIFF_BURST_ERROR,        /* :1400,1406 */
       WPN_DIFF_NEW_TARGET_DELAY,   /* :1231 */
       WPN_DIFF_BURST_SEPARATION,   /* :603 */
       WPN_DIFF_GUIDANCE_VS_PLAYER, /* projectiles.c:772, read WITHOUT a team */
       WPN_DIFF_GRENADE_CHANCE,     /* actions.c:3379 */
       WPN_DIFF_GRENADE_TIMER,      /* actions.c:2090 */
       WPN_DIFF_MELEE_DELAY_BASE,   /* actions.c:2301, read WITHOUT a team: base + scale * the actor's melee attack delay */
       WPN_DIFF_MELEE_DELAY_SCALE,  /* actions.c:2299 */
       WPN_DIFF_MAJOR_UPGRADE,      /* ai.c:618 */
       WPN_DIFF_MAJOR_UPGRADE_1,    /* ai.c:608 */
       WPN_DIFF_MAJOR_UPGRADE_2,    /* ai.c:613 */
       WPN_DIFF_ROWS };
/* wpn_projectile_damage_t.damage[]: the projectile tag's four damage effects (impact damage, attached detonation damage, the
 * detonation effect's first damaging jpt!, the super detonation's) */
enum { WPN_DAMAGE_IMPACT, WPN_DAMAGE_ATTACHED, WPN_DAMAGE_AREA, WPN_DAMAGE_SUPER, WPN_DAMAGE_SLOTS };
#define WPN_NO_DAMAGE 0xFFu         /* wpn_projectile_damage_t.damage[]: the projectile has no such damage effect */
#define WPN_DAMAGE_CAN_CAUSE_HEADSHOTS (1u << 1)   /* wpn_damage_def_t.flags (damage.c:226 _damage_can_cause_headshots_bit; pistol, sniper) */
#define WPN_DAMAGE_CAN_CAUSE_MULTIPLAYER_HEADSHOTS (1u << 11)   /* damage.c:236, multiplayer only: unused in the campaign */
/* wpn_damage_def_t.side_effect (damage.c:253) */
enum { WPN_SIDE_EFFECT_NONE, WPN_SIDE_EFFECT_HARMLESS, WPN_SIDE_EFFECT_LETHAL_TO_THE_UNSUSPECTING, WPN_SIDE_EFFECT_EMP };
/* the 33 material types (game/game_globals.h _material_*; damage jpt! modifier index, coll material `material type`,
 * a unit's `shield material type`, a projectile's material response index) */
enum { WPN_MAT_DIRT, WPN_MAT_SAND, WPN_MAT_STONE, WPN_MAT_SNOW, WPN_MAT_WOOD, WPN_MAT_HOLLOW_METAL, WPN_MAT_THIN_METAL,
       WPN_MAT_THICK_METAL, WPN_MAT_RUBBER, WPN_MAT_GLASS, WPN_MAT_FORCE_FIELD, WPN_MAT_GRUNT, WPN_MAT_HUNTER_ARMOR,
       WPN_MAT_HUNTER_SKIN, WPN_MAT_ELITE, WPN_MAT_JACKAL, WPN_MAT_JACKAL_ENERGY_SHIELD, WPN_MAT_ENGINEER,
       WPN_MAT_ENGINEER_FORCE_FIELD, WPN_MAT_FLOOD_COMBAT_FORM, WPN_MAT_FLOOD_CARRIER_FORM, WPN_MAT_CYBORG,
       WPN_MAT_CYBORG_ENERGY_SHIELD, WPN_MAT_ARMORED_HUMAN, WPN_MAT_HUMAN, WPN_MAT_SENTINEL, WPN_MAT_MONITOR,
       WPN_MAT_PLASTIC, WPN_MAT_WATER, WPN_MAT_LEAVES, WPN_MAT_ELITE_ENERGY_SHIELD, WPN_MAT_ICE, WPN_MAT_HUNTER_SHIELD,
       WPN_MAT_COUNT };
#define WPN_BODY_MATERIALS 8        /* collision materials per body (the shipped coll tags: up to 4) */
#define WPN_BODY_BANDS 8            /* height bands per view */
#define WPN_NO_BODY 0xFFFFu         /* wpn_ai_fire_t.body, the header's player body: no collision model */
#define WPN_NO_MATERIAL 0xFFu       /* wpn_body_t.head_material: the body has no head material */
#define WPN_MATERIAL_HEAD 1u        /* wpn_body_material_t.flags (damage.c:187 _damage_material_head_bit) */
/* wpn_body_t views: the side a shot comes from, in the order of gameplay.h GP_SIDE_FRONT / LEFT / RIGHT / BACK */
enum { WPN_VIEW_FRONT, WPN_VIEW_LEFT, WPN_VIEW_RIGHT, WPN_VIEW_BACK, WPN_VIEWS };
/* wpn_ai_fire_t.special_fire_mode (actor_variant_definition special_fire_mode) */
enum { WPN_SPECIAL_NONE, WPN_SPECIAL_OVERCHARGE, WPN_SPECIAL_SECONDARY_TRIGGER };

/* weapons.bin records; the layouts are documented in tools/assets/export_weapons.py and size-checked in weapon.c. */
typedef struct {
    uint32_t tag; char label[4]; uint32_t flags;
    uint8_t type, secondary_mode, trigger_count, first_trigger;
    int16_t rounds_recharged, rounds_total_initial, rounds_total_maximum, rounds_loaded_maximum;
    int16_t rounds_reloaded; uint16_t magazine_flags, magazine_count, recoil_ticks;
    float heat_recovery, heat_overheated, heat_detonation, heat_detonation_fraction, heat_loss_per_second;
    float age_heat_recovery_penalty, age_rof_penalty, age_misfire_start, age_misfire_chance;
    float ready_time;
    uint32_t fp_model, fp_anims, hud_interface, pickup_sound, ready_effect, overheated_effect, ammo_equipment;
    int16_t ammo_rounds; uint16_t pickup_message;   /* hud item message string (item hud_message_index) */
    uint16_t fp_ticks[WFP_COUNT];
    uint32_t fp_sound[WFP_COUNT];
    uint32_t melee_damage, model_tag;
    uint8_t zoom_levels;                         /* weapons.c:1230: levels step from zoom_mag_lo to zoom_mag_hi, geometrically */
    uint8_t chamber_ticks, pad[2];               /* v6: magazine 0 `chamber time` x 30 (weapons.c:1603 weapon_magazine_start_chamber); read by the vehicle weapons (vehweapon.c) */
    float zoom_mag_lo, zoom_mag_hi;
    uint32_t charge_sound;                       /* v6 (reserved before): the start snd! of the weapon's charge lsnd attachment (export_weapons.py charge_sound), WPN_NONE */
    uint32_t zoom_in_sound, zoom_out_sound;      /* v10: the weapon tag's `zoom in sound` / `zoom out sound` (items/weapon_definitions.h:216-217; played at units.c:5843 / unit_unzoom), WPN_NONE */
} wpn_def_t;

typedef struct {
    uint32_t fire_effect, misfire_effect, empty_effect, fire_sound, misfire_sound, empty_sound, firing_damage;
    uint16_t shots_lo, shots_hi;
} wpn_effect_t;

typedef struct {
    uint32_t flags;
    float rof_initial, rof_final, rof_accel, rof_decel;        /* shots per second; ramp per tick */
    int16_t magazine, rounds_per_shot, min_rounds_loaded, projectiles_per_shot;
    float error_initial, error_final, error_accel, error_decel;
    float error_inner, error_lo, error_hi;                     /* radians */
    uint16_t charging_ticks, charged_ticks; uint8_t overcharged_action, firing_noise;
    uint16_t spew_ticks, overload_ticks, effect_count;
    float heat_per_round, age_per_round, illumination_recovery;
    uint16_t projectile_def, pad2;   /* wpn_projectile_def_t index (weapon_projectile), WPN_NO_PROJECTILE: none */
    uint32_t damage;
    float velocity_initial, velocity_final, gravity_scale, guided_angular_velocity, maximum_range;
    uint32_t projectile_flags;
    float damage_min, damage_lo, damage_hi;
    uint8_t hitscan, rounds_between_tracers, pad[2];   /* rounds_between_tracers (#172): the tag's `projectiles between contrails` (OpenCE rounds_between_tracers), 0 in an older file: a tracer every round, as before */
    wpn_effect_t effects[2];
} wpn_trigger_def_t;

typedef struct {
    uint32_t equipment, projectile; uint8_t grenade_type, timer_starts; uint16_t projectile_flags;
    float arming_time, timer_lo, timer_hi, gravity_scale;
    uint32_t detonation_effect, attached_damage, explosion_damage;
    float radius_lo, radius_hi, damage_min, damage_lo, damage_hi;
    uint32_t explosion_sound;
    uint16_t projectile_def, model;   /* wpn_projectile_def_t index; the equipment's model tag (0xFFFF none, 0 in a file before it) */
    uint32_t throw_sound, pickup_sound;   /* matg throwing effect's sound (units.c:4613), the equipment's pickup sound (equipment.c:64); WPN_NONE */
} wpn_grenade_def_t;

#define WPN_AV_ACTIVE_CAMO 0x10u   /* actv flag 4 active camouflage: the unit spawns cloaked (OpenCE ai/actors.c:2503-2517 actor_customize_unit) */
#define WPN_AV_SUPER_CAMO 0x20u    /* actv flag 5 super active camouflage (the same, plus _unit_super_camouflaged_bit) */
typedef struct {
    uint32_t variant_tag, major_tag, unit_tag, weapon_tag, grenade_type, grenade_equipment;
    uint16_t grenade_min, grenade_max;
    float dont_drop_grenades, drop_loaded_lo, drop_loaded_hi;
    uint16_t drop_ammo_lo, drop_ammo_hi;
    float body_vitality, shield_vitality;
    uint16_t dialogue_count;                /* released maps use at most 6 (unit_dialogue.c:1124) */
    uint16_t actor_flags;                   /* #140: the actv `flags` (WPN_AV_*); was the high half of a u32 dialogue_count, so 0 in an older file: no camouflage */
    uint32_t dialogue[6];
    uint16_t ai_trigger;                    /* first trigger of the actor's weapon (weapon_trigger_at), WPN_NO_PROJECTILE: unarmed */
    uint16_t held_model;                    /* the weapon's third person model tag when it goes in the hand marker (export_weapons.py held_model_of),
                                               WPN_HELD_NONE / 0 (an older file: was pad) none: how a weapon that is no WPN_* kind is held */
    float unit_grenade_velocity;            /* world units per second: units.c:11917 throws at aim * velocity / 30 */
    char weapon_label[24], hand_marker[32];
} wpn_variant_t;

typedef struct {
    uint32_t model_tag, object_tag;
    uint8_t kind, weapon_kind, grenade_type, powerup;
    uint16_t amount, message;   /* message: hud item message string (ammo: the weapon's + 1, hud.c:759) */
} wpn_item_t;

/* One projectile tag, flattened (items/projectiles.c projectile_new :521, projectile_calculate_deceleration :1165). Velocities
 * are world units per tick; a zero timer / arming delta means the timer is off. */
typedef struct {
    uint32_t tag, flags;                                  /* projectile flags: 0 oriented, 1 ballistic aim, 2 max time if attached,
                                                           * 3 super combining, 4 combine with parent velocity */
    float v0, vf, vmin, max_range;                        /* max_range 0: unlimited */
    float grav_per_tick2, decel, decel_timer_delta, max_dmg_dist;   /* decel = (v0^2 - vf^2) / (2 * range span) */
    float guided_rad_per_tick, collision_radius;
    float arming_delta, timer_delta_lo, timer_delta_hi;
    float dmg_dist_lo, dmg_dist_hi;                       /* air damage range */
    float impact_min, impact_lo, impact_hi; uint32_t impact_flags;
    float attached_min, attached_lo, attached_hi;
    float area_min, area_lo, area_hi, area_falloff, area_cutoff, area_core; uint32_t area_flags;
    float super_min, super_lo, super_hi, super_falloff, super_cutoff;
    uint32_t model_tag, contrail_tag, detonation_sound, started_sound;   /* started_sound: the detonation started effect's sound (projectiles.c:1767: stopped or stuck, timer not yet running); WPN_NONE */
    uint16_t light_rgb565; uint8_t timer_starts, render_class;
    uint8_t response_index[WPN_MATERIALS];
    uint8_t decal_lo, decal_hi, pad;                      /* v16 (F-DECAL-SIZES): the detonation effect's first decal radius bounds, 1/WPN_DECAL_STEP wu; 0 none (an older file: 0) */
} wpn_projectile_def_t;

/* One material response (projectile_material_response_definition), shared between projectiles. */
typedef struct {
    uint8_t default_action, potential_action, potential_flags, scale_by, flags;   /* WPN_RESP_* */
    uint8_t decal_lo, decal_hi, pad;   /* v16 (F-DECAL-SIZES): the default effect's first decal radius bounds (decals.c :1744-1751), 1/WPN_DECAL_STEP wu; 0 none (an older file: 0) */
    float skip, angle_lo, angle_hi, velocity_lo, velocity_hi;
    float angular_noise, velocity_noise, initial_friction, parallel_friction, perpendicular_friction;
    uint32_t default_sound, potential_sound, detonation_sound;   /* the sound of the default / potential / detonation effect (projectiles.c:1611, :1476); WPN_NONE */
} wpn_response_t;

/* matg difficulty: rows[WPN_DIFF_*][easy, normal, hard, impossible] */
typedef struct { float rows[WPN_DIFF_ROWS][WPN_DIFFICULTIES]; } wpn_difficulty_t;

/* One firing pattern modifier set (actor_firing_pattern); 0 = leave the value unchanged (actor_start_burst :1227,1262). */
typedef struct { float duration, separation, rate_of_fire, error; } wpn_ai_pattern_t;

/* The AI fire block of one actor variant, parallel to wpn_variant_t (same index). Seconds and radians as in the actv tag, ranges in
 * world units. Ranged combat fields come from firing_tag: the weapon's `actor firing parameters` when it has any, else the
 * variant itself (ai/actor_combat.c:441 actor_combat_get_firing_variant_definition); melee and grenade fields are the variant's own
 * (actions.c:2089,3378,2299). Vitality is the pair the object really gets: actors.c:2400 actor_customize_unit hands the variant's
 * body AND shield to damage.c:420 object_initialize_vitality when EITHER is above zero (so 30 / 0 means no shield even where the
 * collision model has one), else the unit's collision model values stay. These are the unscaled maxima; the enemy / friend
 * vitality and shield rows multiply them at use time (damage.c:463,470). */
typedef struct {
    uint32_t firing_tag;                 /* the actv tag the ranged combat fields were read from */
    uint16_t body, combat_range_cwu;     /* wpn_body_t index of the unit's collision model, WPN_NO_BODY; v7: the firing actv's `combat range` upper bound in
                                          * hundredths of a world unit (action_fight.c:182 ranged_combat.combat_range_upper_bound; was padding) */
    uint8_t gp_kind, special_fire_mode;  /* gp_kind: gameplay.h GP_CREW..GP_MONITOR by the unit path rule of tools/assets/actor_kinds.py (the one convert_campaign.py's spawn rows use) */
    uint8_t berserk_threshold_pc;        /* H2: actr `berserk damage threshold` (berserk.damage_berserk_threshold, actions.c:1293) in hundredths; 0 unless a Hunter (was padding) */
    uint8_t berserk_grenade_pc;          /* H2: actr `berserk grenade chance` (berserk.grenade_attached_chance, actions.c:1695) in hundredths */
    float body_vitality, shield_vitality;
    float maximum_firing_range;          /* world units */
    float rate_of_fire;                  /* shots per second; the delay is max(2, 30 / (rate * diff rate * pattern rate)) ticks (:2371-2404) */
    float projectile_error;              /* radians; x diff projectile error x pattern error; 0: the weapon trigger's own error (weapons.c:2588) */
    float first_burst_delay_lo, first_burst_delay_hi, new_target_pattern_time;   /* s; the pattern lasts time x diff new target delay */
    float target_track_fraction, target_lead_fraction;   /* actor_combat.c:2160-2212 */
    float weapon_damage_modifier;        /* ai.c:625 ai_adjust_damage on weapon projectile impacts; 0: damage_per_second sets it (:1285-1345) */
    float damage_per_second, special_damage_modifier, special_projectile_error;
    float burst_origin_radius, burst_origin_angle;           /* world units, radians (:1360-1470) */
    float burst_return_lo, burst_return_hi, burst_return_angle;
    float burst_duration_lo, burst_duration_hi;              /* s */
    float burst_separation_lo, burst_separation_hi;          /* s; x diff burst separation x pattern separation */
    float burst_max_angular_velocity;
    wpn_ai_pattern_t new_target, moving, berserk;            /* actor_combat_get_firing_parameters :466: berserk, else new target, else moving */
    float melee_range, melee_abort_range, berserk_melee_range, berserk_melee_abort_range;
    float melee_attack_delay;            /* the actor definition's `melee attack delay` (actions.c:2297) */
    float grenade_chance, grenade_check_time, encounter_grenade_timeout;
    float grenade_stimulus, grenade_trajectory, grenade_min_enemies, grenade_enemy_radius;   /* v13: the variant's own grenade decision (actions.c :2062-3380): stimulus 0 never / 1 visible target / 2 seek cover */
    float grenade_velocity, grenade_range_lo, grenade_range_hi, grenade_collateral_radius;   /* velocity in wu a tick (actv `grenade velocity`), the throw range, the radius that must hold no non-enemy and no squad mate */
    uint8_t defense;                     /* v7: the actr's wpn_defense_t row (wpn_defense_of), WPN_NO_DEFENSE none; was a reserved u32 */
    uint8_t berserk_amount_pm;           /* H2: actr `berserk damage amount` (berserk.damage_berserk_amount, actions.c:1291) in thousandths */
    uint8_t berserk_range_lo_dwu, berserk_range_hi_dwu;   /* H2: the firing actv's `berserk firing ranges` (action_charge.c:473-476) in tenths of a world unit */
} wpn_ai_fire_t;

/* ---- weapons.bin v7: the actors' defense block (docs/archive/feature/ENEMY_BEHAVIOUR.md J2a) ----
 * The actr `defensive` block (OpenCE ai/actor_definitions.h:165-205) and its crouch flags (:28-59), for the actr kinds the runtime models
 * (tools/assets/export_weapons.py DEFENSE_TYPES: the Jackal's `hide behind shield`). Times in seconds, angles in radians. */
#define WPN_NO_DEFENSE 0xFFu
#define WPN_MAX_DEFENSES 8   /* c40 / d20: Jackal, Grunt and Elite pairs and the specops (F-GRUNT-PANIC); 76 B each, resident */
#define WPN_CROUCH_DANGER 1u                       /* the Grunt (F-GRUNT-PANIC): a panic row only, no defensive crouch (the port has no danger emotion) */
#define WPN_CROUCH_LOW_SHIELDS 2u                  /* the Elite: a panic row only */
#define WPN_CROUCH_HIDE_BEHIND_SHIELD 3u           /* _defensive_crouch_hide_behind_shield (actor_perception.c:3616-3621) */
#define WPN_DEFENSE_TRY_NOT_TO_MOVE 1u             /* actr flag 5 crouch try not to move (action_fight.c:142-193) */
#define WPN_DEFENSE_CANNOT_MOVE_CROUCHING 2u       /* actr flag 28 (actor_moving.c:3419-3425) */
#define WPN_DEFENSE_FIXED_CROUCH_FACING 4u         /* actr flag 29 (actor_moving.c:3431-3437, actor_looking.c:1868-1919) */
#define WPN_DEFENSE_CROUCH_HIDING_UNOPPOSABLE 8u   /* actr flag 23 (action_guard.c cowering crouch; J2b) */
typedef struct {
    uint8_t crouch_type, flags;
    uint8_t leader_kind;   /* J2c: the actr `leader type` as a gameplay.h GP_* kind + 1, 0 none (actor_stimulus.c:698-771); 0 in a v7 file from before J2c */
    uint8_t evasion_attacking_pc;   /* F-GRUNT-GRENADE: the actr `attacking evasion threshold` in hundredths (grunt 110-130, elite 130-155), 0 in a bin from before it (src/gameplay.c danger_step) */
    float threshold_attacking, threshold_defending;   /* `attacking / defending crouch threshold` */
    float min_crouch_time, min_stand_time;            /* the defensive crouch hold (actor_perception.c:3648-3679) */
    float stationary_facing_angle, change_facing_stand_time;
    float hide_shield_fraction, emerge_attack, emerge_pursue;   /* J2b: `hide / attack / pursue shield fraction` */
    float hide_time[2], cower_time[2];                /* J2b / J2c: `hide behind cover time`, `cowering time` (lo, hi) */
    float panic_damage_threshold, leader_panic_chance, friend_panic_chance;   /* J2c */
    float cover_damage_threshold, max_seek_cover_distance;     /* J2b */
} wpn_defense_t;
const wpn_defense_t *wpn_defense_of(const wpn_ai_fire_t *fire);   /* the AI fire row's defense row, NULL none */

/* ---- weapons.bin v8: the actors' change colours and shader tints (docs/archive/feature/ENEMY_BEHAVIOUR.md "Jackal shield colour, P2") ----
 * OpenCE: objects.c:3121-3175 object_choose_random_change_colors (the unit's change colour permutations) and actors.c:2415-2437 (the actv's change
 * colours replace them); rasterizer_xbox_transparent_geometry.c:2328-2384 (a sotr stage's constant colour 0 = lerp(lower, upper, f) x the object's
 * change colour [source - 1], f = A out when the stage flag "A out controls color0 animation" is set) and shader_transparent_generic_preprocessor.c:560
 * (constant colour 1 = the stage's color1); objects.c:5456-5507 (A out from the unit's function 0). A tint row is one such stage of a unit model's
 * additive sotr whose combiner is (1 - c0.a) x c0 + c0.a x c1 (the Jackal shield: change colour C, flashing to color1 by recent shield damage). */
#define WPN_CHANGE_COLORS 4
#define WPN_NO_TINT 0xFFu
#define WPN_MAX_TINTS 4
enum { WPN_TINT_IN_CONSTANT, WPN_TINT_IN_SHIELD_DAMAGE, WPN_TINT_IN_SHIELD_VITALITY, WPN_TINT_IN_BODY_DAMAGE, WPN_TINT_IN_BODY_VITALITY };
enum { WPN_TINT_BOUNDS_CLIP, WPN_TINT_BOUNDS_NORMALIZE, WPN_TINT_BOUNDS_FIT };
typedef struct {
    uint8_t change_color[WPN_CHANGE_COLORS][3];   /* rgb888: the actv's (lower + upper) / 2, else the unit's first permutation's, else white */
    uint8_t tint_first, tint_count, pad[2];       /* the unit model's tint rows (WPN_NO_TINT / 0: none) */
} wpn_appear_t;
typedef struct {
    uint32_t model_tag;                    /* the unit's render model (the runtime refuses another) */
    uint8_t shader, source, input, map;    /* model shader index; change colour 0-3; WPN_TINT_IN_*; transition function (periodic_functions.c: linear,
                                            * early, very early, late, very late, cosine) */
    uint8_t bounds, pad[3];                /* WPN_TINT_BOUNDS_* (the function's bounds mode) */
    float lower[4], upper[4], color1[4];   /* the stage's constant colours, a r g b */
    float fn_lower, fn_upper, fn_scale;    /* the unit function's bounds and `scale by` (0: none) */
} wpn_tint_t;
const wpn_appear_t *wpn_appear_at(unsigned variant_index);   /* parallel to the variants; NULL when absent */

/* ---- weapons.bin v14: perception (docs/archive/feature/PERCEPTION.md, FEATURE_GAPS F21); v15 + grenade_dive, dive_distance ----
 * One row per variant (parallel to the variants), 60 B (v14: 52 B, no grenade_dive / dive_distance): the actv's actr perception block and the actv's modified vision range, as OpenCE reads them (ai/actor_perception.c
 * actor_get_vision_distances :1348, actor_visibility_at_point :2398, actor_audibility_at_point :2582; a modified_vision_range above 0 replaces the maximum, :2411-2415).
 * Distances in wu, angles in radians (the wounded marine's central angle is a degree value read as radians in the tag: kept as the tag has it), times in seconds. A variant without an
 * actr has an all zero row (max_vision 0). A v13 file has no rows (wpn_percep_at answers NULL: the flat sensing stays). grenade_dive = the actr's `dive from grenade chance`
 * (ai/actor_definitions.h moving.grenade_dive_chance, read at actor_perception.c:6252-6256: a grenade zone of an enemy owner allows a dive when random < it); dive_distance = the actv's unit's `distance of dive anim`
 * (units/unit_definitions.h dive_distance, the evade distance of actions.c:4016 actor_action_find_escape_from_danger: how far the escape probe and the dive reach); a v14 row reads 0 for both. */
typedef struct {
    uint32_t actr_flags;   /* the actr's flags (bit 0: ignore lighting, the lighting factors are stage 2) */
    float max_vision, central_angle, max_angle, peripheral_angle, peripheral_distance, hearing_distance;
    float notice_projectile, notice_vehicle, time_combat, time_guard, time_non_combat, modified_vision;
    float grenade_dive;    /* v15 */
    float dive_distance;   /* v15, wu; 0: the unit has none (no escape probe, no dive) */
} wpn_percep_t;
unsigned wpn_percep_rows(void);   /* the loaded file's perception row count (0 for a v13 file or none loaded) */
unsigned wpn_defs_version(void);   /* the loaded weapons.bin version, 0 when none */
const wpn_percep_t *wpn_percep_at(unsigned variant_index);   /* parallel to the variants; NULL when absent (a v13 file) or the variant has no actr (max_vision 0) */

/* ---- weapons.bin v9: the change colour palettes (docs/archive/feature/ENEMY_BEHAVIOUR.md "Change colours, step 1") ----
 * Per variant and change colour, the palette rows OpenCE picks one object's colour from: the actv's bounds when it sets that colour
 * (actors.c:2415-2437), else the unit's weighted permutations (objects.c:3121-3175). src/actor_tint.h actor_change_colour does the pick. */
#define WPN_NO_PALETTE 0xFFu
#define WPN_MAX_PALETTE 64
typedef struct { uint8_t first[WPN_CHANGE_COLORS * 2]; } wpn_ccpick_t;   /* per change colour: first row (WPN_NO_PALETTE: white), row count */
typedef struct { uint16_t weight; uint8_t lower[3], upper[3]; } wpn_palette_t;   /* weight x 65535 (the permutation's upper weight), rgb888 bounds */
const wpn_ccpick_t *wpn_ccpick_at(unsigned variant_index);  /* parallel to the variants; NULL when absent */
const wpn_palette_t *wpn_palette_at(unsigned index);         /* NULL when absent */
const wpn_tint_t *wpn_tint_at(unsigned index);               /* NULL when absent */

/* One damage effect (jpt!) a projectile uses. material_modifier[type] scales the SHIELD part by the unit's shield material type
 * (damage.c:924) and the BODY part by the struck collision material's type (:1222); a type past WPN_MAT_COUNT has none. */
typedef struct {
    uint8_t side_effect, category, pad[2];   /* WPN_SIDE_EFFECT_* (EMP forces the shield down, damage.c:937), damage category */
    uint32_t flags;                          /* damage flags (WPN_DAMAGE_CAN_CAUSE_HEADSHOTS ...) */
    float material_modifier[WPN_MAT_COUNT];
    float vehicle_passthrough_penalty;       /* v6: jpt! `damage vehicle passthrough penalty` (damage.c:1613: a rider takes (1 - penalty) x the vehicle's rider damage fraction) */
    float camo_damage, stun, maximum_stun, stun_time, instantaneous_acceleration;   /* v12: jpt! `active camouflage damage` (units.c :7052), `damage stun` / `maximum stun` / `stun time` seconds (units.c :7231-7290), `instantaneous acceleration` (damage.c :1040-1110) */
} wpn_damage_def_t;

/* The player's melee of one weapon (weapons.bin v5, tools/assets/export_weapons.py): the `player melee damage` / `player melee response`
 * jpt!s (units.c:9197), the first person melee animation (weapons.c:1363). damage / response index the damage block (WPN_NO_DAMAGE none). */
typedef struct {
    uint32_t damage_sound, anim_sound;       /* the melee jpt!'s sound (units.c:8862), the animation's sound; WPN_NONE */
    float damage_min, damage_lo, damage_hi;  /* damage.c:1487 ((1 - s) * min + random(lo, hi) * s) */
    float response_min, response_lo, response_hi;
    uint8_t damage, response;
    uint16_t fp_ticks, key_frame, sound_frame;   /* the animation's frame count, key frame index (the blow), sound frame index */
} wpn_melee_t;

/* Per wpn_projectile_def_t (same index): which wpn_damage_def_t each of its four damage effects is. */
typedef struct { uint8_t damage[WPN_DAMAGE_SLOTS]; } wpn_projectile_damage_t;

/* One collision material of a body (damage_resistance_material): what damage.c reads once the struck surface is known. */
typedef struct {
    uint8_t type, flags, pad[2];             /* type: WPN_MAT_*; flags: WPN_MATERIAL_HEAD */
    float shield_leak;                       /* the part of the damage that skips the shield (damage.c:865 `shield leak percentage`) */
    float shield_mult, body_mult;            /* `shield damage multiplier`, `body damage multiplier` */
    float z_lo, z_hi;                        /* vertical extent of the material's surfaces in the bind pose, as fractions of standing_height;
                                              * z_lo > z_hi: no surface uses it */
} wpn_body_material_t;

/* One height band: from z_lo (a fraction of standing_height) up to the next band, the hit lands on `material`. */
typedef struct { float z_lo; uint8_t material, pad[3]; } wpn_body_band_t;

/* The collision body of one unit (the cyborg, an elite, a grunt ...): coll tag resistance + materials + bind pose bands. Max body /
 * shield are the collision model's; an actor variant may override both (wpn_ai_fire_t.body_vitality). The materials and bands come
 * from the bind pose surfaces of the first bsp of each collision node: `z_lo` / `z_hi` per material are exact, the bands are a
 * height-only estimate per VIEW (the side of the shot, the nearest surface of rays across the body) and a material that owns no band
 * (arms next to a torso) is HYPOTHESIS territory: OpenCE resolves the exact surface (collision_models.c). z fractions are of the
 * unit's `standing collision height` (the biped tag, OpenCE's cylinder; 0 for a unit without one: then of the model's top). */
typedef struct {
    uint32_t coll_tag;
    float max_body, max_shield;
    float shield_recharge_velocity;          /* fraction of max shield per tick (damage.c:2101 runtime_shield_recharge_velocity) x diff recharge */
    float shield_recharge_time;              /* s, informational (the velocity is what the engine uses) */
    float shield_stun_time;                  /* s the shield waits after a hit before it recharges (damage.c:1009-1014) */
    float minimum_shield_stun_damage;        /* a shield hit below this does not restart the wait */
    float shield_failure_threshold, shield_failure_leak, friendly_damage_resistance;   /* damage.c:867-876, :1202 */
    float standing_height, crouching_height; /* the unit's collision cylinder heights, world units */
    uint32_t flags;                          /* resistance flags (damage.c:242 _damage_resistance_* bits) */
    uint8_t shield_material_type, indirect_material, shield_failure_function, material_count, head_material, pad[3];
    uint8_t band_count[WPN_VIEWS];
    wpn_body_material_t materials[WPN_BODY_MATERIALS];
    wpn_body_band_t bands[WPN_VIEWS][WPN_BODY_BANDS];
} wpn_body_t;

/* ---- weapons.bin v6: the vehicle weapons (CE fidelity G / V1, docs/archive/feature/WEAPON_AUDIT.md "Vehicle weapons") ---- */
#define WPN_MAX_VEHICLE_WEAPONS 8   /* weap tags the vehicle palette names (b40: hog gun, banshee gun, scorpion cannon, turret gun, ghost gun, wraith mortar) */
#define WPN_MAX_MOUNTS 12           /* == level.c VEHICLE_TYPES_MAX: one mount per vehicle palette type with a weapon */
#define WPN_MOUNT_MARKERS 4         /* `primary trigger` / `secondary trigger` marker instances kept per trigger (the c gun turret has 3) */
#define WPN_MOUNT_AIM_SCREEN 1u     /* wpn_mount_t.flags: the weapon class has an aiming screen (units.c:11544 aiming_with_euler_screen: yaw / pitch bounds apply) */
#define WPN_MOUNT_CANNOT_ROTATE 2u  /* vehi `ai weapon cannot rotate` (actor_combat.c:424: an AI gunner's weapon vector is the vehicle forward) */
#define WPN_MOUNT_NO_AIMING 4u      /* unit `has no aiming` */
#define WPN_MOUNT_FROM_CAMERA 8u    /* unit `fires from camera` (unit_adjust_projectile_ray adjust_origin) */
/* Where a vehicle's weapon fires from and how its aim moves: the vehicle model's trigger markers in the model frame at the bind pose, the aiming
 * screen bounds of the vehicle antr (radians: yaw right negative, pitch down negative) and the unit's aiming speed limits. */
typedef struct {
    uint32_t vehi_tag;
    uint16_t weapon;                         /* weapon record index (WPN_TYPES..): weapon_def_any */
    uint8_t marker_count[2];                 /* primary / secondary trigger markers */
    uint32_t flags;                          /* WPN_MOUNT_* */
    float yaw_lo, yaw_hi, pitch_lo, pitch_hi;
    float aim_velocity, aim_accel;           /* rad per tick, rad per tick^2 (0 and 0: the aim snaps, units.c:5876) */
    float marker[2][WPN_MOUNT_MARKERS][6];   /* pos[3], forward[3] */
} wpn_mount_t;

typedef struct { float pos[3], normal[3], age; } wpn_impact;
typedef struct { int mag, reserve, owned, overheated; float heat, age; } weapon_slot_t;

/* ---- the Halo 2 weapon kinds (multiplayer ELF only; the weapons.bin trailer, tools/assets/mp_h2_weapons.py) ----
 * How a Halo 2 weapon fires, as data: the trigger, magazine and damage records of the kind are the ordinary weapons.bin ones, this row adds what they cannot say.
 * WPN_H2_BURST: one press fires `burst_shots` rounds at the trigger's rate of fire, then the weapon waits `recovery_ticks` before the next press counts (the Battle Rifle's
 * three rounds); the other modes use the trigger as it is (WPN_H2_AUTO: held, WPN_H2_SEMI: latched, WPN_H2_CHARGE: the trigger's charge ticks, WPN_H2_MELEE: melee only). */
enum { WPN_H2_AUTO, WPN_H2_SEMI, WPN_H2_BURST, WPN_H2_CHARGE, WPN_H2_MELEE };
typedef struct {
    uint8_t fire_mode;
    uint8_t burst_shots;
    uint8_t recovery_ticks;
    uint8_t ce_fallback;   /* Halo CE kind + 1 whose swing and ready sounds stand in, 0 none */
    uint32_t drop_sound;
    uint32_t drop_soft_sound;
} wpn_h2_t;   /* drop_sound / drop_soft_sound: snd! tags a dropped gun plays where it lands */
_Static_assert(sizeof(wpn_h2_t) == 12, "weapons.bin Halo 2 row");
/* The Halo 2 row of a kind (WPN_CE_TYPES..WPN_TYPES-1); NULL for a campaign kind, outside the multiplayer ELF and in a file without the trailer. */
/* The Halo CE sound a Halo 2 kind plays when its own clip is not loaded: the melee swing of
 * the CE kind its record names, or (FP_STATE_READY only) that kind's ready sound.
 * WPN_NONE when the record names no kind or the state has none. Campaign only. */
#if WPN_H2_KINDS && !(defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER)
uint32_t weapon_ce_swing_fallback(unsigned kind);
uint32_t weapon_ce_ready_fallback(unsigned kind, int fp_state);
#else
static inline uint32_t weapon_ce_swing_fallback(unsigned kind) {
    (void)kind;
    return WPN_NONE;
}
static inline uint32_t weapon_ce_ready_fallback(unsigned kind, int fp_state) {
    (void)kind;
    (void)fp_state;
    return WPN_NONE;
}
#endif
#if WPN_H2_KINDS
const wpn_h2_t *weapon_h2(unsigned kind);
/* The player values of a Halo 2 arena (the weapons.bin trailer's last row, after the kind rows; multiplayer ELF only): the Spartan's maximum body and shield, the shield's
 * recharge per tick (a fraction of the maximum) and the seconds it waits after a hit. Halo 2 damage.cpp function_d5de0 / function_d9110, the Spartan's damage info block.
 * Applied by level.c only on a Halo 2 arena; a Halo CE map keeps its own body record. NULL: no file loaded. */
typedef struct { float max_body, max_shield, shield_recharge_per_tick, shield_stun_seconds, body_recharge_per_tick, body_stun_seconds; } wpn_h2_vitals_t;   /* body: function_d5de0, damage info +0xD4 / +0x30 */
_Static_assert(sizeof(wpn_h2_vitals_t) == 24, "weapons.bin Halo 2 vitals row");
#if WPN_H2_FULL
const wpn_h2_vitals_t *weapon_h2_vitals(void);
#else
static inline const wpn_h2_vitals_t *weapon_h2_vitals(void) {
    return NULL;
}
#endif
/* The Halo 2 grenade blasts of a Halo 2 arena (the trailer's row after the vitals): the frag grenade's explosion, the plasma grenade's explosion and its stuck blast, each as the three
 * damages (min, lower, upper) and the armor multipliers against the Spartan's shield and body. Halo 2 damage.cpp function_d6c80 / function_d74e0 (the area), function_d5bc0 (the multiplier).
 * weapon_h2_arena_damage(1) lays them over the Halo CE grenade records, (0) puts the file's own back; level.c calls it with the map's kind. All zero in a file without a Halo 2 arena. */
typedef struct { float damage_min, damage_lo, damage_hi, shield_mult, body_mult; } wpn_h2_blast_t;
typedef struct { wpn_h2_blast_t frag, plasma, plasma_stuck; } wpn_h2_blasts_t;
_Static_assert(sizeof(wpn_h2_blasts_t) == 60, "weapons.bin Halo 2 blast row");
#if WPN_H2_FULL
void weapon_h2_arena_damage(int on);
#else
static inline void weapon_h2_arena_damage(int on) {
    (void)on;
}
#endif
/* The Halo 2 guns' zoom pictures (a weapons.bin trailer section, tools/assets/h2_scopes.py):
 * per kind a list of layers, each one colour, drawn in order. A layer is wpn_scope_layer_t, then
 * for WPN_SCOPE_MASK u16 strips, u16 pad, the strips' lengths (u16, padded to 4 B) and count
 * vertices i16 x, y: the top left quarter of the screen in 1 / WPN_SCOPE_MASK_UNIT of its width
 * and height, drawn four times mirrored across the centre lines. For WPN_SCOPE_PIECE count
 * rectangles i16 x0, y0, x1, y1 in quarter pixels from the centre of the 640 x 480 screen.
 * zoom: bit 0 shown at the first zoom level, bit 1 at the second. Checked whole at load; a
 * section that does not check out is dropped (no Halo 2 scope, the file still loads). */
enum { WPN_SCOPE_MASK, WPN_SCOPE_PIECE };
#define WPN_SCOPE_MASK_UNIT 8192
#define WPN_SCOPE_PIECE_UNIT 4
#define WPN_H2_SCOPE_BYTES 5056   /* the section's largest size (the bake refuses more) */
typedef struct {
    uint8_t kind;
    uint8_t zoom;
    uint16_t count;
    uint32_t argb;
} wpn_scope_layer_t;
_Static_assert(sizeof(wpn_scope_layer_t) == 8, "weapons.bin scope layer");
/* the layers of a kind (0: none, or a campaign kind) */
#if WPN_H2_FULL
unsigned weapon_h2_scope_layers(unsigned kind);
#else
static inline unsigned weapon_h2_scope_layers(unsigned kind) {
    (void)kind;
    return 0;
}
#endif
/* 4 B aligned; NULL past the last */
#if WPN_H2_FULL
const wpn_scope_layer_t *weapon_h2_scope_layer(unsigned kind, unsigned i);
#else
static inline const wpn_scope_layer_t *weapon_h2_scope_layer(unsigned kind, unsigned i) {
    (void)kind;
    (void)i;
    return NULL;
}
#endif
/* #582 The Halo 2 guns' camera impulse and shake (the section after the zoom pictures, tools/assets/mp_h2_weapons.py cam_section): u32 'CAM1', u32 bytes, u16 rows,
 * u16 first projectile, u16 projectiles, u16 flags (WPN_H2_CAM_EXTRA), then `rows` wpn_h2_cam_t,
 * then per kind (WPN_H2_KINDS), trigger (2) and firing effect (2) the row its firing damage
 * effect plays on the shooter (a barrel with two firing effects takes them in turn, weapons.cpp:3117-3143; one: the second 0xFF), then per projectile record from the first one and damage slot (WPN_DAMAGE_SLOTS) the row a hit or blast of it plays on the player (0xFF: none). One row
 * per distinct damage effect: impulse (seconds, rotation in radians, push back and jitter in wu) and shake (seconds, translation in wu, rotation in radians), the
 * reach of a blast's shake (wu) and the curves (rumble_fire.h RF_CURVE_*). Checked whole at load; a section that does not check out is dropped (no camera). */
/* With WPN_H2_CAM_EXTRA the fire table is followed by the holder and grenade table: per kind
 * the row its melee blow plays on the player it hits and the row its overheated effect plays on
 * its holder, then the grenade blasts (frag, frag stuck, plasma, plasma stuck), then the hit
 * table. */
#define WPN_H2_CAM_BYTES 960    /* largest section: 908 B with the Banshee */
#define WPN_H2_CAM_EXTRA 1u     /* header flag: the holder and grenade table is there */
typedef struct {
    float impulse_seconds, impulse_rotation, pushback, jitter_lo, jitter_hi, shake_seconds, shake_translation, shake_rotation, radius;
    uint8_t fade, falloff, pad[2];
} wpn_h2_cam_t;
_Static_assert(sizeof(wpn_h2_cam_t) == 40, "weapons.bin camera row");
#define WPN_H2_CAM_NONE 0xFFu
#if WPN_H2_FULL
unsigned weapon_h2_cam_fire(unsigned kind, unsigned trigger, unsigned effect);        /* the row of a kind's trigger and firing effect (0, 1); WPN_H2_CAM_NONE: none (a Halo CE kind, no section, no effect) */
#else
static inline unsigned weapon_h2_cam_fire(unsigned kind, unsigned trigger, unsigned effect) {
    (void)kind;
    (void)trigger;
    (void)effect;
    return WPN_H2_CAM_NONE;
}
#endif
#if WPN_H2_FULL
unsigned weapon_h2_cam_hit(const wpn_projectile_def_t *projectile, unsigned slot);     /* the row of a projectile record (weapon_projectile_tables) and WPN_DAMAGE_* slot */
#else
static inline unsigned weapon_h2_cam_hit(const wpn_projectile_def_t *projectile, unsigned slot) {
    (void)projectile;
    (void)slot;
    return WPN_H2_CAM_NONE;
}
#endif
#if WPN_H2_FULL
const wpn_h2_cam_t *weapon_h2_cam_row(unsigned row);                                   /* NULL: WPN_H2_CAM_NONE or past the rows */
#else
static inline const wpn_h2_cam_t *weapon_h2_cam_row(unsigned row) {
    (void)row;
    return NULL;
}
#endif
/* the row a Halo 2 kind's melee blow plays on the player it hits */
#if WPN_H2_FULL
unsigned weapon_h2_cam_melee(const wpn_melee_t *melee);
#else
static inline unsigned weapon_h2_cam_melee(const wpn_melee_t *melee) {
    (void)melee;
    return WPN_H2_CAM_NONE;
}
#endif
/* the row a kind's overheated effect plays on its holder */
#if WPN_H2_FULL
unsigned weapon_h2_cam_overheat(unsigned kind);
#else
static inline unsigned weapon_h2_cam_overheat(unsigned kind) {
    (void)kind;
    return WPN_H2_CAM_NONE;
}
#endif
#if WPN_H2_FULL
int weapon_h2_cam_loaded(void);   /* 1: the section is there (a Halo 2 kind's firing kick is its own, not the stand-in Halo CE gun's) */
#else
static inline int weapon_h2_cam_loaded(void) {
    return 0;
}
#endif
/* #583 The Halo 2 energy sword lunge (the section after the camera, tools/assets/mp_h2_weapons.py lunge_section): u32 'LNG1', u32 bytes, then per kind (WPN_H2_KINDS)
 * the weapon tag's autoaim angle (+0x208) and range (+0x20C), magnetism angle and range (+0x210, +0x214), the melee ray length (+0x1B8) and the lunge strike's damage
 * (dash_melee: min, lower, upper). Halo 2 lunges when the aim-assist score on an enemy is 1.0 (docs/dce_notes h2_sword_lunge.md). Radians, wu. */
typedef struct { float autoaim_angle, autoaim_range, magnetism_angle, magnetism_range, length, dash_min, dash_lo, dash_hi; } wpn_h2_lunge_t;
_Static_assert(sizeof(wpn_h2_lunge_t) == 32, "weapons.bin lunge row");
const wpn_h2_lunge_t *weapon_h2_lunge(unsigned kind);   /* NULL: a Halo CE kind, no section, or a kind that does not lunge (one kind lunges at most, the first in the file) */
/* The rumble of each Halo 2 damage effect (the section after the lunge,
 * tools/assets/mp_h2_weapons.py rumble_section): u32 'RMB1', u32 bytes, u16 rows,
 * u16 first projectile, u16 projectiles, u16 pad, then `rows` wpn_h2_rumble_t, then the
 * fire table and the hit table laid out as the camera section's. Checked whole at load;
 * a section that does not check out is dropped (the Halo CE rumble paths play). */
#define WPN_H2_RUMBLE_BYTES 544   /* largest section: 432 B a host, 472 B with Banshee */
#define WPN_H2_RUMBLE_NONE 0xFFu
enum {
    WPN_RUMBLE_H2,       /* motor = lerp(start, end, curve(t / duration)) */
    WPN_RUMBLE_OPENCE,   /* motor = start * factor * curve(1 - t / duration) */
    WPN_RUMBLE_MODELS
};
/* Two motors (0 low, 1 high): start and end are 0..255 for 0..1, durations in ms,
 * curves rumble_fire.h RF_CURVE_*. scale_floor: the OpenCE scale floor x 255 (0 for
 * Halo 2). reach: a blast's reach in wu (0 for a gun's firing effect or a direct hit). */
typedef struct {
    uint8_t start0;
    uint8_t end0;
    uint8_t start1;
    uint8_t end1;
    uint16_t ms0;
    uint16_t ms1;
    uint8_t curve0;
    uint8_t curve1;
    uint8_t model;
    uint8_t scale_floor;
    float reach;
} wpn_h2_rumble_t;
_Static_assert(sizeof(wpn_h2_rumble_t) == 16, "weapons.bin rumble row");
/* The row of a kind's trigger and firing effect (0, 1); WPN_H2_RUMBLE_NONE: none. */
#if WPN_H2_FULL
unsigned weapon_h2_rumble_fire(unsigned kind, unsigned trigger, unsigned effect);
#else
static inline unsigned weapon_h2_rumble_fire(unsigned kind, unsigned trigger, unsigned effect) {
    (void)kind;
    (void)trigger;
    (void)effect;
    return WPN_H2_RUMBLE_NONE;
}
#endif
/* The row of a projectile record (weapon_projectile_tables) and WPN_DAMAGE_* slot. */
#if WPN_H2_FULL
unsigned weapon_h2_rumble_hit(const wpn_projectile_def_t *projectile, unsigned slot);
#else
static inline unsigned weapon_h2_rumble_hit(const wpn_projectile_def_t *projectile, unsigned slot) {
    (void)projectile;
    (void)slot;
    return WPN_H2_RUMBLE_NONE;
}
#endif
/* NULL: WPN_H2_RUMBLE_NONE or past the rows. 4 B aligned. */
#if WPN_H2_FULL
const wpn_h2_rumble_t *weapon_h2_rumble_row(unsigned row);
#else
static inline const wpn_h2_rumble_t *weapon_h2_rumble_row(unsigned row) {
    (void)row;
    return NULL;
}
#endif
#if WPN_H2_FULL
int weapon_h2_rumble_loaded(void);   /* 1: the section is there */
#else
static inline int weapon_h2_rumble_loaded(void) {
    return 0;
}
#endif
#endif

#if WPN_H2_KINDS
/* #530 Halo 2 dual wield: the gun in the other (left) hand. It is a second weapon that fires, reloads, heats and runs dry on its own, so it keeps the fields weapon_update reads for one
 * gun and nothing else (no inventory slots, no impacts, no melee: those stay with the weapon in the right hand). weapon_off_begin lends it to the ordinary weapon code as a weapon_t. */
typedef struct {
    uint8_t active, kind, trigger_state, overheated, effect_index, last_effect, last_trigger, burst_left;
    int mag, reserve;
    float cooldown, reload_t, kick, flash, heat, age, rate_of_fire, error, charge_t, recoil_t, reload_total;
    uint32_t seed;
} weapon_off_t;
#endif

typedef struct {
    int mag, reserve;
    float cooldown, reload_t, kick, flash;   /* kick/flash: 1 right after a shot, decays to 0 */
    wpn_impact impacts[WPN_IMPACTS];
    int next_impact;
    unsigned kind;
    weapon_slot_t slots[WPN_TYPES]; /* Inactive inventory; the active weapon's mag/reserve/heat/age below are authoritative. */
    float heat, age;                /* weapons.c:2648: heat per round, battery used per round (player only) */
    float rate_of_fire, error;      /* trigger 0 ramps 0..1 (weapons.c:3482) */
    float charge_t, recoil_t, reload_total;
    uint32_t seed;                  /* misfire / damage rolls: deterministic, copied with checkpoints */
    uint8_t trigger_state, overheated, effect_index, last_effect;
    uint8_t last_trigger, burst_left, pad[2];   /* burst_left: rounds of a Halo 2 burst still to come (weapon_update), 0 for every campaign weapon */
    int16_t melee_ticks, melee_attack_tick, melee_elapsed;   /* bipeds.c player_melee_ticks / player_melee_attack_tick; ticks since the swing began */
    float melee_accum;                                       /* seconds toward the next 30 Hz melee tick */
#if WPN_H2_FULL
    weapon_off_t off;                                        /* #530: the left hand's gun while dual wielding (off.active), at the end so no earlier field moves */
#endif
} weapon_t;

#if defined(DCE_CHUPATHINGY_POC) && DCE_CHUPATHINGY_POC /* POC-ONLY BEGIN */
/* One native weapon OBJECT, independent of the campaign's kind-indexed
 * inventory. Impacts stay with the renderer; inventory belongs to the unit.
 * OpenCE items/weapons.c weapon_ready/weapon_put_away/weapon_reset. */
typedef struct {
    int mag, reserve;
    float cooldown, reload_t, kick, flash;
    unsigned kind;
    float heat, age, rate_of_fire, error, charge_t, recoil_t, reload_total;
    uint32_t seed;
    uint8_t trigger_state, overheated, effect_index, last_effect, last_trigger, pad[3];
    int16_t melee_ticks, melee_attack_tick, melee_elapsed;
    float melee_accum;
} weapon_machine_t;
void weapon_machine_save(weapon_machine_t *, const weapon_t *);
void weapon_machine_load(weapon_t *, const weapon_machine_t *);
/* Actual object switch only. Never call for an ammo/age correction. */
void weapon_machine_put_away(weapon_t *);
void weapon_machine_ready(weapon_t *);

#else /* POC-ONLY BASELINE */
#endif /* POC-ONLY END */
/* weapons.bin. Until one loads, a built-in a10 pistol and assault rifle stand in (the host tests, a missing file). */
int weapon_defs_load(const void *data, uint32_t size);   /* 0, or -1 when the blob is malformed (the previous table stays) */
int weapon_defs_load_file(const char *path);
int weapon_defs_loaded(void);
int weapon_tracers_known(void);   /* #172: the loaded weapons.bin is v17+ (the tracer cadence byte); 0 = no bullet tracers */
void weapon_defs_reset(void);   /* a map change: back to the built-in table until the new map's weapons.bin loads */
const wpn_def_t *weapon_def(unsigned kind);                          /* never NULL for kind < WPN_TYPES */
const wpn_trigger_def_t *weapon_trigger(unsigned kind, unsigned trigger);   /* NULL when absent */
const wpn_grenade_def_t *weapon_grenade(unsigned type);              /* NULL when absent */
const wpn_variant_t *weapon_variant(uint32_t actor_variant_tag);     /* NULL when absent */
const wpn_item_t *weapon_item(uint32_t model_tag);                   /* NULL when absent */
unsigned weapon_item_count(void);                                    /* the palette's items (weapons, ammo, health, grenades), 0 until a weapons.bin loads; FIREFIGHT's ring picks its pickups from them */
const wpn_item_t *weapon_item_at(unsigned index);                    /* NULL past the count */
#if WPN_H2_FULL
/* A Halo CE map, once after its weapons.bin loads: the ammo packs refill the Halo CE guns. */
void weapon_items_ce_ammo(void);
#endif
const wpn_trigger_def_t *weapon_trigger_at(unsigned index);          /* by table index (wpn_variant_t.ai_trigger); NULL when absent */
const wpn_projectile_def_t *weapon_projectile(unsigned index);       /* NULL when absent (WPN_NO_PROJECTILE, the built-in table) */
const wpn_response_t *weapon_projectile_response(const wpn_projectile_def_t *p, unsigned material);   /* NULL past WPN_MATERIALS */
unsigned weapon_projectile_count(void);
/* The loaded projectile and response blocks, as arrays (gameplay_set_projectile_defs); NULL and 0 until a weapons.bin loads. */
void weapon_projectile_tables(const wpn_projectile_def_t **defs, unsigned *def_count, const wpn_response_t **responses, unsigned *response_count);
/* The blood of material response `material` (0..WPN_MATERIALS-1) of projectile p, its default (potential == 0) or potential effect (weapons.bin
 * v11), decoded into a static record that the next call overwrites. p must point into the loaded table (weapon_projectile). NULL: no record, a
 * material with no blood column (wpn_spatter_column), p not from the table, a v10 file, or material out of range. */
const wpn_spatter_t *wpn_projectile_spatter(const wpn_projectile_def_t *p, unsigned material, int potential);
/* The blood column of a material response (0..WPN_SPATTER_COLUMNS-1): the body materials only (gameplay.c actor_material and the player's
 * MAT_CYBORG_*); WPN_NO_COLUMN for any other material or one past WPN_MATERIALS. */
unsigned wpn_spatter_column(unsigned material);
int weapon_kind_for_tag(uint32_t weapon_tag);                        /* -1 when absent */

/* ---- weapons.bin v4 readers. All bounds-checked; pointers are into the loaded table, nothing is copied. Until a weapons.bin loads
 * (the host tests, a missing file) the difficulty rows read 1.0, every other lookup NULL / neutral. ---- */
/* The difficulty value of a row (WPN_DIFF_*) at a level (0..3, clamped; game_difficulty_get_value). */
float wpn_difficulty(unsigned row, int difficulty);
/* game_difficulty_get_team_value (game/game_globals.c:203): an enemy-of-the-player team reads the row at the level; the player's team
 * and allies map enemy damage / vitality / shield / recharge to the friend rows (damage: never asked by OpenCE, 1.0) and read the
 * NORMAL column of every other row. */
float wpn_difficulty_team(unsigned row, int difficulty, int team_is_enemy_of_player);
const float *wpn_difficulty_row(unsigned row);           /* the four values, NULL until loaded / row out of range */
const wpn_ai_fire_t *wpn_variant_ai_fire(uint32_t actor_variant_tag);   /* NULL when absent (same variants as weapon_variant) */
const wpn_ai_fire_t *wpn_ai_fire_at(unsigned variant_index);            /* by the variant table index; NULL when absent */
const wpn_variant_t *wpn_variant_at(unsigned variant_index);
unsigned wpn_variant_count(void);
const wpn_damage_def_t *wpn_projectile_damage(const wpn_projectile_def_t *p, unsigned slot);   /* WPN_DAMAGE_*; NULL when none */
/* The modifier an impact (else attached) damage of the projectile applies against a material type; 1.0 for no projectile, no
 * damage effect or a type past WPN_MAT_COUNT (damage.c:924,1222 ports: a missing modifier is no modifier). */
float wpn_material_modifier(const wpn_projectile_def_t *p, unsigned material_type);
float wpn_material_modifier_slot(const wpn_projectile_def_t *p, unsigned slot, unsigned material_type);
const wpn_melee_t *weapon_melee(unsigned kind);                      /* never NULL; fp_ticks 0: the weapon cannot melee */
uint32_t weapon_melee_hit_sound(unsigned material_type);              /* matg materials[].melee hit sound; WPN_NONE */
const wpn_damage_def_t *wpn_damage_at(unsigned index);                /* NULL for WPN_NO_DAMAGE / out of range */
float wpn_damage_material_modifier(const wpn_damage_def_t *d, unsigned material_type);   /* 1.0 for NULL / out of range */
/* The projectile's impact damage can kill an unshielded head hit outright (damage.c:1238-1268): impact damage flags bit 1. */
int wpn_can_cause_headshots(const wpn_projectile_def_t *p);
const wpn_body_t *wpn_body_at(unsigned index);           /* NULL when absent */
const wpn_body_t *wpn_player_body(void);                 /* the cyborg of matg `player information`; NULL when absent */
unsigned wpn_body_count(void);
const wpn_body_material_t *wpn_body_material(const wpn_body_t *b, unsigned index);   /* NULL past material_count */
/* The collision material a hit at height z (a fraction of standing_height; feet 0, shot from `view`) lands on, per the baked bands:
 * its index in b->materials, or -1 when the body has no bands for that view. */
int wpn_body_band_material(const wpn_body_t *b, unsigned view, float z_fraction);

/* ---- weapons.bin v6 readers (NULL / 0 / WPN_NONE until a v6 file loads) ---- */
unsigned wpn_vehicle_weapon_count(void);
/* Any weapon record: kind < WPN_TYPES as weapon_def, kind WPN_TYPES.. a vehicle weapon; NULL past the table. */
const wpn_def_t *weapon_def_any(unsigned kind);
const wpn_trigger_def_t *weapon_trigger_any(unsigned kind, unsigned trigger);   /* NULL when absent */
/* The gunner's firing variant of a vehicle weapon (wpn_ai_fire_t of its `actor firing parameters`), NULL when it has none. */
const wpn_ai_fire_t *wpn_vehicle_ai_fire(unsigned kind);
/* The mount of a vehicle palette type (its vehi tag), NULL when the vehicle has no weapon. */
const wpn_mount_t *wpn_mount_for_vehi(uint32_t vehi_tag);
unsigned wpn_mount_count(void);
const wpn_mount_t *wpn_mount_at(unsigned index);
/* A trigger's `charging effect` sound by its index in the trigger table (weapon_def(k)->first_trigger + t), WPN_NONE. */
uint32_t wpn_trigger_charging_sound(unsigned trigger_index);
/* A projectile detonation's shock wave (weapons.bin v18): the damage effect that does no damage
   and shakes the player within its radii (effects.c:1739-1759, damage.c:2385-2600). */
typedef struct {
    uint32_t tag;      /* its jpt! tag */
    float falloff;     /* full strength inside this radius, world units */
    float cutoff;      /* none past this radius */
} wpn_shock_t;
/* NULL when the projectile has none or the file is older than v18. */
const wpn_shock_t *wpn_projectile_shock(const wpn_projectile_def_t *p);
/* The detonation effect tag a projectile starts where it bursts (weapons.bin v20): WPN_NONE
   when it has none, is not listed in projectile_effects.py, or the file is older. */
uint32_t wpn_projectile_effect_tag(const wpn_projectile_def_t *p);
/* One sprite of a tag's particle drawn on the flat card path (weapons.bin v19): a trigger's
   muzzle flash, a projectile's glow or smoke. */
#define WPN_CARD_NONE 0xFFFFu
#define WPN_CARD_ADDITIVE 1u     /* flags: the particle's own blend is additive */
#define WPN_CARD_UV_ONE 4096.0f  /* uv units in one texture side */
typedef struct {
    uint16_t tag;      /* its bitmaps.pak tag, WPN_CARD_NONE none */
    uint8_t bitmap;    /* the bitmap data index of the sprite */
    uint8_t flags;
    uint16_t uv[4];    /* left, top, right, bottom in 1 / WPN_CARD_UV_ONE */
} wpn_card_t;
enum {
    WPN_CARD_GLOW,
    WPN_CARD_SMOKE,
    WPN_CARD_KINDS
};
/* NULL when the trigger's firing effect has no additive particle or the file is older. */
const wpn_card_t *wpn_trigger_flash(const wpn_trigger_def_t *t);
/* A projectile's WPN_CARD_GLOW or WPN_CARD_SMOKE card from its first effect attachment; NULL
   none. */
const wpn_card_t *wpn_projectile_card(const wpn_projectile_def_t *p, unsigned kind);
/* A projectile's `super detonation` sound (projectiles.c:1413), WPN_NONE. */
uint32_t wpn_projectile_super_sound(const wpn_projectile_def_t *p);
/* matg falling damage `vehicle collision damage` (physics.c:1150 the run-over): its damage effect and (damage lower bound, lo, hi); NULL none. */
const wpn_damage_def_t *wpn_vehicle_collision(float damage[3]);
/* The sound the player hears when a charge begins: the trigger's charging effect, else the weapon's charge attachment (charge_sound). */
uint32_t weapon_charge_sound(unsigned kind);

void weapon_init(weapon_t *w);
/* Advance one frame. eye/dir: where the player looks (dir unit length). Returns WPN_EV_* bits. */
/* weapons.c:3411 weapon.overcharged: 0 unless trigger 0 is charged, then 1 - the charged time left / charged_time (0..1). */
float weapon_overcharged(const weapon_t *w);
int weapon_update(weapon_t *w, float dt, int fire_held, int reload_pressed, const float eye[3], const float dir[3]);
/* 0..1 how far the gun is lowered (reloading). */
float weapon_lowered(const weapon_t *w);
int weapon_select(weapon_t *w, unsigned kind);
int weapon_switch(weapon_t *w);
/* The player's melee (bipeds.c:4348). begin: 1 when a swing started - none under way, not zoomed (zoomed: pass nonzero), the weapon
 * does not prevent it (flag bit 9, a charging or charged trigger) and it has a melee animation; it stops a reload (weapon_stop_reload)
 * and sets the swing's length (the animation's frames) and the tick of the blow (frames - key frame), both less a quarter of the
 * frames. update: runs the swing on the 30 Hz tick (fire is ignored meanwhile: the weapon is busy, units.c:6047) and returns
 * WPN_MELEE_* events. busy: a swing is under way. */
int weapon_melee_begin(weapon_t *w, int zoomed);
int weapon_melee_begin_with(weapon_t *w, int zoomed, const wpn_melee_t *m);   /* a carried object's melee (the ball: level.c ball_melee): its own frames and key frame, the gun's melee flags and triggers do not gate it */
int weapon_melee_update(weapon_t *w, float dt);
int weapon_melee_busy(const weapon_t *w);
#if WPN_H2_KINDS
/* Moves the blow of the swing under way to `elapsed` ticks after it began (the lunge strike's
 * key frame). A tick the swing never reaches leaves the blow where it was. */
void weapon_melee_set_blow(weapon_t *w, int elapsed);
#endif
/* The player carries two weapons (units.c MAXIMUM_WEAPONS_PER_UNIT). weapon_give adds one by rounds (starting profiles, debug; 0 when
 * two are carried), weapon_take adds a dropped or placed one with its exact rounds and battery age and puts it in hand. */
int weapon_has(const weapon_t *w, unsigned kind);
unsigned weapon_count(const weapon_t *w);
int weapon_can_autopick(const weapon_t *w, unsigned kind);          /* players.c:4419: a free slot, not already carried */
int weapon_can_swap(const weapon_t *w, unsigned kind, float age);   /* units.c:1943 unit_approve_weapon_swap */
/* The pickup tests of the walk-over collection (level.c): what weapon_can_autopick and the carried flag were, plus #530 dual wield. weapon_room_weapon is the rounds a pickup of `kind` would bring, 0 when it is refused;
 * weapon_room_carried says the kind is already carried, so a pickup of it gives rounds only (a second gun of a dual wieldable kind is NOT carried while the left hand is free). */
#if WPN_H2_KINDS
unsigned weapon_room_weapon(const weapon_t *w, unsigned kind);
int weapon_room_carried(const weapon_t *w, unsigned kind);
#endif
#if WPN_H2_FULL
/* #530 dual wield (Halo 2 unit_object_type.cpp function_cd7b0: a dual wieldable gun takes the second hand when the first hand holds one too). Departure: Halo CE has no dual wield; the Magnum and the SMG only (first cut). */
int weapon_dual_kind(unsigned kind);                          /* a Halo 2 gun that can be held in the left hand */
int weapon_dual_active(const weapon_t *w);                    /* a gun in the left hand */
int weapon_dual_can_swap(const weapon_t *w, unsigned kind);   /* #553: the gun in hand dual wieldable, the left hand free, `kind` dual wieldable; a holstered weapon may be carried */
/* The left gun as a plain weapon_t: copied into a scratch weapon (shared, one at a time) so weapon_update, weapon_shot_directions and the reads of the HUD run on it unchanged; weapon_off_end copies it back.
 * NULL when the left hand is empty. The pointer is valid until the next weapon_off_begin. */
weapon_t *weapon_off_begin(weapon_t *w);
void weapon_off_end(weapon_t *w);
/* Which hand a reload asks for: 1 = the left hand (its magazine holds a smaller share of its capacity and it can reload), else 0. */
int weapon_dual_reload_hand(const weapon_t *w);
#endif
void weapon_bandanna_refill(weapon_t *w);   /* BANDANNA skull (#33): reserves full, batteries fresh, once a frame */
int weapon_take(weapon_t *w, unsigned kind, int loaded, int reserve, float age);   /* 1 taken, 0 refused */
/* A walk-over pickup: as weapon_take, but never into the left hand (Halo 2 dual wields on
 * the swap button only). 1 taken, 0 refused. */
#if WPN_H2_KINDS
int weapon_take_walk(weapon_t *w, unsigned kind, int loaded, int reserve, float age);
#else
#define weapon_take_walk weapon_take
#endif
/* Remove the weapon in hand (units.c:7779 unit_drop_selected_weapon): the other becomes current. 1 = a fireable weapon to drop
 * with these values, 0 = its battery is spent, so it is deleted (units.c:7801), -1 = it is the only weapon: nothing happens. */
int weapon_drop_current(weapon_t *w, unsigned *kind, int *loaded, int *reserve, float *age);
int weapon_drop_last(weapon_t *w, unsigned *kind, int *loaded, int *reserve, float *age);   /* the ONLY weapon, for a same-kind fresher-battery swap (players.c :4321-4362) */
void weapon_refill(weapon_t *w);                                    /* every carried weapon full: god mode, debug */
unsigned weapon_give(weapon_t *w, unsigned kind, unsigned rounds);
unsigned weapon_give_raw(weapon_t *w, unsigned kind, unsigned loaded, unsigned reserved);   /* the starting profile only: rounds written raw, no cap (players.c:4648 create_weapon) */
unsigned weapon_add_ammo(weapon_t *w, unsigned kind, unsigned rounds);
unsigned weapon_ammo_room(const weapon_t *w, unsigned kind);
unsigned weapon_pickup_room(const weapon_t *w, unsigned kind);
int weapon_mag_capacity(const weapon_t *w);
float weapon_damage(const weapon_t *w);
float weapon_range(const weapon_t *w);
/* The directions of the shot just fired (WPN_EV_FIRE / FIRE2): trigger projectiles_per_shot of them, each the aim direction turned by a
 * random angle between the trigger's inner error and lerp(error_lo, error_hi, the trigger's error ramp) (weapons.c:2571-2613
 * trigger_create_projectiles, random_vector_in_cone). Zoomed with the "use error when unzoomed" flag (bit 10, the sniper) there is no
 * error. Returns how many were written (at most max). dir is unit length. */
int weapon_shot_directions(weapon_t *w, const float dir[3], int zoomed, float out[][3], int max);
int weapon_hitscan(const weapon_t *w);                   /* the last fired trigger's projectile counts as hitscan */
uint32_t weapon_fire_sound(const weapon_t *w);           /* of the last shot (trigger and firing effect) */
uint32_t weapon_empty_sound(const weapon_t *w);
uint32_t weapon_reload_sound(const weapon_t *w);
/* The first person animation sound of a state the animation graph attaches one to (first_person_weapons.c :1880-1889 plays the animation's `sound` reference at its `sound frame
 * index`, 0 in every plasma / needler / pistol tag, so on entering the state): the WFP_* slot of an FP_STATE_* (fp_weapon.h), -1 for a state with none here (the reloads play theirs
 * on WPN_EV_RELOAD: weapon_reload_sound), and the sound of that slot (WPN_NONE none). The plasma rifle's overheat hiss (`plasrifle_overheat`), the pistol's overheated exit and every
 * weapon's ready sounds. */
int weapon_fp_sound_slot(int fp_state);
uint32_t weapon_fp_state_sound(unsigned kind, int fp_state);
float weapon_heat(const weapon_t *w);
float weapon_battery(const weapon_t *w);                 /* 1 - age */
#ifndef DCE_SWORD_DRAIN_MP
#define DCE_SWORD_DRAIN_MP 1   /* 1: the multiplayer sword drains too (retail multiplayer: no) */
#endif
#if !(defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER) || (defined(DCE_SWORD_DRAIN_MP) && DCE_SWORD_DRAIN_MP)
#define WPN_SWORD_DRAINS 1     /* the energy sword spends battery on a hit */
#else
#define WPN_SWORD_DRAINS 0
#endif
#define WPN_SWORD_BATTERY_PER_HIT 0.1f   /* the sword's heat per body hit (function_101c80) */
#define WPN_SWORD_EMPTY_AGE 0.999f       /* float sums of the hit cost land a hair under 1 */
#if WPN_H2_KINDS
void weapon_sword_hit(weapon_t *w);   /* a blow landed on a body: one hit spent */
int weapon_sword_empty(const weapon_t *w);   /* 1: the sword in hand is spent */
#endif

#endif
