/* FIREFIGHT third person, TP2 (Halo: DCE DEPARTURE: OpenCE has no on-foot third person; the rules it does have are kept: see below). Portable, host tested by tests/firefight_tp_test.c.
 * - The camera (fftp_spring_*): an over-the-shoulder view after Mass Effect 1-3 (an explore camera and a tighter aim camera, offsets in the character's own right / up / back frame; no published
 *   BioWare numbers, so the constants in level.c are ours), its POSITION following a critically damped spring (the yaw and pitch are the aim's and never lag).
 * - The aim (fftp_converge): the shot leaves the eye toward what the camera ray through the reticle hits, so what is under the reticle is what is hit; a point too close or behind the eye
 *   falls back to the eye's forward, and the bend is limited (a shot never points back past the body).
 * - The legs (fftp_turn_step): the body faces the aim (Halo's rule); standing, a turn faster than FFTP_TURN_RATE plays the weapon class's turn clip (OpenCE units.c class slots 2 / 3, 7 frames,
 *   not looping, interruptible to idle: units.c:8042-8046, 8033-8034), and fftp_move_slot picks the directional move clip of the stick against the body. */
#ifndef DCE_FIREFIGHT_TP_H
#define DCE_FIREFIGHT_TP_H

#include <math.h>
#include "sh4zam/shz_sh4zam.h"

typedef struct { float pos[3], vel[3]; int valid; } fftp_spring_t;

/* The camera's constants, one block (her playtest: "extreme camera lag"; reference: Mass Effect 3's over-the-shoulder camera. BioWare published no numbers, these are ours). Offsets are in the aim's own
 * right / up / back frame. The camera = a PIVOT that trails the eye on a critically damped spring (FF_TP_LAG) + the shoulder offset, RIGID in the aim's frame, so the yaw and the pitch move the view
 * at once and only the eye's travel lags. Response at 30 and 60 fps (tests/firefight_tp_test.c pins it; scratch sim of the old rule for comparison):
 *   turn (180 degrees in 0.25 or 0.5 s): the camera stays on the shoulder spot, 0 wu off, 0 s lag (the old rule, the whole position on the spring, sat 0.6 wu off it, at its clamp, for every turn and took
 *   0.23-0.25 s to come back after the turn);
 *   standing still: no drift (the pivot is the eye);
 *   running (FF_TP_LAG 0.2 s, was 0.12: a little too rigid): it trails the eye by the speed x FF_TP_LAG, held at FF_TP_LAG_MAX (0.45 wu: a run at 3 wu/s would trail 0.6), so above 2.25 wu/s the lag is shorter than 0.2 s (0.15 s at 3 wu/s). The old rule's 0.06 s lookahead cancelled most of the trail (0.09-0.15 wu);
 *   stopping: back within 0.03 wu in about 0.4 s (0.5 at most), no overshoot (critically damped). */
#define FF_TP_BACK 0.55f           /* explore: wu behind the eye (1.7 m: close over the shoulder, as Mass Effect 2; it was 1.6 wu, 4.9 m) ... */
#define FF_TP_RIGHT 0.20f          /* ... beside it, over the right shoulder (the left one when that side is blocked) (0.6 m; was 0.45 wu) ... */
#define FF_TP_UP 0.10f             /* ... and above it (0.3 m; was 0.22 wu) */
#define FF_TP_AIM_BACK 0.35f       /* aim (a zoom level on, the ZOOM action): closer ... */
#define FF_TP_AIM_RIGHT 0.17f
#define FF_TP_AIM_UP 0.06f
#define FF_TP_SOCKET_BACK 0.10f    /* zoomed, the camera is not on the shoulder but on the weapon's firing socket (its `primary trigger` marker on the posed hand), this far behind it along the aim */
#define FF_TP_MODE_S 0.15f         /* seconds to blend explore <-> aim and one shoulder to the other */
#define FF_TP_LAG 0.20f            /* the pivot's critically damped lag behind the eye, seconds (the yaw and pitch never lag); was 0.12, a little too rigid */
#define FF_TP_LAG_MAX 0.45f        /* wu the pivot may trail the eye at most (a run at 3 wu/s would trail 0.6) */
#define FF_TP_RADIUS 0.10f         /* the pull-in sphere (coll_trace: the arena and its props) */
#define FF_TP_SWAP_BLOCK 0.5f      /* the shoulder swaps when its side is blocked within this share of the offset and the other side is clearer */
#define FF_TP_MIN_AHEAD 0.6f       /* aim: a reticle point less than this ahead of the eye fires along the eye's forward */
#define FF_TP_BEND_COS 0.906f      /* ... and the shot bends at most 25 degrees from it */

