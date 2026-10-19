/* Gameplay vehicles, the Warthog core (vehicles spec P-B2, D6 and D7).  See vehicle.h for the OpenCE sources.
 *
 * Math: SH4ZAM everywhere (vectors, 3x3 matrices for the body frame and the inverse inertia, quaternions for the tyre steering and the angular step,
 * sincos, sqrt, atan2, fmod).  Hand-written code, and why:
 *   - physics_variable_speed_update(_seek) and physics_variable_position_update(_seek): scalar seek rules with no SH4ZAM equivalent.
 *   - the quaternion pair (shz_quat_from_axis_angle + shz_quat_transform_vec3) replaces matrix4x3_rotation_from_axis_and_angle in
 *     rotate_vectors3d_by_angular_velocity; tests/vehicle_test.c checks it against Rodrigues' formula (they agree), so no hand loop was needed there.
 *   - the ground adapter, the sweep bookkeeping and the suspension shift are plain scalar logic around the SH4ZAM calls.
 */
#include "vehicle.h"
#include "campaign.h"   /* campaign_label_hash: how a package names a seat */

#include <stdint.h>
#include <string.h>
#include <sh4zam/shz_sh4zam.h>

_Static_assert(sizeof(dcvh_header_t) == 52, "DCVH header");
_Static_assert(sizeof(dcvh_type_t) == 184, "DCVH type row");
_Static_assert(sizeof(dcvh_physics_t) == 152, "DCVH physics row");
_Static_assert(sizeof(dcvh_point_t) == 60, "DCVH point row");
_Static_assert(sizeof(dcvh_powered_t) == 28, "DCVH powered row");
_Static_assert(sizeof(dcvh_susp_t) == 12, "DCVH suspension row");
_Static_assert(sizeof(dcvh_seat_t) == 152, "DCVH seat row");
_Static_assert(sizeof(vehicles_t) <= 4096, "vehicles_t is copied whole into every checkpoint (SPEC D11): 4 KB at most");
_Static_assert(sizeof(dcvh_placement_t) == 44, "DCVH placement row");
_Static_assert(sizeof(dcvh_material_t) == 20, "DCVH material row");

#define NO_FOCUS_RADIUS2 1.0e30f
#define REST_POINT_V2 0.0011111111f          /* physics_compute_new: a point is at rest below this |v|^2 */
#define REST_LIN_V2 0.0011111111f            /* physics_update_new */
#define REST_ANG_V2 0.0027415568f
#define REST_LIN_A2 0.00000030864197f
#define REST_ANG_A2 0.0000030461742f
#define COAST_DAMP 0.835f                    /* slowly_stop_vehicle */

typedef struct { const vehicle_world_t *world; int traces; } sim_t;
typedef struct { int n; float angle[2], speed[2]; } drive_t;
typedef struct {
    shz_vec3_t pos, r, vel, fwd, up;
    float depth, dist, ndup;                 /* depth: signed, > 0 in contact; dist: distance from the point to the surface along its normal */
    int probed, hit, ground, rest;
} mp_t;

static inline shz_vec3_t vget(const float *a) { return shz_vec3_init(a[0], a[1], a[2]); }
static inline void vput(float *o, shz_vec3_t v) { o[0] = v.x; o[1] = v.y; o[2] = v.z; }
static inline shz_mat3x3_t frame_of(shz_vec3_t fwd, shz_vec3_t up) {
    shz_mat3x3_t m;
    m.col[0] = fwd;
    m.col[1] = shz_vec3_cross(up, fwd);      /* left = up x forward (vehicles.c vehicle_update) */
    m.col[2] = up;
    return m;
}
static inline float sqrf(float x) { return x * x; }

int vehicle_type_simulated(const dcvh_type_t *t) {
    return t->vehicle_type == 1 && !(t->type_flags & DCVH_TYPE_PHYS_OLD) && t->point_count > 0;
}

/* ---------------------------------------------------------------------------------------------------------------------------------------------
 * loading */

int vehicles_load(vehicle_defs_t *d, const void *blob, size_t size) {
    memset(d, 0, sizeof(*d));
    if (!blob) return VEHICLE_LOAD_NULL;
    if (((uintptr_t)blob & 3u) != 0) return VEHICLE_LOAD_ALIGN;
    if (size < sizeof(dcvh_header_t)) return VEHICLE_LOAD_TRUNCATED;
    const dcvh_header_t *h = (const dcvh_header_t *)blob;
    if (memcmp(h->magic, "DCVH", 4) != 0) return VEHICLE_LOAD_MAGIC;
    if (h->version != 1) return VEHICLE_LOAD_VERSION;
    const uint32_t off[10] = { h->off_types, h->off_physics, h->off_points, h->off_powered, h->off_suspension, h->off_seats, h->off_placements,
                               h->off_strings, h->off_camera_tracks, h->off_materials };
    for (int i = 0; i < 10; i++) {
        if ((off[i] & 3u) != 0 || off[i] < sizeof(dcvh_header_t) || off[i] > size) return VEHICLE_LOAD_OFFSETS;
        if (i && off[i] < off[i - 1]) return VEHICLE_LOAD_OFFSETS;
    }
    /* each table is the gap to the next offset; the strings table has no row size, the last table ends the file */
    static const uint32_t row[10] = { sizeof(dcvh_type_t), sizeof(dcvh_physics_t), sizeof(dcvh_point_t), sizeof(dcvh_powered_t), sizeof(dcvh_susp_t),
                                      sizeof(dcvh_seat_t), sizeof(dcvh_placement_t), 0, 27 * sizeof(float), sizeof(dcvh_material_t) };
    uint32_t count[10];
    for (int i = 0; i < 10; i++) {
        if (!row[i]) { count[i] = 0; continue; }
        uint32_t end = i == 9 ? (uint32_t)size : off[i + 1];
        uint32_t bytes = end - off[i];
        if (i == 9) { count[i] = h->material_count; if ((uint64_t)h->material_count * row[i] > bytes) return VEHICLE_LOAD_TABLES; continue; }
        if (bytes % row[i]) return VEHICLE_LOAD_TABLES;
        count[i] = bytes / row[i];
    }
    if (count[0] != h->type_count || count[1] != h->type_count || count[6] != h->placement_count) return VEHICLE_LOAD_TABLES;
    const uint8_t *b = (const uint8_t *)blob;
    d->blob = b; d->size = size;
    d->types = (const dcvh_type_t *)(b + off[0]);
    d->physics = (const dcvh_physics_t *)(b + off[1]);
    d->points = (const dcvh_point_t *)(b + off[2]);
    d->powered = (const dcvh_powered_t *)(b + off[3]);
    d->suspension = (const dcvh_susp_t *)(b + off[4]);
    d->seats = (const dcvh_seat_t *)(b + off[5]);
    d->placements = (const dcvh_placement_t *)(b + off[6]);
    d->camera_tracks = (const float (*)[27])(b + off[8]);
    d->materials = (const dcvh_material_t *)(b + off[9]);
    d->type_count = h->type_count; d->placement_count = h->placement_count; d->material_count = h->material_count;
    d->camera_track_count = (uint16_t)count[8];
    d->point_total = count[2]; d->powered_total = count[3]; d->susp_total = count[4]; d->seat_total = count[5];
    for (unsigned i = 0; i < d->type_count; i++) {
        const dcvh_type_t *t = &d->types[i];
        if (t->point_count > VEHICLE_MAX_POINTS || t->powered_count > VEHICLE_MAX_POINTS || t->susp_count > VEHICLE_MAX_SUSPENSION ||
            t->seat_count > VEHICLE_MAX_SEATS)
            return VEHICLE_LOAD_RANGE;
        if ((uint32_t)t->first_point + t->point_count > d->point_total || (uint32_t)t->first_powered + t->powered_count > d->powered_total ||
            (uint32_t)t->first_susp + t->susp_count > d->susp_total || (uint32_t)t->first_seat + t->seat_count > d->seat_total)
            return VEHICLE_LOAD_RANGE;
        for (unsigned k = 0; k < t->point_count; k++) {
            const dcvh_point_t *p = &d->points[t->first_point + k];
            if (p->powered_index >= (int)t->powered_count || p->friction_type > 3) return VEHICLE_LOAD_RANGE;
        }
        for (unsigned k = 0; k < t->susp_count; k++) {
            const dcvh_susp_t *s = &d->suspension[t->first_susp + k];
            if (s->point_index >= (int)t->point_count) return VEHICLE_LOAD_RANGE;
        }
        for (unsigned k = 0; k < t->seat_count; k++)
            if (d->seats[t->first_seat + k].camera_track >= (int)d->camera_track_count) return VEHICLE_LOAD_RANGE;
        if (vehicle_type_simulated(t)) {
            const dcvh_physics_t *p = &d->physics[i];
            if (!(p->mass > 0.0f) || !(p->ground_depth > 0.0f)) return VEHICLE_LOAD_PHYSICS;
        }
    }
    for (unsigned i = 0; i < d->placement_count; i++)
        if (d->placements[i].type >= d->type_count) return VEHICLE_LOAD_RANGE;
    return VEHICLE_LOAD_OK;
}

/* ---------------------------------------------------------------------------------------------------------------------------------------------
 * physics_variables.c: the speed and position seek rules (hand written, no SH4ZAM equivalent) */

/* parameters {positive_scale, negative_scale, acceleration, deceleration} = the tag's {max forward, max reverse, accel, decel}. */
static void speed_update(float *speed, const float p[4], float delta) {
    float mag = shz_fabsf(delta), acc = mag * p[2], dec = mag * p[3];
    if (delta > 0.0f) {
        if (*speed <= -dec) *speed += dec;
        else if (*speed >= 0.0f) *speed += acc;
        else *speed = (*speed / dec + 1.0f) * acc;
        if (*speed > mag * p[0]) *speed = mag * p[0];
        return;
    }
    if (delta < 0.0f) {
        if (*speed >= dec) *speed -= dec;
        else if (*speed <= 0.0f) *speed -= acc;
        else *speed = (*speed / dec - 1.0f) * acc;
        if (*speed < -mag * p[1]) *speed = -mag * p[1];
    }
}

