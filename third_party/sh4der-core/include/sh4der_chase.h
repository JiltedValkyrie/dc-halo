/*
    ██████╗██╗  ██╗ █████╗ ███████╗███████╗
   ██╔════╝██║  ██║██╔══██╗██╔════╝██╔════╝
   ██║     ███████║███████║███████╗█████╗
   ██║     ██╔══██║██╔══██║╚════██║██╔══╝
   ╚██████╗██║  ██║██║  ██║███████║███████╗
    ╚═════╝╚═╝  ╚═╝╚═╝  ╚═╝╚══════╝╚══════╝

   SH4DER-PVR: chase (a pounce-and-dart chase as a pure function of time, and the cameras to watch it)

   sh4der_chase.h
   Copyright (c) 2026 Jilted Valkyrie
   See ../LICENSE.
   Needs: SH4ZAM

   STATIC LIGHT: not used; the chase moves things, not lights

   RECOMMENDED (nothing here is measured on a console; wiki/limits/header-recommended.md)
   Start with: sh4der_chase_default's timings: stalk 3.6 s, crouch 1.6 s, pounce 0.55 s, land 0.6 s, idle 1.65 s, dart 1.0 s
               (a cycle of 8 s), the cat crouching 1.2 m from the mouse and landing 0.62 m short of it. ADVISED, NOT RUN
   Cost:       NOT MEASURED. Counts: sh4der_chase_at is a few dozen multiplies, two atan2 and a handful of sine calls, once a
               frame; nothing is stored between frames
   Status:     PROTOTYPE: host tested (test/chase_test.c); NOT RUN on a console
   Do:         pick waypoints with room round them (sh4der_chase_clear says whether the routes clear the furniture); look at the
               chase through sh4der_chase_follow or your own camera, and pass sh4der_chase_cam_clip every polygon of the room
               when the eye is inside it
   Do not:     put the eye nearer an animal than about 0.6 m (the projector does not clip: send only what is in front)
   See:        wiki/effects/chase.md (settings, human guide), README.md "The chase helper"
*/

/** \file    sh4der_chase.h
    \brief   A cat-and-mouse chase as a pure function of time, and a small camera kit.

    THE CHASE. A mouse has a loop of resting places (waypoints). Each cycle the cat walks up on the mouse (stalk), crouches
    with a wiggle (crouch), springs in an arc (pounce), lands just short of it (land), the mouse darts off to the next
    waypoint along the line the cat came on (dart) and the cat sits and watches it go (idle); then the next cycle starts. The
    cat crouches on the line from the mouse's next waypoint through its resting place, so the mouse always runs straight away
    from the cat, never through it. Everything is a function of the time: sh4der_chase_at(c, t) gives both animals' state at
    any t, forwards or backwards, with nothing kept between frames.

    THE CAMERA KIT. sh4der_chase_cam_t is an eye and its three axes; sh4der_chase_cam_point puts a world point on a 640 x 480
    screen, sh4der_chase_cam_matrix gives the matrix for shz_dce_pvr_project, sh4der_chase_cam_clip cuts a convex polygon at a
    near plane (so a room can be drawn from inside it), and sh4der_chase_follow puts the eye a set distance from a lagged
    target for a close-up.

    Bearings are radians from +z, clockwise seen from above: forward is (sin b, 0, cos b). Metres, y up.

    No allocation, no globals. SH4ZAM through sh4der_core.h (sincos, atan2, vectors).
    Version and maturity: wiki/status/maturity.md
    The effect: a readable chase, and the views to watch it from.
    Typical use: a pet and a toy in a room; any one chasing another between fixed resting places.
    Use it for: scripted chases that must be the same on every run and cost nothing to evaluate.
    \author Jilted Valkyrie
*/

#ifndef SH4DER_CHASE_H
#define SH4DER_CHASE_H

#include "sh4der_core.h"

