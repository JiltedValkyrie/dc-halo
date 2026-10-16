/* Player weapon inventory, triggers, reload, heat and BSP impacts, driven by weapons.bin (tools/assets/export_weapons.py: the
 * a10 weapon tags flattened). Pointer-free state may be copied for pause/checkpoints. Actor damage belongs to gameplay.c.
 * OpenCE: items/weapons.c weapon_update :3016, weapon_trigger_begin_firing :2864, weapon_trigger_fire :2591,
 * weapon_trigger_can_fire_again :1935, weapon_magazine_start_reload :1713. */
#ifndef WEAPON_H
#define WEAPON_H

#include <stdint.h>

#define WPN_MAG 12        /* a new campaign's pistol: one magazine ... */
#define WPN_RESERVE 48    /* ... and four more (weapons.c:845 weapon_new: rounds total initial 60) */
#define WPN_IMPACTS 8
#define WPN_IMPACT_LIFE 0.35f
#define WPN_NONE 0xFFFFFFFFu
#define WPN_NO_RANGE 1000.0f   /* projectile maximum range 0: no limit */

enum { WPN_EV_FIRE = 1, WPN_EV_DRY = 2, WPN_EV_RELOAD = 4, WPN_EV_HIT = 8,
       WPN_EV_MISFIRE = 16, WPN_EV_OVERHEAT = 32, WPN_EV_CHARGED = 64, WPN_EV_FIRE2 = 128 };
/* Record order of weapons.bin. */
enum { WPN_PISTOL, WPN_RIFLE, WPN_PLASMA_PISTOL, WPN_PLASMA_RIFLE, WPN_TYPES };
/* First person animation slots kept per weapon (items/weapons.h: 7, 8, 9, 10, 12, 21, 22, 26). */
enum { WFP_RELOAD_EMPTY, WFP_RELOAD_FULL, WFP_OVERHEATED, WFP_READY, WFP_OVERCHARGED,
       WFP_OVERHEATING, WFP_OVERHEATING_AGAIN, WFP_OVERHEATED_EXIT, WFP_COUNT };
enum { WPN_ITEM_HEALTH, WPN_ITEM_SHIELD, WPN_ITEM_GRENADE, WPN_ITEM_WEAPON, WPN_ITEM_AMMO, WPN_ITEM_POWERUP };
enum { WPN_TRIGGER_IDLE, WPN_TRIGGER_CHARGING, WPN_TRIGGER_CHARGED, WPN_TRIGGER_LOCKED };
#define WPN_FLAG_CANNOT_FIRE_AT_MAXIMUM_AGE (1u << 11)   /* weapon flags */
#define WPN_TRIGGER_RANDOM_EFFECTS (1u << 1)              /* trigger flags (weapon_definitions.h:49) */
#define WPN_TRIGGER_PARTIAL_AMMUNITION (1u << 2)
#define WPN_TRIGGER_LATCHED (1u << 3)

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
    uint32_t projectile, damage;
    float velocity_initial, velocity_final, gravity_scale, guided_angular_velocity, maximum_range;
    uint32_t projectile_flags;
    float damage_min, damage_lo, damage_hi;
    uint8_t hitscan, pad[3];
    wpn_effect_t effects[2];
} wpn_trigger_def_t;

typedef struct {
    uint32_t equipment, projectile; uint8_t grenade_type, timer_starts; uint16_t projectile_flags;
    float arming_time, timer_lo, timer_hi, gravity_scale;
    uint32_t detonation_effect, attached_damage, explosion_damage;
    float radius_lo, radius_hi, damage_min, damage_lo, damage_hi;
    uint32_t explosion_sound;
} wpn_grenade_def_t;

typedef struct {
    uint32_t variant_tag, major_tag, unit_tag, weapon_tag, grenade_type, grenade_equipment;
    uint16_t grenade_min, grenade_max;
    float dont_drop_grenades, drop_loaded_lo, drop_loaded_hi;
    uint16_t drop_ammo_lo, drop_ammo_hi;
    float body_vitality, shield_vitality;
    uint32_t dialogue_count, dialogue[6];   /* released maps use at most 6 (unit_dialogue.c:1124) */
    char weapon_label[32], hand_marker[32];
} wpn_variant_t;