#define FFTP_SPRING_STEP (1.0f / 120.0f)   /* the integrator's longest step: stable for a lag down to 0.04 s */

/* One frame: pos follows target with the lag `lag` seconds (w = 2 / lag: critically damped, no overshoot, about 90 % there after 2 lags). The first call (or lag <= 0) snaps. */
static inline void fftp_spring_step(fftp_spring_t *s, const float target[3], float lag, float dt) {
    if (!s->valid || lag <= 0.0f || dt <= 0.0f) {
        for (int i = 0; i < 3; i++) { s->pos[i] = target[i]; s->vel[i] = 0.0f; }
        s->valid = 1;
        return;
    }
    if (dt > 0.25f) dt = 0.25f;
    const float w = 2.0f * shz_invf(lag);
    int n = (int)(dt * (1.0f / FFTP_SPRING_STEP)) + 1;
    const float h = dt / (float)n;
    while (n--)
        for (int i = 0; i < 3; i++) {
            const float a = -2.0f * w * s->vel[i] - w * w * (s->pos[i] - target[i]);
            s->vel[i] += a * h;          /* semi-implicit Euler */
            s->pos[i] += s->vel[i] * h;
        }
}
/* The lag never leaves the camera farther than max from where it wants to be. */
static inline void fftp_spring_clamp(fftp_spring_t *s, const float target[3], float max) {
    const float d[3] = { s->pos[0] - target[0], s->pos[1] - target[1], s->pos[2] - target[2] };
    const float l2 = shz_vec3_magnitude_sqr(shz_vec3_init(d[0], d[1], d[2]));
    if (l2 <= max * max || l2 <= 0.0f) return;
    const float k = max * shz_inv_sqrtf(l2);
    for (int i = 0; i < 3; i++) s->pos[i] = target[i] + d[i] * k;
}

/* The camera of one frame: the pivot follows the eye (FF_TP_LAG, at most FF_TP_LAG_MAX behind), out = pivot + offset (the shoulder offset in the aim's frame of THIS frame, rigid). */
static inline void fftp_cam_follow(fftp_spring_t *pivot, const float eye[3], const float offset[3], float dt, float out[3]) {
    fftp_spring_step(pivot, eye, FF_TP_LAG, dt);
    fftp_spring_clamp(pivot, eye, FF_TP_LAG_MAX);
    for (int i = 0; i < 3; i++) out[i] = pivot->pos[i] + offset[i];
}

/* Zoomed, the camera moves to the weapon's firing socket: the muzzle backed off `back` along the aim (fwd: unit), so the zoom is centred on where the weapon fires from, not on the shoulder.
 * fftp_cam_blend blends the shoulder camera toward this position (k = 0..1). */
static inline void fftp_socket_cam(const float muzzle[3], const float fwd[3], float back, float out[3]) {
    const shz_vec3_t m = shz_vec3_init(muzzle[0], muzzle[1], muzzle[2]);
    const shz_vec3_t f = shz_vec3_init(fwd[0], fwd[1], fwd[2]);
    const shz_vec3_t p = shz_vec3_sub(m, shz_vec3_scale(f, back));
    out[0] = p.x; out[1] = p.y; out[2] = p.z;
}
static inline void fftp_cam_blend(float pos[3], const float to[3], float k) {
    const shz_vec3_t a = shz_vec3_init(pos[0], pos[1], pos[2]);
    const shz_vec3_t b = shz_vec3_init(to[0], to[1], to[2]);
    const shz_vec3_t p = shz_vec3_lerp(a, b, k);
    pos[0] = p.x; pos[1] = p.y; pos[2] = p.z;
}