static int speed_seek(float *speed, const float p[4], float target, float delta) {
    if (*speed > target) {
        speed_update(speed, p, -delta);
        if (*speed <= target) { *speed = target; return 1; }
    } else if (*speed < target) {
        speed_update(speed, p, delta);
        if (*speed >= target) { *speed = target; return 1; }
    } else return 1;
    return 0;
}

/* limits[0] upper, limits[1] lower, no wrap (the jeep turn). */
static int position_seek(float *position, float upper, float lower, float target, float delta) {
    float direction = target - *position;
    if (direction != 0.0f) {
        direction = direction > 0.0f ? 1.0f : -1.0f;
        *position += direction * delta;
        if (*position < lower) *position = lower;
        else if (*position > upper) *position = upper;
        float after = target - *position;
        if (after != 0.0f) after = after > 0.0f ? 1.0f : -1.0f;
        if (after == direction) return 0;
    }
    *position = target;
    return 1;
}

/* ---------------------------------------------------------------------------------------------------------------------------------------------
 * orientation */

/* physics.c rotate_vectors3d_by_angular_velocity: the angular velocity is a rotation vector per tick (axis * angle). */
static void rotate_by_angular_velocity(const float f[3], const float u[3], const float w[3], float fo[3], float uo[3]) {
    shz_vec3_t wv = vget(w);
    float mag = shz_sqrtf(shz_vec3_magnitude_sqr(wv));
    if (mag != 0.0f) {
        shz_quat_t q = shz_quat_from_axis_angle(shz_vec3_scale(wv, shz_invf(mag)), mag);
        shz_vec3_t nf = shz_vec3_normalize_safe(shz_quat_transform_vec3(q, vget(f)));
        shz_vec3_t nu = shz_quat_transform_vec3(q, vget(u));
        nu = shz_vec3_add(nu, shz_vec3_scale(nf, -shz_vec3_dot(nu, nf)));
        vput(fo, nf); vput(uo, shz_vec3_normalize_safe(nu));
    } else {
        memcpy(fo, f, 12); memcpy(uo, u, 12);
    }
}

/* The port's placement convention (level.c rotation()): Rz(yaw) * Ry(pitch) * Rx(roll); forward is the first column, up the third. */
static void euler_axes(const float rot[3], float fwd[3], float up[3]) {
    shz_sincos_t y = shz_sincosf(rot[0]), p = shz_sincosf(rot[1]), r = shz_sincosf(rot[2]);
    fwd[0] = y.cos * p.cos; fwd[1] = y.sin * p.cos; fwd[2] = -p.sin;
    up[0] = y.cos * p.sin * r.cos + y.sin * r.sin;
    up[1] = y.sin * p.sin * r.cos - y.cos * r.sin;
    up[2] = p.cos * r.cos;
}

/* ---------------------------------------------------------------------------------------------------------------------------------------------
 * ground adapter (spec D7 step 2, adaptation 3) */

static int world_trace(sim_t *sim, const float a[3], const float b[3], float radius, vehicle_hit_t *h) {
    sim->traces++;
    h->fraction = 1.0f; h->normal[0] = h->normal[1] = 0.0f; h->normal[2] = 1.0f; h->material = VEHICLE_MATERIAL_NONE;
    if (!sim->world || !sim->world->trace) return 0;
    return sim->world->trace(sim->world->ctx, a, b, radius, h);
}

/* OpenCE compute_ground_plane gathers every collision feature inside the point's sphere (collision_get_features_in_sphere + collision_features_test_point)
 * and takes the nearest plane.  The port has no feature query, only coll_trace, so the contact is found with ONE vertical point ray from p + z*radius down
 * to p - z*max(radius, reach) (reach: how far the suspension row of this point looks, so the suspension shift needs no extra ray).  With h the height of
 * p over the hit and n the surface normal, the plane is h*n.z from p along its normal and the sphere of the point penetrates it by
 *     depth = radius - h*n.z      (positive in contact; a point below the surface, h < 0, is handled because the ray starts above it).
 * Why a point ray and not the spec's first idea, a swept sphere (spec D7 step 2, review log row 59): coll_trace sweeps a sphere as 12 equator points plus
 * 2 poles, which (a) costs 14 BSP descents per call instead of 1, (b) puts the first hit at the pole, so depth = (radius - h) * n.z is too small on
 * a slope, and (c) reports a MISS for a pole that starts inside solid, so a tyre that sank below the surface lost its spring and fell through.
 * Remaining difference from OpenCE: a tyre hanging over an edge or against a step has no contact until the ray under its centre hits (the sphere/edge
 * features are dropped); walls have no spring, the sweep of physics_update_new stops the body.  A trace that reports fraction 0 (a world that
 * flags a start inside solid) is read as full penetration with the reported normal, else straight up. */
static __attribute__((noinline)) int ground_probe(sim_t *sim, shz_vec3_t p, float radius, float reach, shz_vec3_t *n, float *depth, float *dist, uint8_t *material) {
    float down = reach > radius ? reach : radius;
    float a[3] = { p.x, p.y, p.z + radius }, b[3] = { p.x, p.y, p.z - down };
    vehicle_hit_t h;
    if (!world_trace(sim, a, b, 0.0f, &h) || h.fraction >= 1.0f) return 0;
    *material = h.material;
    shz_vec3_t hn = vget(h.normal);
    float len2 = shz_vec3_magnitude_sqr(hn);
    int valid = len2 > 0.5f && len2 < 1.5f && hn.z > 0.05f;
    if (h.fraction <= 0.0f) {
        *n = valid ? hn : shz_vec3_init(0.0f, 0.0f, 1.0f);
        *depth = radius;
        *dist = 0.0f;
        return 1;
    }
    if (!valid) return 0;                                /* a wall or a ceiling under the ray is no ground */
    *n = hn;
    float height = p.z - (a[2] + (b[2] - a[2]) * h.fraction);
    *dist = height * hn.z;
    *depth = radius - *dist;
    return 1;
}

static __attribute__((noinline)) shz_vec3_t friction_evaluate(int type, float par, float perp, shz_vec3_t f, shz_vec3_t fwd, shz_vec3_t up) {
    shz_vec3_t axis;
    switch (type) {
    case 1: axis = fwd; break;
    case 2: axis = shz_vec3_cross(up, fwd); break;
    case 3: axis = up; break;
    default: return f;                       /* point friction: unchanged */
    }
    shz_vec3_t parallel = shz_vec3_scale(axis, shz_vec3_dot(f, axis));
    shz_vec3_t perpendicular = shz_vec3_sub(f, parallel);
    return shz_vec3_add(shz_vec3_scale(parallel, par), shz_vec3_scale(perpendicular, perp));
}

static float pin_fraction(float value, float begin, float end) {
    if (begin < end) {
        if (value <= begin) return 0.0f;
        if (value >= end) return 1.0f;
        return (value - begin) / (end - begin);
    }
    if (value <= end) return 1.0f;
    if (value >= begin) return 0.0f;
    return (begin - value) / (begin - end);
}

static void make_drive(const dcvh_type_t *t, const vehicle_t *v, drive_t *d) {
    /* update_human_jeep_physics: with exactly two powered mass points the front one steers by +turn and the rear one counter-steers by -turn
     * (the quaternion (0, 0, sin(turn/2), cos(turn/2)) is a rotation of `turn` about the vertical; the matrix transpose OpenCE applies afterwards
     * is a convention of its row-vector matrices.  The sign is fixed by the physical result and tested: a positive turn yaws the vehicle left). */
    d->n = 0;
    if (t->powered_count == 2) {
        d->n = 2;
        d->angle[0] = v->turn; d->angle[1] = -v->turn;
        d->speed[0] = d->speed[1] = v->speed;
    }
}

/* The tyre steering: the forward and up of a powered point turned about the vertical by `angle` (OpenCE: the quaternion (0, 0, sin(a/2), cos(a/2))
 * of update_human_jeep_physics, which is this rotation).  shz_vec3_rotate_z instead of the quaternion pair: sh-elf gcc 14 cannot allocate registers
 * for shz_quat_transform_vec3 (fixed fr0..fr15 asm) when it is inlined into the point loop (internal compiler error in reload), and a rotation about
 * +z needs no quaternion.  noinline for the same reason as point_forces. */
static __attribute__((noinline)) void steer_axes(float angle, shz_vec3_t *lf, shz_vec3_t *lu) {
    *lf = shz_vec3_rotate_z(*lf, angle);
    *lu = shz_vec3_rotate_z(*lu, angle);
}

/* One mass point of physics.c physics_compute_new: its place, the ground contact and the force and torque it adds.  A function of its own (noinline)
 * because the sh-elf gcc 14 hits an internal compiler error in the reload pass ("gen_reg_rtx") when the whole point loop sits in one function with the
 * SH4ZAM inline vector code and -ffast-math: a small function leaves the register allocator room (Dreamcast build constraint, no behaviour change). */
typedef struct {
    const vehicle_defs_t *defs;
    const dcvh_type_t *t;
    const dcvh_physics_t *ph;
    const drive_t *drv;
    shz_mat3x3_t F;
    shz_vec3_t com, vel, ang;
} point_ctx_t;

