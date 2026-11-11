/* Vehicle weapons (CE fidelity G / V1, docs/archive/feature/WEAPON_AUDIT.md "Vehicle weapons", docs/archive/feature/VEHICLES.md "Vehicle weapons").
 *
 * Portable: no KOS, no PVR, no level state. The data is weapons.bin v6 (weapon.h: the vehicle weapon records WPN_TYPES.., wpn_mount_t).
 * OpenCE (<OpenCE checkout>/source) is authoritative:
 *   units/units.c :5570-5600 unit_update: the vehicle copies its gunner's desired_aiming_vector and trigger control (a seat with the gunner
 *     flag; a driver seat that also has it, Banshee / Ghost / Scorpion, drives AND guns); :5833-5880 the aiming update (aiming_velocity_maximum,
 *     aiming_acceleration_maximum, unit_euler_aiming_update :9699 inside the aiming screen bounds :11539, snap when both limits are 0 :5840);
 *     :7543 unit_clip_to_aiming_bounds; items/items.c :188 item_in_unit_inventory (a vehicle's weapon never belongs to a player: the vehicle has
 *     no player_index, so its reserve is never spent, items/weapons.c :1546, and its heat never passes the overheated threshold, :2784).
 *   items/weapons.c :1935 weapon_trigger_can_fire_again (30 / rate of fire ticks, the rate ramping with the trigger held), :2591 weapon_trigger_fire
 *     (rounds per shot, the must-be-chambered magazine flag :2640), :1524 weapon_magazine_finish_reload / :1713 start_reload (the timer is the first
 *     person reload animation: a vehicle weapon has none, so 0 ticks), :1564 weapon_magazine_start_chamber (chamber time), :3070 the heat /
 *     overheat cycle, :2373 trigger_create_projectiles (an invisible vehicle weapon fires from the VEHICLE's `primary trigger` / `secondary trigger`
 *     markers, :1885; one projectile set per marker when the trigger has `uses weapon origin`, else the first; a gunner's direction is the
 *     marker forward, use_aiming_vector FALSE).
 *   9c AIM_barrel, the shot direction (weapons.c:2477-2538): with a gunner, unit_adjust_projectile_ray keeps the marker's forward (use_aiming_vector FALSE, :2440-2445),
 *     so a player gunner fires along the POSED barrel; an AI gunner's direction is then replaced by ai/actor_combat.c:1093 actor_aim_projectile: the burst aim vector
 *     (projectiles.c:2081 projectile_aim: ballistic, :1878, for a projectile with the `AI must use ballistic aiming` flag and gravity, else linear, :2022, from the shot's
 *     origin to the burst target), pulled back to within 30 degrees (GRENADE_AIMING_ANGLE, :233) of the weapon vector (:402 actor_get_weapon_vector: the vehicle's
 *     clipped aiming vector, or its forward when `ai weapon cannot rotate`).
 * Dreamcast adaptations and what is not there (docs/archive/feature/WEAPON_AUDIT.md "Vehicle weapons"): without a posed barrel (no aiming screen clip, the model not posable, or no
 * trigger held so the level did not pose it) a player shot goes along the clipped aiming vector (screen) or the marker's bind pose forward (Banshee); the origin is
 * the marker on the node the aiming screen posed (9c AIM: vehweapon_frame_t.posed, filled by the level while a trigger is held) and the BIND POSE position otherwise;
 * the AI's ballistic aim lobs (the high arc) past the bombarding variant's `super ballistic range` (ai.bin version 4, #272: the Wraith pilot's 30 wu, actor_combat.c:1881-1886;
 * vehweapon_frame_t.lob), and is taken from the shot's origin, not from the gunner's estimated gun position (:2250-2275); the AI pilot of a fighter (the Banshee)
 * goes through actor_aim_projectile too since 9c BANSHEE_AIM (the weapon vector is the hull's forward: `ai weapon cannot rotate`); a player gunner's shot goes through
 * player_aim_projectile (aim_line.h, vehweapon_frame_t.player: toward the point under the reticle, within the weapon's deviation cone; the level's camera trace runs only when a
 * round fires, once a frame at most); the projectile does not inherit the
 * vehicle's velocity (unit_adjust_projectile_ray :5007); the state is not checkpointed (a revert gives a fresh, loaded weapon).
 */
#ifndef HALO_VEHWEAPON_H
#define HALO_VEHWEAPON_H

#include <stdint.h>
#include "weapon.h"

#define VEHWEAPON_TRIGGERS 2
#define VEHWEAPON_MAX_SHOTS (2 * WPN_MOUNT_MARKERS * 4)   /* both triggers, every marker, up to 4 projectiles per shot */

enum { VEHWEAPON_MAG_NONE = 0, VEHWEAPON_MAG_IDLE = 1, VEHWEAPON_MAG_CHAMBERING = 2 };

typedef struct {
    uint32_t serial;                       /* vehicle_t.serial the state belongs to, 0 none (a new vehicle in the slot resets it) */
    uint16_t kind;                         /* weapon record (WPN_TYPES..), 0xFFFF none */
    uint8_t mag_state, mag_timer;          /* VEHWEAPON_MAG_*, ticks left of the chamber */
    int16_t rounds;                        /* magazine 0 rounds loaded */
    uint8_t idle[VEHWEAPON_TRIGGERS];      /* trigger idle ticks since its last shot (weapon_trigger_can_fire_again), capped */
    float aim[3];                          /* unit.aiming_vector, world, unit length */
    float aim_vel[2];                      /* yaw / pitch angular velocity, rad per tick (the acceleration plan of unit_euler_aiming_update) */
    float rate[VEHWEAPON_TRIGGERS];        /* trigger rate_of_fire 0..1 */
    float error[VEHWEAPON_TRIGGERS];       /* trigger error 0..1 */
    float heat;
    uint8_t overheated, held_last, pad[2];
    uint32_t seed;
} vehweapon_t;