/* The fire direction from the eye toward p (the camera ray's hit, or its far point). fwd: the eye's unit forward. A p less than min_ahead along fwd (or behind the eye) gives fwd; the angle to fwd is at most
 * the one whose cosine is cos_max. out: unit. Returns 1 when it bent the shot, 0 when it kept fwd. */
static inline int fftp_converge(const float eye[3], const float fwd[3], const float p[3], float min_ahead, float cos_max, float out[3]) {
    const float d[3] = { p[0] - eye[0], p[1] - eye[1], p[2] - eye[2] };
    const shz_vec3_t vd = shz_vec3_init(d[0], d[1], d[2]);
    const float ahead = shz_vec3_dot(vd, shz_vec3_init(fwd[0], fwd[1], fwd[2]));
    const float l2 = shz_vec3_magnitude_sqr(vd);
    if (ahead < min_ahead || l2 <= 1e-8f) { for (int i = 0; i < 3; i++) out[i] = fwd[i]; return 0; }
    const float inv = shz_inv_sqrtf(l2);
    float n[3] = { d[0] * inv, d[1] * inv, d[2] * inv };
    const float c = ahead * inv;
    if (c < cos_max) {   /* rotate fwd toward n by the largest angle allowed */
        float perp[3] = { n[0] - fwd[0] * c, n[1] - fwd[1] * c, n[2] - fwd[2] * c };
        const float p2 = shz_vec3_magnitude_sqr(shz_vec3_init(perp[0], perp[1], perp[2]));
        const float pinv = p2 > 1e-12f ? shz_inv_sqrtf(p2) : 0.0f;
        const float s = shz_sqrtf(1.0f - cos_max * cos_max);
        for (int i = 0; i < 3; i++) n[i] = fwd[i] * cos_max + perp[i] * pinv * s;
    }
    for (int i = 0; i < 3; i++) out[i] = n[i];
    return 1;
}

/* The legs. FFTP_TURN_RATE: a standing aim turning faster than this (rad/s) steps; FFTP_TURN_HOLD: how long after the turn slows the step clip may finish (interruptible to idle, OpenCE). */
#define FFTP_TURN_RATE 1.2f
#define FFTP_TURN_HOLD 0.12f
typedef struct { float last_yaw, rate, hold; int dir, valid; } fftp_turn_t;   /* dir: +1 turning left (yaw rising), -1 right, 0 none */
static inline float fftp_wrap(float a) {   /* to (-pi, pi] */
    const float two_pi = 6.28318530718f;
    while (a > 3.14159265359f) a -= two_pi;
    while (a <= -3.14159265359f) a += two_pi;
    return a;
}
/* One frame: the aim's yaw, whether the player moves (the stick), dt. Returns the turn direction to show: +1 left, -1 right, 0 none (moving never steps: OpenCE has no turn clip in biped_state_moving). */
static inline int fftp_turn_step(fftp_turn_t *t, float yaw, int moving, float dt) {
    if (!t->valid || dt <= 0.0f) { t->last_yaw = yaw; t->rate = 0.0f; t->dir = 0; t->hold = 0.0f; t->valid = 1; return 0; }
    const float d = fftp_wrap(yaw - t->last_yaw);
    t->last_yaw = yaw;
    t->rate = d / dt;
    if (moving) { t->dir = 0; t->hold = 0.0f; return 0; }
    if (t->rate > FFTP_TURN_RATE || t->rate < -FFTP_TURN_RATE) { t->dir = t->rate > 0.0f ? 1 : -1; t->hold = FFTP_TURN_HOLD; }
    else if (t->hold > 0.0f) { t->hold -= dt; if (t->hold <= 0.0f) t->dir = 0; }
    else t->dir = 0;
    return t->dir;
}