static __attribute__((noinline)) void point_forces(const point_ctx_t *c, const dcvh_point_t *d, float reach, sim_t *sim, mp_t *m, shz_vec3_t *force_out) {
    const vehicle_defs_t *defs = c->defs;
    const dcvh_physics_t *ph = c->ph;
    const drive_t *drv = c->drv;
    const dcvh_type_t *t = c->t;
    shz_vec3_t zaxis = shz_vec3_init(0.0f, 0.0f, 1.0f);
    memset(m, 0, sizeof(*m));
    m->r = shz_mat3x3_transform_vec3(&c->F, shz_vec3_sub(vget(d->position), vget(ph->com)));
    m->pos = shz_vec3_add(c->com, m->r);
    m->vel = shz_vec3_add(c->vel, shz_vec3_cross(c->ang, m->r));
    shz_vec3_t lf = vget(d->forward), lu = vget(d->up);
    int pw = (d->powered_index >= 0 && d->powered_index < drv->n) ? d->powered_index : -1;
    if (pw >= 0) steer_axes(drv->angle[pw], &lf, &lu);
    m->fwd = shz_mat3x3_transform_vec3(&c->F, lf);
    m->up = shz_mat3x3_transform_vec3(&c->F, lu);

    shz_vec3_t force = shz_vec3_fill(0.0f);
    shz_vec3_t n = zaxis;
    float depth = 0.0f;
    uint8_t material = VEHICLE_MATERIAL_NONE;
    m->probed = 1;
    float dist = 1.0e9f;
    m->hit = ground_probe(sim, m->pos, d->radius, reach, &n, &depth, &dist, &material);
    m->depth = m->hit ? depth : -d->radius;
    m->dist = dist;
    m->ndup = m->hit ? shz_vec3_dot(n, m->up) : 1.0f;
    if (m->hit && depth > 0.0f) {
        float gfriction = ph->ground_friction, k1 = ph->ground_k1, k0 = ph->ground_k0, gdepth = ph->ground_depth, damp = ph->ground_damp;
        if (material < defs->material_count) {
            const dcvh_material_t *mt = &defs->materials[material];   /* every scale > 0 applies, whatever the material (physics_compute_new) */
            if (mt->friction_scale > 0.0f && ph->mass <= 7500.0f) gfriction *= mt->friction_scale;
            if (mt->normal_k1_scale > 0.0f) k1 *= mt->normal_k1_scale;
            if (mt->normal_k0_scale > 0.0f) k0 *= mt->normal_k0_scale;
            if (mt->depth_scale > 0.0f) gdepth *= mt->depth_scale;
            if (mt->damp_fraction_scale > 0.0f) damp *= mt->damp_fraction_scale;
        }
        float nv = shz_vec3_dot(m->vel, n);
        float nmag = ph->mass * (VEHICLE_GRAVITY / gdepth * depth - nv * damp);
        shz_vec3_t normal_force = shz_vec3_scale(n, nmag);
        shz_vec3_t vrel = shz_vec3_add(shz_vec3_scale(n, -nv), m->vel);
        float gscale = -d->mass * gfriction;
        shz_vec3_t friction = shz_vec3_scale(vrel, gscale);
        if (pw >= 0 && (defs->powered[t->first_powered + pw].flags & 1u) && drv->speed[pw] != 0.0f) {
            float fraction = pin_fraction(n.z, k0, k1);
            float alignment = shz_clampf(shz_vec3_dot(m->up, n), 0.0f, 1.0f);
            float weight = alignment * alignment * fraction * fraction * gscale;
            shz_vec3_t powered_v = shz_vec3_scale(m->fwd, -drv->speed[pw]);
            shz_vec3_t projected = shz_vec3_add(shz_vec3_scale(n, -shz_vec3_dot(powered_v, n)), powered_v);
            friction = shz_vec3_add(friction, shz_vec3_scale(projected, weight));
        }
        friction = friction_evaluate(d->friction_type, d->friction_par, d->friction_perp, friction, m->fwd, m->up);
        force = shz_vec3_add(normal_force, friction);
    }
    shz_vec3_t air = shz_vec3_scale(m->vel, -d->mass * ph->air_friction);
    force = shz_vec3_add(force, friction_evaluate(d->friction_type, d->friction_par, d->friction_perp, air, m->fwd, m->up));
    m->ground = m->hit && depth > 0.0f;
    m->rest = shz_vec3_magnitude_sqr(m->vel) < REST_POINT_V2;
    *force_out = force;
}

/* physics.c physics_compute_new for the mass point solver (radius <= 0).  Water is not modelled (adaptation 5). */
static void compute_forces(const vehicle_defs_t *defs, const dcvh_type_t *t, const dcvh_physics_t *ph, const vehicle_t *v, const drive_t *drv,
                           sim_t *sim, mp_t *mp, shz_vec3_t *total_force, shz_vec3_t *total_torque) {
    const dcvh_point_t *pts = defs->points + t->first_point;
    point_ctx_t c = { defs, t, ph, drv, frame_of(vget(v->forward), vget(v->up)), vget(v->com), vget(v->vel), vget(v->ang) };
    shz_vec3_t force_sum = shz_vec3_init(0.0f, 0.0f, -ph->mass * ph->gravity_scale * VEHICLE_GRAVITY), torque_sum = shz_vec3_fill(0.0f);
    float reach[VEHICLE_MAX_POINTS];                     /* how far below the point the ground ray looks: the point's radius, or the suspension extension */
    for (unsigned i = 0; i < t->point_count; i++) reach[i] = pts[i].radius;
    for (unsigned k = 0; k < t->susp_count && k < VEHICLE_MAX_SUSPENSION; k++) {
        const dcvh_susp_t *su = &defs->suspension[t->first_susp + k];
        if (su->point_index >= 0 && su->point_index < (int)t->point_count && -su->extension > reach[su->point_index]) reach[su->point_index] = -su->extension;
    }
    for (unsigned i = 0; i < t->point_count; i++) {
        shz_vec3_t force;
        point_forces(&c, &pts[i], reach[i], sim, &mp[i], &force);
        force_sum = shz_vec3_add(force_sum, force);
        torque_sum = shz_vec3_add(torque_sum, shz_vec3_cross(mp[i].r, force));
    }
    *total_force = force_sum;
    *total_torque = torque_sum;
}

/* ---------------------------------------------------------------------------------------------------------------------------------------------
 * units/vehicles.c update_suspension without rays: the four rays of OpenCE start `compression - extent` above the point along its up and reach
 * `extension` below it (the com.z terms of the tag cancel); the tyre ground sweep already measured the gap to the surface up to 2*radius below the
 * point, which covers the reach, so the shift comes from it (spec D7 HYPOTHESIS, visual only). */

static uint8_t quantize_byte(float x) {
    if (x <= 0.0f) return 0;
    if (x >= 1.0f) return 255;
    return (uint8_t)(x * 255.0f);
}

static void suspension_update(const vehicle_defs_t *defs, vehicle_t *v, const dcvh_type_t *t, const mp_t *mp) {
    unsigned n = t->susp_count < VEHICLE_MAX_SUSPENSION ? t->susp_count : VEHICLE_MAX_SUSPENSION;
    for (unsigned s = 0; s < n; s++) {
        const dcvh_susp_t *su = &defs->suspension[t->first_susp + s];
        if (su->point_index < 0 || su->point_index >= (int)t->point_count || su->clip < 0) continue;
        if (mp) {
            const mp_t *m = &mp[su->point_index];
            float extent = su->extension - su->compression;
            float s0 = su->compression - extent, s1 = s0 + 2.0f * extent;
            float tt = 1.0f;
            if (m->hit && s1 != s0) {
                float ground = -(m->dist / (m->ndup > 0.05f ? m->ndup : 0.05f));
                tt = shz_clampf((ground - s0) / (s1 - s0), 0.0f, 1.0f);
            }
            v->susp_goal[s] = quantize_byte(2.0f * (1.0f - tt));
        }
        float shift = v->susp_goal[s] * (1.0f / 255.0f), current = v->susp[s] * (1.0f / 255.0f);
        v->susp[s] = quantize_byte((shift + current) * 0.5f);
    }
}

/* physics_update_new: the object is at rest when EVERY mass point is at rest (|v|^2 < 0.0011111), at least 3 points are on the ground, no point
 * is on a volatile surface (v1 treats none as volatile, spec D7 step 7), and the body's own velocities and accelerations are under the limits. */
int vehicle_rest_test(int rest_points, int points, int ground_points, float lin_v2, float ang_v2, float lin_a2, float ang_a2) {
    return rest_points == points && ground_points >= 3 && lin_v2 <= REST_LIN_V2 && ang_v2 <= REST_ANG_V2 && lin_a2 <= REST_LIN_A2 && ang_a2 <= REST_ANG_A2;
}

/* ---------------------------------------------------------------------------------------------------------------------------------------------
 * physics_update_new for one jeep tick */

