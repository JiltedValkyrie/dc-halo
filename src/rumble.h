/* OpenCE player_rumble.c impulse timing adapted to one Dreamcast Jump Pack motor. */
#ifndef HALO_RUMBLE_H
#define HALO_RUMBLE_H

#include <stdint.h>

void rumble_init(void);
void rumble_set_strength(int percent);   /* SETTINGS > RUMBLE STRENGTH: 0 (OFF) to 150, applied to everything sent to the pack */
void rumble_impulse(float low_scale, float low_duration, short low_transition,
                    float high_scale, float high_duration, short high_transition);
/* Source is an actor-variant tag index, or GP_DAMAGE_SOURCE_FRAG_GRENADE. */
void rumble_player_damage(uint32_t source, float effect_scale);

/* A damage effect's camera shake (OpenCE damage_effect_definitions.h camera_shake_definition):
   seconds, world units, radians; the functions are OpenCE transition and periodic numbers. */
typedef struct {
    float seconds;
    float translation;
    float rotation;
    float period;            /* the wobble's period, seconds */
    float weight;            /* the wobble's share of the shake, 0 none */
    float zero_scale;
    uint8_t falloff;
    uint8_t periodic;
} rumble_shake_t;

/* A damage effect's camera fields, read from its jpt! tag with its rumble
   (camera_impulse_definition and the shake). Seconds, radians, world units. */
typedef struct {
    float impulse_seconds;
    float impulse_rotation;
    float impulse_translation;
    float jitter_lower;
    float jitter_upper;
    float impulse_zero_scale;
    float permanent_angle;
    float permanent_zero_scale;
    rumble_shake_t shake;
    uint8_t impulse_transition;
    uint8_t said;            /* the game's own flag: this tag's camera row was printed this load */
} rumble_camera_t;

/* The camera fields of the damage effect a hit from `source` plays (the tag
   rumble_player_damage finds); NULL when it has none. */
rumble_camera_t *rumble_damage_camera(uint32_t source);
/* The same for a damage effect named by its jpt! tag (a shock wave); NULL when it has none. */
rumble_camera_t *rumble_tag_camera(uint32_t tag);
/* The rumble of a damage effect named by its jpt! tag, at this effect scale (a shock wave). */
void rumble_tag_damage(uint32_t tag, float effect_scale);
#if DCE_MULTIPLAYER
extern uint32_t rumble_mp_hit_tag;   /* #211 B probe: the last rumble_player_damage's damage tag (GP_INVALID_ID: none found) */
extern uint8_t rumble_mp_hit_sent;   /* ... and 1 when its impulse went to the pack */
#endif
#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
void rumble_mp_weapons(void);   /* #211 B: a match load, after rumble_init and weapons.bin: each weapon kind's projectile -> damage tag */
void rumble_fire_rows_reset(void);   /* #572: a match start, the RUMBLE FIRE row again once a kind */
#endif
/* A Halo 2 damage effect's rumble (weapon_h2_rumble_row), multiplayer only: a shot that hit
 * the player, or a blast in reach. effect_scale (0..1) scales an OpenCE row only. */
void rumble_h2_hit(unsigned row, float effect_scale);
void rumble_h2_blast(unsigned row, float effect_scale);
/* Gunfire kicks (rumble_fire.h): the player's weapon (a WPN_ kind) fired, secondary = the charged plasma pistol shot; a vehicle gun the player works fired (vehicle_type, trigger).
 * Halo 2's short envelopes, campaign and FIREFIGHT (Halo: DCE DEPARTURE, user-approved 2026-10-25); OpenCE's own trigger effects stay tabled in rumble_fire.h. */
void rumble_fire_weapon(unsigned wpn_kind, int secondary);
void rumble_fire_vehicle(int vehicle_type, int trigger);
/* HEARTBEAT (F-RUMBLE-HEARTBEAT, SETTINGS > CONTROLS): the Jump Pack beats while the player's shield is down. rumble_heartbeat(shield) is called by the game every frame the HUD
 * runs: shield 0..1 while the HUD's shield-low alarm holds (hud_unit.c :454-489, shield < 25 %) and until the shield is full again, -1 when it is off, dead or hidden; no call for
 * 0.3 s ends the beat. Local feel only: the motor, nothing shared. rumble_set_heartbeat: the menu option, 1 ON (default). */
void rumble_heartbeat(float shield);
void rumble_set_heartbeat(int on);
void rumble_scripted_values(float low_motor, float high_motor);
/* OpenCE rumble_player_continuous (player_rumble.c): both motors held at these levels, added to
 * the impulses every update until set again (0 0 stops it). */
void rumble_continuous(float low_motor, float high_motor);
void rumble_scripted_start(float maximum_intensity, float attack_time);
void rumble_scripted_stop(float duration);
float rumble_scripted_scale(void);   /* the ramped 0..1 intensity of the scripted player effect: scales the rumble and the camera shake alike */
void rumble_update(float dt);
void rumble_pause(int on);   /* the game pauses (1) / resumes (0): silent while paused, the scripted effect survives; rumble_clear ends everything */
void rumble_clear(void);
void rumble_shutdown(void);

#endif
