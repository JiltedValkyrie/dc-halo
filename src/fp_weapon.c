#include <math.h>
#include <sh4zam/shz_sh4zam.h>
#include <string.h>
#include "fp_weapon.h"
#include "dce_mem.h"

#define TICK (1.0f / 30.0f)
#define PUSH_BACK_VELOCITY 0.05f   /* FIRST_PERSON_WEAPON_FIRING_PUSH_BACK_VELOCITY */
#define OVERLAY_FRAMES 9           /* NUMBER_OF_FIRST_PERSON_WEAPON_OVERLAY_FRAMES */
/* player_information first_person_idle_time_lower/upper_bound and idle_skip_fraction: the values are in the scenario's globals, these
 * stand in for them (a pose every 8 to 16 seconds of standing still, one in five skipped) */
#define IDLE_POSE_MIN 8.0f
#define IDLE_POSE_MAX 16.0f
#define IDLE_POSE_SKIP 0.2f

static float frand(fp_weapon_t *fp) {
    fp->rng = fp->rng * 1664525u + 1013904223u;
    return (fp->rng >> 8) * (1.0f / 16777216.0f);
}

int fp_accelerate(float *position, float *velocity, float target, float max_velocity, float acceleration, float min_position, float max_position) {
    float delta = target - *position, v = *velocity;
    float limit = shz_fminf(max_velocity, acceleration);
    if (shz_fabsf(delta - v) <= limit) {
        *velocity = 0.0f;
        *position = shz_clampf(target, min_position, max_position);
        return 1;
    }
    float braking = (max_velocity + max_velocity) * shz_fabsf(delta);
    float speed = braking >= acceleration * acceleration ? acceleration : shz_sqrtf(braking);
    speed = shz_copysignf(speed, delta);
    float step = speed - v;
    step = shz_clampf(step, -max_velocity, max_velocity);
    v += step;
    float p = step * 0.5f + v + *position;
    *velocity = v;
    *position = shz_clampf(p, min_position, max_position);
    return 0;
}

static void start_interpolation(fp_weapon_t *fp, int frames) {
    dce_memcpy(fp->original, fp->current, sizeof(anim_orient_t) * fp->set->node_count);
    if (frames >= fp->interp_count - fp->interp_index) {
        fp->interp_index = 0;
        fp->interp_count = frames;
    }
}

static int state_slot(int state) {
    switch (state) {
        case FP_STATE_IDLE: return ANIM_SLOT_IDLE;
        case FP_STATE_POSING: return ANIM_SLOT_POSING;
        case FP_STATE_FIRE: return ANIM_SLOT_PRIMARY_FIRE;
        case FP_STATE_RELOAD_EMPTY: return ANIM_SLOT_RELOAD_EMPTY;
        case FP_STATE_RELOAD_FULL: return ANIM_SLOT_RELOAD_FULL;
        case FP_STATE_SECONDARY_FIRE: return ANIM_SLOT_SECONDARY_FIRE;
        case FP_STATE_OVERHEATING: return ANIM_SLOT_OVERHEATING;
        case FP_STATE_OVERHEATING_AGAIN: return ANIM_SLOT_OVERHEATING_AGAIN;
        case FP_STATE_OVERHEATED: return ANIM_SLOT_OVERHEATED;
        case FP_STATE_OVERHEATED_EXIT: return ANIM_SLOT_OVERHEATED_EXIT;
        case FP_STATE_SHOTGUN_ENTER: return ANIM_SLOT_SHOTGUN_ENTER;
        case FP_STATE_SHOTGUN_EXIT_EMPTY: return ANIM_SLOT_SHOTGUN_EXIT_EMPTY;
        case FP_STATE_SHOTGUN_EXIT_FULL: return ANIM_SLOT_SHOTGUN_EXIT_FULL;
        case FP_STATE_MELEE: return ANIM_SLOT_MELEE;
        case FP_STATE_CHARGED: return ANIM_SLOT_OVERCHARGED;   /* first_person_weapons.c:2307 */
        case FP_STATE_THROW_GRENADE: return ANIM_SLOT_THROW_GRENADE;   /* first_person_weapons.c:2333-2336 */
        case FP_STATE_LUNGE_DASH: return ANIM_SLOT_LUNGE_DASH;
        case FP_STATE_LUNGE_STRIKE: return ANIM_SLOT_LUNGE_STRIKE;
        default: return ANIM_SLOT_READY;
    }
}