static void physics_step(const vehicle_defs_t *defs, vehicle_t *v, const dcvh_type_t *t, sim_t *sim) {
    const dcvh_physics_t *ph = &defs->physics[v->type];
    const dcvh_point_t *pts = defs->points + t->first_point;
    drive_t drv;
    mp_t mp[VEHICLE_MAX_POINTS];
    shz_vec3_t tf, tt;

    /* update_human_jeep_physics: the wheel angle follows the speed */
    if (t->wheel_circumference > 0.0f) {
        v->wheel = shz_fmodf(v->wheel + v->speed, t->wheel_circumference);
        if (v->wheel < 0.0f) v->wheel += t->wheel_circumference;
    }
    make_drive(t, v, &drv);
    compute_forces(defs, t, ph, v, &drv, sim, mp, &tf, &tt);
    /* vehicle.collision_force / torque are zero (vehicle-vehicle contact is dropped, adaptation 5); no magic force for the jeep */

    shz_vec3_t lin_acc = shz_vec3_scale(tf, shz_invf(ph->mass));
    shz_vec3_t lin_vel = shz_vec3_add(lin_acc, vget(v->vel));
    shz_vec3_t position = shz_vec3_add(vget(v->com), lin_vel);

    shz_mat3x3_t F = frame_of(vget(v->forward), vget(v->up)), Ib;
    for (int c = 0; c < 3; c++)
        for (int r = 0; r < 3; r++) Ib.elem2D[c][r] = ph->inertia_inverse[r * 3 + c];
    /* alpha = F * Iinv * F^T * torque (physics_update_new) */
    shz_vec3_t body = shz_mat3x3_transform_vec3_transpose(&F, tt);
    shz_vec3_t ang_acc = shz_mat3x3_transform_vec3(&F, shz_mat3x3_transform_vec3(&Ib, body));
    shz_vec3_t ang_vel = shz_vec3_add(ang_acc, vget(v->ang));

    float fwd[3], up[3], tmp[3];
    vput(tmp, ang_vel);
    rotate_by_angular_velocity(v->forward, v->up, tmp, fwd, up);
    vput(v->vel, lin_vel);
    vput(v->ang, ang_vel);

    /* sweep: up to VEHICLE_SWEEP_PASSES passes (OpenCE 4), each keeps the worst hit of every point's path from its old to its new position */
    for (int pass = 0; pass < VEHICLE_SWEEP_PASSES; pass++) {
        shz_mat3x3_t NF = frame_of(vget(fwd), vget(up));
        int found = 0;
        float worst_t = 2.0f, worst_n[3] = { 0, 0, 1 };
        shz_vec3_t worst_delta = shz_vec3_fill(0.0f);
        for (unsigned i = 0; i < t->point_count; i++) {
            shz_vec3_t swept = shz_vec3_add(position, shz_mat3x3_transform_vec3(&NF, shz_vec3_sub(vget(pts[i].position), vget(ph->com))));
            shz_vec3_t delta = shz_vec3_sub(swept, mp[i].pos);
            if (shz_vec3_magnitude_sqr(delta) < 1.0e-12f) continue;   /* a point that does not move cannot hit anything front-facing */
            float a[3], b[3];
            vput(a, mp[i].pos); vput(b, swept);
            vehicle_hit_t h;
            if (!world_trace(sim, a, b, 0.0f, &h) || h.fraction >= 1.0f) continue;
            /* _collision_test_front_facing_surfaces_bit: a surface the path leaves does not count */
            if (shz_vec3_dot(delta, vget(h.normal)) >= 0.0f) continue;
            if (!found || worst_t > h.fraction) {
                found = 1; worst_t = h.fraction; worst_delta = delta;
                memcpy(worst_n, h.normal, 12);
            }
        }
        if (!found) break;
        shz_vec3_t n = vget(worst_n);
        float n_delta = shz_vec3_dot(worst_delta, n);
        float epsilon = n_delta != 0.0f ? 0.0078125f / shz_fabsf(n_delta) : 0.03125f;
        float s = worst_t - epsilon;
        if (s < 0.0f) s = 0.0f;
        float n_vel = shz_vec3_dot(n, lin_vel);
        if (n_vel < 0.0f) {
            /* PHYSICS_POINT_FROM_LINE3D(v, n, (t-1) n.v, v): v + n (t-1) (n.v), so the into-surface part of v shrinks to t of itself (the spec text
             * had the opposite sign: review log row 58) */
            lin_vel = shz_vec3_add(lin_vel, shz_vec3_scale(n, (s - 1.0f) * n_vel));
            vput(v->vel, lin_vel);
            position = shz_vec3_add(vget(v->com), lin_vel);
        }
        ang_vel = shz_vec3_scale(ang_vel, s);
        vput(v->ang, ang_vel);
        vput(tmp, ang_vel);
        rotate_by_angular_velocity(v->forward, v->up, tmp, fwd, up);
        /* After the last pass the corrected state is applied (OpenCE would leave the position unchanged when every pass hit; DC adaptation 4). */
    }
    vput(v->com, position);
    memcpy(v->forward, fwd, 12);
    memcpy(v->up, up, 12);

    int rest_points = 0, ground = 0;
    for (unsigned i = 0; i < t->point_count; i++) { rest_points += mp[i].rest; ground += mp[i].ground; }
    v->ground_points = (uint8_t)ground;
    v->at_rest = (uint8_t)vehicle_rest_test(rest_points, (int)t->point_count, ground, shz_vec3_magnitude_sqr(lin_vel), shz_vec3_magnitude_sqr(ang_vel),
                                            shz_vec3_magnitude_sqr(lin_acc), shz_vec3_magnitude_sqr(ang_acc));

    /* compute_airborne_ticks */
    if (v->airborne_ticks < 0xff) v->airborne_ticks++;
    if (ground) {
        v->airborne_ticks = 0;
        if (v->on_ground_ticks < 0xff) v->on_ground_ticks++;
    } else v->on_ground_ticks = 0;

    suspension_update(defs, v, t, mp);
}

/* units/vehicles.c slowly_stop_vehicle */
static void slowly_stop(vehicle_t *v) {
    v->stop_time--;
    shz_vec3_t vel = shz_vec3_scale(vget(v->vel), COAST_DAMP), ang = shz_vec3_scale(vget(v->ang), COAST_DAMP);
    shz_vec3_t position = shz_vec3_add(vget(v->com), vel);
    float fwd[3], up[3], a[3];
    vput(a, ang);
    rotate_by_angular_velocity(v->forward, v->up, a, fwd, up);
    if (!v->stop_time) { vel = shz_vec3_fill(0.0f); ang = shz_vec3_fill(0.0f); }
    vput(v->vel, vel); vput(v->ang, ang);
    vput(v->com, position);
    memcpy(v->forward, fwd, 12); memcpy(v->up, up, 12);
}

/* ---------------------------------------------------------------------------------------------------------------------------------------------
 * units/vehicles.c vehicle_update */

static void vehicle_tick(const vehicle_defs_t *defs, vehicle_t *v, const vehicle_control_t *ctl, sim_t *sim, int allow_physics) {
    const dcvh_type_t *t = &defs->types[v->type];
    if (!vehicle_type_simulated(t)) return;              /* phase C vehicles are kinematic: nothing moves them here */

    if (v->parent) {                                     /* a carried vehicle zeroes its velocities and skips physics */
        memset(v->vel, 0, 12); memset(v->ang, 0, 12);
        v->at_rest = 0;
        return;
    }
    /* unit_update: the vehicle copies its driver's control; no driver = zero throttle.  seat_power ramps by 1/(powerup * 30). */
    if (v->driver >= 0 && ctl) {
        v->throttle_i = ctl->throttle_i; v->throttle_j = ctl->throttle_j;
        memcpy(v->facing, ctl->facing, 12);
        if (ctl->flags & VEHICLE_CTL_CROUCH) v->flags |= VEH_F_CROUCH; else v->flags &= ~VEH_F_CROUCH;
    } else {
        v->throttle_i = v->throttle_j = 0.0f;
        memset(v->facing, 0, 12);                        /* HYPOTHESIS: an empty seat leaves desired_facing_vector zero, so the steering angle is 0 */
        v->flags &= ~VEH_F_CROUCH;
    }
    {
        float target = v->driver >= 0 ? 1.0f : 0.0f;
        float up_rate = t->powered_seat_up > 0.0f ? 1.0f / (t->powered_seat_up * 30.0f) : 1.0f;
        float down_rate = t->powered_seat_down > 0.0f ? 1.0f / (t->powered_seat_down * 30.0f) : 1.0f;
        float *sp = &v->seat_power[0];
        if (*sp < target) { *sp += up_rate; if (*sp > target) *sp = target; }
        else if (*sp > target) { *sp -= down_rate; if (*sp < target) *sp = target; }
    }

    int opposes = (v->throttle_i > 0.0f && v->speed < 0.0f) || (v->throttle_i < 0.0f && v->speed > 0.0f);
    int brake = (ctl && v->driver >= 0 && (ctl->flags & VEHICLE_CTL_JUMP)) || ((t->vehicle_flags & (1u << 4)) && opposes);
    if (brake) v->flags |= VEH_F_BRAKE; else v->flags &= ~VEH_F_BRAKE;

    {   /* steering_angle = atan2(dot(left, desired), dot(desired, forward)); left = up x forward.  Steering follows the LOOK vector. */
        shz_vec3_t left = shz_vec3_cross(vget(v->up), vget(v->forward)), want = vget(v->facing);
        v->steering_angle = shz_atan2f(shz_vec3_dot(left, want), shz_vec3_dot(want, vget(v->forward)));
    }
    /* The upend block: upending_type is never assigned in this source (spec evidence row), so it only resets. */
    v->upending_ticks = 0; v->upending_type = 0; v->flags &= ~VEH_F_UPEND;

    {
        const float speed_params[4] = { t->max_fwd, t->max_rev, t->accel, t->decel };
        const float slide_params[4] = { t->slide_max_left, t->slide_max_right, t->slide_accel, t->slide_decel };
        if (v->flags & VEH_F_BRAKE) speed_seek(&v->speed, speed_params, 0.0f, 1.0f);
        else {
            speed_seek(&v->speed, speed_params, v->throttle_i, 1.0f);   /* the throttle IS the target speed in wu/tick, clamped by the maximum */
            speed_seek(&v->slide, slide_params, v->throttle_j, 1.0f);
        }
        float desired = v->speed < 0.0f ? -v->steering_angle : v->steering_angle;
        if (desired < t->turn_right) desired = t->turn_right;       /* turn_right is the lower limit (negative), turn_left the upper */
        else if (desired > t->turn_left) desired = t->turn_left;
        position_seek(&v->turn, t->turn_left, t->turn_right, desired, t->turn_rate * (1.0f / 30.0f));
    }
    /* the wake rule: any of the definition's wake flags with a non-zero value clears the at-rest state (Warthog flags 3281: bit 0, the speed) */
    if (((t->vehicle_flags & 1u) && v->speed != 0.0f) || ((t->vehicle_flags & 2u) && v->turn != 0.0f) ||
        ((t->vehicle_flags & 4u) && v->seat_power[0] != 0.0f) || ((t->vehicle_flags & 8u) && v->seat_power[1] != 0.0f) ||
        ((t->vehicle_flags & 32u) && v->slide != 0.0f))
        v->at_rest = 0;

    if (!v->at_rest) {
        if (!allow_physics) return;                      /* outside the simulation set (D13): the pose holds */
        physics_step(defs, v, t, sim);
        if (v->at_rest) v->stop_time = VEHICLE_STOP_TIME;
    } else if (v->stop_time > 0) {
        slowly_stop(v);
        suspension_update(defs, v, t, NULL);
    }
}

/* ---------------------------------------------------------------------------------------------------------------------------------------------
 * the table */

void vehicles_init(vehicles_t *vs) {
    memset(vs, 0, sizeof(*vs));
    vs->last_evicted_placement = -1;
    vs->last_exit_vehicle = -1;
}

void vehicle_destroy(vehicles_t *vs, int vi) {
    if (vi >= 0 && vi < VEHICLE_MAX) memset(&vs->v[vi], 0, sizeof(vs->v[vi]));
}

