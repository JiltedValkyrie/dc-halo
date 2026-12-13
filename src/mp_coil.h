/* MULTIPLAYER: Halo 2 props that blow up when shot (the fusion coils). MP ELF only (level.c mp_coil_*).
 * A coil is a prop row of the arena's .pl. coil_<arena>.bin in the host folder (tools/assets/h2_coil.py) lists them:
 *   head  32 B  'DCCO', version u32 (1), types u32, coils u32, sound tag u32 (0xFFFFFFFF none), 12 B zero
 *   types x 32 B { body vitality f32, falloff f32, cutoff f32 (wu), damage lower f32, lo f32, hi f32, flags u32, 4 B zero }
 *   coils x 48 B { model tag u32, type u32, position f32 x3, box lo f32 x3, box hi f32 x3 (its own space), 4 B zero }
 * Rules (OpenCE objects/damage.c):
 *   a hit or a blast takes the scaled damage off the body (:1230-1300); a body used up is depleted (object_deplete_body
 *   :555-590) and its effect's damage part damages everything in its sphere (effects/effects.c :1737-1760 ->
 *   area_of_effect_cause_damage :1945), so coils near each other blow up in turn; the blast belongs to the effect's owner,
 *   which scenery has none of: no kill credit.
 * In the port a coil is a target of the combat world beside the vehicles (gameplay_vehicle_ops_t): the hit, the body and the
 * blast run in gameplay.c (vehicle_cause_damage, vehicle_death_blast). Its solid is a plain box in the devices table, gone
 * once it blew up. The host owns the coils: ITEMS bits from MP_ITEM_SYNC_COIL_BIT (mp_damage.h).
 * DEPARTURES: the box is the drawn model's bounds, not its collision model; the blast's fireball and scorch are the port's
 * (fx_blast, as every Halo 2 blast), the effect's light and particles are not drawn; a chain stops after GP_BLAST_DEPTH
 * blasts in one tick (gameplay.c: the coil still blows up, its blast deals no damage). */
#ifndef DCE_MP_COIL_H
#define DCE_MP_COIL_H
#include <stdint.h>
#include "sh4zam/shz_sh4zam.h"

#define MP_COIL_MAX 64u
#define MP_COIL_TYPES 4u
#define MP_COIL_HEAD_BYTES 32u
#define MP_COIL_TYPE_BYTES 32u
#define MP_COIL_ROW_BYTES 48u
#define MP_COIL_NO_SOUND 0xFFFFFFFFu
#define MP_COIL_SKIN_WU 0.01f      /* a shot meets the coil this much before its solid box */
#define MP_COIL_MATCH_WU 0.05f     /* a table row and its .pl row are this close */

typedef struct {
    float body;
    float falloff;
    float cutoff;
    float lower;
    float lo;
    float hi;
    uint32_t flags;
} mp_coil_type_t;

typedef struct {
    float health;        /* the body left: 1 whole, 0 used up */
    int16_t box;         /* its devices box, -1 none */
    int16_t placement;   /* its .pl row, -1 none */
    uint8_t type;
    uint8_t gone;        /* blew up: hidden, no box */
    uint8_t pad[2];
} mp_coil_t;

/* A world point in a box's own space (devices.c trace_boxes: rotation rows are the box axes). */
static inline shz_vec3_t mp_coil_local(const float pos[3], const float rot[9], const float p[3]) {
    const shz_vec3_t d = shz_vec3_init(p[0] - pos[0], p[1] - pos[1], p[2] - pos[2]);
    const shz_vec3_t x = shz_vec3_init(rot[0], rot[3], rot[6]);
    const shz_vec3_t y = shz_vec3_init(rot[1], rot[4], rot[7]);
    const shz_vec3_t z = shz_vec3_init(rot[2], rot[5], rot[8]);
    return shz_vec3_init(shz_vec3_dot(d, x), shz_vec3_dot(d, y), shz_vec3_dot(d, z));
}

/* The distance from a point to the box (0 inside): the blast's reach (damage.c measures to the object). */
static inline float mp_coil_distance(const float pos[3], const float rot[9],
                                     const float lo[3], const float hi[3], const float p[3]) {
    const shz_vec3_t q = mp_coil_local(pos, rot, p);
    const float at[3] = { q.x, q.y, q.z };
    float sum = 0.0f;
    for (int k = 0; k < 3; k++) {
        const float out = shz_fmaxf(shz_fmaxf(lo[k] - at[k], at[k] - hi[k]), 0.0f);
        sum = shz_fmaf(out, out, sum);
    }
    return shz_sqrtf(sum);
}

/* A ray from `from` along unit `dir` against the box grown by `grow`: 1 and *dist (wu) and the world normal of the face
 * it enters when it meets it within max_dist; a ray that starts inside meets nothing. */
static inline int mp_coil_ray(const float pos[3], const float rot[9], const float lo[3], const float hi[3],
                              const float from[3], const float dir[3], float max_dist, float grow,
                              float *dist, float normal[3]) {
    const shz_vec3_t o = mp_coil_local(pos, rot, from);
    const float zero[3] = { 0.0f, 0.0f, 0.0f };
    const shz_vec3_t v = mp_coil_local(zero, rot, dir);
    const float a[3] = { o.x, o.y, o.z };
    const float d[3] = { v.x, v.y, v.z };
    float enter = 0.0f;
    float leave = max_dist;
    int axis = -1;
    float side = 0.0f;
    for (int k = 0; k < 3; k++) {
        const float l = lo[k] - grow;
        const float h = hi[k] + grow;
        if (shz_fabsf(d[k]) < 1.0e-8f) {
            if (a[k] < l || a[k] > h)
                return 0;
            continue;
        }
        const float inv = shz_invf(d[k]);
        const float t0 = (l - a[k]) * inv;
        const float t1 = (h - a[k]) * inv;
        const float near = shz_fminf(t0, t1);
        const float far = shz_fmaxf(t0, t1);
        if (near > enter) {
            enter = near;
            axis = k;
            side = d[k] > 0.0f ? -1.0f : 1.0f;
        }
        leave = shz_fminf(leave, far);
        if (enter > leave)
            return 0;
    }
    if (axis < 0)
        return 0;
    *dist = enter;
    for (int k = 0; k < 3; k++)
        normal[k] = rot[k * 3 + axis] * side;
    return 1;
}

/* The body loses `fraction` of its maximum: 1 the moment it is used up (once), else 0. */
static inline int mp_coil_damage(mp_coil_t *c, float fraction) {
    if (c->gone || !(c->health > 0.0f) || !(fraction > 0.0f))
        return 0;
    c->health -= fraction;
    if (c->health > 0.0f)
        return 0;
    c->health = 0.0f;
    return 1;
}

#endif