typedef struct {
    uint32_t model_tag, object_tag;
    uint8_t kind, weapon_kind, grenade_type, powerup;
    uint16_t amount, message;   /* message: hud item message string (ammo: the weapon's + 1, hud.c:757) */
} wpn_item_t;

typedef struct { float pos[3], normal[3], age; } wpn_impact;
typedef struct { int mag, reserve, owned, overheated; float heat, age; } weapon_slot_t;

typedef struct {
    int mag, reserve;
    float cooldown, reload_t, kick, flash;   /* kick/flash: 1 right after a shot, decays to 0 */
    wpn_impact impacts[WPN_IMPACTS];
    int next_impact;
    unsigned kind;
    weapon_slot_t slots[WPN_TYPES]; /* Inactive inventory; the active weapon's mag/reserve/heat/age below are authoritative. */
    float heat, age;                /* weapons.c:2591: heat per round, battery used per round (player only) */
    float rate_of_fire, error;      /* trigger 0 ramps 0..1 (weapons.c:3425) */
    float charge_t, recoil_t, reload_total;
    uint32_t seed;                  /* misfire / damage rolls: deterministic, copied with checkpoints */
    uint8_t trigger_state, overheated, effect_index, last_effect;
    uint8_t last_trigger, pad[3];
} weapon_t;

/* weapons.bin. Until one loads, a built-in a10 pistol and assault rifle stand in (the host tests, a missing file). */
int weapon_defs_load(const void *data, uint32_t size);   /* 0, or -1 when the blob is malformed (the previous table stays) */
int weapon_defs_load_file(const char *path);
int weapon_defs_loaded(void);
void weapon_defs_reset(void);   /* a map change: back to the built-in table until the new map's weapons.bin loads */
const wpn_def_t *weapon_def(unsigned kind);                          /* never NULL for kind < WPN_TYPES */
const wpn_trigger_def_t *weapon_trigger(unsigned kind, unsigned trigger);   /* NULL when absent */
const wpn_grenade_def_t *weapon_grenade(unsigned type);              /* NULL when absent */
const wpn_variant_t *weapon_variant(uint32_t actor_variant_tag);     /* NULL when absent */
const wpn_item_t *weapon_item(uint32_t model_tag);                   /* NULL when absent */
int weapon_kind_for_tag(uint32_t weapon_tag);                        /* -1 when absent */

void weapon_init(weapon_t *w);
/* Advance one frame. eye/dir: where the player looks (dir unit length). Returns WPN_EV_* bits. */
int weapon_update(weapon_t *w, float dt, int fire_held, int reload_pressed, const float eye[3], const float dir[3]);
/* 0..1 how far the gun is lowered (reloading). */
float weapon_lowered(const weapon_t *w);
int weapon_select(weapon_t *w, unsigned kind);
int weapon_switch(weapon_t *w);
unsigned weapon_give(weapon_t *w, unsigned kind, unsigned rounds);
unsigned weapon_add_ammo(weapon_t *w, unsigned kind, unsigned rounds);
unsigned weapon_ammo_room(const weapon_t *w, unsigned kind);
unsigned weapon_pickup_room(const weapon_t *w, unsigned kind);
int weapon_mag_capacity(const weapon_t *w);
float weapon_damage(const weapon_t *w);
float weapon_range(const weapon_t *w);
int weapon_hitscan(const weapon_t *w);                   /* the last fired trigger's projectile counts as hitscan */
uint32_t weapon_fire_sound(const weapon_t *w);           /* of the last shot (trigger and firing effect) */
uint32_t weapon_empty_sound(const weapon_t *w);
uint32_t weapon_reload_sound(const weapon_t *w);
float weapon_heat(const weapon_t *w);
float weapon_battery(const weapon_t *w);                 /* 1 - age */

#endif