int vehicle_find_placement(const vehicles_t *vs, int placement) {
    for (int i = 0; i < VEHICLE_MAX; i++)
        if (vs->v[i].created && vs->v[i].placement == placement) return i;
    return -1;
}

void vehicle_wake(vehicles_t *vs, int vi) {
    if (vi < 0 || vi >= VEHICLE_MAX || !vs->v[vi].created) return;
    vs->v[vi].at_rest = 0;
    vs->v[vi].air_ticks = 0;
}

int vehicle_occupied(const vehicle_t *v) {
    if (v->driver >= 0 || v->gunner >= 0) return 1;
    for (int s = 0; s < VEHICLE_MAX_SEATS; s++) if (v->rider[s]) return 1;
    return 0;
}

static int is_carrier(const vehicles_t *vs, int vi) {
    for (int i = 0; i < VEHICLE_MAX; i++) if (vs->v[i].created && vs->v[i].parent == vi + 1) return 1;
    return 0;
}

static float dist2_focus(const vehicles_t *vs, const vehicle_t *v) {
    if (!vs->has_focus) return 0.0f;
    return sqrf(v->com[0] - vs->focus[0]) + sqrf(v->com[1] - vs->focus[1]) + sqrf(v->com[2] - vs->focus[2]);
}

/* D13: which vehicles run physics this tick.  Occupied vehicles always; then the nearest in-range vehicles that are not at rest up to
 * VEHICLE_MAX_AWAKE; a vehicle that is not on the ground (fewer than 3 contacts) keeps running for VEHICLE_AIR_SETTLE_TICKS so it never floats. */
static uint32_t select_awake(vehicles_t *vs, const vehicle_defs_t *defs) {
    uint32_t mask = 0;
    int slots = VEHICLE_MAX_AWAKE;
    int cand[VEHICLE_MAX], nc = 0;
    float cd[VEHICLE_MAX];
    for (int i = 0; i < VEHICLE_MAX; i++) {
        vehicle_t *v = &vs->v[i];
        if (!v->created || v->parent || !vehicle_type_simulated(&defs->types[v->type])) continue;
        if (v->driver >= 0) { mask |= 1u << i; slots--; v->air_ticks = 0; continue; }
        if (v->at_rest) continue;
        float d2 = dist2_focus(vs, v);
        if (!vs->has_focus || d2 <= sqrf(VEHICLE_SIM_RADIUS)) { cand[nc] = i; cd[nc++] = d2; }
        else if (v->ground_points < 3 && v->air_ticks < VEHICLE_AIR_SETTLE_TICKS) { mask |= 1u << i; v->air_ticks++; }
    }
    for (int k = 0; k < nc; k++) {                       /* nearest first (selection by repeated minimum: at most VEHICLE_MAX entries) */
        int best = -1;
        for (int j = 0; j < nc; j++) if (cand[j] >= 0 && (best < 0 || cd[j] < cd[best])) best = j;
        if (best < 0) break;
        int i = cand[best];
        cand[best] = -1;
        if (slots > 0) { mask |= 1u << i; slots--; vs->v[i].air_ticks = 0; }
        else if (vs->v[i].ground_points < 3 && vs->v[i].air_ticks < VEHICLE_AIR_SETTLE_TICKS) { mask |= 1u << i; vs->v[i].air_ticks++; }
    }
    return mask;
}

static void seat_tick(vehicle_t *v);

/* The vehicle the budget never holds: a driver, or the player in any seat (the occupied vehicle keeps the gameplay of D13 intact). */
static int budget_exempt(const vehicle_t *v) {
    if (v->driver >= 0) return 1;
    for (int s = 0; s < VEHICLE_MAX_SEATS; s++) if (v->rider[s] == 1) return 1;
    return 0;
}

int vehicles_update_budget(vehicles_t *vs, const vehicle_defs_t *defs, const vehicle_world_t *world, const vehicle_control_t ctl[VEHICLE_MAX], const float focus[3],
                           int *budget) {
    sim_t sim = { world, 0 };
    vs->tick++;
    if (focus) { memcpy(vs->focus, focus, 12); vs->has_focus = 1; }
    uint32_t awake = select_awake(vs, defs);
    for (int pass = 0; pass < 2; pass++) {               /* pass 0: the player's vehicle, which is charged first; pass 1: the rest, which the budget can hold */
        for (int i = 0; i < VEHICLE_MAX; i++) {
            vehicle_t *v = &vs->v[i];
            if (!v->created || budget_exempt(v) != (pass == 0)) continue;
            int run = (int)((awake >> i) & 1u);
            int before = sim.traces;
            seat_tick(v);
            if (pass == 1 && run && !v->at_rest && budget && *budget < VEHICLE_TICK_TRACES) { run = 0; vs->budget_skips++; }
            vehicle_tick(defs, v, ctl ? &ctl[i] : NULL, &sim, run);
            if (budget) *budget -= sim.traces - before;
        }
    }
    return sim.traces;
}

int vehicles_update(vehicles_t *vs, const vehicle_defs_t *defs, const vehicle_world_t *world, const vehicle_control_t ctl[VEHICLE_MAX], const float focus[3]) {
    return vehicles_update_budget(vs, defs, world, ctl, focus, NULL);
}

int vehicles_advance(vehicles_t *vs, const vehicle_defs_t *defs, const vehicle_world_t *world, const vehicle_control_t ctl[VEHICLE_MAX], const float focus[3],
                     float dt, float *accum, int *traces) {
    int steps = 0, made = 0, budget = VEHICLE_TRACE_BUDGET;
    if (dt > VEHICLE_STEP * VEHICLE_MAX_STEPS) dt = VEHICLE_STEP * VEHICLE_MAX_STEPS;
    *accum += dt;
    while (*accum + 0.000001f >= VEHICLE_STEP && steps < VEHICLE_MAX_STEPS) {
        *accum -= VEHICLE_STEP;
        if (*accum < 0.0f) *accum = 0.0f;
        made += vehicles_update_budget(vs, defs, world, ctl, focus, &budget);
        steps++;
    }
    if (traces) *traces = made;
    return steps;
}

/* ---------------------------------------------------------------------------------------------------------------------------------------------
 * create */

static int pick_eviction(const vehicles_t *vs, uint32_t protect) {
    int best = -1;
    for (int i = 0; i < VEHICLE_MAX; i++) {
        const vehicle_t *v = &vs->v[i];
        if (!v->created || vehicle_occupied(v) || v->parent || is_carrier(vs, i) || ((protect >> i) & 1u)) continue;
        if (best < 0 || v->serial < vs->v[best].serial) best = i;
    }
    return best;
}

/* D6 settle-on-create for a vehicle outside the simulation set: one downward trace from the centre of mass, the vehicle placed at its resting
 * height with the equilibrium penetration shared by its lowest points, at rest.  Returns 0 when there is no ground within VEHICLE_DROP_MAX (the
 * vehicle then keeps simulating under the mid-air rule). */
static int drop_to_ground(const vehicle_defs_t *defs, const vehicle_world_t *world, vehicle_t *v) {
    const dcvh_type_t *t = &defs->types[v->type];
    const dcvh_physics_t *ph = &defs->physics[v->type];
    const dcvh_point_t *pts = defs->points + t->first_point;
    sim_t sim = { world, 0 };
    float a[3] = { v->com[0], v->com[1], v->com[2] }, b[3] = { v->com[0], v->com[1], v->com[2] - VEHICLE_DROP_MAX };
    vehicle_hit_t h;
    if (!world_trace(&sim, a, b, 0.0f, &h) || h.fraction >= 1.0f) return 0;
    float ground_z = a[2] + (b[2] - a[2]) * h.fraction;
    shz_mat3x3_t F = frame_of(vget(v->forward), vget(v->up));
    float low = 1.0e9f;
    float bottom[VEHICLE_MAX_POINTS];
    for (unsigned i = 0; i < t->point_count; i++) {
        shz_vec3_t r = shz_mat3x3_transform_vec3(&F, shz_vec3_sub(vget(pts[i].position), vget(ph->com)));
        bottom[i] = r.z - pts[i].radius;
        if (bottom[i] < low) low = bottom[i];
    }
    int lowest = 0;
    for (unsigned i = 0; i < t->point_count; i++) if (bottom[i] < low + 0.02f) lowest++;
    v->com[2] = ground_z - low - ph->ground_depth / (float)(lowest > 0 ? lowest : 1);
    memset(v->vel, 0, 12); memset(v->ang, 0, 12);
    v->at_rest = 1; v->stop_time = 0; v->ground_points = (uint8_t)lowest;
    return 1;
}

int vehicle_create(vehicles_t *vs, const vehicle_defs_t *defs, const vehicle_world_t *world, int placement, const float pos[3], const float rot[3],
                   uint32_t protect) {
    if (placement < 0 || placement >= defs->placement_count) { vs->create_refused++; return -1; }
    if (vehicle_find_placement(vs, placement) >= 0) return -2;
    const dcvh_placement_t *pl = &defs->placements[placement];
    int slot = -1;
    for (int i = 0; i < VEHICLE_MAX; i++) if (!vs->v[i].created) { slot = i; break; }
    if (slot < 0) {
        int ev = pick_eviction(vs, protect);
        if (ev < 0) { vs->create_refused++; return -1; }
        vs->last_evicted_placement = (int16_t)vs->v[ev].placement;
        vs->evictions++;
        vehicle_destroy(vs, ev);
        slot = ev;
    }
    const dcvh_type_t *t = &defs->types[pl->type];
    vehicle_t *v = &vs->v[slot];
    memset(v, 0, sizeof(*v));
    const float *p = pos ? pos : pl->pos, *r = rot ? rot : pl->rot;
    euler_axes(r, v->forward, v->up);
    memcpy(v->com, p, 12);
    v->type = pl->type; v->placement = (uint16_t)placement;
    v->created = 1; v->enterable = 1; v->driver = -1; v->gunner = -1; v->parent_seat = -1;
    v->serial = ++vs->serial_next;
    if (!vehicle_type_simulated(t)) return slot;         /* kinematic: placed where the scenario says (phase C paths move it) */
    v->com[2] += t->bounding_radius * 0.5f;              /* vehicle_new */
    /* the set it would join: in range of the focus, and a free awake slot */
    int awake = 0;
    for (int i = 0; i < VEHICLE_MAX; i++)
        if (i != slot && vs->v[i].created && !vs->v[i].parent && vehicle_type_simulated(&defs->types[vs->v[i].type]) &&
            (vs->v[i].driver >= 0 || !vs->v[i].at_rest)) awake++;
    int gated = (vs->has_focus && dist2_focus(vs, v) > sqrf(VEHICLE_SIM_RADIUS)) || awake >= VEHICLE_MAX_AWAKE;
    if (gated) drop_to_ground(defs, world, v);
    return slot;
}