/* Ticks a new state cross-fades from the pose before it. */
static int state_blend_frames(int state) {
    switch (state) {
        case FP_STATE_READY:
        case FP_STATE_OVERHEATED:
        case FP_STATE_OVERHEATING_AGAIN:
        case FP_STATE_MELEE:
        case FP_STATE_LUNGE_DASH:
            return 0;
        case FP_STATE_FIRE:
        case FP_STATE_SECONDARY_FIRE:
        case FP_STATE_LUNGE_STRIKE:
            return 3;
        default:
            return 6;
    }
}

/* first_person_weapon_set_state: some states are only allowed from some others, and each cross-fades by its own number of ticks */
static void set_state(fp_weapon_t *fp, int state) {
    if (state == FP_STATE_READY && fp->overheated)   /* :946 a weapon readied while overheated plays overheating-again */
        state = FP_STATE_OVERHEATING_AGAIN;
    if (state == FP_STATE_READY && fp->state == FP_STATE_READY)
        return;
    if ((state == FP_STATE_FIRE || state == FP_STATE_SECONDARY_FIRE) && fp->state != FP_STATE_IDLE && fp->state != FP_STATE_POSING &&
        fp->state != FP_STATE_FIRE && fp->state != FP_STATE_RELOAD_EMPTY && fp->state != FP_STATE_RELOAD_FULL &&
        fp->state != FP_STATE_SHOTGUN_ENTER && fp->state != FP_STATE_SHOTGUN_EXIT_EMPTY && fp->state != FP_STATE_SHOTGUN_EXIT_FULL &&
        fp->state != FP_STATE_OVERHEATED_EXIT && fp->state != FP_STATE_CHARGED)   /* :994 a charged shot is released by a fire */
        return;
    int anim = anim_slot(fp->set, state_slot(state));
    if (anim < 0)
        return;
    /* first_person_weapons.c:1051: overheated, melee and ready cross-fade over no frames */
    const int frames = state_blend_frames(state);
    if (frames > 0)
        start_interpolation(fp, frames);
    fp->state = state;
    fp->anim = anim;
    fp->frame = 0;
}

void fp_init(fp_weapon_t *fp, const anim_set_t *set) {
    dce_memset(fp, 0, sizeof(*fp));
    fp->set = set;
    fp->state = -1;
    fp->moving_anim = -1;
    fp->jitter_anim = -1;
    fp->rng = 0x2545F491u;
    for (int n = 0; n < set->node_count; n++)
        fp->current[n].rot[3] = 1.0f;
    set_state(fp, FP_STATE_IDLE);
}

void fp_message(fp_weapon_t *fp, int message) {
    switch (message) {
        case FP_MSG_READY:
            set_state(fp, FP_STATE_READY);
            fp->interp_count = 0;
            break;
        case FP_MSG_FIRE:
            fp->push_back_v += PUSH_BACK_VELOCITY;
            set_state(fp, FP_STATE_FIRE);
            break;
        case FP_MSG_RELOAD_EMPTY:
            set_state(fp, FP_STATE_RELOAD_EMPTY);
            break;
        case FP_MSG_RELOAD_FULL:
            set_state(fp, FP_STATE_RELOAD_FULL);
            break;
        case FP_MSG_FIRE2:
            fp->push_back_v += PUSH_BACK_VELOCITY;
            set_state(fp, FP_STATE_SECONDARY_FIRE);
            break;
        case FP_MSG_OVERHEATING:
            fp->overheated = 1;
            set_state(fp, FP_STATE_OVERHEATING);
            break;
        case FP_MSG_SHOTGUN_ENTER:
            set_state(fp, FP_STATE_SHOTGUN_ENTER);
            break;
        case FP_MSG_SHOTGUN_EXIT_EMPTY:
            set_state(fp, FP_STATE_SHOTGUN_EXIT_EMPTY);
            break;
        case FP_MSG_SHOTGUN_EXIT_FULL:
            set_state(fp, FP_STATE_SHOTGUN_EXIT_FULL);
            break;
        case FP_MSG_MELEE:   /* first_person_weapons.c:2271: any state may start the swing; it returns to idle (:1731) */
            set_state(fp, FP_STATE_MELEE);
            break;
        case FP_MSG_LUNGE_DASH:   /* a graph without the dash and strike clips keeps the swing */
            set_state(fp, FP_STATE_LUNGE_DASH);
            break;
        case FP_MSG_LUNGE_STRIKE:
            set_state(fp, FP_STATE_LUNGE_STRIKE);
            break;
        case FP_MSG_CHARGED:   /* first_person_weapons.c:2285, sent by weapons.c:1652 weapon_trigger_fully_charged */
            set_state(fp, FP_STATE_CHARGED);
            break;
        case FP_MSG_THROW_GRENADE:   /* first_person_weapons.c:2289-2290 (units.c:4606 sends it at the throw's start); render only: nothing is timed by it (:1870-1873); it returns to idle */
            set_state(fp, FP_STATE_THROW_GRENADE);
            break;
    }
}