#ifdef __cplusplus
extern "C" {
#endif

#define SH4DER_CHASE_WAYPOINTS_MAX 8u
#define SH4DER_CHASE_RECTS_MAX     16u

/** \brief What the cat is doing. */
enum { SH4DER_CHASE_STALK = 0, SH4DER_CHASE_CROUCH = 1, SH4DER_CHASE_POUNCE = 2, SH4DER_CHASE_LAND = 3, SH4DER_CHASE_IDLE = 4 };

/** \brief An upright box on the floor the animals must keep out of (x and z, and its height for the eye). */
typedef struct { float x0, x1, z0, z1, top; } sh4der_chase_rect_t;

/** \brief The chase: the waypoints and the timings. Fill it with sh4der_chase_default, set `n` and `w`, then sh4der_chase_init. */
typedef struct {
    uint32_t n;                                       /**< \brief Waypoints, 2 .. SH4DER_CHASE_WAYPOINTS_MAX. */
    float    w[SH4DER_CHASE_WAYPOINTS_MAX][2];        /**< \brief The mouse's resting places (x, z). */
    float    stalk, crouch, pounce, land, idle, dart; /**< \brief Seconds. The cycle is stalk + crouch + pounce + land + idle. */
    float    stand_off;                               /**< \brief Metres from the mouse the cat crouches. */
    float    land_off;                                /**< \brief Metres short of the mouse the cat lands. */
    float    hop;                                     /**< \brief The pounce's height, metres. */
    float    stride;                                  /**< \brief The cat's step: one leg cycle in metres walked. */
    float    mouse_stride;                            /**< \brief The mouse's, the same. */
    /* derived by sh4der_chase_init */
    float    period;
    float    flee[SH4DER_CHASE_WAYPOINTS_MAX][2];     /**< \brief Unit direction from waypoint k to k + 1. */
    float    crouch_at[SH4DER_CHASE_WAYPOINTS_MAX][2];/**< \brief Where the cat crouches for waypoint k. */
    float    land_at[SH4DER_CHASE_WAYPOINTS_MAX][2];  /**< \brief Where it lands. */
} sh4der_chase_t;

/** \brief The cat's state: what a rig needs to pose it. y is the hop. */
typedef struct {
    float    x, y, z, yaw;
    float    pitch;         /**< \brief Nose up, radians. */
    float    crouch;        /**< \brief 0 standing .. 1 flat to the floor. */
    float    wiggle;        /**< \brief The rump's sway, radians (a signed value). */
    float    head_yaw;      /**< \brief The head turned from the body toward the mouse, radians. */
    float    head_pitch;    /**< \brief Nose down positive. */
    float    gait;          /**< \brief The walk's phase, radians. */
    float    stride;        /**< \brief The legs' swing 0 .. 1. */
    float    tail_up;       /**< \brief 0 low .. 1 up. */
    float    tail_phase;    /**< \brief The tail's sway, radians. */
    uint32_t mode;
} sh4der_chase_cat_t;

/** \brief The mouse's state. */
typedef struct {
    float x, z, yaw;
    float gait;             /**< \brief The run's phase, radians. */
    float run;              /**< \brief 0 sitting .. 1 running. */
    float nibble;           /**< \brief The head's bob, radians. */
} sh4der_chase_mouse_t;

/** \brief hand: smoothstep 0 .. 1. */
static inline float sh4der_chase_ease_(float x) { x = sh4der_sat_(x); return x * x * (3.0f - 2.0f * x); }

/** \brief hand: an angle brought into -pi .. pi. */
static inline float sh4der_chase_wrap_(float a) {
    return a - SHZ_F_TAU * sh4der_floor_((a + SHZ_F_PI) * (1.0f / SHZ_F_TAU));
}

/** \brief hand: `a` turned toward `b` by t (0 .. 1) the short way round. */
static inline float sh4der_chase_turn_(float a, float b, float t) { return a + sh4der_chase_wrap_(b - a) * t; }

/** \brief The bearing of a direction (dx, dz). */
static inline float sh4der_chase_bearing(float dx, float dz) { return shz_atan2f(dx, dz); }

/** \brief The ADVISED timings; the caller sets `n` and `w`. */
static inline void sh4der_chase_default(sh4der_chase_t *c) {
    c->n = 0u;
    c->stalk = 3.6f; c->crouch = 1.6f; c->pounce = 0.55f; c->land = 0.6f; c->idle = 1.65f; c->dart = 1.0f;
    c->stand_off = 1.2f; c->land_off = 0.62f; c->hop = 0.30f; c->stride = 0.34f; c->mouse_stride = 0.11f;
}

/** \brief Works out the routes. Returns 0 (and leaves nothing usable) for fewer than 2 waypoints, two waypoints on top of each
    other, a timing at or under 0 or a `land_off` not under `stand_off`. */
static inline int sh4der_chase_init(sh4der_chase_t *c) {
    uint32_t k;

    if (c->n < 2u || c->n > SH4DER_CHASE_WAYPOINTS_MAX) return 0;
    if (!(c->stalk > 0.0f && c->crouch > 0.0f && c->pounce > 0.0f && c->land > 0.0f && c->idle > 0.0f && c->dart > 0.0f)) return 0;
    if (!(c->land_off > 0.0f && c->land_off < c->stand_off)) return 0;
    c->period = c->stalk + c->crouch + c->pounce + c->land + c->idle;
    for (k = 0; k < c->n; k++) {
        const uint32_t j = (k + 1u) % c->n;
        const float dx = c->w[j][0] - c->w[k][0], dz = c->w[j][1] - c->w[k][1], len = sh4der_sqrt_(sh4der_len3_(dx, 0.0f, dz));

        if (!(len > 0.1f)) return 0;
        c->flee[k][0] = dx * sh4der_recip_pos_(len);
        c->flee[k][1] = dz * sh4der_recip_pos_(len);
        c->crouch_at[k][0] = c->w[k][0] - c->stand_off * c->flee[k][0];
        c->crouch_at[k][1] = c->w[k][1] - c->stand_off * c->flee[k][1];
        c->land_at[k][0]   = c->w[k][0] - c->land_off * c->flee[k][0];
        c->land_at[k][1]   = c->w[k][1] - c->land_off * c->flee[k][1];
    }
    return 1;
}

/** \brief Both animals at time t seconds (any t). The cat's walk starts where its last pounce landed. */
static inline void sh4der_chase_at(const sh4der_chase_t *c, float t, sh4der_chase_cat_t *cat, sh4der_chase_mouse_t *mouse) {
    const float cyc = sh4der_floor_(t * sh4der_recip_pos_(c->period));
    const float s = t - cyc * c->period;
    const uint32_t n = c->n, ki = (uint32_t)(int32_t)(cyc - sh4der_floor_(cyc / (float)n) * (float)n);   /* the cycle number mod n */
    const uint32_t k = ki % n, p = (k + n - 1u) % n, q = (k + 1u) % n;
    const float t_crouch = c->stalk, t_pounce = t_crouch + c->crouch, t_land = t_pounce + c->pounce, t_idle = t_land + c->land;
    const float *W = c->w[k], *S = c->crouch_at[k], *L = c->land_at[k], *C = c->land_at[p];
    const float yaw_prev = sh4der_chase_bearing(c->flee[p][0], c->flee[p][1]), yaw_face = sh4der_chase_bearing(c->flee[k][0], c->flee[k][1]);
    float x, z, y = 0.0f, yaw = yaw_face, pitch = 0.0f, crouch = 0.0f, wiggle = 0.0f, gait = 0.0f, stride = 0.0f, tail_up = 0.3f;
    float tph = t * 2.6f;
    uint32_t mode;

    /* the cat */
    if (s < t_crouch) {
        const float u = s / c->stalk, e = sh4der_chase_ease_(u), dx = S[0] - C[0], dz = S[1] - C[1], d = sh4der_sqrt_(sh4der_len3_(dx, 0.0f, dz));
        const float walk = d > 0.01f ? sh4der_chase_bearing(dx, dz) : yaw_prev;

        mode = SH4DER_CHASE_STALK;
        x = C[0] + dx * e; z = C[1] + dz * e;
        yaw = sh4der_chase_turn_(sh4der_chase_turn_(yaw_prev, walk, sh4der_chase_ease_(u * 5.0f)), yaw_face, sh4der_chase_ease_((u - 0.72f) * 3.6f));
        gait = d * e * (SHZ_F_TAU / c->stride);
        stride = sh4der_sat_(d * 6.0f * u * (1.0f - u) / c->stalk * (1.0f / 0.7f));
        crouch = 0.25f * sh4der_chase_ease_((u - 0.6f) * 2.5f);              /* the hunter lowers a little as it gets close */
        tail_up = 0.1f;
    } else if (s < t_pounce) {
        const float u = (s - t_crouch) / c->crouch;

        mode = SH4DER_CHASE_CROUCH;
        x = S[0]; z = S[1];
        crouch = 0.25f + 0.75f * sh4der_chase_ease_(u * 4.0f);
        wiggle = 0.20f * sh4der_chase_ease_((u - 0.2f) * 2.0f) * shz_sinf(u * c->crouch * 2.0f * SHZ_F_TAU);   /* 2 sways a second, more as it nears */
        tail_up = 0.0f; tph = t * 7.0f;
    } else if (s < t_land) {
        const float u = (s - t_pounce) / c->pounce;

        mode = SH4DER_CHASE_POUNCE;
        x = S[0] + (L[0] - S[0]) * u; z = S[1] + (L[1] - S[1]) * u;
        y = c->hop * 4.0f * u * (1.0f - u);
        pitch = 0.5f - 1.0f * u;
        crouch = 1.0f - u; stride = 0.0f; tail_up = 0.8f;
    } else if (s < t_idle) {
        const float u = (s - t_land) / c->land;

        mode = SH4DER_CHASE_LAND;
        x = L[0]; z = L[1];
        crouch = 0.6f * (1.0f - sh4der_chase_ease_(u));
        tail_up = 0.8f;
    } else {
        mode = SH4DER_CHASE_IDLE;
        x = L[0]; z = L[1];
        tail_up = 0.7f;
    }

    /* the mouse */
    {
        const float t_dart = t_land;                                       /* the cat's feet touch down: the mouse bolts */
        float mx = W[0], mz = W[1], myaw, run = 0.0f, gt = 0.0f;
        const float arrive = sh4der_chase_bearing(c->flee[p][0], c->flee[p][1]);

        myaw = sh4der_chase_turn_(arrive, yaw_face, sh4der_chase_ease_((s - (t_dart - 0.5f)) * 2.5f));
        if (s >= t_dart) {
            const float u = sh4der_sat_((s - t_dart) / c->dart), e = 1.0f - (1.0f - u) * (1.0f - u), d = sh4der_sqrt_(sh4der_len3_(c->w[q][0] - W[0], 0.0f, c->w[q][1] - W[1]));

            mx = W[0] + (c->w[q][0] - W[0]) * e; mz = W[1] + (c->w[q][1] - W[1]) * e;
            myaw = yaw_face;
            gt = d * e * (SHZ_F_TAU / c->mouse_stride);
            run = u < 1.0f ? sh4der_sat_(2.0f * (1.0f - u) + 0.3f) : 0.0f;
        }
        mouse->x = mx; mouse->z = mz; mouse->yaw = myaw; mouse->gait = gt; mouse->run = run;
        mouse->nibble = run > 0.0f ? 0.0f : 0.25f * shz_sinf(t * 28.0f) * (0.5f + 0.5f * shz_sinf(t * 3.1f));
    }

    /* the head follows the mouse, the body's yaw never leaves its own */
    {
        const float to = sh4der_chase_bearing(mouse->x - x, mouse->z - z);
        const float hy = sh4der_clamp_(sh4der_chase_wrap_(to - yaw), -0.95f, 0.95f);

        cat->head_yaw = hy;
    }
    cat->x = x; cat->y = y; cat->z = z; cat->yaw = yaw;
    cat->pitch = pitch; cat->crouch = crouch; cat->wiggle = wiggle;
    cat->head_pitch = 0.15f + 0.3f * crouch + (mode == SH4DER_CHASE_POUNCE ? -0.3f : 0.0f);
    cat->gait = gait; cat->stride = stride; cat->tail_up = tail_up; cat->tail_phase = tph;
    cat->mode = mode;
}

/** \brief 1 when the point (x, z) is `margin` clear of every rectangle and of the walls at +-bound (x and z), else 0. */
static inline int sh4der_chase_free(const sh4der_chase_rect_t *r, uint32_t nr, float bound_x0, float bound_x1, float bound_z0, float bound_z1, float x, float z, float margin) {
    uint32_t i;

    if (x < bound_x0 + margin || x > bound_x1 - margin || z < bound_z0 + margin || z > bound_z1 - margin) return 0;
    for (i = 0; i < nr; i++)
        if (x > r[i].x0 - margin && x < r[i].x1 + margin && z > r[i].z0 - margin && z < r[i].z1 + margin) return 0;
    return 1;
}

/* ---- the camera kit ---------------------------------------------------------------------------------------------- */

/** \brief An eye and its axes. The screen is 640 x 480, `focal` in pixels (640: about 53 degrees across). */
typedef struct { float e[3], f[3], r[3], u[3], focal; } sh4der_chase_cam_t;

/** \brief An eye looking at a target (right-handed, y up: right = forward x up). The eye must not be straight above or below. */
static inline void sh4der_chase_cam_look(sh4der_chase_cam_t *c, const float eye[3], const float target[3], float focal) {
    const float up[3] = { 0.0f, 1.0f, 0.0f };
    uint32_t i;

    for (i = 0; i < 3u; i++) { c->e[i] = eye[i]; c->f[i] = target[i] - eye[i]; }
    sh4der_norm3_(c->f);
    sh4der_cross_(c->f, up, c->r);
    sh4der_norm3_(c->r);
    sh4der_cross_(c->r, c->f, c->u);
    c->focal = focal;
}

/** \brief A world point on the screen: x, y, 1 / depth. Returns the depth in metres (a point behind the eye has a negative one
    and the screen values are not usable). */
static inline float sh4der_chase_cam_point(const sh4der_chase_cam_t *c, const float p[3], float s[3]) {
    const float d[3] = { p[0] - c->e[0], p[1] - c->e[1], p[2] - c->e[2] };
    const float depth = sh4der_dot3_(d, c->f);

    if (!(depth > 0.01f)) { s[0] = s[1] = 0.0f; s[2] = 100.0f; return depth; }
    {
        const float iw = sh4der_recip_pos_(depth);

        s[0] = 320.0f + c->focal * sh4der_dot3_(d, c->r) * iw;
        s[1] = 240.0f - c->focal * sh4der_dot3_(d, c->u) * iw;
        s[2] = iw;
    }
    return depth;
}

/** \brief The matrix that takes a world point to (X, Y, W) with sx = X / W, sy = Y / W and W the depth: load it into XMTRX and
    shz_dce_pvr_project gives the screen's x, y and 1 / depth. */
static inline void sh4der_chase_cam_matrix(const sh4der_chase_cam_t *c, shz_mat4x4_t *m) {
    const float fe = sh4der_dot3_(c->f, c->e), re = sh4der_dot3_(c->r, c->e), ue = sh4der_dot3_(c->u, c->e);
    uint32_t i;

    for (i = 0; i < 3u; i++) {
        m->elem2D[i][0] = 320.0f * c->f[i] + c->focal * c->r[i];
        m->elem2D[i][1] = 240.0f * c->f[i] - c->focal * c->u[i];
        m->elem2D[i][2] = c->f[i];
        m->elem2D[i][3] = c->f[i];
    }
    m->elem2D[3][0] = -(320.0f * fe + c->focal * re);
    m->elem2D[3][1] = -(240.0f * fe - c->focal * ue);
    m->elem2D[3][2] = -fe;
    m->elem2D[3][3] = -fe;
}

/** \brief A polygon corner with its texture coordinates and its colour (0xAARRGGBB, every channel carried), for the clip. */
typedef struct { float p[3]; float u, v; uint32_t argb; } sh4der_chase_vert_t;

/** \brief hand: two colours blended by t, a channel at a time. */
static inline uint32_t sh4der_chase_lerp_argb_(uint32_t a, uint32_t b, float t) {
    uint32_t out = 0u, sh;

    for (sh = 0u; sh < 32u; sh += 8u) {
        const float ca = (float)((a >> sh) & 0xFFu), cb = (float)((b >> sh) & 0xFFu);

        out |= (uint32_t)(ca + (cb - ca) * t + 0.5f) << sh;
    }
    return out;
}

#define SH4DER_CHASE_CLIP_MAX 8u

/** \brief Cuts the convex polygon `in` (n corners, at most SH4DER_CHASE_CLIP_MAX - 1) against the plane `near` metres in front of
    the eye (depth along the view). Writes the part in front to `out` (corners in the same order, texture coordinates carried
    along) and returns how many (0 when none is in front, up to n + 1). */
static inline uint32_t sh4der_chase_cam_clip(const sh4der_chase_cam_t *c, float near, const sh4der_chase_vert_t *in, uint32_t n, sh4der_chase_vert_t *out) {
    uint32_t i, m = 0u;

    for (i = 0; i < n; i++) {
        const sh4der_chase_vert_t *a = &in[i], *b = &in[(i + 1u) % n];
        const float da = (a->p[0] - c->e[0]) * c->f[0] + (a->p[1] - c->e[1]) * c->f[1] + (a->p[2] - c->e[2]) * c->f[2] - near;
        const float db = (b->p[0] - c->e[0]) * c->f[0] + (b->p[1] - c->e[1]) * c->f[1] + (b->p[2] - c->e[2]) * c->f[2] - near;

        if (da >= 0.0f && m < SH4DER_CHASE_CLIP_MAX) out[m++] = *a;
        if ((da >= 0.0f) != (db >= 0.0f) && m < SH4DER_CHASE_CLIP_MAX) {
            const float t = sh4der_div_(da, da - db);
            uint32_t k;

            for (k = 0; k < 3u; k++) out[m].p[k] = a->p[k] + (b->p[k] - a->p[k]) * t;
            out[m].u = a->u + (b->u - a->u) * t;
            out[m].v = a->v + (b->v - a->v) * t;
            out[m].argb = sh4der_chase_lerp_argb_(a->argb, b->argb, t);
            m++;
        }
    }
    return m;
}

/** \brief A close-up's eye: `dist` metres from `target` at an angle `az` (radians from +x toward +z) and `height` above the floor,
    looking at `target`. The caller gives the target at a time a little behind the animal's (the lag), and varies `az` slowly. */
static inline void sh4der_chase_follow(sh4der_chase_cam_t *c, const float target[3], float az, float dist, float height, float focal) {
    float sn, cs, eye[3];

    sh4der_sincos_(az, &sn, &cs);
    eye[0] = target[0] + dist * cs; eye[1] = height; eye[2] = target[2] + dist * sn;
    sh4der_chase_cam_look(c, eye, target, focal);
}

#ifdef __cplusplus
}
#endif

#endif /* SH4DER_CHASE_H */
