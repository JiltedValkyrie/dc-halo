/* FIREFIGHT's sentinels (QUARANTINE's third group): they fly (OUTPOST O10; Halo: DCE DEPARTURE for the mode, the flight is OpenCE's). Portable, host tested by tests/firefight_sentinel_test.c; level.c
 * firefight_sentinels_tick drives it, FIREFIGHT only: the campaign's sentinel still hovers where it was placed (gameplay.c move_actor, hovers()).
 *
 * The flight model is OpenCE's flying biped, one tick at a time (units/bipeds.c:3856-3893 biped_update_moving, the flying throttle; :2390-2420 biped_update_physics, the flying velocity step;
 * :1436 biped_build_flying_axes; src/bipmove.c has the same physics for the mover): the throttle (forward, sideways, up, each -1..1) times `max velocity` (forward) and `max sidestep velocity`
 * (sideways and up) is the desired velocity on the flying axes, and the velocity moves toward it by at most a mix of `acceleration` and `deceleration` per tick (deceleration when the throttle
 * is small). No gravity. The numbers are the c40 / d40 sentinel bipd's (tools/assets/probe_actor_kinds.py reads the same tag): max velocity 2.25, max sidestep velocity 1.8, acceleration 0.06,
 * deceleration 0.12; the actv `desired combat range` 5..8 wu and the actr `free flying sidestep` 2.0 wu.
 *
 * What chooses the throttle is a DEPARTURE (Dreamcast: FIREFIGHT has no encounter, no 3D firing positions and no flight navigation, which OpenCE's sentinel flies between,
 * actor_firing_position.c :598 / :2175 the flying evaluation): a sentinel that perceives its target keeps the desired combat range from it and sidesteps left and right by the free flying
 * sidestep distance; one that only knows where the target was flies there to the near edge of that range; one with no knowledge drifts back over the arena's centre. It holds an
 * altitude of its own (FFS_ALT_MIN..FFS_ALT_MAX over the floor, by its row) and never comes lower than FFS_FLOOR_CLEAR. Collision (walls, props, the barrier) is level.c's, through coll_trace. */
#ifndef DCE_FIREFIGHT_SENTINEL_H
#define DCE_FIREFIGHT_SENTINEL_H

#include <stdint.h>
#include <math.h>
#include "sh4zam/shz_sh4zam.h"
#include "firefight.h"   /* ff_hash */

#define FFS_TICK (1.0f / 30.0f)       /* TICKS_PER_SECOND */
#define FFS_VMAX 2.25f                /* bipd flying: max velocity (wu/s) */
#define FFS_VSIDE 1.8f                /* bipd flying: max sidestep velocity (wu/s), sideways and up */
#define FFS_ACC 0.06f                 /* bipd flying: acceleration (wu/s per tick) */
#define FFS_DEC 0.12f                 /* bipd flying: deceleration (wu/s per tick) */
#define FFS_RANGE_MIN 5.0f            /* actv desired combat range */
#define FFS_RANGE_MAX 8.0f
#define FFS_SIDESTEP 2.0f             /* actr free flying sidestep (wu) */
#define FFS_ALT_MIN 1.2f              /* DEPARTURE: the altitude a sentinel holds over the floor (wu), by its row */
#define FFS_ALT_MAX 2.6f
#define FFS_FLOOR_CLEAR 0.6f          /* never lower than this over the floor */
#define FFS_UP_GAIN 1.0f              /* up throttle per wu of altitude error */
#define FFS_RADIUS 0.26f              /* gameplay.c GP_SENTINEL_VOLUME_RADIUS: the sphere level.c sweeps */

enum { FFS_GOAL_NONE, FFS_GOAL_SEEN, FFS_GOAL_KNOWN };   /* nothing known (the arena's centre); the target seen now; only where it was */

typedef struct {
    float vel[3];          /* wu/s */
    float side_left;       /* wu of sidestep left before the side flips */
    float alt;             /* the altitude it holds over the floor */
    int8_t side;           /* +1 left, -1 right */
    uint8_t ready;
} ffs_t;

/* |v| that is 0 for a zero vector (shz_vec3_magnitude is NaN there: inverse square root of 0; shz_sqrtf keeps 0) */
static inline float ffs_len3(const float v[3]) { const shz_vec3_t w = shz_vec3_init(v[0], v[1], v[2]); return shz_sqrtf(shz_vec3_dot(w, w)); }
static inline float ffs_clamp1(float v) { return v < -1.0f ? -1.0f : v > 1.0f ? 1.0f : v; }

/* A fresh sentinel in spawn row `row` of a run with `seed`: still, its own altitude and first side. */
static inline void ffs_init(ffs_t *s, uint32_t seed, unsigned row) {
    const uint32_t h = ff_hash(seed ^ 0x5e17e1u, (int32_t)row, 0);
    s->vel[0] = s->vel[1] = s->vel[2] = 0.0f;
    s->alt = FFS_ALT_MIN + (FFS_ALT_MAX - FFS_ALT_MIN) * (float)(h & 1023u) * (1.0f / 1023.0f);
    s->side = (h >> 10 & 1u) ? 1 : -1;
    s->side_left = FFS_SIDESTEP;
    s->ready = 1;
}