void fp_set_overheated(fp_weapon_t *fp, int overheated) {
    fp->overheated = overheated != 0;
}

void fp_release_charge(fp_weapon_t *fp) {
    if (fp->state != FP_STATE_CHARGED) return;
    set_state(fp, FP_STATE_IDLE);
    fp->jitter_anim = -1;
}

void fp_set_overcharged(fp_weapon_t *fp, float overcharged) {
    fp->overcharged = shz_saturatef(overcharged);
}

static void tick(fp_weapon_t *fp, float throttle_i, float throttle_j, int airborne, float yaw, float pitch) {
    const anim_set_t *set = fp->set;
    /* the state animation: on its last frame (and not looping) the weapon goes on to idle */
    int frames = anim_frame_count(set, fp->anim);
    if (fp->state == FP_STATE_CHARGED && fp->frame + 1 >= frames) {
        /* no next state for charged (first_person_weapons.c:1710-1810): the last frame holds until a fire, a reload or the release changes the state */
    } else if (fp->frame + 1 >= frames && anim_loop_frame(set, fp->anim) == 0) {
        /* overheating ends in the overheated loop while the weapon stays hot, which leaves through the exit animation; everything
         * else goes on to idle */
        if ((fp->state == FP_STATE_OVERHEATING || fp->state == FP_STATE_OVERHEATING_AGAIN || fp->state == FP_STATE_OVERHEATED) && fp->overheated) {
            if (fp->state == FP_STATE_OVERHEATED) fp->frame = 0;
            else set_state(fp, FP_STATE_OVERHEATED);
        } else if (fp->state == FP_STATE_OVERHEATED || fp->state == FP_STATE_OVERHEATING || fp->state == FP_STATE_OVERHEATING_AGAIN) {
            set_state(fp, FP_STATE_OVERHEATED_EXIT);
        } else
            set_state(fp, FP_STATE_IDLE);
    } else
        fp->frame++;
    if (fp->state == FP_STATE_OVERHEATED && !fp->overheated)
        set_state(fp, FP_STATE_OVERHEATED_EXIT);

    /* the overcharged jitter overlay (:1940-1980): started on entering CHARGED, advanced by (overcharged + 1) * 2 frames a tick, dropped when the state leaves */
    if (fp->jitter_anim < 0) {
        if (fp->state == FP_STATE_CHARGED) { fp->jitter_frame = 0.0f; fp->jitter_anim = anim_slot(set, ANIM_SLOT_OVERCHARGED_JITTER); }
    } else if (fp->state == FP_STATE_CHARGED) {
        const int jf = anim_frame_count(set, fp->jitter_anim);
        const float r = jf > 0 ? shz_fmodf((fp->overcharged + 1.0f) * 2.0f + fp->jitter_frame, (float)jf) : 0.0f;
        fp->jitter_frame = shz_fmaxf(r, 0.0f);   /* shz_fmodf's approximate quotient can round up across a whole count: -eps, the wrap's own frame 0 (anim.c:509 drops a negative frame) */
    } else
        fp->jitter_anim = -1;

    int moving = shz_vec2_magnitude_sqr(shz_vec2_init(throttle_i, throttle_j)) > 0.01f && !airborne;
    if (fp->moving_anim >= 0) {
        int mf = anim_frame_count(set, fp->moving_anim);
        if (++fp->moving_frame >= mf)
            fp->moving_frame = 0;
        if (!moving) {
            if (fp->state == FP_STATE_IDLE)
                start_interpolation(fp, 6);
            fp->moving_anim = -1;
        }
    } else if (moving) {
        fp->moving_anim = anim_slot(set, ANIM_SLOT_MOVING);
        fp->moving_frame = 0;
    }

    float dyaw = fp->have_last ? yaw - fp->last_yaw : 0.0f, dpitch = fp->have_last ? pitch - fp->last_pitch : 0.0f;
    fp->last_yaw = yaw; fp->last_pitch = pitch; fp->have_last = 1;
    float ti = dyaw * 30.0f, tj = dpitch * -30.0f;
    ti = shz_clampf(ti, -1.0f, 1.0f);
    tj = shz_clampf(tj, -1.0f, 1.0f);
    fp_accelerate(&fp->position[0], &fp->position_v[0], throttle_i, 0.08f, 0.5f, -1.0f, 1.0f);
    fp_accelerate(&fp->position[1], &fp->position_v[1], throttle_j, 0.08f, 0.5f, -1.0f, 1.0f);
    fp_accelerate(&fp->turning[0], &fp->turning_v[0], ti, 0.03f, 0.2f, -1.0f, 1.0f);
    fp_accelerate(&fp->turning[1], &fp->turning_v[1], tj, 0.03f, 0.2f, -1.0f, 1.0f);
    fp_accelerate(&fp->push_back, &fp->push_back_v, 0.0f, 0.01f, 0.2f, 0.0f, 1.0f);
    if (fp->push_back == 1.0f)
        fp->push_back_v = 0.0f;
    if (fp->interp_count > 0 && ++fp->interp_index >= fp->interp_count)
        fp->interp_count = 0;

    /* standing still with the weapon idle: after a while it plays its posing animation */
    if (fp->push_back != 0.0f || fp->position[0] != 0.0f || fp->position[1] != 0.0f || fp->turning[0] != 0.0f || fp->turning[1] != 0.0f) {
        fp->ticks_idle = 0;
        if (fp->state == FP_STATE_POSING)
            set_state(fp, FP_STATE_IDLE);
    } else if (fp->state == FP_STATE_IDLE) {
        if (!fp->ticks_until_pose)
            fp->ticks_until_pose = (int)(shz_lerpf(IDLE_POSE_MIN, IDLE_POSE_MAX, frand(fp)) * 30.0f);
        if (++fp->ticks_idle > fp->ticks_until_pose) {
            fp->ticks_until_pose = 0;
            if (frand(fp) >= IDLE_POSE_SKIP)
                set_state(fp, FP_STATE_POSING);
        }
    } else {
        fp->ticks_idle = 0;
    }
}