/* ---------------------------------------------------------------------------------------------------------------------------------------------
 * read-only views */

int vehicle_probe(const vehicle_defs_t *defs, const vehicle_t *v, const vehicle_world_t *world, vehicle_probe_t *out) {
    const dcvh_type_t *t = &defs->types[v->type];
    memset(out, 0, sizeof(*out));
    if (!vehicle_type_simulated(t)) return 0;
    sim_t sim = { world, 0 };
    mp_t mp[VEHICLE_MAX_POINTS];
    drive_t drv;
    shz_vec3_t tf, tt;
    make_drive(t, v, &drv);
    compute_forces(defs, t, &defs->physics[v->type], v, &drv, &sim, mp, &tf, &tt);
    for (unsigned i = 0; i < t->point_count; i++) {
        out->depth[i] = mp[i].depth;
        out->contact[i] = (uint8_t)mp[i].ground;
        out->contacts += mp[i].ground;
    }
    vput(out->force, tf); vput(out->torque, tt);
    out->traces = sim.traces; out->points = t->point_count;
    return 1;
}

void vehicle_point_world(const vehicle_defs_t *defs, const vehicle_t *v, int point, float out[3]) {
    const dcvh_type_t *t = &defs->types[v->type];
    const dcvh_point_t *d = &defs->points[t->first_point + point];
    shz_mat3x3_t F = frame_of(vget(v->forward), vget(v->up));
    vput(out, shz_vec3_add(vget(v->com), shz_mat3x3_transform_vec3(&F, shz_vec3_sub(vget(d->position), vget(defs->physics[v->type].com)))));
}

/* ---------------------------------------------------------------------------------------------------------------------------------------------
 * pose and level of detail (P-B3) */

void vehicle_node_pose(const vehicle_defs_t *defs, const vehicle_t *v, vehicle_pose_t *out) {
    const dcvh_type_t *t = &defs->types[v->type];
    const dcvh_physics_t *ph = &defs->physics[v->type];
    memset(out, 0, sizeof(*out));
    out->steer_clip = out->speed_clip = -1;
    shz_mat3x3_t F = frame_of(vget(v->forward), vget(v->up));
    /* object_compute_node_matrices: position * rotation * translation(-center_of_mass); the model origin is com - F * com_local */
    vput(out->origin, shz_vec3_sub(vget(v->com), shz_mat3x3_transform_vec3(&F, vget(ph->com))));
    for (int c = 0; c < 3; c++) {
        out->r[0 + c] = F.col[c].x;
        out->r[3 + c] = F.col[c].y;
        out->r[6 + c] = F.col[c].z;
    }
    if (t->steering_clip >= 0 && t->steer_frames >= 1) {
        /* aiming_screen_apply: grid_width = negative + positive + 1 frames, yaw_frame = yaw / delta, clamped to the outer cells.  The baker asserts a
         * symmetric grid with no pitch rows, so both counts are (frames - 1) / 2 and the delta is one bound. */
        float side = (float)(t->steer_frames - 1) * 0.5f;
        float yaw_frame = t->steer_yaw_bound != 0.0f ? v->turn / t->steer_yaw_bound : 0.0f;
        out->steer_clip = t->steering_clip;
        out->steer_frame = side + shz_clampf(yaw_frame, -side, side);
    }
    if (t->ground_speed_clip >= 0) {
        out->speed_clip = t->ground_speed_clip;
        out->speed_value = t->wheel_circumference > 0.0f ? v->wheel / t->wheel_circumference : 0.0f;
    }
    unsigned n = t->susp_count < VEHICLE_MAX_SUSPENSION ? t->susp_count : VEHICLE_MAX_SUSPENSION;
    for (unsigned s = 0; s < n; s++) {
        const dcvh_susp_t *su = &defs->suspension[t->first_susp + s];
        out->susp_clip[s] = su->clip;
        out->susp_value[s] = v->susp[s] == 255 ? 1.0f : (float)v->susp[s] * (1.0f / 255.0f);
    }
    out->susp_count = (uint8_t)n;
}

int vehicle_lod(const dcvh_type_t *t, float pixels, int occupied, int pressure) {
    if (occupied) return VEHICLE_LOD_NEAR;
    if (pixels < t->lod_cutoff[0]) return VEHICLE_LOD_NONE;
    if (pressure) return VEHICLE_LOD_FAR;
    return pixels >= t->lod_cutoff[VEHICLE_NEAR_SLOT] ? VEHICLE_LOD_NEAR : VEHICLE_LOD_FAR;
}

int vehicle_driver_seat(const vehicle_defs_t *defs, int type) {
    const dcvh_type_t *t = &defs->types[type];
    for (unsigned s = 0; s < t->seat_count; s++)
        if (defs->seats[t->first_seat + s].flags & DCVH_SEAT_DRIVER) return (int)s;
    return -1;
}

/* ---------------------------------------------------------------------------------------------------------------------------------------------
 * driver mode (P-B4): actions, seats, enter / exit, the following camera.  All vector work is SH4ZAM (shz_vec3_*, shz_mat3x3_transform_vec3,
 * shz_vec3_cubic_hermite, shz_sincosf); the only hand written arithmetic is the scalar bookkeeping around it. */

#define VEHICLE_PI 3.14159265f

void vehicle_action_reset(vehicle_action_t *a) {
    a->result = VEH_ACT_RELOAD; a->object = -1; a->seat = -1; a->distance = 0.0f;
}

/* players.c player_set_action_result */
int vehicle_action_offer(vehicle_action_t *a, int result, int object, int seat, float distance) {
    int set = 0;
    if (result == VEH_ACT_FLIP_VEHICLE) set = 1;
    else if (result == a->result) set = a->distance > distance;
    else if (result > a->result) set = 1;
    if (set) { a->result = result; a->object = object; a->seat = seat; a->distance = distance; }
    return set;
}

typedef struct { shz_mat3x3_t F; shz_vec3_t origin; } vframe_t;
static inline vframe_t vframe_of(const vehicle_defs_t *defs, const vehicle_t *v) {
    vframe_t f;
    f.F = frame_of(vget(v->forward), vget(v->up));
    f.origin = shz_vec3_sub(vget(v->com), shz_mat3x3_transform_vec3(&f.F, vget(defs->physics[v->type].com)));   /* vehicle_node_pose */
    return f;
}
static inline shz_vec3_t vframe_world(const vframe_t *f, shz_vec3_t local) {
    return shz_vec3_add(f->origin, shz_mat3x3_transform_vec3(&f->F, local));
}

void vehicle_model_to_world(const vehicle_defs_t *defs, const vehicle_t *v, const float local[3], float out[3]) {
    vframe_t f = vframe_of(defs, v);
    vput(out, vframe_world(&f, vget(local)));
}

static const dcvh_seat_t *seat_row(const vehicle_defs_t *defs, const vehicle_t *v, int seat) {
    const dcvh_type_t *t = &defs->types[v->type];
    return seat >= 0 && seat < (int)t->seat_count ? &defs->seats[t->first_seat + seat] : NULL;
}

static int seat_points_in(const vframe_t *f, const dcvh_seat_t *s, const vehicle_marker_t *m, shz_vec3_t *entry, shz_vec3_t *seat_pos) {
    if (!s || !m || !m->ok || (s->flags & DCVH_SEAT_NOT_ENTERABLE)) return 0;
    shz_mat3x3_t M;
    memcpy(&M, m->r, sizeof(M));
    /* entrance_matrix = seat_marker.matrix * root_matrix(enter clip, frame 0): the marker's position plus its axes applied to the root translation */
    *entry = vframe_world(f, shz_vec3_add(vget(m->pos), shz_mat3x3_transform_vec3(&M, vget(s->enter_offset))));
    *seat_pos = vframe_world(f, vget(m->pos));
    return 1;
}

int vehicle_seat_points(const vehicle_defs_t *defs, const vehicle_t *v, int seat, const vehicle_marker_t *marker, float entry[3], float seat_pos[3]) {
    vframe_t f = vframe_of(defs, v);
    shz_vec3_t e, p;
    if (!seat_points_in(&f, seat_row(defs, v, seat), marker, &e, &p)) return 0;
    vput(entry, e); vput(seat_pos, p);
    return 1;
}

/* units.c unit_find_nearby_seat.  The comparison keeps OpenCE's `||` (a closer seat replaces the best one even when its state is lower; with no
 * occupied state offered here the two conditions only differ in the 1.5 scale). */
