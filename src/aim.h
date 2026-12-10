/* OpenCE aim assist, look curve and zoom (portable, no KOS).
 *
 * <OpenCE checkout>/source/
 *   game/aim_assist.c   compute_attenuation :142, unit_get_aim_assist_parameters :170, compare_targets :205,
 *                       object_compute_autoaim_target :274, aim_assist_compute_target :330, aim_assist :500,
 *                       player_aim_projectile :542, local_player_aim_assist :640
 *   game/player_control.c  evaluate_piecewise_linear_function :567, look code :1131-1361, zoom :747
 *   items/weapons.c     weapon_rotate_zoom_level :1200, weapon_get_zoom_magnification :1218, weapon_get_field_of_view :1241
 * Departures (docs/archive/feature/HUD.md): actors are capsules (gameplay.h) with the biped tag's autoaim width, not pelvis/head nodes; the line of sight
 * tests the world only;
 * the DC pad has no analog pitch, aim_pitch_input() synthesizes the analog value OpenCE's look function expects.
 */
#ifndef HALO_AIM_H
#define HALO_AIM_H

#include <stdint.h>
#include "gameplay.h"

#define AIM_LOOK_POINTS 16

/* weapon tag (weap): the aim assist parameters and zoom range, as authored */
typedef struct {
    float autoaim_angle, autoaim_distance, magnetism_angle, magnetism_distance, deviation_angle;   /* radians, world units */
    int zoom_levels;
    float zoom_min, zoom_max;
    int only_zoomed;                /* weapon flag aim_assists_only_when_zoomed */
} aim_weapon_t;

/* matg player control */
typedef struct {
    float magnetism_friction, magnetism_adhesion, inconsequential_scale;
    float look_acceleration_time, look_acceleration_scale, look_peg_threshold;
    float pitch_rate, yaw_rate;   /* degrees per second at full input */
    float autolevel_scale; int autolevel_ticks;   /* look autolevelling scale, minimum ticks before it engages */
    int look_count;
    float look[AIM_LOOK_POINTS];
} aim_control_t;

/* unit_get_aim_assist_parameters output, already scaled by the zoom magnification */
typedef struct { float autoaim_angle, autoaim_distance, magnetism_angle, magnetism_distance, deviation_angle; } aim_params_t;

typedef struct {
    int actor;                      /* gameplay actor slot */
    float autoaim, magnetism;       /* levels 0..1 (autoaim 1.0: target lock reticle) */
    float position[3];              /* autoaim point on the body */
    float actor_pos[3];             /* the actor's own position: magnetism takes its velocity from this, not from position */
    float vector[3];                /* eye to position */
    float distance, angle;
} aim_target_t;

/* Tracks the locked actor's position between frames to give magnetism its angular velocity (object_get_velocities in OpenCE);
 * target holds the actor position. Velocity is divided by the frame's ticks (dt * 30). A frame in which the eye or the actor moved
 * more than 0.25 wu per tick is a jump (teleport, stall): it counts as first sight, so the view gets no one-frame kick. */
typedef struct { int actor; float target[3], eye[3]; int valid; } aim_tracker_t;

/* tags.pak blobs (OpenCE struct bytes, rebased): weap and matg. Return 0 when the blob is too small. */
int aim_weapon_from_tag(const uint8_t *blob, uint32_t size, aim_weapon_t *out);
int aim_control_from_tag(const uint8_t *blob, uint32_t size, aim_control_t *out);

float aim_zoom_magnification(const aim_weapon_t *w, int zoom_level);
/* weapon_rotate_zoom_level: NONE (-1) -> 0 -> .. -> NONE; unchanged while reloading */
int aim_zoom_rotate(const aim_weapon_t *w, int zoom_level, int reloading);
/* weapon_get_field_of_view: field_of_view / magnification, kept inside (pi/100, pi - pi/100) */
float aim_field_of_view(const aim_weapon_t *w, float field_of_view, int zoom_level);
/* 0: the weapon gives no aim assist at this zoom */
int aim_parameters(const aim_weapon_t *w, int zoom_level, aim_params_t *out);

float aim_attenuation(float variable, float maximum);
float aim_composite_attenuation(float distance, float maximum_distance, float angle, float maximum_angle);

