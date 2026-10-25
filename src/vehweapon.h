/* Vehicle weapons (CE fidelity G / V1, docs/WEAPON_AUDIT.md "Vehicle weapons", docs/VEHICLES.md "Vehicle weapons").
 *
 * Portable: no KOS, no PVR, no level state. The data is weapons.bin v6 (weapon.h: the vehicle weapon records WPN_TYPES.., wpn_mount_t).
 * OpenCE (D:/Workspace-Claude/game-decomps/xbox/OpenCE/source) is authoritative:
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
 * Dreamcast adaptations and what is not there (docs/WEAPON_AUDIT.md "Vehicle weapons"): the shot direction is the clipped aiming vector where the weapon class has
 * an aiming screen (what the posed barrel's marker forward points along) and the marker's bind pose forward where it has none (Banshee); the origin is the marker on
 * the node the aiming screen posed (9c AIM: vehweapon_frame_t.posed, filled by the level while a trigger is held) and the BIND POSE position otherwise; no player autoaim (player_aim_projectile); the projectile does not inherit the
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
typedef struct { float origin[3], r[9]; uint8_t posed_ok[2], pad[2]; float posed[2][12]; } vehweapon_frame_t;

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
/* Seconds-free helpers for the tests: yaw / pitch of a world vector in the vehicle frame (euler_angles2d_from_vector3d). */
void vehweapon_local_angles(const vehweapon_frame_t *f, const float v[3], float *yaw, float *pitch);

#endif