typedef struct {
    float origin[3], dir[3];
    uint16_t projectile_def;               /* wpn_projectile_def_t index, WPN_NO_PROJECTILE none */
    uint8_t trigger, hitscan;
    uint32_t fire_sound;                   /* the trigger's first firing effect's sound (one per trigger pull, the first shot carries it), WPN_NONE */
} vehweapon_shot_t;

/* The model frame of the vehicle this tick: model origin and the row major model -> world rotation (columns forward, left, up), vehicle_pose_t.
 * 9c AIM: posed_ok[t] = the trigger's markers ride a node the aiming screen moved; posed[t] is that node's posed-over-bind transform in the model frame (row major 3x4:
 * the skin matrix of level.c pose_vehicle), applied to the markers' bind positions so the shot leaves the turned barrel (objects.c object_get_marker_by_name reads the
 * posed node). Zero (as an initializer that names only origin and r leaves it): the bind pose markers, as before. */
/* aim_line.h (player_aim_projectile, game/aim_assist.c:550-654) for a player gunner: each round leaves its marker toward `point` (the camera ray's trace point), bent toward
 * `target` by `level` (has_target), pinned within `deviation` radians of the barrel's own direction. resolve fills them (1) or says the weapon has no aim assist (0: the barrel's
 * direction, aim_assist.c:571); vehweapon_tick calls it on the first round that fires (asked), so a held trigger that cannot fire (cooldown, chamber, overheat) costs no trace. */
typedef struct vehweapon_player_aim {
    int (*resolve)(struct vehweapon_player_aim *a);
    const void *user;
    uint8_t asked, ok, has_target, pad;
    float point[3], target[3], level, deviation;
} vehweapon_player_aim_t;

typedef struct {
    float origin[3], r[9];
    uint8_t posed_ok[2], ai, lob;          /* lob (#272): the AI's burst is superballistic (projectile_aim's high arc), was a pad */
    float posed[2][12];
    /* 9c AIM_barrel: ai = an AI gunner pulls the trigger: the shot goes at ai_target (its burst target) by actor_aim_projectile (above); gravity_scale = the level's gravity
     * (vehicle_gravity_scale, FIREFIGHT TERMINUS; 0 reads as 1) for the ballistic solution */
    float ai_target[3], gravity_scale;
    vehweapon_player_aim_t *player;          /* a player guns (f->ai 0): his rounds go through player_aim_projectile (above); NULL: the barrel's direction */
} vehweapon_frame_t;

/* A fresh weapon (weapon_new): loaded magazine, aim along forward. kind WPN_TYPES.. (weapon_def_any), anything else: no weapon. */
void vehweapon_reset(vehweapon_t *w, uint32_t serial, unsigned kind, const float forward[3]);
/* One 30 Hz tick of the vehicle's aiming toward `desired` (world, any length; NULL: hold). */
void vehweapon_aim(vehweapon_t *w, const wpn_mount_t *m, const vehweapon_frame_t *f, const float desired[3]);
/* The aim clipped to the aiming screen bounds (unit_clip_to_aiming_bounds; a mount without a screen: unchanged), world. */
void vehweapon_clip(const wpn_mount_t *m, const vehweapon_frame_t *f, const float in[3], float out[3]);
/* One 30 Hz tick of the triggers: held bit t = trigger t is down. error_override >= 0 replaces the trigger's own error (an AI gunner's burst error,
 * actor_aim_projectile). Writes the shots of this tick, returns their count. */
int vehweapon_tick(vehweapon_t *w, const wpn_mount_t *m, const vehweapon_frame_t *f, unsigned held, float error_override,
                   vehweapon_shot_t *out, int max);
/* Where the weapon fires from now (the first primary marker, world), and the direction it points (the clipped aim, or the marker forward). */
void vehweapon_muzzle(const vehweapon_t *w, const wpn_mount_t *m, const vehweapon_frame_t *f, float origin[3], float dir[3]);
/* 9c AIM_barrel: items/projectiles.c:2081 projectile_aim for trigger `trigger` of weapon `kind`, `lob` (#272: the high arc, :1939-1992 (lob sign :1987)), no velocity override: the unit launch direction from origin
 * that reaches target (ballistic, :1878-1999, when the projectile has the ballistic aim flag and gravity; else the straight line, :2022). Returns 1 when a ballistic or
 * linear solution exists, 0 when the target is out of the projectile's reach (the direction is then the one of the farthest reach, as OpenCE's t_max / v_min). */
int vehweapon_projectile_aim(unsigned kind, int trigger, const float origin[3], const float target[3], float gravity_scale, int lob, float out[3]);
/* Seconds-free helpers for the tests: yaw / pitch of a world vector in the vehicle frame (euler_angles2d_from_vector3d). */
void vehweapon_local_angles(const vehweapon_frame_t *f, const float v[3], float *yaw, float *pitch);

#endif