/* aim_assist: best enemy in the cones with a clear line from the eye (world->trace). dir must be unit length.
 * aim_find_c also applies the matg inconsequential-target scale to the magnetism of actors flagged GP_AIM_INCONSEQUENTIAL
 * (aim_assist.c:362) and orders by the scaled level, as OpenCE does; c may be NULL (scale 1). aim_find is aim_find_c with c NULL.
 * Actors flagged GP_AIM_IGNORED are never targets. */
int aim_find_c(const gameplay_t *g, const aim_control_t *c, const aim_params_t *p, const float eye[3], const float dir[3],
               const gameplay_world_t *world, aim_target_t *out);
int aim_find(const gameplay_t *g, const aim_params_t *p, const float eye[3], const float dir[3], const gameplay_world_t *world,
             aim_target_t *out);
/* player_aim_projectile: aim direction bent toward the target by its autoaim level, pinned to the deviation cone around dir.
 * collision_point: where the camera ray ends (128 world units, or the first world hit). target may be NULL. */
void aim_projectile(const aim_params_t *p, const aim_target_t *target, const float origin[3], const float dir[3],
                    const float collision_point[3], float out[3]);

/* A numeric display's digit (rasterizer_xbox_transparent_geometry.c:2459, chicago numeric: a weapon's ammo, the compass), the index of
 * the bitmap to show. counter = clamp(floor(limit * value + 0.5), 0, limit), divided by frames (the bitmaps of the base bitmap tag)
 * once per digit position, bitmap = counter % frames. value 0..1. Lives here because it is portable and host tested; level.c's
 * numeric_entry calls it. frames <= 0 gives 0. */
int numeric_counter(int limit, float value, int digit, int frames);

/* evaluate_piecewise_linear_function over the matg look function, input -1..1 */
float aim_look_function(const aim_control_t *c, float input);
/* Look rate, radians per tick (30 Hz), for one axis: look function, rate, yaw acceleration. input -1..1. accel_time is the
 * running time the axis has been pegged; updated for yaw (axis 0) only, as OpenCE accelerates only yaw. */
float aim_look_rate(const aim_control_t *c, int axis, float input, float *accel_time, float dt);
/* #266 the look input's two OpenCE steps (yaw, pitch; -1..1). stick: both look axes come from one stick, so its round gate is stretched to the square first
 * (input_abstraction.c:543-554: x 1 / max(|sin a|, |cos a|), then PIN); then for any source, both axes past 0.1 scale the pair so the larger reads 1 (player_control.c:1147-1172,
 * look_scale, then PIN). A pure left / right or up / down push is unchanged; a full diagonal reads (1, 1) as on CE.
 * k blends the result with the input untouched (#266 b3, hardware boot: "diagonal ... like double speed. I am sure there is a sweetspot"): 0 = the port before #266,
 * 1 = OpenCE's two steps in full; Halo: DCE DEPARTURE at AIM_LOOK_DIAG_K (tracker F-LOOK-SQUARE). A pure push is unchanged at any k. */
#define AIM_LOOK_DIAG_K 0.5f   /* the shipped blend; a PARITYTEST image's DEBUG > TOOLS LOOK DIAGONAL row steps it 0 / 25 / 50 / 75 / 100 % (this session only) */
#define AIM_LOOK_DIAG_STEP 0.25f
void aim_look_square(float look[2], int stick, float k);
/* The DC pad's D-pad pitch as the analog input the look function expects: 0.3 at first, full after half a second held. */
float aim_pitch_input(float held_seconds);
/* Magnetism (player_control.c:1310): friction on the player's own look, adhesion toward the target's angular motion.
 * look_delta: yaw, pitch rad/tick. Returns the new look_delta. */
void aim_magnetism(const aim_control_t *c, aim_tracker_t *t, const aim_target_t *target, const float eye[3], float look_delta[2], float dt);
void aim_tracker_reset(aim_tracker_t *t);
/* Autocenter (player_control.c:778, 2067): while walking forward without pitch input or magnetism for a few ticks the view
 * eases back to level, faster the faster the player moves. held: running tick count, kept by the caller. speed: world units
 * per tick. Returns the new pitch. */
float aim_autolevel(const aim_control_t *c, float *held, float pitch, float forward, int pitch_input, float magnetism, float speed, float dt);

#endif