int vehicle_find_seat(const vehicle_defs_t *defs, const vehicle_t *v, const vehicle_marker_t markers[], const float centre[3], int *seat, float *distance) {
    const dcvh_type_t *t = &defs->types[v->type];
    int best_state = VEHICLE_SEAT_NONE, best_seat = -1, best_driver = 0;
    float best_distance = 1.0e30f, best_raw = 0.0f;
    if (seat) *seat = -1;
    if (distance) *distance = 0.0f;
    if (!v->created || !v->enterable || !markers) return VEHICLE_SEAT_NONE;
    vframe_t f = vframe_of(defs, v);
    shz_vec3_t c = vget(centre);
    for (int s = 0; s < (int)t->seat_count && s < VEHICLE_MAX_SEATS; s++) {
        const dcvh_seat_t *row = &defs->seats[t->first_seat + s];
        shz_vec3_t entry, spos;
        if (!seat_points_in(&f, row, &markers[s], &entry, &spos)) continue;
        float d = shz_sqrtf(shz_fminf(shz_vec3_distance_sqr(entry, c), shz_vec3_distance_sqr(spos, c)));   /* shz_sqrtf: 0 stays 0, the fsrra magnitude would be NaN */
        if (!(d < VEHICLE_ENTER_DISTANCE)) continue;
        if ((row->flags & DCVH_SEAT_REQUIRES_DRIVER) && v->driver < 0) continue;
        if (row->label[0] == 0) continue;
        int driver = (row->flags & DCVH_SEAT_DRIVER) != 0;
        if (v->rider[s] || (driver && v->driver >= 0) || ((row->flags & DCVH_SEAT_GUNNER) && v->gunner >= 0)) continue;   /* no eviction: see the header */
        int state = VEHICLE_SEAT_AVAILABLE;
        float scale = best_driver && !driver ? VEHICLE_ENTER_FAR_SCALE : 1.0f;
        if (best_seat < 0 || state > best_state || d * scale < best_distance) {
            best_state = state; best_seat = s; best_driver = driver; best_distance = d; best_raw = d;
        }
    }
    if (seat) *seat = best_seat;
    if (distance) *distance = best_raw;
    return best_state;
}

/* players.c player_examine_nearby_vehicle.  `centre` is the player's bounding sphere centre; the distance of the offer is to the vehicle's position
 * (object.position, the centre of mass) as player_set_action_result measures it. */
int vehicle_examine_player(const vehicle_defs_t *defs, const vehicle_t *v, int object, const vehicle_marker_t markers[], const float centre[3],
                           float player_speed2, vehicle_action_t *action) {
    if (!v->created || !v->enterable) return 0;
    if (!(v->up[2] > VEHICLE_FLIP_MIN_UP_Z)) return 0;            /* else: the flip offer, F13 */
    if (!(player_speed2 < VEHICLE_EXAMINE_SPEED2)) return 0;
    if (!(shz_vec3_magnitude_sqr(vget(v->ang)) < VEHICLE_EXAMINE_SPEED2)) return 0;
    int seat;
    if (vehicle_find_seat(defs, v, markers, centre, &seat, NULL) != VEHICLE_SEAT_AVAILABLE) return 0;
    return vehicle_action_offer(action, VEH_ACT_ENTER_VEHICLE, object, seat, shz_sqrtf(shz_vec3_distance_sqr(vget(v->com), vget(centre))));
}

int vehicle_player_seat(const vehicle_t *v) {
    if (!v->created) return -1;
    for (int s = 0; s < VEHICLE_MAX_SEATS; s++) if (v->rider[s] == 1) return s;
    return -1;
}

int vehicle_enter(vehicles_t *vs, const vehicle_defs_t *defs, int vi, int seat, int enter_ticks) {
    if (vi < 0 || vi >= VEHICLE_MAX || !vs->v[vi].created) return 0;
    vehicle_t *v = &vs->v[vi];
    const dcvh_seat_t *row = seat_row(defs, v, seat);
    if (!row || seat >= VEHICLE_MAX_SEATS || (row->flags & DCVH_SEAT_NOT_ENTERABLE) || v->rider[seat]) return 0;
    if ((row->flags & DCVH_SEAT_DRIVER) && v->driver >= 0) return 0;
    if ((row->flags & DCVH_SEAT_GUNNER) && v->gunner >= 0) return 0;
    for (int i = 0; i < VEHICLE_MAX; i++) if (vehicle_player_seat(&vs->v[i]) >= 0) return 0;   /* one player body */
    v->rider[seat] = 1;
    if (row->flags & DCVH_SEAT_DRIVER) v->driver = 0;
    if (row->flags & DCVH_SEAT_GUNNER) v->gunner = 0;
    if (enter_ticks < 0) enter_ticks = 0;
    if (enter_ticks > 255) enter_ticks = 255;
    v->seat_phase = enter_ticks > 0 ? VEHICLE_PHASE_ENTERING : VEHICLE_PHASE_SEATED;
    v->seat_ticks = (uint8_t)enter_ticks;
    v->at_rest = 0; v->air_ticks = 0;
    return 1;
}

int vehicle_exit_request(vehicles_t *vs, int vi, int exit_ticks) {
    if (vi < 0 || vi >= VEHICLE_MAX || vehicle_player_seat(&vs->v[vi]) < 0) return 0;
    vehicle_t *v = &vs->v[vi];
    if (v->seat_phase != VEHICLE_PHASE_SEATED) return 0;       /* unit_animation_busy: entering or exiting */
    if (exit_ticks < 0) exit_ticks = 0;
    if (exit_ticks > 255) exit_ticks = 255;
    v->seat_phase = exit_ticks > 0 ? VEHICLE_PHASE_EXITING : VEHICLE_PHASE_EXIT_DONE;
    v->seat_ticks = (uint8_t)exit_ticks;
    return 1;
}

void vehicle_exit_finish(vehicles_t *vs, int vi) {
    if (vi < 0 || vi >= VEHICLE_MAX) return;
    vehicle_t *v = &vs->v[vi];
    int seat = vehicle_player_seat(v);
    if (seat < 0) return;
    v->rider[seat] = 0;
    if (v->driver == 0) v->driver = -1;
    if (v->gunner == 0) v->gunner = -1;
    v->seat_phase = VEHICLE_PHASE_SEATED; v->seat_ticks = 0;
    vs->last_exit_vehicle = (int16_t)vi;
    vs->last_exit_tick = vs->tick;
}

static void seat_tick(vehicle_t *v) {
    if (v->seat_phase != VEHICLE_PHASE_ENTERING && v->seat_phase != VEHICLE_PHASE_EXITING) return;
    if (v->seat_ticks > 0) v->seat_ticks--;
    if (v->seat_ticks == 0) v->seat_phase = v->seat_phase == VEHICLE_PHASE_ENTERING ? VEHICLE_PHASE_SEATED : VEHICLE_PHASE_EXIT_DONE;
}

int vehicle_exit_position(const vehicle_defs_t *defs, const vehicle_t *v, int seat, const vehicle_marker_t *marker, const float hint[3], const vehicle_body_t *body,
                          float out[3]) {
    const dcvh_seat_t *row = seat_row(defs, v, seat);
    if (!row || !marker || !marker->ok || !body || !body->fit) return 0;
    vframe_t f = vframe_of(defs, v);
    const float lateral = shz_fabsf(marker->pos[1]);
    const float reach = lateral + body->radius + 0.1f;          /* |seat marker lateral offset| + the body's radius + 0.1 (spec D8), from the centre line */
    shz_vec3_t cand[5];
    int n = 0;
    if (hint) {                                                 /* where the exit clip leaves the Chief, accepted only beside the seat, never over the hull */
        shz_mat3x3_t M;
        memcpy(&M, marker->r, sizeof(M));
        shz_vec3_t local = shz_vec3_add(vget(marker->pos), shz_mat3x3_transform_vec3(&M, vget(hint)));
        if (shz_fabsf(local.y) >= lateral + body->radius) cand[n++] = vframe_world(&f, local);
    }
    cand[n++] = vframe_world(&f, shz_vec3_init(marker->pos[0], reach, marker->pos[2]));      /* left (model y is the left axis) */
    cand[n++] = vframe_world(&f, shz_vec3_init(marker->pos[0], -reach, marker->pos[2]));     /* right */
    cand[n++] = vframe_world(&f, shz_vec3_init(marker->pos[0], marker->pos[1], marker->pos[2] + defs->types[v->type].bounding_radius));   /* above (may stand on the hull's footprint) */
    cand[n++] = vframe_world(&f, vget(marker->pos));                                          /* the seat itself */
    for (int i = 0; i < n; i++) {
        float p[3], feet[3];
        vput(p, cand[i]);
        if (body->fit(body->ctx, p, feet)) { memcpy(out, feet, 12); return 1; }
    }
    return 0;
}

/* ---- the camera track and the following camera ---- */

/* shz_vec3_cubic_hermite on the SH4 reserves fr0..fr11; on its own it stays out of the register allocator's way (the gcc 14 ICE of the quaternion
 * transform, VEHICLES.md "Driver mode"), so it lives in a function of its own. */
static __attribute__((noinline)) shz_vec3_t hermite(shz_vec3_t p0, shz_vec3_t t0, shz_vec3_t p1, shz_vec3_t t1, float amount) {
    return shz_vec3_cubic_hermite(p0, t0, p1, t1, amount);
}

/* uniform_cubic_spline (math/real_math.h) is the Newton form of the cubic through f0..f3 at t0, t0+h, t0+2h, t0+3h.  The Hermite segment between two
 * of those points with the interpolating cubic's own derivatives there (finite difference formulas, per unit of u = (t - t0) / h) is the same cubic, so
 * the tests compare it with the Newton form to 1e-4. */
