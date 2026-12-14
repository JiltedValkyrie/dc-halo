/* First-person weapon animation as the engine does it (OpenCE interface/first_person_weapons.c): a state animation (ready, idle,
 * posing, fire, reload) that returns to idle, plus overlays on top: the moving animation, the strafe / turning sway springs and the
 * firing push back, cross-faded when the state changes.  Runs at the game's 30 Hz tick; the pose is built every frame. */
#ifndef HALO_FP_WEAPON_H
#define HALO_FP_WEAPON_H

#include "anim.h"

enum { FP_STATE_IDLE, FP_STATE_POSING, FP_STATE_FIRE, FP_STATE_RELOAD_EMPTY, FP_STATE_RELOAD_FULL, FP_STATE_READY,
       FP_STATE_SECONDARY_FIRE, FP_STATE_OVERHEATING, FP_STATE_OVERHEATING_AGAIN, FP_STATE_OVERHEATED, FP_STATE_OVERHEATED_EXIT,
       FP_STATE_SHOTGUN_ENTER, FP_STATE_SHOTGUN_EXIT_EMPTY, FP_STATE_SHOTGUN_EXIT_FULL, FP_STATE_MELEE, FP_STATE_THROW_GRENADE,
       FP_STATE_CHARGED,   /* first_person_weapons.c _first_person_weapon_state_charged: the overcharged animation (slot 12), held on its last frame while the trigger stays charged */
       FP_STATE_LUNGE_DASH,
       FP_STATE_LUNGE_STRIKE };
enum { FP_MSG_READY, FP_MSG_FIRE, FP_MSG_RELOAD_EMPTY, FP_MSG_RELOAD_FULL, FP_MSG_FIRE2, FP_MSG_OVERHEATING, FP_MSG_SHOTGUN_ENTER,
       FP_MSG_SHOTGUN_EXIT_EMPTY, FP_MSG_SHOTGUN_EXIT_FULL, FP_MSG_MELEE, FP_MSG_THROW_GRENADE, FP_MSG_CHARGED,
       FP_MSG_LUNGE_DASH,
       FP_MSG_LUNGE_STRIKE };

typedef struct {
    const anim_set_t *set;
    int state;
    int anim, frame;                 /* state animation and its frame (ticks) */
    float position[2], position_v[2], turning[2], turning_v[2], push_back, push_back_v;
    int moving_anim;                 /* -1 when not moving */
    int moving_frame;
    anim_orient_t current[ANIM_MAX_NODES];    /* the last pose built, source of the cross-fade */
    anim_orient_t original[ANIM_MAX_NODES];
    int interp_count, interp_index;
    int ticks_idle, ticks_until_pose;
    float last_yaw, last_pitch, tick_accum;
    int have_last, moving_prev;
    int jitter_anim;                 /* the overcharged jitter overlay (slot 15) while CHARGED, else -1 (first_person_weapons.c:1960-2000) */
    float jitter_frame, overcharged; /* its frame; weapon.overcharged 0..1 (fp_set_overcharged) */
    int overheated;                  /* the weapon is overheated: OVERHEATING ends in OVERHEATED, which leaves through OVERHEATED_EXIT */
    uint32_t rng;
} fp_weapon_t;

void fp_init(fp_weapon_t *fp, const anim_set_t *set);
void fp_message(fp_weapon_t *fp, int message);
/* The weapon's overheated flag, every frame (first_person_weapons.c :946, :1015): a ready weapon that is overheated plays
 * overheating-again, and the overheated loop ends with the exit animation when it cools. */
void fp_set_overheated(fp_weapon_t *fp, int overheated);
/* weapon.weapon.overcharged, every frame (weapons.c:3411: 1 - the held charge's timer / charged_time): scales and advances the jitter overlay while the state is CHARGED. */
void fp_set_overcharged(fp_weapon_t *fp, float overcharged);
/* The charge ended without a fire (a misfire, a dry release, a reload that took the trigger): OpenCE plays the misfire state (first_person_weapons.c:1749); the port leaves CHARGED for idle so the held frame and the jitter do not stay. */
void fp_release_charge(fp_weapon_t *fp);
/* throttle: forward / left in -1..1; yaw, pitch in radians. */
void fp_update(fp_weapon_t *fp, float dt, float throttle_forward, float throttle_left, int airborne, float yaw, float pitch);
/* The graph matrices for this frame (root: where the camera is). rounds_loaded drives the ammunition overlay. */
void fp_build(fp_weapon_t *fp, int rounds_loaded, const anim_mat_t *root, anim_mat_t world[]);

#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
/* #530 dual wield. The graphs of every Halo 2 gun share the Chief's 37 arm nodes, then the gun's own: node 37 is the gun, hung from the right hand (node 6); the left hand is node 5. fp_build_dual builds
 * the right gun as fp_build does into world_right, the left gun (its own state, the gun node mirrored onto the left hand) into world_left, and in world_arms the arms the two states drive together: the left arm from
 * the left gun's state, the rest from the right gun's. Returns 0 (only world_right built) when the graphs are not that rig. */
#define FP_ARM_NODES 37
#define FP_DUAL_GUN_NODE 37
#define FP_RIGHT_HAND_NODE 6
#define FP_LEFT_HAND_NODE 5
int fp_build_dual(fp_weapon_t *right, int rounds_right, fp_weapon_t *left, int rounds_left, const anim_mat_t *root,
                  anim_mat_t world_right[], anim_mat_t world_left[], anim_mat_t world_arms[]);
#endif

/* OpenCE accelerate_to_position (math/real_math.c): a velocity limited spring toward a target. */
int fp_accelerate(float *position, float *velocity, float target, float max_velocity, float acceleration, float min_position, float max_position);

#endif