/* The directional move clip of the stick (forward, strafe right, in -1..1) against the body that faces the aim: -1 front, 0 back, 1 left, 2 right (level.c's stance_dir order); dead zone 0.2. -2: standing. */
static inline int fftp_move_slot_dz(float fwd, float right, float dead) {
    const float af = fwd < 0.0f ? -fwd : fwd, ar = right < 0.0f ? -right : right;
    if (af < dead && ar < dead) return -2;
    if (af >= ar) return fwd >= 0.0f ? -1 : 0;
    return right > 0.0f ? 2 : 1;
}
static inline int fftp_move_slot(float fwd, float right) { return fftp_move_slot_dz(fwd, right, 0.2f); }

/* ---- the pose: which clip the third person Chief plays. OpenCE (the choice is OpenCE's, the mode is a Halo: DCE DEPARTURE): bipeds.c biped_update_turning / moving / airborne / landing (:4329-4346) each overwrite
 * animation->state_desired in that order, so an airborne body is airborne whatever the throttle and a landing beats both; biped_update_moving (:3601-3634) picks the move state from the THROTTLE alone (any non
 * zero throttle: front when |i| >= |j| and i >= 0, back when i < 0, else left or right): there is no walk clip, a gentle push plays the same clip as a hard one; units.c unit_animation_set_state
 * (:10225-10620) takes the clip from the unit's base seat (crouch while crouching, else stand) and the weapon class slot of the state (moving_front.., airborne, land_soft, land_hard). A clip the graph lacks:
 * a crouching body with no crouch move clip keeps its crouch idle (the pose stays low), a standing one with no direction clip plays the front move, a body with no airborne clip keeps its idle (never the run). ---- */
#define FFTP_STICK_DEAD 0.05f   /* the pad's own dead zone is already out of the value: any push is a throttle */
enum { FFTP_LAND_NONE, FFTP_LAND_SOFT, FFTP_LAND_HARD };
typedef struct { int16_t idle, front, back, left, right, turn_left, turn_right, air, land_soft, land_hard; } fftp_seat_t;   /* one seat's clips for the weapon class, -1: the graph has none */
typedef struct { const fftp_seat_t *stand, *crouch; int crouched, grounded, landing, turn; float fwd, right; } fftp_pose_in_t;   /* landing: FFTP_LAND_*; turn: +1 left, -1 right, 0 */
/* Returns the clip (-1 none). *one_shot is set for a landing: the caller times it from the touchdown and holds its last frame; every other pose loops. */
static inline int fftp_pose(const fftp_pose_in_t *in, int *one_shot) {
    *one_shot = 0;
    const fftp_seat_t *st = in->stand, *cr = in->crouch;
    const int crouching = in->crouched && cr && cr->idle >= 0;
    const fftp_seat_t *seat = crouching ? cr : st;
    int clip = seat->idle >= 0 ? seat->idle : st->idle;
    const int idle = clip;
    const int slot = fftp_move_slot_dz(in->fwd, in->right, FFTP_STICK_DEAD);
    if (slot != -2) {
        int c = slot == -1 ? seat->front : slot == 0 ? seat->back : slot == 1 ? seat->left : seat->right;
        if (c < 0 && !crouching) c = st->front;
        if (c >= 0) clip = c;
    } else if (in->turn) {
        int c = in->turn > 0 ? seat->turn_left : seat->turn_right;
        if (c < 0) c = in->turn > 0 ? st->turn_left : st->turn_right;
        if (c < 0 && !crouching) c = st->front;   /* the lead's fallback: the walk steps the turn */
        if (c >= 0) clip = c;
    }
    if (!in->grounded) {
        const int c = seat->air >= 0 ? seat->air : st->air;
        clip = c >= 0 ? c : idle;
    } else if (in->landing != FFTP_LAND_NONE) {
        int c = in->landing == FFTP_LAND_HARD ? seat->land_hard : seat->land_soft;
        if (c < 0) c = in->landing == FFTP_LAND_HARD ? st->land_hard : st->land_soft;
        if (c >= 0) { clip = c; *one_shot = 1; }
    }
    return clip;
}

#endif