void vehicle_camera_offset(const vehicle_defs_t *defs, int track, float pitch, float out[3]) {
    out[0] = out[1] = out[2] = 0.0f;
    if (track < 0 || track >= (int)defs->camera_track_count) return;
    const float *pts = defs->camera_tracks[track];
    const int count = 9;
    float t = (pitch + VEHICLE_PI * 0.5f) * (1.0f / VEHICLE_PI);       /* following_camera.c camera_track_splut */
    t = t < 0.0f ? 0.0f : t > 1.0f ? 1.0f : t;
    int frame = (int)((float)(count - 1) * t), index = frame;
    while (index > 0 && (index + 4 > count || index > frame - 1)) index--;
    const float h = 1.0f / (float)(count - 1);
    float u = (t - (float)index * h) / h;                                  /* 0..3 over the window */
    int a = (int)u;
    a = a < 0 ? 0 : a > 2 ? 2 : a;
    float amount = u - (float)a;
    amount = amount < 0.0f ? 0.0f : amount > 1.0f ? 1.0f : amount;
    shz_vec3_t f[4], d[4];
    for (int k = 0; k < 4; k++) f[k] = vget(pts + (index + k) * 3);
    d[0] = shz_vec3_scale(shz_vec3_add(shz_vec3_add(shz_vec3_scale(f[0], -11.0f), shz_vec3_scale(f[1], 18.0f)), shz_vec3_add(shz_vec3_scale(f[2], -9.0f), shz_vec3_scale(f[3], 2.0f))), 1.0f / 6.0f);
    d[1] = shz_vec3_scale(shz_vec3_add(shz_vec3_add(shz_vec3_scale(f[0], -2.0f), shz_vec3_scale(f[1], -3.0f)), shz_vec3_add(shz_vec3_scale(f[2], 6.0f), shz_vec3_neg(f[3]))), 1.0f / 6.0f);
    d[2] = shz_vec3_scale(shz_vec3_add(shz_vec3_add(f[0], shz_vec3_scale(f[1], -6.0f)), shz_vec3_add(shz_vec3_scale(f[2], 3.0f), shz_vec3_scale(f[3], 2.0f))), 1.0f / 6.0f);
    d[3] = shz_vec3_scale(shz_vec3_add(shz_vec3_add(shz_vec3_scale(f[0], -2.0f), shz_vec3_scale(f[1], 9.0f)), shz_vec3_add(shz_vec3_scale(f[2], -18.0f), shz_vec3_scale(f[3], 11.0f))), 1.0f / 6.0f);
    vput(out, hermite(f[a], d[a], f[a + 1], d[a + 1], amount));
}

void vehicle_camera(const vehicle_defs_t *defs, const vehicle_t *v, int seat, const vehicle_marker_t *cam_marker, float yaw, float pitch,
                    const vehicle_world_t *world, vehicle_cam_t *out) {
    const dcvh_seat_t *row = seat_row(defs, v, seat);
    pitch = pitch < -VEHICLE_PI * 0.5f ? -VEHICLE_PI * 0.5f : pitch > VEHICLE_PI * 0.5f ? VEHICLE_PI * 0.5f : pitch;
    shz_vec3_t base = vget(v->com);                                       /* unit_get_camera_position: the vehicle's position ... */
    if (cam_marker && cam_marker->ok) {                                   /* ... unless the seat names a camera marker */
        vframe_t fr = vframe_of(defs, v);
        base = vframe_world(&fr, vget(cam_marker->pos));
    }
    float track[3];
    vehicle_camera_offset(defs, row ? row->camera_track : -1, pitch, track);
    const shz_vec3_t tv = vget(track);
    const float depth = shz_sqrtf(shz_vec3_magnitude_sqr(tv));   /* shz_sqrtf: a zero offset (no track) must stay 0, not NaN */
    shz_sincos_t sp = shz_sincosf(pitch), sy = shz_sincosf(yaw);
    const float oi = depth * sp.cos + tv.x, oj = -tv.y, oz = depth * sp.sin + tv.z;   /* command->offset, distance_scale 1 */
    float distance = depth > 0.6f ? depth : 0.6f;                         /* MAX((depth - 0.6) * scale + 0.6, 0.6) */
    const shz_vec3_t fwd = shz_vec3_init(sp.cos * sy.cos, sp.cos * sy.sin, sp.sin);
    /* observer_postcheck: the focus is moved by the offset along the facing's heading (i) and its right (j), then the camera backs off along the facing */
    shz_vec3_t focus = shz_vec3_add(base, shz_vec3_init(oi * sy.cos + oj * sy.sin, oi * sy.sin - oj * sy.cos, oz));
    if (world && world->trace) {
        shz_vec3_t desired = shz_vec3_sub(focus, shz_vec3_scale(fwd, distance + VEHICLE_CAMERA_SAFE));
        float a[3], b[3];
        vehicle_hit_t hit;
        vput(a, focus); vput(b, desired);
        if (world->trace(world->ctx, a, b, VEHICLE_CAMERA_RADIUS, &hit) && hit.fraction < 1.0f) distance *= hit.fraction < 0.0f ? 0.0f : hit.fraction;
    }
    vput(out->focus, focus);
    out->distance = distance;
    vput(out->forward, fwd);
    vput(out->position, shz_vec3_sub(focus, shz_vec3_scale(fwd, distance)));
}

/* ---------------------------------------------------------------------------------------------------------------------------------------------
 * script ops (P-B5).  Scalar bookkeeping only; the vector work is SH4ZAM (shz_vec3_*, vehicle_model_to_world). */

unsigned vehicle_seat_hash(const dcvh_seat_t *row) {
    return campaign_label_hash(row->label);
}

int vehicle_test_seat_list_players(const vehicle_defs_t *defs, const vehicle_t *v, unsigned label_hash) {
    if (!v->created) return 0;                                   /* unit_get of NONE: the object does not exist */
    const dcvh_type_t *t = &defs->types[v->type];
    for (unsigned s = 0; s < t->seat_count && s < VEHICLE_MAX_SEATS; s++)
        if (v->rider[s] == 1 && vehicle_seat_hash(&defs->seats[t->first_seat + s]) == label_hash) return 1;
    return 0;
}

int vehicle_script_seat(const vehicle_defs_t *defs, const vehicle_t *v, unsigned label_hash, int for_player) {
    if (!v->created) return -1;
    const dcvh_type_t *t = &defs->types[v->type];
    for (unsigned s = 0; s < t->seat_count && s < VEHICLE_MAX_SEATS; s++) {
        const dcvh_seat_t *row = &defs->seats[t->first_seat + s];
        if (vehicle_seat_hash(row) != label_hash || row->label[0] == 0) continue;
        if (v->rider[s] || ((row->flags & DCVH_SEAT_DRIVER) && v->driver >= 0) || ((row->flags & DCVH_SEAT_GUNNER) && v->gunner >= 0)) continue;   /* unit_seat_filled */
        if (for_player && (row->flags & DCVH_SEAT_NOT_ENTERABLE)) continue;
        return (int)s;
    }
    return -1;
}

int vehicle_enter_actor(vehicles_t *vs, const vehicle_defs_t *defs, int vi, int seat, int actor_slot) {
    if (vi < 0 || vi >= VEHICLE_MAX || !vs->v[vi].created || actor_slot < 0 || actor_slot > 120) return 0;
    vehicle_t *v = &vs->v[vi];
    const dcvh_seat_t *row = seat_row(defs, v, seat);
    if (!row || seat >= VEHICLE_MAX_SEATS || v->rider[seat]) return 0;
    if ((row->flags & DCVH_SEAT_DRIVER) && v->driver >= 0) return 0;
    if ((row->flags & DCVH_SEAT_GUNNER) && v->gunner >= 0) return 0;
    for (int i = 0; i < VEHICLE_MAX; i++) if (vehicle_actor_seat(&vs->v[i], actor_slot) >= 0) return 0;   /* one seat per unit */
    v->rider[seat] = 2;
    v->rider_actor[seat] = (uint8_t)(actor_slot + 1);
    if (row->flags & DCVH_SEAT_DRIVER) v->driver = (int8_t)(actor_slot + 1);
    if (row->flags & DCVH_SEAT_GUNNER) v->gunner = (int8_t)(actor_slot + 1);
    v->at_rest = 0; v->air_ticks = 0;
    return 1;
}

int vehicle_actor_seat(const vehicle_t *v, int actor_slot) {
    if (!v->created) return -1;
    for (int s = 0; s < VEHICLE_MAX_SEATS; s++) if (v->rider[s] == 2 && v->rider_actor[s] == actor_slot + 1) return s;
    return -1;
}

void vehicle_exit_actor(vehicles_t *vs, int vi, int seat) {
    if (vi < 0 || vi >= VEHICLE_MAX || seat < 0 || seat >= VEHICLE_MAX_SEATS) return;
    vehicle_t *v = &vs->v[vi];
    if (v->rider[seat] != 2) return;
    int slot = v->rider_actor[seat];
    v->rider[seat] = 0; v->rider_actor[seat] = 0;
    if (v->driver == slot) v->driver = -1;
    if (v->gunner == slot) v->gunner = -1;
}

int vehicle_rider_count(const vehicle_t *v) {
    int n = 0;
    if (!v->created) return 0;
    for (int s = 0; s < VEHICLE_MAX_SEATS; s++) n += v->rider[s] != 0;
    return n;
}

void vehicle_set_enterable(vehicles_t *vs, int vi, int enterable) {
    if (vi >= 0 && vi < VEHICLE_MAX && vs->v[vi].created) vs->v[vi].enterable = enterable != 0;
}

void vehicle_teleport(vehicles_t *vs, int vi, const float pos[3], float yaw, float pitch) {
    if (vi < 0 || vi >= VEHICLE_MAX || !vs->v[vi].created) return;
    vehicle_t *v = &vs->v[vi];
    const float rot[3] = { yaw, -pitch, 0.0f };          /* a flag's pitch is up, the scenario rotation's is down (euler_axes) */
    euler_axes(rot, v->forward, v->up);
    memcpy(v->com, pos, 12);
    memset(v->vel, 0, 12); memset(v->ang, 0, 12);        /* object_reset */
    v->speed = v->slide = v->turn = 0.0f;
    v->at_rest = 0; v->stop_time = 0; v->air_ticks = 0; v->parent = 0; v->parent_seat = -1;   /* object_detach: a carried vehicle is let go */
}

void vehicle_bounding_centre(const vehicle_defs_t *defs, const vehicle_t *v, float out[3]) {
    vehicle_model_to_world(defs, v, defs->types[v->type].bounding_offset, out);
}

int vehicle_moving_near(const vehicles_t *vs, const vehicle_defs_t *defs, const float centre[3]) {
    for (int i = 0; i < VEHICLE_MAX; i++) {
        const vehicle_t *v = &vs->v[i];
        if (!v->created) continue;
        float c[3];
        vehicle_bounding_centre(defs, v, c);
        if (shz_vec3_distance_sqr(vget(c), vget(centre)) < VEHICLE_NEAR_SAVE_DISTANCE2 &&
            shz_vec3_magnitude_sqr(vget(v->vel)) >= VEHICLE_MOVING_SPEED2) return 1;
    }
    return 0;
}