/* The flying axes of a horizontal forward (fx, fy) (bipeds.c:1421 with global up): left = up x forward. */
static inline void ffs_axes(float fx, float fy, float left[2]) { left[0] = -fy; left[1] = fx; }

/* The throttle (forward, sideways, up) of one tick and the forward it is on. pos: the sentinel's centre; goal: what it flies at (kind FFS_GOAL_*); centre: the arena's;
 * floor_z: the floor under it. fwd: out, the horizontal unit forward the throttle is on (toward the goal; the yaw's when it is on the goal). */
static inline void ffs_throttle(const ffs_t *s, const float pos[3], int kind, const float goal[3], const float centre[2], float floor_z, float yaw, float thr[3], float fwd[2]) {
    float gx = kind == FFS_GOAL_NONE ? centre[0] : goal[0], gy = kind == FFS_GOAL_NONE ? centre[1] : goal[1];
    const float dx = gx - pos[0], dy = gy - pos[1];
    const float d = shz_sqrtf(shz_vec2_magnitude_sqr(shz_vec2_init(dx, dy)));
    if (d > 1e-3f) { fwd[0] = dx / d; fwd[1] = dy / d; }
    else { shz_sincos_t sc = shz_sincosf(yaw); fwd[0] = sc.cos; fwd[1] = sc.sin; }
    thr[0] = thr[1] = 0.0f;
    if (kind == FFS_GOAL_SEEN) {
        thr[0] = d > FFS_RANGE_MAX ? 1.0f : d < FFS_RANGE_MIN ? -1.0f : 0.0f;
        thr[1] = (float)s->side;
    } else if (kind == FFS_GOAL_KNOWN) thr[0] = d > FFS_RANGE_MIN ? 1.0f : 0.0f;
    else thr[0] = d > FFS_RANGE_MAX ? 1.0f : 0.0f;
    float want = floor_z + s->alt;
    if (kind != FFS_GOAL_NONE && goal[2] + s->alt * 0.5f > want) want = goal[2] + s->alt * 0.5f;   /* over a target standing on something higher */
    if (want < floor_z + FFS_FLOOR_CLEAR) want = floor_z + FFS_FLOOR_CLEAR;
    thr[2] = ffs_clamp1((want - pos[2]) * FFS_UP_GAIN);
}

/* One tick of the flight (bipeds.c:3856-3893 then :2390-2420): the velocity steps toward the throttle's, the displacement of the tick is returned in delta (wu). */
static inline void ffs_step(ffs_t *s, const float thr[3], const float fwd[2], float delta[3]) {
    float left[2];
    ffs_axes(fwd[0], fwd[1], left);
    const float mag = ffs_len3(thr);
    const float ds = 1.0f - (mag < 1.0f ? mag : 1.0f);
    const float acc = (1.0f - ds) * FFS_ACC + FFS_DEC * ds;   /* wu/s per tick */
    const float want[3] = { fwd[0] * FFS_VMAX * thr[0] + left[0] * FFS_VSIDE * thr[1],
                            fwd[1] * FFS_VMAX * thr[0] + left[1] * FFS_VSIDE * thr[1],
                            FFS_VSIDE * thr[2] };
    const float a[3] = { want[0] - s->vel[0], want[1] - s->vel[1], want[2] - s->vel[2] };
    const float am = ffs_len3(a);
    const float k = am > acc ? acc / am : 1.0f;
    for (int i = 0; i < 3; i++) { s->vel[i] += a[i] * k; delta[i] = s->vel[i] * FFS_TICK; }
    /* the sidestep: flips side after FFS_SIDESTEP wu sideways */
    if (thr[1] != 0.0f) {
        const float side = shz_vec2_dot(shz_vec2_init(delta[0], delta[1]), shz_vec2_init(left[0], left[1]));
        s->side_left -= side < 0.0f ? -side : side;
        if (s->side_left <= 0.0f) { s->side = (int8_t)-s->side; s->side_left = FFS_SIDESTEP; }
    }
}

/* What a wall did: the velocity loses its part into the wall's normal n (unit, facing the sentinel), and the sidestep flips when it was the sideways that hit. */
static inline void ffs_hit(ffs_t *s, const float n[3]) {
    const float into = shz_vec3_dot(shz_vec3_init(s->vel[0], s->vel[1], s->vel[2]), shz_vec3_init(n[0], n[1], n[2]));
    if (into < 0.0f) for (int i = 0; i < 3; i++) s->vel[i] -= into * n[i];
    s->side = (int8_t)-s->side; s->side_left = FFS_SIDESTEP;
}

#endif