void fp_update(fp_weapon_t *fp, float dt, float throttle_forward, float throttle_left, int airborne, float yaw, float pitch) {
    fp->tick_accum += dt;
    fp->tick_accum = shz_fminf(fp->tick_accum, 0.25f);
    while (fp->tick_accum >= TICK) {
        fp->tick_accum -= TICK;
        tick(fp, throttle_forward, throttle_left, airborne, yaw, pitch);
    }
}

void fp_build(fp_weapon_t *fp, int rounds_loaded, const anim_mat_t *root, anim_mat_t world[]) {
    const anim_set_t *set = fp->set;
    anim_orient_t *o = fp->current;
    float frac = fp->tick_accum * ANIM_FPS;   /* between ticks: the pose runs on smoothly */
    anim_orient_base(set, fp->anim, (float)fp->frame + frac, o);

    int ammo = anim_slot(set, ANIM_SLOT_AMMUNITION);
    if (ammo >= 0 && rounds_loaded < anim_frame_count(set, ammo))
        anim_orient_overlay(set, ammo, rounds_loaded, 1.0f, o);
    if (fp->moving_anim >= 0)
        anim_orient_overlay(set, fp->moving_anim, fp->moving_frame, 1.0f, o);

    if (fp->jitter_anim >= 0)   /* :1328-1343, after the moving overlay: the continuous overlay scaled by overcharged + 0.5 */
        anim_orient_overlay_continuous(set, fp->jitter_anim, fp->jitter_frame, fp->overcharged + 0.5f, o);

    int overlays = anim_slot(set, ANIM_SLOT_OVERLAYS);
    if (overlays >= 0 && anim_frame_count(set, overlays) >= OVERLAY_FRAMES) {
        /* frames: 0/1 forward/back, 2/3 right/left, 4/5 turn left/right, 6/7 look down/up, 8 firing push back */
        if (fp->position[0] > 0.0f) anim_orient_overlay(set, overlays, 0, fp->position[0], o);
        else if (fp->position[0] < 0.0f) anim_orient_overlay(set, overlays, 1, -fp->position[0], o);
        if (fp->position[1] > 0.0f) anim_orient_overlay(set, overlays, 3, fp->position[1], o);
        else if (fp->position[1] < 0.0f) anim_orient_overlay(set, overlays, 2, -fp->position[1], o);
        if (fp->turning[0] > 0.0f) anim_orient_overlay(set, overlays, 4, fp->turning[0], o);
        else if (fp->turning[0] < 0.0f) anim_orient_overlay(set, overlays, 5, -fp->turning[0], o);
        if (fp->turning[1] > 0.0f) anim_orient_overlay(set, overlays, 7, fp->turning[1], o);
        else if (fp->turning[1] < 0.0f) anim_orient_overlay(set, overlays, 6, -fp->turning[1], o);
        if (fp->push_back > 0.0f) anim_orient_overlay(set, overlays, 8, fp->push_back, o);
    }
    if (fp->interp_count > 0) {
        float f = ((float)fp->interp_index + 1.0f + frac) * shz_invf_fsrra((float)(fp->interp_count + 1));
        anim_orient_blend(fp->original, o, set->node_count, shz_fminf(f, 1.0f));
    }
    anim_world(set, o, root, world);
}

#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
/* #530 dual wield, Halo 2 unknown_165ce5.cpp (the second weapon's nodes) and s_animation_state::nodes_compute_mirrored (retail 0x1cbd80): the left gun is the same clips with the gun's own node
 * mirrored onto the other hand. Its local transform has position.y, forward.y and up.y negated and left rebuilt as up x forward (a proper turn: the model is not flipped), and it hangs from the
 * left hand node instead of the right one. The nodes under the gun (barrel, magazine ...) follow it unchanged. The left arm (every node of graph flag 0x20) comes from the left gun's state, the rest of the
 * arms from the right gun's. The 37 arm nodes are the same rig in every graph (tools/assets/h2_fp_anims.py bind_check), so the node numbers are fixed: the left arm is these. */
static const uint8_t left_arm[FP_ARM_NODES] = { [1] = 1, [3] = 1, [5] = 1, [7] = 1, [8] = 1, [9] = 1, [10] = 1, [11] = 1, [17] = 1, [18] = 1, [19] = 1, [20] = 1, [21] = 1, [27] = 1, [28] = 1, [29] = 1, [30] = 1, [31] = 1 };

int fp_build_dual(fp_weapon_t *right, int rounds_right, fp_weapon_t *left, int rounds_left, const anim_mat_t *root,
                  anim_mat_t world_right[], anim_mat_t world_left[], anim_mat_t world_arms[]) {
    fp_build(right, rounds_right, root, world_right);
    const anim_set_t *ls = left->set;
    if (ls->node_count <= FP_DUAL_GUN_NODE || right->set->node_count <= FP_DUAL_GUN_NODE || ls->parent[FP_DUAL_GUN_NODE] != FP_RIGHT_HAND_NODE) return 0;   /* not the rig this expects: no left gun */
    fp_build(left, rounds_left, root, world_left);   /* the left state's pose into left->current (and a first set of matrices, redone below with the mirrored gun node) */
    const anim_orient_t *o = left->current;
    for (int n = FP_DUAL_GUN_NODE; n < ls->node_count; n++) {   /* the arm nodes above are already the left state's own */
        anim_mat_t local;
        anim_mat_from(o[n].rot, o[n].pos, &local);
        int p = ls->parent[n];
        if (n == FP_DUAL_GUN_NODE) {
            float *e = local.elem;
            e[1] = -e[1]; e[7] = -e[7]; e[10] = -e[10];   /* forward.y, up.y, position.y */
            const shz_vec3_t l = shz_vec3_cross(shz_vec3_init(e[6], e[7], e[8]), shz_vec3_init(e[0], e[1], e[2]));   /* left = up x forward */
            e[3] = l.x; e[4] = l.y; e[5] = l.z;
            p = FP_LEFT_HAND_NODE;
        }
        anim_mat_mul(&world_left[p], &local, &world_left[n]);
    }
    for (int n = 0; n < right->set->node_count; n++) world_arms[n] = n < FP_ARM_NODES && left_arm[n] ? world_left[n] : world_right[n];   /* #555: the guns of a pair may differ in nodes (an SMG 41, a Magnum 43): only the 37 arm nodes are shared */
    return 1;
}
#endif
