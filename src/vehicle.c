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
#include "dce_mem.h"

static float gravity_scale = 1.0f;
void vehicle_set_gravity_scale(float scale) { gravity_scale = scale > 0.0f && scale < 16.0f ? scale : 1.0f; }
float vehicle_gravity_scale(void) { return gravity_scale; }
#include "campaign.h"   /* campaign_label_hash: how a package names a seat */

#include <stdint.h>
#include <string.h>
#include <sh4zam/shz_sh4zam.h>

_Static_assert(sizeof(dcvh_header_t) == 56, "DCVH header (v2)");
_Static_assert(sizeof(dcvh_header_v3_t) == 60, "DCVH header (v3)");
_Static_assert(sizeof(dcvh_driver_t) == 24, "DCVH driver row (v3)");
_Static_assert(sizeof(dcvh_header_v4_t) == 64, "DCVH header (v4)");
_Static_assert(sizeof(dcvh_aim_t) == 24, "DCVH aim row (v4)");
_Static_assert(sizeof(dcvh_type_t) == 244, "DCVH type row (v2)");
_Static_assert(sizeof(dcvh_sphere_t) == 16, "DCVH hull sphere row (v2)");
_Static_assert(sizeof(dcvh_physics_t) == 152, "DCVH physics row");
_Static_assert(sizeof(dcvh_point_t) == 60, "DCVH point row");
_Static_assert(sizeof(dcvh_powered_t) == 28, "DCVH powered row");
_Static_assert(sizeof(dcvh_susp_t) == 12, "DCVH suspension row");
_Static_assert(sizeof(dcvh_seat_t) == 152, "DCVH seat row");
_Static_assert(sizeof(vehicles_t) <= VEHICLES_T_MAX_BYTES, "vehicles_t is copied whole into every checkpoint (SPEC D11)");
_Static_assert(sizeof(dcvh_placement_t) == 44, "DCVH placement row");
_Static_assert(sizeof(dcvh_material_t) == 20, "DCVH material row");
_Static_assert(sizeof(dcvq_header_t) == 8, "DCVQ header");
_Static_assert(sizeof(dcvq_row_t) == 12, "DCVQ row");
_Static_assert(sizeof(dcvp_header_t) == 32, "DCVP header");
_Static_assert(sizeof(dcvp_key_t) == 14, "DCVP key");

#define REST_POINT_V2 0.0011111111f          /* physics_compute_new: a point is at rest below this |v|^2 */
#define REST_LIN_V2 0.0011111111f            /* physics_update_new */
#define REST_ANG_V2 0.0027415568f
#define REST_LIN_A2 0.00000030864197f
#define REST_ANG_A2 0.0000030461742f
#define COAST_DAMP 0.835f                    /* slowly_stop_vehicle */

typedef struct { const vehicle_world_t *world; int traces; } sim_t;
typedef struct { int n; float angle[2], speed[2]; float antigrav; } drive_t;   /* antigrav: powered_mass_point_datum.antigrav_fraction (the scout: seat_power[0]) */
typedef struct {
    shz_vec3_t pos, r, vel, fwd, up;
    float depth, dist, ndup;                 /* depth: signed, > 0 in contact; dist: distance from the point to the surface along its normal */
    int probed, hit, ground, rest;
    shz_vec3_t n, slip;                      /* ground plane normal; velocity_relative_to_ground (physics.c :1829-1835, + the powered part :1869) */
    uint8_t material;                        /* ground_material_type, VEHICLE_MATERIAL_NONE none */
    int antigrav;                            /* _point_antigraving_bit (physics.c :1039): the point's antigrav ray found the ground this tick */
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

int vehicle_type_simulated(const dcvh_type_t *t) {   /* the jeep, the alien scout since CE fidelity G / V4 piece G1 (update_alien_scout_physics), the human tank since 9c P5b
                                                       * (update_human_tank_physics, units/vehicles.c :1877: two powered tread points; another powered count runs physics_update unpowered, not ported) */
    return (t->vehicle_type == DCVH_VEHICLE_HUMAN_JEEP || t->vehicle_type == DCVH_VEHICLE_ALIEN_SCOUT || (t->vehicle_type == DCVH_VEHICLE_HUMAN_TANK && t->powered_count == 2)) &&
           !(t->type_flags & DCVH_TYPE_PHYS_OLD) && t->point_count > 0;
}

int vehicle_runs_over(const dcvh_type_t *t) {
    return vehicle_type_simulated(t) || (t->vehicle_type == DCVH_VEHICLE_ALIEN_FIGHTER && !(t->type_flags & DCVH_TYPE_PHYS_OLD));
}

int vehicle_type_fixed(const dcvh_type_t *t) {
    return t->vehicle_type == DCVH_VEHICLE_TURRET;
}

int vehicle_fixed_wanted(const vehicles_t *vs, const vehicle_defs_t *defs, const dcvh_placement_t *pl, int live) {
    if (!vs->has_focus || pl->type >= defs->type_count || !vehicle_type_fixed(&defs->types[pl->type])) return 1;
    const float dx = pl->pos[0] - vs->focus[0], dy = pl->pos[1] - vs->focus[1], dz = pl->pos[2] - vs->focus[2];
    const float limit = live ? VEHICLE_FIXED_FAR : VEHICLE_FIXED_NEAR;
    return shz_mag_sqr3f(dx, dy, dz) <= limit * limit;
}

/* ---------------------------------------------------------------------------------------------------------------------------------------------
 * loading */

int vehicles_load(vehicle_defs_t *d, const void *blob, size_t size) {
    dce_memset(d, 0, sizeof(*d));
    if (!blob) return VEHICLE_LOAD_NULL;
    if (((uintptr_t)blob & 3u) != 0) return VEHICLE_LOAD_ALIGN;
    if (size < sizeof(dcvh_header_t)) return VEHICLE_LOAD_TRUNCATED;
    const dcvh_header_t *h = (const dcvh_header_t *)blob;
    if (memcmp(h->magic, "DCVH", 4) != 0) return VEHICLE_LOAD_MAGIC;
    if (h->version < DCVH_VERSION_MIN || h->version > DCVH_VERSION) return VEHICLE_LOAD_VERSION;
    const int tables = h->version >= 4 ? 13 : h->version >= 3 ? 12 : 11;   /* v3 appends the driver table (VEHICLES P4), v4 the aim table (9c AIM) */
    const uint32_t header = h->version >= 4 ? (uint32_t)sizeof(dcvh_header_v4_t) : h->version >= 3 ? (uint32_t)sizeof(dcvh_header_v3_t) : (uint32_t)sizeof(dcvh_header_t);
    if (size < header) return VEHICLE_LOAD_TRUNCATED;
    const uint32_t off[13] = { h->off_types, h->off_physics, h->off_points, h->off_powered, h->off_suspension, h->off_seats, h->off_placements,
                               h->off_strings, h->off_camera_tracks, h->off_materials, h->off_spheres,
                               tables >= 12 ? ((const dcvh_header_v3_t *)blob)->off_driver : 0u,
                               tables >= 13 ? ((const dcvh_header_v4_t *)blob)->off_aim : 0u };
    for (int i = 0; i < tables; i++) {
        if ((off[i] & 3u) != 0 || off[i] < header || off[i] > size) return VEHICLE_LOAD_OFFSETS;
        if (i && off[i] < off[i - 1]) return VEHICLE_LOAD_OFFSETS;
    }
    /* each table is the gap to the next offset; the strings table has no row size, the last table (v2: the hull spheres, v3: the drivers, v4: the aims) ends the file */
    static const uint32_t row[13] = { sizeof(dcvh_type_t), sizeof(dcvh_physics_t), sizeof(dcvh_point_t), sizeof(dcvh_powered_t), sizeof(dcvh_susp_t),
                                      sizeof(dcvh_seat_t), sizeof(dcvh_placement_t), 0, 27 * sizeof(float), sizeof(dcvh_material_t), sizeof(dcvh_sphere_t),
                                      sizeof(dcvh_driver_t), sizeof(dcvh_aim_t) };
    uint32_t count[13] = { 0 };
    for (int i = 0; i < tables; i++) {
        if (!row[i]) { count[i] = 0; continue; }
        uint32_t end = i == tables - 1 ? (uint32_t)size : off[i + 1];
        uint32_t bytes = end - off[i];
        if (i == 9) { count[i] = h->material_count; if ((uint64_t)h->material_count * row[i] > bytes) return VEHICLE_LOAD_TABLES; continue; }
        if (bytes % row[i]) return VEHICLE_LOAD_TABLES;
        count[i] = bytes / row[i];
    }
    if (count[0] != h->type_count || count[1] != h->type_count || count[6] != h->placement_count) return VEHICLE_LOAD_TABLES;
    if (tables >= 12 && count[11] != h->type_count) return VEHICLE_LOAD_TABLES;
    if (tables >= 13 && count[12] != h->type_count) return VEHICLE_LOAD_TABLES;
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
    d->spheres = (const dcvh_sphere_t *)(b + off[10]);
    d->sphere_total = count[10];
    d->drivers = tables >= 12 ? (const dcvh_driver_t *)(b + off[11]) : NULL;
    d->aims = tables >= 13 ? (const dcvh_aim_t *)(b + off[12]) : NULL;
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
        if ((uint32_t)t->first_sphere + t->sphere_count > d->sphere_total) return VEHICLE_LOAD_RANGE;   /* v2 */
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
    float mag = shz_vec3_magnitude(wv);
    if (mag != 0.0f) {
        shz_quat_t q = shz_quat_from_axis_angle(shz_vec3_scale(wv, shz_invf(mag)), mag);
        shz_vec3_t nf = shz_vec3_normalize_safe(shz_quat_transform_vec3(q, vget(f)));
        shz_vec3_t nu = shz_quat_transform_vec3(q, vget(u));
        nu = shz_vec3_add(nu, shz_vec3_scale(nf, -shz_vec3_dot(nu, nf)));
        vput(fo, nf); vput(uo, shz_vec3_normalize_safe(nu));
    } else {
        dce_memcpy(fo, f, 12); dce_memcpy(uo, u, 12);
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

/* Align a vehicle's orthonormal (forward, up) frame to an upward ground normal while keeping its heading yaw. */
static void align_frame_to_normal(float fwd[3], float up[3], const float normal[3]) {
    const shz_vec3_t raw = vget(normal);
    const float len2 = shz_vec3_magnitude_sqr(raw);
    if (!(len2 > 0.5f && len2 < 1.5f && normal[2] >= 0.5f)) return;
    const shz_vec3_t nu = shz_vec3_normalize_safe(raw);
    shz_vec3_t nf = shz_vec3_sub(vget(fwd), shz_vec3_scale(nu, shz_vec3_dot(vget(fwd), nu)));
    if (shz_vec3_magnitude_sqr(nf) < 1.0e-6f) {
        const shz_vec3_t ref = shz_fabsf(nu.x) < 0.9f ? shz_vec3_init(1.0f, 0.0f, 0.0f) : shz_vec3_init(0.0f, 1.0f, 0.0f);
        nf = shz_vec3_cross(ref, nu);
    }
    vput(fwd, shz_vec3_normalize_safe(nf));
    vput(up, nu);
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
    float height = p.z - (shz_lerpf(a[2], b[2], h.fraction));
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
    d->antigrav = 0.0f;
    if (t->vehicle_type == DCVH_VEHICLE_ALIEN_SCOUT) {
        /* update_alien_scout_physics :2124-2140: every powered mass point gets antigrav_fraction = seat_power[0] and the identity rotation (no tyre steering,
         * no drive speed): the scout moves by its magic force (scout_magic), not by powered ground friction */
        d->antigrav = v->seat_power[0];
        return;
    }
    if (t->vehicle_type == 0 && t->powered_count == 2) {
        /* update_human_tank_physics (units/vehicles.c :1877): the two powered points are the treads, left = speed - turn, right = turn + speed, with no
         * steering rotation (rotation_pairs (0,0),(0,1)); `turn` of a tank is a speed (vehicle_update :2600-2616), not an angle.  The offline cutscene bake
         * (tests/vehicle_bake_probe.c, tools/assets/cinematic_vehicles.py) and, since 9c P5b, the runtime (b40's Scorpion). */
        d->n = 2;
        d->angle[0] = d->angle[1] = 0.0f;
        d->speed[0] = v->speed - v->turn; d->speed[1] = v->turn + v->speed;
    } else if (t->powered_count == 2) {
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

#define POWERED_ANTIGRAV_BIT (1u << 6)       /* _powered_mass_point_antigrav_bit (the Ghost's powered rows: flags 64) */

/* physics.c physics_compute_new :1007-1041, the antigrav of one powered mass point: a ray straight down from the point, `radius + antigrav_height` long
 * (the 0xC0A0 ground set), and on a hit a force along the plane normal
 *     (ground_effect^2 g - dot(n, v) damp) x antigrav_fraction x strength x total mass x pin_fraction(up.k, k0, k1),
 * ground_effect = 1 - height / antigrav_height above the surface (height = distance - radius), 1 at or under it; the point is then antigraving (bit 4).
 * DEPARTURE D1 (Dreamcast CPU, vehicle traces are budgeted, D13): no ray of its own. The point's ground ray (ground_probe, the same vertical line and
 * the same flags) is extended to reach `radius + antigrav_height` below the point (compute_forces) and its hit is read here: `vdist` is the vertical
 * distance from the point to the surface. Remaining difference: the ground ray starts `radius` above the point, so a surface between the point and
 * that start counts as height < 0 (ground effect 1) where OpenCE's ray, which starts at the point, would not see it; a wall (normal z <= 0.05) is no
 * hit for either use. Returns 1 when the point is antigraving. */
static __attribute__((noinline)) int antigrav_force(const dcvh_powered_t *pd, float radius, float vdist, shz_vec3_t n, shz_vec3_t vel, shz_vec3_t up, float fraction,
                                                    float mass, shz_vec3_t *force) {
    if (!(vdist <= radius + pd->height)) return 0;
    const float height = vdist - radius;
    const float alignment = pin_fraction(up.z, pd->k0, pd->k1);
    const float ground_effect = height > 0.0f && pd->height > 0.0f ? 1.0f - height / pd->height : 1.0f;
    const float magnitude = (ground_effect * ground_effect * VEHICLE_G - shz_vec3_dot(n, vel) * pd->damp) * fraction * pd->antigrav_strength * mass * alignment;
    *force = shz_vec3_add(*force, shz_vec3_scale(n, magnitude));
    return 1;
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
    dce_memset(m, 0, sizeof(*m));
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
        float nmag = ph->mass * (VEHICLE_G / gdepth * depth - nv * damp);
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
            vrel = shz_vec3_add(vrel, projected);         /* physics.c :1869-1871: the wheel's own speed counts as slip (create_slipping_effects) */
        }
        friction = friction_evaluate(d->friction_type, d->friction_par, d->friction_perp, friction, m->fwd, m->up);
        force = shz_vec3_add(normal_force, friction);
        m->slip = vrel;
    }
    shz_vec3_t air = shz_vec3_scale(m->vel, -d->mass * ph->air_friction);
    force = shz_vec3_add(force, friction_evaluate(d->friction_type, d->friction_par, d->friction_perp, air, m->fwd, m->up));
    if (m->hit && d->powered_index >= 0 && d->powered_index < (int)t->powered_count) {
        const dcvh_powered_t *pd = &defs->powered[t->first_powered + d->powered_index];
        if (pd->flags & POWERED_ANTIGRAV_BIT)
            m->antigrav = antigrav_force(pd, d->radius, n.z > 0.05f ? dist / n.z : 0.0f, n, m->vel, m->up, drv->antigrav, ph->mass, &force);
    }
    m->ground = m->hit && depth > 0.0f;
    m->n = n;
    m->material = m->hit ? material : VEHICLE_MATERIAL_NONE;
    m->rest = shz_vec3_magnitude_sqr(m->vel) < REST_POINT_V2;
    *force_out = force;
}

/* physics.c physics_compute_new for the mass point solver (radius <= 0).  Water is not modelled (adaptation 5). */
static void compute_forces(const vehicle_defs_t *defs, const dcvh_type_t *t, const dcvh_physics_t *ph, const vehicle_t *v, const drive_t *drv,
                           sim_t *sim, mp_t *mp, shz_vec3_t *total_force, shz_vec3_t *total_torque) {
    const dcvh_point_t *pts = defs->points + t->first_point;
    point_ctx_t c = { defs, t, ph, drv, frame_of(vget(v->forward), vget(v->up)), vget(v->com), vget(v->vel), vget(v->ang) };
    shz_vec3_t force_sum = shz_vec3_init(0.0f, 0.0f, -ph->mass * ph->gravity_scale * VEHICLE_G), torque_sum = shz_vec3_fill(0.0f);
    float reach[VEHICLE_MAX_POINTS];                     /* how far below the point the ground ray looks: the point's radius, or the suspension extension */
    for (unsigned i = 0; i < t->point_count; i++) reach[i] = pts[i].radius;
    for (unsigned k = 0; k < t->susp_count && k < VEHICLE_MAX_SUSPENSION; k++) {
        const dcvh_susp_t *su = &defs->suspension[t->first_susp + k];
        if (su->point_index >= 0 && su->point_index < (int)t->point_count && -su->extension > reach[su->point_index]) reach[su->point_index] = -su->extension;
    }
    for (unsigned i = 0; i < t->point_count; i++) {          /* DEPARTURE D1: an antigrav point's ground ray also serves its antigrav probe (antigrav_force) */
        const int pw = pts[i].powered_index;
        if (pw >= 0 && pw < (int)t->powered_count && (defs->powered[t->first_powered + pw].flags & POWERED_ANTIGRAV_BIT)) {
            const float probe = pts[i].radius + defs->powered[t->first_powered + pw].height;
            if (probe > reach[i]) reach[i] = probe;
        }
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

/* Sound events of vehicles.c update_suspension :1729 and create_crashing_effects :1744 (object_impulse_sound_new of the vehi `suspension sound` /
 * `crash sound`). Cosmetic: a module ring the level drains each frame (vehicle_pop_sound_event), never checkpointed, like the fx pool. */
#define SOUND_RING 16
static vehicle_sound_event_t sound_ring[SOUND_RING];
static unsigned sound_ring_n;
static int sound_slot = -1;   /* the table slot vehicle_tick is running (set by vehicles_advance) */

static void push_sound(int kind, float scale) {
    if (sound_slot < 0 || sound_ring_n >= SOUND_RING) return;
    sound_ring[sound_ring_n].vehicle = (int16_t)sound_slot;
    sound_ring[sound_ring_n].kind = (uint8_t)kind;
    sound_ring[sound_ring_n].pad = 0;
    sound_ring[sound_ring_n].scale = scale;
    sound_ring_n++;
}

int vehicle_pop_sound_event(vehicle_sound_event_t *out) {
    if (!sound_ring_n) return 0;
    *out = sound_ring[0];
    dce_memmove(sound_ring, sound_ring + 1, (sound_ring_n - 1) * sizeof(sound_ring[0]));
    sound_ring_n--;
    return 1;
}

void vehicle_sound_events_clear(void) { sound_ring_n = 0; }

/* Slip events of vehicles.c create_slipping_effects :1820-1871 (material_effect_new of the vehi `material effects` foot tag, src/matfx.c).
 * Cosmetic, a separate module ring of its own (not the sound ring), drained by the level each frame, never checkpointed. */
static vehicle_slip_event_t slip_ring[VEHICLE_SLIP_RING];
static unsigned slip_ring_n;

int vehicle_pop_slip_event(vehicle_slip_event_t *out) {
    if (!slip_ring_n) return 0;
    *out = slip_ring[0];
    dce_memmove(slip_ring, slip_ring + 1, (slip_ring_n - 1) * sizeof(slip_ring[0]));
    slip_ring_n--;
    return 1;
}

void vehicle_slip_events_clear(void) { slip_ring_n = 0; }

/* create_slipping_effects for one tick: every mass point on the ground (flag bit 1, the port's `ground`) whose velocity relative to the
 * ground is over 0.03 wu/tick makes event 10 (the point's `metallic` flag) or 9 on its ground material, at the point pushed along the
 * ground normal by (ground_depth - radius + 0.003) (the contact point; mass point def +0x68 = Invader `radius`), facing
 * slip * 0.866 / speed + normal * 0.5 (60 degrees off the ground), scale PIN((speed - 0.03) * 4.5454545). The vehi without a foot tag is
 * filtered by the level (it knows the matfx tables). A point on a surface with no material (VEHICLE_MATERIAL_NONE: the flat FIREFIGHT floor, a
 * machine's panel) makes its event too, as create_slipping_effects does (it passes ground_material_type whatever it is): src/matfx.c gives it the
 * default dust (matfx_vehicle), the sound stays silent (footstep_vehicle: no row past FOOT_MATERIALS). */
static void slip_events(const dcvh_type_t *t, const dcvh_point_t *pts, const mp_t *mp) {
    if (sound_slot < 0) return;
    for (unsigned i = 0; i < t->point_count; i++) {
        const mp_t *m = &mp[i];
        if (!m->ground) continue;   /* airborne: nothing (create_slipping_effects tests mass point flag bit 1 only) */
        float speed = shz_vec3_magnitude(m->slip);   /* zero-safe: shz_sqrtf inside (tests/test_zero_vector.py) */
        if (!(speed > 0.03f)) continue;
        if (slip_ring_n >= VEHICLE_SLIP_RING) return;   /* full: the rest of the tick is dropped */
        vehicle_slip_event_t *e = &slip_ring[slip_ring_n++];
        float depth = m->depth - pts[i].radius + 0.003f;
        shz_vec3_t at = shz_vec3_add(m->pos, shz_vec3_scale(m->n, depth));
        shz_vec3_t fwd = shz_vec3_add(shz_vec3_scale(m->slip, 0.8660254f / speed), shz_vec3_scale(m->n, 0.5f));
        e->vehicle = (int16_t)sound_slot;
        e->event = (pts[i].flags & 1u) ? 10 : 9;
        e->material = m->material;
        vput(e->pos, at);
        vput(e->forward, fwd);
        e->scale = shz_clampf((speed - 0.03f) * 4.5454545f, 0.0f, 1.0f);
    }
}

/* update_suspension :1729-1736: the largest rise (shift - current) of any suspension this tick above 0.3 plays the suspension sound at
 * PIN((shift - 0.3) / 0.6); returns 1 when it did (create_crashing_effects is then skipped, vehicle_update :2670-2671). */
static int suspension_sound(float maximum_shift) {
    if (maximum_shift <= 0.3f) return 0;
    push_sound(VEHICLE_SOUND_SUSPENSION, shz_clampf((maximum_shift - 0.3f) * (1.0f / (0.9f - 0.3f)), 0.0f, 1.0f));
    return 1;
}

/* create_crashing_effects :1744-1806: the velocity change over the tick above 0.02 wu/tick with a mass point in contact plays the crash sound at
 * PIN((|dv| - 0.02) x 45.45). The contact test is mass point flag bit 1; the port reads it as `ground` (HYPOTHESIS: the bit's name is not recovered).
 * The vehicle_hit_environment damage of the same function is not applied: the port has no vehicle damage yet (docs/archive/graphics/CE_FIDELITY_PLAN.md G V2). */
static void crash_sound(const float prev_vel[3], const float vel[3], const mp_t *mp, unsigned points) {
    float d[3] = { vel[0] - prev_vel[0], vel[1] - prev_vel[1], vel[2] - prev_vel[2] };
    float speed = shz_sqrtf(shz_mag_sqr3f(d[0], d[1], d[2]));
    if (speed <= 0.02f) return;
    for (unsigned i = 0; i < points; i++)
        if (mp[i].ground) { push_sound(VEHICLE_SOUND_CRASH, shz_clampf((speed - 0.02f) * 45.454544f, 0.0f, 1.0f)); return; }
}

static float suspension_update(const vehicle_defs_t *defs, vehicle_t *v, const dcvh_type_t *t, const mp_t *mp) {
    float maximum_shift = 0.0f;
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
        if (shift - current > maximum_shift) maximum_shift = shift - current;
        v->susp[s] = quantize_byte((shift + current) * 0.5f);
    }
    return maximum_shift;
}

/* physics_update_new: the object is at rest when EVERY mass point is at rest (|v|^2 < 0.0011111), at least 3 points are on the ground, no point
 * is on a volatile surface (v1 treats none as volatile, spec D7 step 7), and the body's own velocities and accelerations are under the limits. */
int vehicle_rest_test(int rest_points, int points, int ground_points, float lin_v2, float ang_v2, float lin_a2, float ang_a2) {
    return rest_points == points && ground_points >= 3 && lin_v2 <= REST_LIN_V2 && ang_v2 <= REST_ANG_V2 && lin_a2 <= REST_LIN_A2 && ang_a2 <= REST_ANG_A2;
}

/* ---------------------------------------------------------------------------------------------------------------------------------------------
 * the alien scout (the Ghost, CE fidelity G / V4 piece G1, docs/archive/feature/GHOST_DESIGN.md): units/vehicles.c update_alien_scout_physics :2105-2393.
 * The mass points, ground contact, friction and gravity are the jeep's (physics_compute_new); the antigrav is antigrav_force; what is the scout's own
 * is the magic force and torque (scout_magic, added to the solver's totals as physics.c physics_update :2301-2320 does) and the hover state (scout_hover).
 * DEPARTURE D2 (adaptation 5, the port has no water depth or forces): the `water_depth < 0.5` test of :2142 always passes. */

/* math/real_math.h normalize2d: a vector shorter than _real_epsilon stays as it is (OpenCE leaves it and returns 0) */
static inline shz_vec2_t scout_normalize2d(shz_vec2_t v) {
    const float m = shz_vec2_magnitude(v);
    return m >= 0.0001f ? shz_vec2_scale(v, 1.0f / m) : v;
}

#define SCOUT_STEER_CUT_ANGLE 0.785398185f   /* :2172 45 degrees */
#define SCOUT_YAW_GAIN 0.0069813174f         /* :2192 desired yaw rate = sqrt(|steering| x this) rad/tick */
#define SCOUT_YAW_ACCEL 0.0034906587f        /* :2198 the yaw rate error clamp, rad/tick^2 (0.2 degrees) */
#define SCOUT_CONTROL_TORQUE 0.0015514038f   /* :2253-2256 the stick's air attitude torque */
#define SCOUT_LEVEL_TORQUE 0.0038785094f     /* :2258 */
#define SCOUT_JUMP_PITCH (-0.005817764f)     /* :2307 */

/* update_alien_scout_physics :2124-2352: the magic force and torque of one tick from the vehicle's state BEFORE the physics step (seat power, hover,
 * throttle, steering angle, the brake flag, on ground / airborne ticks). t->max_fwd is the definition's `unknown2f8` (maximum forward speed, 0.225 on the
 * Ghost), t->accel its `unknown300` (acceleration, 0.005). Both outputs are written. */
static __attribute__((noinline)) void scout_magic(const dcvh_type_t *t, const dcvh_physics_t *ph, const vehicle_t *v, shz_vec3_t *force_out, shz_vec3_t *torque_out) {
    shz_vec3_t force = shz_vec3_fill(0.0f), torque = shz_vec3_fill(0.0f);
    const float antigrav = v->seat_power[0], hover = v->hover_level, steering = v->steering_angle;
    const shz_vec3_t fwd = vget(v->forward), up = vget(v->up), w = vget(v->ang), vel = vget(v->vel);
    if (up.z > -0.2f) {                                  /* :2142 (water: DEPARTURE D2) */
        const shz_mat3x3_t F = frame_of(fwd, up);
        const shz_vec3_t local = shz_mat3x3_transform_vec3_transpose(&F, vel);
        if (hover > 0.0f) {                              /* :2153-2185 the drive: a target LOCAL velocity, forward and sideways */
            float maximum_speed = t->max_fwd, maximum_acceleration = t->accel;
            if (v->flags & VEH_F_BRAKE) maximum_speed *= 0.8f;
            shz_vec3_t acceleration = shz_vec3_init(maximum_speed * v->throttle_i - local.x, maximum_speed * v->throttle_j - local.y, 0.0f);
            if (v->on_ground_ticks > 0 && shz_fabsf(steering) > SCOUT_STEER_CUT_ANGLE)
                maximum_acceleration *= 1.0f - shz_fminf((float)v->on_ground_ticks * 0.05f, 0.98f);
            const float a2 = shz_vec3_magnitude_sqr(acceleration);   /* limit3d */
            if (a2 > maximum_acceleration * maximum_acceleration) acceleration = shz_vec3_scale(acceleration, maximum_acceleration * shz_inv_sqrtf(a2));
            force = shz_vec3_add(force, shz_vec3_scale(shz_mat3x3_transform_vec3(&F, acceleration), ph->mass * hover));
        }
        if (hover > 0.0f) {                              /* :2187-2206 the yaw seek toward the look */
            const float current = shz_vec3_dot(up, w);
            const float sign = steering != 0.0f ? (steering < 0.0f ? -1.0f : 1.0f) : 0.0f;
            float desired = shz_sqrtf(shz_fabsf(steering) * SCOUT_YAW_GAIN) * sign;
            if (shz_fabsf(desired) > 0.0001f && steering / desired < 2.0f) desired = steering * 0.5f;
            const float error = shz_clampf(desired - current, -SCOUT_YAW_ACCEL, SCOUT_YAW_ACCEL);
            torque = shz_vec3_add(torque, shz_vec3_scale(up, error * ph->zz * hover));
        }
        if (hover < 1.0f) {                              /* :2208-2294 the air attitude: level seeking plus the stick */
            const shz_vec3_t left = shz_vec3_cross(up, fwd);
            const shz_vec2_t forward2d = scout_normalize2d(shz_vec2_init(fwd.x, fwd.y)), left2d = scout_normalize2d(shz_vec2_init(left.x, left.y));
            float control_i = 0.0f, control_j = 0.0f, torque_a, torque_b;
            if (up.z > 0.0f) {
                const shz_vec2_t up2d = shz_vec2_init(up.x, up.y), w2d = shz_vec2_init(w.x, w.y);
                const float level_i = -shz_vec2_dot(up2d, forward2d) - 15.0f * shz_vec2_dot(w2d, left2d);
                const float level_j = -shz_vec2_dot(up2d, left2d) + 15.0f * shz_vec2_dot(w2d, forward2d);
                const float pa = v->throttle_i * level_i, pb = v->throttle_j * level_j;
                const float weight_a = shz_fabsf(level_i) * (pa != 0.0f ? (pa < 0.0f ? -1.0f : 1.0f) : 0.0f);
                const float weight_b = shz_fabsf(level_j) * (pb != 0.0f ? (pb < 0.0f ? -1.0f : 1.0f) : 0.0f);
                control_i += v->throttle_i * shz_clampf(weight_a + 1.0f, 0.3f, 2.5f) * SCOUT_CONTROL_TORQUE;
                control_j += v->throttle_j * shz_clampf(weight_b + 1.0f, 0.3f, 2.5f) * SCOUT_CONTROL_TORQUE;
                const float level_scale = (1.0f - up.z) * SCOUT_LEVEL_TORQUE;
                torque_a = level_scale * level_i + control_i;
                torque_b = level_scale * level_j;
            } else {
                torque_a = v->throttle_i * SCOUT_CONTROL_TORQUE + control_i;
                torque_b = v->throttle_j * SCOUT_CONTROL_TORQUE;
            }
            torque_b += control_j;
            const shz_vec3_t air = shz_vec3_add(shz_vec3_scale(left, ph->yy * torque_a), shz_vec3_scale(fwd, -(ph->xx * torque_b)));
            torque = shz_vec3_add(torque, shz_vec3_scale(air, 1.0f - hover));
        }
        if (v->flags & VEH_F_BRAKE) {                    /* :2296-2344 jump held: nose up and lift with forward speed, a fading push while airborne */
            const float speed = t->max_fwd > 0.0f ? shz_clampf(shz_vec3_dot(fwd, vel) / t->max_fwd, 0.0f, 1.0f) : 0.0f;
            const shz_vec3_t left = shz_vec3_cross(up, fwd);
            if (speed > 0.0f) {
                torque = shz_vec3_add(torque, shz_vec3_scale(left, ph->yy * speed * hover * SCOUT_JUMP_PITCH));
                force.z += ph->mass * speed * hover * 0.004f;
            }
            if (v->airborne_ticks > 0) {
                shz_vec3_t axis = shz_vec3_cross(left, shz_vec3_init(0.0f, 0.0f, 1.0f));
                const float m = shz_vec3_magnitude(axis);   /* normalize3d: 0 below _real_epsilon */
                if (m >= 0.0001f) {
                    axis = shz_vec3_scale(axis, 1.0f / m);
                    const float fade = shz_clampf(1.0f - (float)v->airborne_ticks * (1.0f / 30.0f), 0.0f, 1.0f);
                    force = shz_vec3_add(force, shz_vec3_scale(axis, (1.0f - hover) * ph->mass * fade * 0.002f));
                    force.z += (1.0f - hover) * ph->mass * fade * 0.001f;
                }
            }
        }
        force = shz_vec3_scale(force, antigrav);        /* :2346-2352 */
        torque = shz_vec3_scale(torque, antigrav);
    }
    *force_out = force;
    *torque_out = torque;
}

/* The magic terms added to the solver's totals (physics.c physics_update :2301-2320). Its own noinline function so the jeep's force sums are never
 * merged with a zero magic term: with -ffast-math the Warthog must stay bit identical (tests/test_vehicle_ghost.py WarthogIdentity). */
static __attribute__((noinline)) void scout_add_magic(const dcvh_type_t *t, const dcvh_physics_t *ph, const vehicle_t *v, shz_vec3_t *total_force, shz_vec3_t *total_torque) {
    shz_vec3_t magic_force, magic_torque;
    scout_magic(t, ph, v, &magic_force, &magic_torque);
    *total_force = shz_vec3_add(*total_force, magic_force);
    *total_torque = shz_vec3_add(*total_torque, magic_torque);
}

/* update_alien_scout_physics :2356-2388, after the physics step: ratio = the powered mass points antigraving / the powered mass points (the points whose
 * powered_mass_point_index is set), target PIN(ratio x max(up.k, 0.4), 0, 1), moved by at most 0.1 a tick. */
static void scout_hover(vehicle_t *v, int powered_points, int antigraving_points) {
    const float maximum = shz_fmaxf(v->up[2], 0.4f);
    const float ratio = powered_points > 0 ? (float)antigraving_points / (float)powered_points : 0.0f;
    float target = shz_clampf(ratio * maximum, 0.0f, 1.0f);
    if (target - v->hover_level > 0.1f) target = v->hover_level + 0.1f;
    else if (target - v->hover_level < -0.1f) target = v->hover_level - 0.1f;
    v->hover_level = target;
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
    /* 9c TREADS, update_human_tank_physics (units/vehicles.c:1887-1898): each tread runs by its speed (left = speed - turn, right = turn + speed), kept in [0, circumference).
     * OpenCE divides by the tag's circumference unguarded; a tank without one keeps its treads at 0 here. Visual only (the shader scroll), no force. */
    if (t->vehicle_type == DCVH_VEHICLE_HUMAN_TANK && t->wheel_circumference > 0.0f) {
        const float run[2] = { v->speed - v->turn, v->turn + v->speed };
        for (int k = 0; k < 2; k++) {
            v->tread[k] = shz_fmodf(v->tread[k] + run[k], t->wheel_circumference);
            if (v->tread[k] < 0.0f) v->tread[k] += t->wheel_circumference;
        }
    }
    float prev_vel[3];
    dce_memcpy(prev_vel, v->vel, 12);   /* vehicle_update's previous_velocity, for create_crashing_effects */
    const int scout = t->vehicle_type == DCVH_VEHICLE_ALIEN_SCOUT;
    make_drive(t, v, &drv);
    compute_forces(defs, t, ph, v, &drv, sim, mp, &tf, &tt);
    /* vehicle.collision_force / torque are zero (vehicle-vehicle contact is dropped, adaptation 5); no magic force for the jeep */
    if (scout) scout_add_magic(t, ph, v, &tf, &tt);      /* physics.c physics_update :2301-2320; v is still the state before the step */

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
                dce_memcpy(worst_n, h.normal, 12);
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
    dce_memcpy(v->forward, fwd, 12);
    dce_memcpy(v->up, up, 12);

    int rest_points = 0, ground = 0, antigraving = 0;
    for (unsigned i = 0; i < t->point_count; i++) { rest_points += mp[i].rest; ground += mp[i].ground; antigraving += mp[i].antigrav; }
    v->ground_points = (uint8_t)ground;
    v->at_rest = (uint8_t)vehicle_rest_test(rest_points, (int)t->point_count, ground, shz_vec3_magnitude_sqr(lin_vel), shz_vec3_magnitude_sqr(ang_vel),
                                            shz_vec3_magnitude_sqr(lin_acc), shz_vec3_magnitude_sqr(ang_acc));

    if (scout) {                                         /* update_alien_scout_physics :2356-2388: the hover state after physics_update */
        int powered = 0;
        for (unsigned i = 0; i < t->point_count; i++) powered += pts[i].powered_index >= 0;
        scout_hover(v, powered, antigraving);
    }
    /* compute_airborne_ticks; :917-918: an antigraving point also resets airborne_ticks but is no ground (the jeep has none) */
    if (v->airborne_ticks < 0xff) v->airborne_ticks++;
    if (ground) {
        v->airborne_ticks = 0;
        if (v->on_ground_ticks < 0xff) v->on_ground_ticks++;
    } else {
        v->on_ground_ticks = 0;
        if (antigraving) v->airborne_ticks = 0;
    }

    slip_events(t, pts, mp);                             /* vehicle_update :2669 create_slipping_effects, before update_suspension */
    if (!suspension_sound(suspension_update(defs, v, t, mp)))
        crash_sound(prev_vel, v->vel, mp, t->point_count);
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
    dce_memcpy(v->forward, fwd, 12); dce_memcpy(v->up, up, 12);
}

/* ---------------------------------------------------------------------------------------------------------------------------------------------
 * units/vehicles.c vehicle_update */

static void vehicle_tick(const vehicle_defs_t *defs, vehicle_t *v, const vehicle_control_t *ctl, sim_t *sim, int allow_physics) {
    const dcvh_type_t *t = &defs->types[v->type];
    if (!vehicle_type_simulated(t)) return;              /* phase C vehicles are kinematic: nothing moves them here */

    if (v->parent) {                                     /* a carried vehicle zeroes its velocities and skips physics */
        dce_memset(v->vel, 0, 12); dce_memset(v->ang, 0, 12);
        v->at_rest = 0;
        return;
    }
    /* unit_update: the vehicle copies its driver's control; no driver = zero throttle.  seat_power ramps by 1/(powerup * 30). */
    if (v->driver >= 0 && ctl) {
        v->throttle_i = ctl->throttle_i; v->throttle_j = ctl->throttle_j;
        dce_memcpy(v->facing, ctl->facing, 12);
        if (ctl->flags & VEHICLE_CTL_CROUCH) v->flags |= VEH_F_CROUCH; else v->flags &= ~VEH_F_CROUCH;
    } else {
        v->throttle_i = v->throttle_j = 0.0f;
        dce_memset(v->facing, 0, 12);                        /* HYPOTHESIS: an empty seat leaves desired_facing_vector zero, so the steering angle is 0 */
        v->flags &= ~VEH_F_CROUCH;
    }
    {   /* units.c :6058-6098: seat 0 is powered while there is a driver and the unit is not dead (:6079 _object_dead_bit) */
        float target = v->driver >= 0 && !(v->flags & VEH_F_DEAD) ? 1.0f : 0.0f;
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
    /* The upend block (vehicles.c :2500-2561, CE fidelity G / V2): the player's flip (vehicle_flip: players.c sets the bit and `approach_type`, which is
     * this datum's upending_type, vehicle.h) spins the vehicle about its forward axis (approach 1, 2: from the side, tilted by the nose's pitch) or its
     * left axis (3, 4: nose up / down) for at most 30 ticks while up.z <= 0.9; the rate is -2 up.z clamped to the type's flipping angular velocities. */
    if ((v->flags & VEH_F_UPEND) && v->upending_type && v->upending_ticks < 30 && v->up[2] <= 0.9f) {
        const int type = v->upending_type;
        float torque = (type == 2 || type == 4) ? 0.3f : -0.3f;
        shz_vec3_t fwd = vget(v->forward), up = vget(v->up), side = shz_vec3_cross(fwd, up);
        shz_vec3_t axis = (type == 4 || type == 3) ? side : fwd;
        float roll = v->up[2] * -2.0f;
        if (roll < t->flip_min) roll = t->flip_min;
        else if (roll > t->flip_max) roll = t->flip_max;
        torque *= roll;
        v->at_rest = 0;
        if (type == 2 || type == 1) axis = shz_vec3_add(axis, shz_vec3_scale(side, -v->forward[2]));   /* point_from_line3d(axis, forward x up, -forward.k) */
        vput(v->ang, shz_vec3_scale(axis, torque));
        if (t->vehicle_type == 5) { if (v->vel[2] > -0.01f) v->vel[2] = -0.01f; }   /* an alien fighter falls */
        else if (t->vehicle_type == 0) vput(v->vel, shz_vec3_scale(fwd, shz_vec3_dot(fwd, vget(v->vel))));   /* a tank keeps only its forward velocity */
        v->upending_ticks++;
    } else {
        v->upending_ticks = 0; v->upending_type = 0; v->flags &= ~VEH_F_UPEND;
    }

    {
        const float speed_params[4] = { t->max_fwd, t->max_rev, t->accel, t->decel };
        const float slide_params[4] = { t->slide_max_left, t->slide_max_right, t->slide_accel, t->slide_decel };
        if (v->flags & VEH_F_BRAKE) speed_seek(&v->speed, speed_params, 0.0f, 1.0f);
        else {
            speed_seek(&v->speed, speed_params, v->throttle_i, 1.0f);   /* the throttle IS the target speed in wu/tick, clamped by the maximum */
            speed_seek(&v->slide, slide_params, v->throttle_j, 1.0f);
        }
        if (t->vehicle_type == DCVH_VEHICLE_HUMAN_TANK) {
            /* vehicle_update :2600-2616 (definition->vehicle_type 0): a tank's turn is a tread speed difference, seeked like the speed: to 0 while the tank stands, else to
             * PIN(steering_angle * 2 / pi, -1, 1) * the maximum forward speed at twice the rate */
            if (v->speed == 0.0f) speed_seek(&v->turn, speed_params, 0.0f, 1.0f);
            else speed_seek(&v->turn, speed_params, shz_clampf(v->steering_angle * 0.63661975f, -1.0f, 1.0f) * t->max_fwd, 2.0f);
        } else {
            float desired = v->speed < 0.0f ? -v->steering_angle : v->steering_angle;
            if (desired < t->turn_right) desired = t->turn_right;       /* turn_right is the lower limit (negative), turn_left the upper */
            else if (desired > t->turn_left) desired = t->turn_left;
            position_seek(&v->turn, t->turn_left, t->turn_right, desired, t->turn_rate * (1.0f / 30.0f));
        }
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
        suspension_sound(suspension_update(defs, v, t, NULL));
    }
}

/* ---------------------------------------------------------------------------------------------------------------------------------------------
 * the table */

void vehicles_init(vehicles_t *vs) {
    dce_memset(vs, 0, sizeof(*vs));
    vs->last_evicted_placement = -1;
    vs->last_exit_vehicle = -1;
    for (int i = 0; i < 4; i++) vs->gone[i] = vs->pilot_kill[i] = vs->rider_kill[i] = -1;
}

void vehicle_destroy(vehicles_t *vs, int vi) {
    if (vi < 0 || vi >= VEHICLE_MAX) return;
    if (vs->v[vi].created) {
        vehicle_cargo_unload(vs, vi);                    /* a cargo vehicle frees its carrier's seat; a carrier lets its cargo go (unit_exit_seat_end) */
        for (int i = 0; i < VEHICLE_MAX; i++)
            if (vs->v[i].created && vs->v[i].parent == vi + 1) vehicle_cargo_unload(vs, i);
    }
    for (int r = 0; r < VEHICLE_BOARD_MAX; r++) if (vs->board[r].spawn && vs->board[r].vehicle == vi) dce_memset(&vs->board[r], 0, sizeof(vs->board[r]));   /* a slot is reused: no walk may lead to the next vehicle */
    dce_memset(&vs->v[vi], 0, sizeof(vs->v[vi]));
}

int vehicle_find_placement(const vehicles_t *vs, int placement) {
    for (int i = 0; i < VEHICLE_MAX; i++)
        if (vs->v[i].created && vs->v[i].placement == placement) return i;
    return -1;
}

void vehicle_door(vehicles_t *vs, int vi, int open) {
    if (vi < 0 || vi >= VEHICLE_MAX || !vs->v[vi].created) return;
    vehicle_t *v = &vs->v[vi];
    const uint8_t want = open ? VEH_DOOR_OPENING : VEH_DOOR_CLOSING;
    if (v->door_state == want) return;                   /* units.c:10598: new_state != the current state, else nothing restarts */
    v->door_prev = v->door_state; v->door_prev_tick = v->door_tick;
    v->door_state = want; v->door_tick = 0;
}

void vehicle_set_collideable(vehicles_t *vs, int vi, int collideable) {
    if (vi < 0 || vi >= VEHICLE_MAX || !vs->v[vi].created) return;
    if (collideable) vs->v[vi].flags &= ~VEH_F_NO_COLLISIONS; else vs->v[vi].flags |= VEH_F_NO_COLLISIONS;
}

int vehicle_collideable(const vehicle_t *v) {
    return !(v->flags & VEH_F_NO_COLLISIONS);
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

static uint64_t pvs_inactive;   /* vehicles_set_pvs_inactive: slots out of the players' PVS (objects.c:4615-4650) */
void vehicles_set_pvs_inactive(uint64_t mask) { pvs_inactive = mask; }
/* D13: which vehicles run physics this tick.  Occupied vehicles always; then the nearest in-range vehicles that are not at rest up to
 * VEHICLE_MAX_AWAKE; a vehicle that is not on the ground (fewer than 3 contacts) keeps running for VEHICLE_AIR_SETTLE_TICKS so it never floats. */
static uint64_t select_awake(vehicles_t *vs, const vehicle_defs_t *defs) {   /* bit i: slot i (G0: VEHICLE_MAX 36 > 32) */
    uint64_t mask = 0;
    int slots = VEHICLE_MAX_AWAKE;
    int cand[VEHICLE_MAX], nc = 0;
    float cd[VEHICLE_MAX];
    for (int i = 0; i < VEHICLE_MAX; i++) {
        vehicle_t *v = &vs->v[i];
        if (!v->created || v->parent || vehicle_outside_bsp(v) ||
            !vehicle_type_simulated(&defs->types[v->type]))
            continue;
        if (v->driver >= 0) { mask |= 1ull << i; slots--; v->air_ticks = 0; continue; }
        if (v->at_rest || ((pvs_inactive >> i) & 1ull)) continue;   /* deactivated: objects.c:4662-4680 updates active objects only */
        float d2 = dist2_focus(vs, v);
        if (!vs->has_focus || d2 <= sqrf(VEHICLE_SIM_RADIUS)) { cand[nc] = i; cd[nc++] = d2; }
        else if (v->ground_points < 3 && v->air_ticks < VEHICLE_AIR_SETTLE_TICKS) { mask |= 1ull << i; v->air_ticks++; }
    }
    for (int k = 0; k < nc; k++) {                       /* nearest first (selection by repeated minimum: at most VEHICLE_MAX entries) */
        int best = -1;
        for (int j = 0; j < nc; j++) if (cand[j] >= 0 && (best < 0 || cd[j] < cd[best])) best = j;
        if (best < 0) break;
        int i = cand[best];
        cand[best] = -1;
        if (slots > 0) { mask |= 1ull << i; slots--; vs->v[i].air_ticks = 0; }
        else if (vs->v[i].ground_points < 3 && vs->v[i].air_ticks < VEHICLE_AIR_SETTLE_TICKS) { mask |= 1ull << i; vs->v[i].air_ticks++; }
    }
    return mask;
}

static void seat_tick(vehicles_t *vs, const vehicle_defs_t *defs, int vi);
static void kinematic_pass(vehicles_t *vs, const vehicle_defs_t *defs, const vehicle_world_t *world);
static int fighter_ai_flown(const vehicle_defs_t *d, const vehicle_t *v);                                  /* CE fidelity F, at the end of the file */
static void fighter_pass(vehicles_t *vs, const vehicle_defs_t *d, const vehicle_world_t *world);
static void player_fighter_pass(vehicles_t *vs, const vehicle_defs_t *d, const vehicle_control_t ctl[VEHICLE_MAX], const vehicle_world_t *world);   /* the player's Banshee, at the end of the file */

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
    vehicle_exit_expire(vs);                             /* the run-over grace rows whose 90 ticks ended (units.c:3245-3246 / physics.c:1136-1139) */
    if (focus) { dce_memcpy(vs->focus, focus, 12); vs->has_focus = 1; }
    kinematic_pass(vs, defs, world);                     /* P-C2: the ships' baked paths first, then the cargo on their seats */
    player_fighter_pass(vs, defs, ctl, world);           /* a Banshee whose driver seat the player holds flies on his throttle and look (c40 / d20 / d40 / b40), a vacated one falls */
    uint64_t awake = select_awake(vs, defs);
    for (int pass = 0; pass < 2; pass++) {               /* pass 0: the player's vehicle, which is charged first; pass 1: the rest, which the budget can hold */
        for (int i = 0; i < VEHICLE_MAX; i++) {
            vehicle_t *v = &vs->v[i];
            if (!v->created || vehicle_outside_bsp(v) || budget_exempt(v) != (pass == 0))
                continue;
            int run = (int)((awake >> i) & 1ull);
            int before = sim.traces;
            seat_tick(vs, defs, i);
            if (pass == 1 && run && !v->at_rest && budget && *budget < VEHICLE_TICK_TRACES) { run = 0; vs->budget_skips++; }
            sound_slot = i;
            vehicle_tick(defs, v, ctl ? &ctl[i] : NULL, &sim, run);
            sound_slot = -1;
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
    int best_out = 0;
    for (int i = 0; i < VEHICLE_MAX; i++) {
        const vehicle_t *v = &vs->v[i];
        if (!v->created || vehicle_occupied(v) || v->parent || is_carrier(vs, i))
            continue;
        if (i < 32 && ((protect >> i) & 1u))
            continue;
        const int out = vehicle_outside_bsp(v);
        if (best < 0 || (out && !best_out) ||
            (out == best_out && v->serial < vs->v[best].serial)) {
            best = i;
            best_out = out;
        }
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
    float ground_z = shz_lerpf(a[2], b[2], h.fraction);
    const shz_vec3_t hn = vget(h.normal);
    const float hlen2 = shz_vec3_magnitude_sqr(hn);
    const int valid_n = hlen2 > 0.5f && hlen2 < 1.5f && h.normal[2] >= 0.5f;
    const float nz = valid_n ? shz_vec3_normalize_safe(hn).z : 1.0f;
    const int sloped = valid_n && nz < 0.9995f;
    if (sloped) align_frame_to_normal(v->forward, v->up, h.normal);
    shz_mat3x3_t F = frame_of(vget(v->forward), vget(v->up));
    const shz_vec3_t up_axis = sloped ? vget(v->up) : shz_vec3_init(0.0f, 0.0f, 1.0f);
    float low = 1.0e9f;
    float bottom[VEHICLE_MAX_POINTS];
    for (unsigned i = 0; i < t->point_count; i++) {
        shz_vec3_t r = shz_mat3x3_transform_vec3(&F, shz_vec3_sub(vget(pts[i].position), vget(ph->com)));
        bottom[i] = shz_vec3_dot(r, up_axis) - pts[i].radius;
        if (bottom[i] < low) low = bottom[i];
    }
    int lowest = 0;
    for (unsigned i = 0; i < t->point_count; i++) if (bottom[i] < low + 0.02f) lowest++;
    const float eq_pen = ph->ground_depth / (float)(lowest > 0 ? lowest : 1);
    const float d_target = -low - eq_pen;
    v->com[2] = ground_z + (sloped ? d_target / nz : d_target);
    if (sloped) {
        /* Guard against convex ridges/bumps under support points on curved terrain (sloped spawns only). */
        float max_pen = 0.0f;
        for (unsigned i = 0; i < t->point_count; i++) {
            if (bottom[i] >= low + 0.02f) continue;
            shz_vec3_t wp = shz_vec3_add(vget(v->com), shz_mat3x3_transform_vec3(&F, shz_vec3_sub(vget(pts[i].position), vget(ph->com))));
            const float span = pts[i].radius + 0.5f;
            float pa[3] = { wp.x, wp.y, wp.z + span }, pb[3] = { wp.x, wp.y, wp.z - span };
            vehicle_hit_t phit;
            if (!world_trace(&sim, pa, pb, 0.0f, &phit) || phit.fraction >= 1.0f || phit.normal[2] < 0.5f) continue;
            const shz_vec3_t pn = shz_vec3_normalize_safe(vget(phit.normal));
            const float pt_gz = shz_lerpf(pa[2], pb[2], phit.fraction);
            const float pen = pts[i].radius - (wp.z - pt_gz) * pn.z;
            if (pen > max_pen) max_pen = pen;
        }
        if (max_pen > eq_pen + 0.02f) v->com[2] += (max_pen - eq_pen) / nz;
    }
    dce_memset(v->vel, 0, 12); dce_memset(v->ang, 0, 12);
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
    dce_memset(v, 0, sizeof(*v));
    const float *p = pos ? pos : pl->pos, *r = rot ? rot : pl->rot;
    euler_axes(r, v->forward, v->up);
    dce_memcpy(v->com, p, 12);
    v->type = pl->type; v->placement = (uint16_t)placement;
    v->created = 1; v->enterable = 1; v->driver = -1; v->gunner = -1; v->parent_seat = -1;
    v->serial = ++vs->serial_next;
    v->body = 1.0f;                                      /* CE fidelity F: object_initialize_vitality; units.c:4775 a placement's body vitality > 0 replaces it */
    if (pl->body_vitality > 0.0f && pl->body_vitality != 1.0f) { v->body = pl->body_vitality; v->flags |= VEH_F_DAMAGED; }
    v->fly_list = v->fly_pos = -1;
    if (vehicle_type_fixed(t)) {                         /* work item J2b: a gun turret settles once (vehicle_new raises it, physics_update drops it on its four mass points) and stays */
        const float lift = t->bounding_radius * 0.5f;
        v->com[2] += lift;                               /* vehicle_new */
        if (!drop_to_ground(defs, world, v)) v->com[2] -= lift;   /* no world (a host test) or no floor within VEHICLE_DROP_MAX: it stands where the scenario puts it */
        v->at_rest = 1;                                  /* units.c :1486 unit_set_enterable_by_player / :5150 unit_find_nearby_seat: only a dead vehicle or the not-enterable flag keep the player off a seat; a gun turret is enterable armed or not (the armed gate is gone, the campaign's turrets all carry a weapon) */
        return slot;
    }
    if (!vehicle_type_simulated(t)) {                    /* kinematic: placed where the scenario says (phase C paths move it) */
        if (t->vehicle_type == DCVH_VEHICLE_ALIEN_FIGHTER && !(t->type_flags & DCVH_TYPE_PHYS_OLD)) {   /* #285: the scenario position is the object ORIGIN; OpenCE centre of mass = world_matrix x physics center_of_mass (physics/physics.c:497), the
            * port's com is the centre of mass (vframe origin = com - F com): a parked Banshee stood its 0.6 wu com low, the hull in the floor. Its paths start under
            * VEHICLE_PATH_SNAP of this (|com| 0.61 wu), so they play as before; the Pelican, dropship and lifepods keep the old pose (paths baked from it) */
            const shz_mat3x3_t F = frame_of(vget(v->forward), vget(v->up));
            vput(v->com, shz_vec3_add(vget(v->com), shz_mat3x3_transform_vec3(&F, vget(defs->physics[pl->type].com))));
        }
        return slot;
    }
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
    dce_memset(out, 0, sizeof(*out));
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
    dce_memset(out, 0, sizeof(*out));
    out->steer_clip = out->speed_clip = -1;
    out->door_clip = out->door_prev_clip = -1; out->door_blend = 1.0f;
    out->aim_clip = -1;
    out->fire_clip = -1;
    out->fire_frame = 0.0f;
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
    if (v->door_state) {   /* units.c unit_preprocess_node_orientations: the state's base clip at frame = ticks, held at its end (anim_orient_base clamps), blended in from the pose before it */
        out->door_clip = (int16_t)((v->door_state == VEH_DOOR_OPENING ? t->door_open : t->door_close) - 1);
        out->door_frame = (float)v->door_tick;
        if (out->door_clip >= 0 && v->door_tick < VEHICLE_DOOR_BLEND_TICKS) {
            out->door_blend = (float)(v->door_tick + 1u) * (1.0f / (float)VEHICLE_DOOR_BLEND_TICKS);
            if (v->door_prev) out->door_prev_clip = (int16_t)((v->door_prev == VEH_DOOR_OPENING ? t->door_open : t->door_close) - 1);
            out->door_prev_frame = (float)v->door_prev_tick;
        }
    }
}

/* 9c AIM: models/model_animations.c:1756-1866 aiming_screen_apply, the cell part (the four quaternion nlerps are anim.c anim_orient_overlay_grid). fmod(x, 1) of
 * :1810 / :1838 is x - trunc(x) for the |x| this sees (a few frames); a fraction below 0 moves to the cell before (:1811-1815). */
static void aim_axis(float angle, float neg_delta, float pos_delta, int neg, int pos, int *index, float *fraction) {
    const float delta = angle < 0.0f ? neg_delta : pos_delta;
    const float frame = delta == 0.0f ? 0.0f : angle * shz_invf(delta);
    int i = (int)frame;                                 /* (short) truncates toward zero */
    float f = frame - (float)i;
    if (f < 0.0f) { f += 1.0f; i--; }
    if (i >= pos) { i = pos - 1; f = 1.0f; }            /* :1816-1820 */
    if (i < -neg) { i = -neg; f = 0.0f; }               /* :1821-1825 */
    *index = i + neg;
    *fraction = f;
}

int vehicle_aim_pose(const vehicle_defs_t *defs, const vehicle_t *v, float yaw, float pitch, vehicle_pose_t *out) {
    out->aim_clip = -1;
    if (!defs->aims || v->type >= defs->type_count) return 0;
    const dcvh_aim_t *a = &defs->aims[v->type];
    if (a->clip < 0) return 0;
    const int width = a->yaw_neg + a->yaw_pos + 1, height = a->pitch_neg + a->pitch_pos + 1;
    int yi, pi;
    float yf, pf;
    aim_axis(yaw, a->yaw_neg_delta, a->yaw_pos_delta, a->yaw_neg, a->yaw_pos, &yi, &yf);
    aim_axis(pitch, a->pitch_neg_delta, a->pitch_pos_delta, a->pitch_neg, a->pitch_pos, &pi, &pf);
    if (pi < 0 || pi >= height || yi < 0 || yi >= width) return 0;   /* :1849-1853 */
    const int ny = yi + 1 == width ? yi : yi + 1, np = pi + 1 == height ? pi : pi + 1;   /* :1855-1856 */
    out->aim_frame[0] = (int16_t)(yi + pi * width);
    out->aim_frame[1] = (int16_t)(ny + pi * width);
    out->aim_frame[2] = (int16_t)(yi + np * width);
    out->aim_frame[3] = (int16_t)(ny + np * width);
    out->aim_yaw_fraction = yf;
    out->aim_pitch_fraction = pf;
    out->aim_clip = a->clip;
    return 1;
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

void vehicle_model_matrix(const vehicle_defs_t *defs, const vehicle_t *v, float m[12]) {
    vframe_t f = vframe_of(defs, v);
    for (int r = 0; r < 3; r++) {
        for (int c = 0; c < 3; c++) m[r * 4 + c] = f.F.elem2D[c][r];
        m[r * 4 + 3] = r == 0 ? f.origin.x : r == 1 ? f.origin.y : f.origin.z;
    }
}

static const dcvh_seat_t *seat_row(const vehicle_defs_t *defs, const vehicle_t *v, int seat) {
    const dcvh_type_t *t = &defs->types[v->type];
    return seat >= 0 && seat < (int)t->seat_count ? &defs->seats[t->first_seat + seat] : NULL;
}

static int seat_points_in(const vframe_t *f, const dcvh_seat_t *s, const vehicle_marker_t *m, shz_vec3_t *entry, shz_vec3_t *seat_pos) {
    if (!s || !m || !m->ok || (s->flags & DCVH_SEAT_NOT_ENTERABLE)) return 0;
    shz_mat3x3_t M;
    dce_memcpy(&M, m->r, sizeof(M));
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

/* units.c:2993 unit_can_enter_seat (filled: a unit holds the seat, or the port's driver / gunner slot of that seat is taken; a player is refused at every seat while an
 * enemy rides), then units.c:5232-5252: a seat it cannot enter whose occupant is an AI actor ai_try_vehicle_eviction accepts is OCCUPIED. */
int vehicle_seat_state(const vehicle_defs_t *defs, const vehicle_t *v, int seat, const vehicle_entrant_t *entrant) {
    const dcvh_seat_t *row = seat_row(defs, v, seat);
    if (!row || seat < 0 || seat >= VEHICLE_MAX_SEATS) return VEHICLE_SEAT_NONE;
    const int filled = v->rider[seat] || ((row->flags & DCVH_SEAT_DRIVER) && v->driver >= 0) || ((row->flags & DCVH_SEAT_GUNNER) && v->gunner >= 0);
#if DCE_MULTIPLAYER
    if (entrant && (row->flags & entrant->refused & (DCVH_SEAT_DRIVER | DCVH_SEAT_GUNNER))) return VEHICLE_SEAT_NONE;   /* #577: a Halo 2 carrier takes no driver or gunner seat, not even by eviction */
#endif
    if (!filled && !(entrant && entrant->enemy_aboard)) return VEHICLE_SEAT_AVAILABLE;
    if (v->rider[seat] == 2 && v->rider_actor[seat] && entrant && (entrant->evictable >> seat & 1u)) return VEHICLE_SEAT_OCCUPIED;   /* occupant->unit.actor_index != NONE */
    return VEHICLE_SEAT_NONE;
}

int vehicle_find_seat(const vehicle_defs_t *defs, const vehicle_t *v, const vehicle_marker_t markers[], const float centre[3], int *seat, float *distance) {
    return vehicle_find_seat_for(defs, v, markers, centre, NULL, seat, distance);
}

/* units.c:5168 unit_find_nearby_seat.  The comparison keeps OpenCE's `||` (:5228: a closer seat replaces the best one even when its state is lower, so a nearer
 * occupied seat wins over a farther free one; the 1.5 scale applies once the best so far is a driver seat). */
int vehicle_find_seat_for(const vehicle_defs_t *defs, const vehicle_t *v, const vehicle_marker_t markers[], const float centre[3], const vehicle_entrant_t *entrant,
                          int *seat, float *distance) {
    const dcvh_type_t *t = &defs->types[v->type];
    int best_state = VEHICLE_SEAT_NONE, best_seat = -1, best_driver = 0;
    float best_distance = 1.0e30f, best_raw = 0.0f;
    if (seat) *seat = -1;
    if (distance) *distance = 0.0f;
    if (!v->created || !v->enterable || !markers) return VEHICLE_SEAT_NONE;  /* units.c :5150: a dead vehicle and the not-enterable flag only */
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
        int state = vehicle_seat_state(defs, v, s, entrant);
        if (state == VEHICLE_SEAT_NONE) continue;
        float scale = best_driver && !driver ? VEHICLE_ENTER_FAR_SCALE : 1.0f;
        if (best_seat < 0 || state > best_state || d * scale < best_distance) {
            best_state = state; best_seat = s; best_driver = driver; best_distance = d; best_raw = d;
        }
    }
    if (seat) *seat = best_seat;
    if (distance) *distance = best_raw;
    return best_state;
}

int vehicle_examine_player(const vehicle_defs_t *defs, const vehicle_t *v, int object, const vehicle_marker_t markers[], const float centre[3],
                           float player_speed2, vehicle_action_t *action) {
    return vehicle_examine_player_for(defs, v, object, markers, centre, player_speed2, NULL, action);
}

/* players.c player_examine_nearby_vehicle.  `centre` is the player's bounding sphere centre; the distance of the offer is to the vehicle's position
 * (object.position, the centre of mass) as player_set_action_result measures it. */
int vehicle_examine_player_for(const vehicle_defs_t *defs, const vehicle_t *v, int object, const vehicle_marker_t markers[], const float centre[3],
                               float player_speed2, const vehicle_entrant_t *entrant, vehicle_action_t *action) {
    if (!v->created || vehicle_outside_bsp(v) || (v->flags & VEH_F_DEAD)) return 0;          /* players.c :4094: nothing for a dead vehicle */
    if (!(v->up[2] > VEHICLE_FLIP_MIN_UP_Z)) {                     /* players.c :4161-4168 (G / V2): not upright, not upending, no driver: flip it */
        const dcvh_type_t *t = &defs->types[v->type];
        if ((v->flags & VEH_F_UPEND) || v->driver >= 0 || !vehicle_type_simulated(t)) return 0;
        float bc[3];
        vehicle_bounding_centre(defs, v, bc);
        const float reach = t->bounding_radius + VEHICLE_PLAYER_BOUNDING_RADIUS;   /* objects_in_sphere: the two bounding spheres touch */
        const float d2 = shz_vec3_distance_sqr(vget(bc), vget(centre));
        if (!(d2 < reach * reach)) return 0;
        return vehicle_action_offer(action, VEH_ACT_FLIP_VEHICLE, object, -1, shz_sqrtf(d2));
    }
    if (!v->enterable) return 0;
    if (!(player_speed2 < VEHICLE_EXAMINE_SPEED2)) return 0;
    if (!(shz_vec3_magnitude_sqr(vget(v->ang)) < VEHICLE_EXAMINE_SPEED2)) return 0;
    int seat;
    const int state = vehicle_find_seat_for(defs, v, markers, centre, entrant, &seat, NULL);
    if (state == VEHICLE_SEAT_NONE) return 0;
    return vehicle_action_offer(action, state == VEHICLE_SEAT_OCCUPIED ? VEH_ACT_EVICT_VEHICLE : VEH_ACT_ENTER_VEHICLE, object, seat,   /* players.c :4120 / :4140 */
                                shz_sqrtf(shz_vec3_distance_sqr(vget(v->com), vget(centre))));
}

int vehicle_evict_request(vehicles_t *vs, int vi, int seat) {   /* ai/ai.c:896 actor_stimulus_vehicle_eviction */
    if (!vs || vi < 0 || vi >= VEHICLE_MAX || seat < 0 || seat >= VEHICLE_MAX_SEATS) return 0;
    vehicle_t *v = &vs->v[vi];
    if (!v->created || v->rider[seat] != 2 || !v->rider_actor[seat]) return 0;
    v->evict |= (uint16_t)(1u << seat);
    return 1;
}

int vehicle_ejects_riders(const vehicle_t *v) {   /* units/bipeds.c:4245-4249: rider_ejection && vehicle->object.up.k < 0 && _object_on_ground_bit */
    return v && v->created && v->up[2] < 0.0f && v->ground_points > 0;
}

/* Once per vehicle tick (vehicles_update_budget, right after vs->tick++): a row whose window has ended is freed. The rows hold 16 bit ticks, so a row left standing would read as
 * graced again 32768 ticks (18 min) after it ended; freeing it the tick after its window (90 ticks) makes the signed compare exact for every row that is still held. */
void vehicle_exit_expire(vehicles_t *vs) {
    for (int i = 0; i < VEHICLE_EXIT_MAX; i++)
        if (vs->exited[i].spawn && (int16_t)(uint16_t)((uint16_t)vs->tick - vs->exited[i].until) > 0) vs->exited[i].spawn = 0;
}

void vehicle_exit_note(vehicles_t *vs, unsigned spawn, int vi) {   /* units.c:3245-3246 */
    if (!vs || vi < 0 || vi >= VEHICLE_MAX || spawn >= 0xffffu || !vs->v[vi].created) return;
    const uint16_t now = (uint16_t)vs->tick;
    int row = -1;
    for (int i = 0; i < VEHICLE_EXIT_MAX && row < 0; i++) if (vs->exited[i].spawn == spawn + 1) row = i;   /* one pair per unit */
    for (int i = 0; i < VEHICLE_EXIT_MAX && row < 0; i++) if (!vs->exited[i].spawn || (int16_t)(uint16_t)(now - vs->exited[i].until) > 0) row = i;   /* a free or an ended row */
    if (row < 0) {   /* full: the row that ends first goes */
        row = 0;
        for (int i = 1; i < VEHICLE_EXIT_MAX; i++) if ((int16_t)(uint16_t)(vs->exited[i].until - vs->exited[row].until) < 0) row = i;
    }
    vs->exited[row].spawn = (uint16_t)(spawn + 1);
    vs->exited[row].serial = (uint16_t)vs->v[vi].serial;
    vs->exited[row].until = (uint16_t)(now + VEHICLE_RUNOVER_GRACE);
}

int vehicle_exit_graced(const vehicles_t *vs, unsigned spawn, int vi) {   /* physics.c:1136-1139: damage only when game_time > exit + 90 or another vehicle */
    if (!vs || vi < 0 || vi >= VEHICLE_MAX || spawn >= 0xffffu || !vs->v[vi].created) return 0;
    for (int i = 0; i < VEHICLE_EXIT_MAX; i++)
        if (vs->exited[i].spawn == spawn + 1 && vs->exited[i].serial == (uint16_t)vs->v[vi].serial) return (int16_t)(uint16_t)(vs->exited[i].until - (uint16_t)vs->tick) >= 0;
    return 0;
}

void vehicle_ignore_set(vehicles_t *vs, unsigned spawn, int vi) {   /* ai/actions.c:4232-4233 */
    if (!vs || vi < 0 || vi >= VEHICLE_MAX || spawn >= 0xffffu || !vs->v[vi].created) return;
    int row = -1;
    for (int i = 0; i < VEHICLE_IGNORE_MAX && row < 0; i++) if (vs->ignore[i].spawn == spawn + 1) row = i;   /* one pair per unit: the new exit replaces it */
    for (int i = 0; i < VEHICLE_IGNORE_MAX && row < 0; i++) if (!vs->ignore[i].spawn || (int32_t)(vs->tick - vs->ignore[i].until) >= 0) row = i;   /* a free or an ended row */
    if (row < 0) {   /* full: the row that ends first goes */
        row = 0;
        for (int i = 1; i < VEHICLE_IGNORE_MAX; i++) if ((int32_t)(vs->ignore[i].until - vs->ignore[row].until) < 0) row = i;
    }
    vs->ignore[row].spawn = (uint16_t)(spawn + 1); vs->ignore[row].pad = 0;
    vs->ignore[row].serial = vs->v[vi].serial;
    vs->ignore[row].until = vs->tick + VEHICLE_IGNORE_TICKS;
}

int vehicle_ignored(const vehicles_t *vs, unsigned spawn, int vi) {   /* ai/actions.c:3778: vehicle == vehicle_ignore_index && game_time < vehicle_ignore_time */
    if (!vs || vi < 0 || vi >= VEHICLE_MAX || !vs->v[vi].created) return 0;
    for (int i = 0; i < VEHICLE_IGNORE_MAX; i++) {
        const vehicle_ignore_t *r = &vs->ignore[i];
        if (r->spawn == spawn + 1 && r->serial == vs->v[vi].serial && (int32_t)(vs->tick - r->until) < 0) return 1;
    }
    return 0;
}

int vehicle_flip(vehicles_t *vs, const vehicle_defs_t *defs, int vi, const float player_origin[3]) {   /* players.c :1962-1991 */
    if (!vs || !defs || vi < 0 || vi >= VEHICLE_MAX || !vs->v[vi].created || !player_origin) return 0;
    vehicle_t *v = &vs->v[vi];
    if ((v->flags & (VEH_F_UPEND | VEH_F_DEAD)) || v->driver >= 0 || !vehicle_type_simulated(&defs->types[v->type])) return 0;
    uint8_t approach;
    if (shz_fabsf(v->forward[2]) > 0.70710677f) approach = (uint8_t)((v->forward[2] < 0.0f) + 3);   /* nose up or down */
    else {   /* from the side: which side of the vehicle the player stands on (global_up x (vehicle - player)) . forward */
        const float zero[3] = { 0.0f, 0.0f, 0.0f };
        float origin[3];
        vehicle_model_to_world(defs, v, zero, origin);   /* object_get_world_matrix(vehicle).position: the model origin */
        shz_vec3_t delta = shz_vec3_init(origin[0] - player_origin[0], origin[1] - player_origin[1], origin[2] - player_origin[2]);
        shz_vec3_t across = shz_vec3_cross(shz_vec3_init(0.0f, 0.0f, 1.0f), delta);
        approach = (uint8_t)((shz_vec3_dot(across, vget(v->forward)) > 0.0f) + 1);
    }
    v->flags |= VEH_F_UPEND;
    v->upending_type = approach;
    v->upending_ticks = 0;                                 /* players.c :1991 unknown42A = upending_ticks */
    vs->last_exit_vehicle = (int16_t)vi;                   /* unit.last_vehicle_index / game_time_at_last_vehicle_exit */
    vs->last_exit_tick = vs->tick;
    vehicle_wake(vs, vi);
    return 1;
}

int vehicle_runover(const vehicles_t *vs, const vehicle_defs_t *defs, int vi, const float base[3], float height, float width, const float biped_vel[3],
                    vehicle_runover_t *out) {   /* physics.c :1059-1195, see vehicle.h */
    if (!vs || !defs || !base || !out || vi < 0 || vi >= VEHICLE_MAX) return 0;
    const vehicle_t *v = &vs->v[vi];
    if (!v->created || vehicle_outside_bsp(v) || v->parent || v->at_rest || v->type >= defs->type_count || !vehicle_runs_over(&defs->types[v->type])) return 0;
    const dcvh_type_t *t = &defs->types[v->type];
    if (!defs->spheres || !t->sphere_count || (uint32_t)t->first_sphere + t->sphere_count > defs->sphere_total) return 0;
    float bc[3];
    vehicle_bounding_centre(defs, v, bc);
    shz_vec3_t b = vget(base), top = shz_vec3_add(b, shz_vec3_init(0.0f, 0.0f, height > 0.0f ? height : 0.0f));
    {   /* objects_in_sphere: the biped's bounding sphere must touch the vehicle's */
        const float reach = t->bounding_radius + width + height;
        if (shz_vec3_distance_sqr(vget(bc), b) > reach * reach) return 0;
    }
    int contact = 0;
    for (unsigned k = 0; k < t->sphere_count && !contact; k++) {
        const dcvh_sphere_t *s = &defs->spheres[t->first_sphere + k];
        float c[3];
        vehicle_model_to_world(defs, v, s->pos, c);
        /* the closest point of the pill's segment to the sphere centre */
        float along = height > 0.0f ? shz_clampf((c[2] - b.z) / height, 0.0f, 1.0f) : 0.0f;
        shz_vec3_t p = shz_vec3_add(b, shz_vec3_scale(shz_vec3_sub(top, b), along));
        const float r = s->radius + width;
        contact = shz_vec3_distance_sqr(p, vget(c)) < r * r;
    }
    if (!contact) return 0;
    const float speed = shz_vec3_magnitude(vget(v->vel));   /* shz_sqrtf: 0 stays 0 */
    shz_vec3_t centre = shz_vec3_add(b, shz_vec3_init(0.0f, 0.0f, 0.5f * height)), dir = shz_vec3_sub(centre, vget(bc));
    float l2 = shz_vec3_magnitude_sqr(dir);
    dir = l2 > 1.0e-12f ? shz_vec3_scale(dir, shz_inv_sqrtf(l2)) : shz_vec3_init(0.0f, 0.0f, 0.0f);
    dir.z += 0.8f;
    l2 = shz_vec3_magnitude_sqr(dir);
    dir = l2 > 1.0e-12f ? shz_vec3_scale(dir, shz_inv_sqrtf(l2)) : shz_vec3_init(0.0f, 0.0f, 1.0f);
    shz_vec3_t accel = shz_vec3_scale(shz_vec3_add(shz_vec3_scale(dir, speed > 0.1f ? speed : 0.1f), vget(v->vel)), 0.5f);
    vput(out->accel, accel);
    vput(out->move, shz_vec3_scale(accel, 2.0f));
    shz_vec3_t rel = shz_vec3_sub(vget(v->vel), biped_vel ? vget(biped_vel) : shz_vec3_init(0.0f, 0.0f, 0.0f));
    out->damage = (uint8_t)(speed > VEHICLE_RUNOVER_SLOW || shz_vec3_magnitude_sqr(rel) > VEHICLE_RUNOVER_RELATIVE2);
    return 1;
}

int vehicle_player_seat(const vehicle_t *v) {
    if (!v->created) return -1;
    for (int s = 0; s < VEHICLE_MAX_SEATS; s++) if (v->rider[s] == 1) return s;
    return -1;
}

static int vehicle_should_close_on_enter(const vehicle_defs_t *defs, const vehicle_t *v) {
    if (v->door_state == VEH_DOOR_OPENING) return 1;
    if (!defs || v->type >= defs->type_count) return 0;
    const dcvh_type_t *t = &defs->types[v->type];
    /* A freshly spawned fighter (Banshee) begins with its canopy open in bind pose (door_state == VEH_DOOR_IDLE);
     * boarding its driver seat closes the canopy on first entry without altering vehicles that lack a closing clip (Warthog). */
    return t->vehicle_type == DCVH_VEHICLE_ALIEN_FIGHTER && t->door_close != 0 && v->door_state != VEH_DOOR_CLOSING;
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
    if (row->flags & DCVH_SEAT_DRIVER) { v->driver = 0; if (enter_ticks <= 0 && vehicle_should_close_on_enter(defs, v)) vehicle_door(vs, vi, 0); }   /* units.c :10424-10438 the end of the entering_seat clip closes the vehicle (unit_close); with a clip: seat_tick */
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
    if (v->driver == 0) vehicle_door(vs, vi, 1);   /* units.c :4885 unit_try_and_exit_seat: the driver's exit opens the vehicle (unit_open) */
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

static void seat_tick(vehicles_t *vs, const vehicle_defs_t *defs, int vi) {
    vehicle_t *v = &vs->v[vi];
    if (v->seat_phase != VEHICLE_PHASE_ENTERING && v->seat_phase != VEHICLE_PHASE_EXITING) return;
    if (v->seat_ticks > 0) v->seat_ticks--;
    if (v->seat_ticks == 0) {
        if (v->seat_phase == VEHICLE_PHASE_ENTERING && v->driver == 0 && vehicle_should_close_on_enter(defs, v)) vehicle_door(vs, vi, 0);   /* units.c :10424-10438 */
        v->seat_phase = v->seat_phase == VEHICLE_PHASE_ENTERING ? VEHICLE_PHASE_SEATED : VEHICLE_PHASE_EXIT_DONE;
    }
}

void vehicle_exit_velocity(const vehicle_defs_t *defs, const vehicle_t *v, const vehicle_marker_t *marker, const float root_step[3], float out[3]) {
    shz_vec3_t tick = vget(v->vel);
    if (root_step && marker && marker->ok) {
        shz_mat3x3_t M;
        dce_memcpy(&M, marker->r, sizeof(M));
        const shz_vec3_t step = shz_mat3x3_transform_vec3(&M, vget(root_step));
        const float zero[3] = { 0.0f, 0.0f, 0.0f }, local[3] = { step.x, step.y, step.z };
        float a[3], b[3];
        vehicle_model_to_world(defs, v, zero, a);
        vehicle_model_to_world(defs, v, local, b);
        tick = shz_vec3_add(tick, shz_vec3_init(b[0] - a[0], b[1] - a[1], b[2] - a[2]));
    }
    out[0] = tick.x * 30.0f; out[1] = tick.y * 30.0f; out[2] = tick.z * 30.0f;
}

int vehicle_exit_position(const vehicle_defs_t *defs, const vehicle_t *v, int seat, const vehicle_marker_t *marker, const float hint[3], const vehicle_body_t *body,
                          float out[3]) {
    const dcvh_seat_t *row = seat_row(defs, v, seat);
    if (!row || !marker || !marker->ok || !body || !body->fit) return 0;
    vframe_t f = vframe_of(defs, v);
    const float lateral = shz_fabsf(marker->pos[1]);
    const float reach = lateral + body->radius + 0.1f;          /* |seat marker lateral offset| + the body's radius + 0.1 (spec D8), from the centre line */
    shz_vec3_t cand[14];   /* hint 1 + left / right / above 3 + wide 2 + behind / ahead 2 + corners 4 + the seat 1 = 13 */
    int n = 0;
    if (hint) {                                                 /* where the exit clip leaves the Chief, accepted only beside the seat, never over the hull */
        shz_mat3x3_t M;
        dce_memcpy(&M, marker->r, sizeof(M));
        shz_vec3_t local = shz_vec3_add(vget(marker->pos), shz_mat3x3_transform_vec3(&M, vget(hint)));
        if (shz_fabsf(local.y) >= lateral + body->radius) cand[n++] = vframe_world(&f, local);
    }
    cand[n++] = vframe_world(&f, shz_vec3_init(marker->pos[0], reach, marker->pos[2]));      /* left (model y is the left axis) */
    cand[n++] = vframe_world(&f, shz_vec3_init(marker->pos[0], -reach, marker->pos[2]));     /* right */
    cand[n++] = vframe_world(&f, shz_vec3_init(marker->pos[0], marker->pos[1], marker->pos[2] + defs->types[v->type].bounding_radius));   /* above (may stand on the hull's footprint) */
    if (body->hull) {   /* VEHICLES B: a solid hull (the caller's fit refuses a spot inside it) wider than the seat's offset: beside the bounding sphere, left then right
                         * (biped_fix_position's search around the vehicle it left, units/bipeds.c:1331-1353) */
        const float wide = defs->types[v->type].bounding_radius + body->radius + 0.1f;
        cand[n++] = vframe_world(&f, shz_vec3_init(marker->pos[0], wide, marker->pos[2]));
        cand[n++] = vframe_world(&f, shz_vec3_init(marker->pos[0], -wide, marker->pos[2]));
        /* both sides walled (a Warthog against a wall or a rock): behind, ahead and the four corners of the bounding sphere, so the body is never left in the hull
         * (the crush on exit). Dreamcast adaptation of biped_fix_position's search: fixed spots instead of its feature push. */
        const float diag = wide * 0.70710678f;
        cand[n++] = vframe_world(&f, shz_vec3_init(-wide, 0.0f, marker->pos[2]));
        cand[n++] = vframe_world(&f, shz_vec3_init(wide, 0.0f, marker->pos[2]));
        const float side = marker->pos[1] < 0.0f ? -diag : diag;   /* the seat's side first */
        cand[n++] = vframe_world(&f, shz_vec3_init(-diag, side, marker->pos[2]));
        cand[n++] = vframe_world(&f, shz_vec3_init(diag, side, marker->pos[2]));
        cand[n++] = vframe_world(&f, shz_vec3_init(-diag, -side, marker->pos[2]));
        cand[n++] = vframe_world(&f, shz_vec3_init(diag, -side, marker->pos[2]));
    }
    cand[n++] = vframe_world(&f, vget(marker->pos));                                          /* the seat itself */
    for (int i = 0; i < n; i++) {
        float p[3], feet[3];
        vput(p, cand[i]);
        if (body->fit(body->ctx, p, feet)) { dce_memcpy(out, feet, 12); return 1; }
    }
    return 0;
}

/* ---- the camera track and the following camera ---- */

/* shz_vec3_cubic_hermite on the SH4 reserves fr0..fr11; on its own it stays out of the register allocator's way (the gcc 14 ICE of the quaternion
 * transform, docs/archive/feature/VEHICLES.md "Driver mode"), so it lives in a function of its own. */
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
    t = shz_saturatef(t);
    int frame = (int)((float)(count - 1) * t), index = frame;
    while (index > 0 && (index + 4 > count || index > frame - 1)) index--;
    const float h = 1.0f / (float)(count - 1);
    float u = (t - (float)index * h) / h;                                  /* 0..3 over the window */
    int a = (int)u;
    a = a < 0 ? 0 : a > 2 ? 2 : a;
    float amount = u - (float)a;
    amount = shz_saturatef(amount);
    shz_vec3_t f[4], d[4];
    for (int k = 0; k < 4; k++) f[k] = vget(pts + (index + k) * 3);
    d[0] = shz_vec3_scale(shz_vec3_add(shz_vec3_add(shz_vec3_scale(f[0], -11.0f), shz_vec3_scale(f[1], 18.0f)), shz_vec3_add(shz_vec3_scale(f[2], -9.0f), shz_vec3_scale(f[3], 2.0f))), 1.0f / 6.0f);
    d[1] = shz_vec3_scale(shz_vec3_add(shz_vec3_add(shz_vec3_scale(f[0], -2.0f), shz_vec3_scale(f[1], -3.0f)), shz_vec3_add(shz_vec3_scale(f[2], 6.0f), shz_vec3_neg(f[3]))), 1.0f / 6.0f);
    d[2] = shz_vec3_scale(shz_vec3_add(shz_vec3_add(f[0], shz_vec3_scale(f[1], -6.0f)), shz_vec3_add(shz_vec3_scale(f[2], 3.0f), shz_vec3_scale(f[3], 2.0f))), 1.0f / 6.0f);
    d[3] = shz_vec3_scale(shz_vec3_add(shz_vec3_add(shz_vec3_scale(f[0], -2.0f), shz_vec3_scale(f[1], 9.0f)), shz_vec3_add(shz_vec3_scale(f[2], -18.0f), shz_vec3_scale(f[3], 11.0f))), 1.0f / 6.0f);
    vput(out, hermite(f[a], d[a], f[a + 1], d[a + 1], amount));
}

void vehicle_camera_command(const vehicle_defs_t *defs, const vehicle_t *v, int seat, const vehicle_marker_t *cam_marker, float pitch, chasecam_cmd_t *out) {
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
    const float depth = shz_vec3_magnitude(tv);   /* shz_sqrtf: a zero offset (no track) must stay 0, not NaN */
    shz_sincos_t sp = shz_sincosf(pitch);
    vput(out->focus, base);
    out->offset[0] = depth * sp.cos + tv.x;                              /* command->offset, distance_scale 1 */
    out->offset[1] = -tv.y;
    out->offset[2] = depth * sp.sin + tv.z;
    out->distance = depth > 0.6f ? depth : 0.6f;                         /* MAX((depth - 0.6) * scale + 0.6, 0.6) */
    out->velocity[0] = v->vel[0]; out->velocity[1] = v->vel[1]; out->velocity[2] = v->vel[2];   /* object_get_velocities, wu/tick */
}

void vehicle_camera_place(const float focus_in[3], const float offset[3], float distance, float yaw, float pitch, const vehicle_world_t *world, vehicle_cam_t *out) {
    pitch = pitch < -VEHICLE_PI * 0.5f ? -VEHICLE_PI * 0.5f : pitch > VEHICLE_PI * 0.5f ? VEHICLE_PI * 0.5f : pitch;
    shz_sincos_t sp = shz_sincosf(pitch), sy = shz_sincosf(yaw);
    const float oi = offset[0], oj = offset[1], oz = offset[2];
    distance = distance > 0.0f ? distance : 0.0f;                        /* PIN(focus_distance, 0, REAL_MAX) */
    const shz_vec3_t fwd = shz_vec3_init(sp.cos * sy.cos, sp.cos * sy.sin, sp.sin);
    /* observer_postcheck: the focus is moved by the offset along the facing's heading (i) and its right (j), then the camera backs off along the facing */
    shz_vec3_t focus = shz_vec3_add(vget(focus_in), shz_vec3_init(shz_vec2_dot(shz_vec2_init(oi, oj), shz_vec2_init(sy.cos, sy.sin)), oi * sy.sin - oj * sy.cos, oz));
    if (distance != 0.0f && world && world->trace) {                     /* focus_distance != 0.f */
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

void vehicle_camera(const vehicle_defs_t *defs, const vehicle_t *v, int seat, const vehicle_marker_t *cam_marker, float yaw, float pitch,
                    const vehicle_world_t *world, vehicle_cam_t *out) {
    chasecam_cmd_t cmd;
    vehicle_camera_command(defs, v, seat, cam_marker, pitch, &cmd);
    vehicle_camera_place(cmd.focus, cmd.offset, cmd.distance, yaw, pitch, world, out);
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
    v->evict &= (uint16_t)~(1u << seat);                 /* 9c P1: a new rider has no eviction stimulus */
    if (row->flags & DCVH_SEAT_DRIVER) { v->driver = (int8_t)(actor_slot + 1); v->driver_seat = (uint8_t)(seat + 1); }
    if (row->flags & DCVH_SEAT_GUNNER) { v->gunner = (int8_t)(actor_slot + 1); v->gunner_seat = (uint8_t)(seat + 1); }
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
    v->rider[seat] = 0; v->rider_actor[seat] = 0; v->rider_spawn[seat] = 0;
    v->evict &= (uint16_t)~(1u << seat);                 /* 9c P1: the stimulus belonged to the unit that left */
    if (v->pilot == VEH_PILOT_SEATED && v->pilot_seat == seat) {   /* P-C4: the pilot of a fighter is gone; no power, no path */
        v->pilot = VEH_PILOT_LOST;
        v->path_state = VEH_PATH_NONE; v->path_index = 0; v->flags &= ~(VEH_F_HOVER | VEH_F_FLY_LIST);
        v->fly_mode = VEH_FLY_NONE;                      /* CE fidelity F: no pilot, no AI flight */
        v->at_rest = 0;
    }
    if (slot > 0 && v->driver == slot) v->driver = -1;     /* slot 0 is a reserved squad seat that no actor holds yet: driver 0 is the PLAYER */
    if (slot > 0 && v->gunner == slot) v->gunner = -1;
    if (v->driver_seat == seat + 1) { v->driver_seat = 0; if (v->driver != 0) v->driver = -1; }   /* work item E: a reserved rider's seat (no slot, or a slot that moved) */
    if (v->gunner_seat == seat + 1) { v->gunner_seat = 0; if (v->gunner != 0) v->gunner = -1; }
}

/* ---- squads in a dropship (P-C3) ---- */
static int seat_is_free(const vehicle_t *v, const dcvh_seat_t *row, int seat) {
    return !v->rider[seat] && !((row->flags & DCVH_SEAT_DRIVER) && v->driver >= 0) && !((row->flags & DCVH_SEAT_GUNNER) && v->gunner >= 0);   /* unit_seat_filled */
}

int vehicle_ride_load(vehicles_t *vs, const vehicle_defs_t *defs, int vi, unsigned mask, const uint16_t *spawns, int count) {
    if (vi < 0 || vi >= VEHICLE_MAX || !vs->v[vi].created || !spawns) return 0;
    vehicle_t *v = &vs->v[vi];
    const dcvh_type_t *t = &defs->types[v->type];
    int loaded = 0;
    for (int n = 0; n < count; n++) {
        for (unsigned s = 0; s < t->seat_count && s < VEHICLE_MAX_SEATS; s++) {
            const dcvh_seat_t *row = &defs->seats[t->first_seat + s];
            const int pilot_seat = t->vehicle_type == 5 && (row->flags & DCVH_SEAT_DRIVER);   /* P-C4: the driver seat of a fighter takes its pilot (rider only: v->driver stays free, nothing here is the player) */
            /* the driver seat of a Ghost (alien scout, vehicle_type 4; the Wraith shares the class) takes a scripted unit as OpenCE does: units.c vehicle_scripting_load_magic has no driver
             * exclusion, unit_enter_seat -> unit_update_driver_and_gunner sets driver_object_index, which powers the ship (seat_power, units.c :6058-6098, vehicles.c update_alien_scout_physics :2105) */
            const int ghost_driver = t->vehicle_type == DCVH_VEHICLE_ALIEN_SCOUT && (row->flags & DCVH_SEAT_DRIVER);
            /* the same holds for every SIMULATED vehicle's driver and gunner seats (a Warthog's "warthog_d" / "warthog_g", a Scorpion, a turret): vehicle_scripting_load_magic (units.c :4950-5010)
             * walks the seat by its label and unit_enter_seat -> unit_update_driver_and_gunner fills the driver / gunner object. A kinematic ship (Pelican, dropship, Banshee on rails) keeps its
             * driver and gunner seats out: they are its pilots (the P-C4 pilot rule above), not a squad's. */
            const int sim_seat = !pilot_seat && !ghost_driver && (row->flags & (DCVH_SEAT_DRIVER | DCVH_SEAT_GUNNER)) && !vehicle_type_kinematic(defs, v->type);
            if (!(mask >> s & 1u) || row->label[0] == 0 || ((row->flags & (DCVH_SEAT_DRIVER | DCVH_SEAT_GUNNER)) && !pilot_seat && !ghost_driver && !sim_seat) || !seat_is_free(v, row, (int)s)) continue;
            for (int i = 0; i < VEHICLE_MAX; i++)                  /* unit_exit_seat_end first: one seat per unit */
                for (int k = 0; k < VEHICLE_MAX_SEATS; k++)
                    if (vs->v[i].created && vs->v[i].rider[k] == 2 && vs->v[i].rider_spawn[k] == spawns[n] + 1u) vehicle_exit_actor(vs, i, k);
            v->rider[s] = 2; v->rider_actor[s] = 0; v->rider_spawn[s] = (uint16_t)(spawns[n] + 1u);
            if (pilot_seat) { v->pilot = VEH_PILOT_SEATED; v->pilot_seat = (uint8_t)s; }
            if (ghost_driver || sim_seat) {                      /* a reserved rider (board_seat_unit): vehicle_ride_bind puts its actor slot in the driver / gunner slot */
                if (row->flags & DCVH_SEAT_DRIVER) { v->driver = VEHICLE_RESERVED_SLOT; v->driver_seat = (uint8_t)(s + 1); }
                if (row->flags & DCVH_SEAT_GUNNER) { v->gunner = VEHICLE_RESERVED_SLOT; v->gunner_seat = (uint8_t)(s + 1); }   /* the Ghost's driver seat is its gunner seat too (tag flags 0x1c) */
            }
            loaded++;
            break;
        }
    }
    if (loaded) { v->at_rest = 0; v->air_ticks = 0; }
    return loaded;
}

int vehicle_ride_overflow(const vehicles_t *vs, const vehicle_defs_t *defs, int vi, const uint16_t *spawns, int count, uint16_t *out, int max) {
    if (vi < 0 || vi >= VEHICLE_MAX || !vs->v[vi].created || !spawns || !out || vs->v[vi].type >= defs->type_count) return 0;
    const dcvh_type_t *t = &defs->types[vs->v[vi].type];
    if (!vehicle_type_kinematic(defs, vs->v[vi].type) || t->vehicle_type == 5) return 0;   /* a fighter's pilots are not a squad in the air: its one seat is the pilot's */
    int n = 0;
    for (int k = 0; k < count && n < max; k++) {
        int rides = 0;
        for (int i = 0; i < VEHICLE_MAX && !rides; i++) {
            if (!vs->v[i].created) continue;
            for (int s = 0; s < VEHICLE_MAX_SEATS; s++)
                if (vs->v[i].rider[s] == 2 && vs->v[i].rider_spawn[s] == spawns[k] + 1u) { rides = 1; break; }
        }
        if (!rides) out[n++] = spawns[k];
    }
    return n;
}

void vehicle_ride_bind(vehicles_t *vs, vehicle_ride_slot_fn slot_of, void *user) {
    for (int i = 0; i < VEHICLE_MAX; i++) {
        vehicle_t *v = &vs->v[i];
        if (!v->created) continue;
        for (int s = 0; s < VEHICLE_MAX_SEATS; s++) {
            if (v->rider[s] != 2 || !v->rider_spawn[s]) continue;
            int slot = slot_of ? slot_of(user, (unsigned)v->rider_spawn[s] - 1u) : -1;
            if (slot == -2) { vehicle_exit_actor(vs, i, s); continue; }
            v->rider_actor[s] = slot >= 0 && slot < 255 ? (uint8_t)(slot + 1) : 0;
            const int held = slot >= 0 && slot < VEHICLE_RESERVED_SLOT - 1 ? slot + 1 : VEHICLE_RESERVED_SLOT;   /* the driver / gunner slot of a boarded unit follows its actor slot */
            if (v->driver_seat == s + 1) v->driver = (int8_t)held;
            if (v->gunner_seat == s + 1) v->gunner = (int8_t)held;
        }
    }
}

int vehicle_ride_unload(vehicles_t *vs, int vi, unsigned mask, vehicle_unloaded_t *out, int max) {
    if (vi < 0 || vi >= VEHICLE_MAX || !vs->v[vi].created) return 0;
    vehicle_t *v = &vs->v[vi];
    int n = 0;
    for (int s = 0; s < VEHICLE_MAX_SEATS; s++) {
        if (!(mask >> s & 1u) || v->rider[s] != 2) continue;
        if (out && n < max) { out[n].seat = (int8_t)s; out[n].spawn = (int16_t)((int)v->rider_spawn[s] - 1); out[n].slot = (int16_t)((int)v->rider_actor[s] - 1); }
        n++;
        vehicle_exit_actor(vs, vi, s);
    }
    return n;
}

int vehicle_ride_spawns(const vehicles_t *vs, uint16_t *out, int max) {
    int n = 0;
    for (int i = 0; i < VEHICLE_MAX; i++) {
        if (!vs->v[i].created || vehicle_outside_bsp(&vs->v[i])) continue;
        for (int s = 0; s < VEHICLE_MAX_SEATS && n < max; s++)
            if (vs->v[i].rider[s] == 2 && vs->v[i].rider_spawn[s]) out[n++] = (uint16_t)(vs->v[i].rider_spawn[s] - 1u);
    }
    return n;
}

int vehicle_rider_count(const vehicle_t *v) {
    int n = 0;
    if (!v->created) return 0;
    for (int s = 0; s < VEHICLE_MAX_SEATS; s++) n += v->rider[s] != 0;
    return n;
}

/* ---- marines boarding (work item E) ---- */
static void seat_world(const vehicle_defs_t *defs, const vehicle_t *v, int seat, float out[3]) {
    const vehicle_marker_t *m = defs->seat_markers ? &defs->seat_markers[v->type * VEHICLE_MAX_SEATS + seat] : NULL;
    static const float origin[3] = { 0.0f, 0.0f, 0.0f };
    vehicle_model_to_world(defs, v, m && m->ok ? m->pos : origin, out);   /* the same point level.c vehicle_riders_frame holds a rider at */
}

static int board_seat_taken(const vehicles_t *vs, int vi, int seat, int except_row) {
    for (int r = 0; r < VEHICLE_BOARD_MAX; r++)
        if (r != except_row && vs->board[r].spawn && vs->board[r].vehicle == vi && vs->board[r].seat == seat && vs->board[r].age < VEHICLE_BOARD_MAX_TICKS) return 1;
    return 0;
}

/* action_vehicle.c:326-360: a friendly walker to the seat rejects this unit only when it is the closer. Scripted walks (vehicle_board_order) and walkers not yet stepped hold the seat. */
static int board_seat_held(const vehicles_t *vs, int vi, int seat, float d) {
    for (int r = 0; r < VEHICLE_BOARD_MAX; r++) {
        const vehicle_board_t *e = &vs->board[r];
        if (e->spawn && e->vehicle == vi && e->seat == seat && e->age < VEHICLE_BOARD_MAX_TICKS && (!e->impromptu || !e->seat_q || (float)e->seat_q * 0.125f < d)) return 1;
    }
    return 0;
}

int vehicle_board_find(const vehicles_t *vs, unsigned spawn) {
    for (int r = 0; r < VEHICLE_BOARD_MAX; r++) if (vs->board[r].spawn == spawn + 1u) return r;
    return -1;
}

static int unit_rides(const vehicles_t *vs, unsigned spawn) {
    for (int i = 0; i < VEHICLE_MAX; i++)
        if (vs->v[i].created) for (int s = 0; s < VEHICLE_MAX_SEATS; s++) if (vs->v[i].rider[s] == 2 && vs->v[i].rider_spawn[s] == spawn + 1u) return 1;
    return 0;
}

int vehicle_board_order(vehicles_t *vs, const vehicle_defs_t *defs, int vi, unsigned mask, const vehicle_board_cand_t *cands, int count, int override) {
    if (vi < 0 || vi >= VEHICLE_MAX || !vs->v[vi].created || !cands || count <= 0) return 0;
    const vehicle_t *v = &vs->v[vi];
    const dcvh_type_t *t = &defs->types[v->type];
    int avail[VEHICLE_MAX_SEATS], navail = 0;                      /* vehicle_scripting_find_available_seats: the matching seats nobody holds (and, here, nobody walks to), tag order */
    for (unsigned s = 0; s < t->seat_count && s < VEHICLE_MAX_SEATS; s++) {
        const dcvh_seat_t *row = &defs->seats[t->first_seat + s];
        if (!(mask >> s & 1u) || row->label[0] == 0 || !seat_is_free(v, row, (int)s) || board_seat_taken(vs, vi, (int)s, -1)) continue;
        avail[navail++] = (int)s;
    }
    if (!navail || v->up[2] < 0.5f) return 0;                       /* action_vehicle_desirable: a vehicle on its side is not entered */
    /* ai_scripting_vehicle_candidate_qsort: not yet going first, then nearest first (a stable insertion sort; qsort's order of equal distances is the platform's) */
    uint16_t order[64];
    int n = count < 64 ? count : 64;
    for (int i = 0; i < n; i++) {
        const int going_i = vehicle_board_find(vs, cands[i].spawn) >= 0;
        int j = i;
        for (; j > 0; j--) {
            const int going_j = vehicle_board_find(vs, cands[order[j - 1]].spawn) >= 0;
            if (going_j < going_i || (going_j == going_i && cands[order[j - 1]].dist2 <= cands[i].dist2)) break;
            order[j] = order[j - 1];
        }
        order[j] = (uint16_t)i;
    }
    int sent = 0;
    for (int k = 0; k < n && sent < navail; k++) {
        const unsigned spawn = cands[order[k]].spawn;
        const int old = vehicle_board_find(vs, spawn);
        if (old >= 0 && !override) break;                           /* :4560 already_going_to_vehicle && !override_previous_vehicles */
        if (unit_rides(vs, spawn)) continue;                        /* action_vehicle_setup_specific: actor->input.vehicle_index must be NONE */
        int seat = -1, slot = -1;
        for (int a = 0; a < navail; a++) if (avail[a] >= 0) { seat = avail[a]; slot = a; break; }
        if (seat < 0) break;
        int row = old;                                              /* actor_action_change replaces the unit's action: its old walk is gone */
        if (row < 0) for (int r = 0; r < VEHICLE_BOARD_MAX; r++) if (!vs->board[r].spawn) { row = r; break; }
        if (row < 0) break;                                         /* the table is full (16 rows for the 12 + 3 seats: only units that walk to several vehicles at once could fill it) */
        dce_memset(&vs->board[row], 0, sizeof(vs->board[row]));
        vs->board[row].spawn = (uint16_t)(spawn + 1u); vs->board[row].vehicle = (int8_t)vi; vs->board[row].seat = (int8_t)seat;
        avail[slot] = -1;                                           /* precomputed_seat_indices[seat_index_index] = NONE */
        sent++;
    }
    return sent;
}

int vehicle_board_count(const vehicles_t *vs, int vi) {
    int n = 0;
    if (vi < 0) return 0;
    for (int r = 0; r < VEHICLE_BOARD_MAX; r++) n += vs->board[r].spawn && vs->board[r].vehicle == vi;
    return n;
}

int vehicle_board_dest(const vehicles_t *vs, unsigned spawn, float out[3]) {
    const int r = vehicle_board_find(vs, spawn);
    if (r < 0 || !vs->board[r].has_dest) return 0;
    dce_memcpy(out, vs->board[r].dest, 12);
    return 1;
}

int vehicle_board_spawns(const vehicles_t *vs, uint16_t *out, int max) {
    int n = 0;
    for (int r = 0; r < VEHICLE_BOARD_MAX && n < max; r++) {
        if (!vs->board[r].spawn)
            continue;
        const int vi = vs->board[r].vehicle;
        if (vi >= 0 && vi < VEHICLE_MAX && vehicle_outside_bsp(&vs->v[vi]))
            continue;
        out[n++] = (uint16_t)(vs->board[r].spawn - 1u);
    }
    return n;
}

void vehicle_board_cancel(vehicles_t *vs, unsigned spawn) {
    const int r = vehicle_board_find(vs, spawn);
    if (r >= 0) dce_memset(&vs->board[r], 0, sizeof(vs->board[r]));
}

static void board_seat_unit(const vehicle_defs_t *defs, vehicle_t *v, int seat, unsigned spawn) {
    const dcvh_seat_t *row = seat_row(defs, v, seat);
    if (seat < 0 || seat >= VEHICLE_MAX_SEATS) return;
    v->rider[seat] = 2; v->rider_actor[seat] = 0; v->rider_spawn[seat] = (uint16_t)(spawn + 1u);   /* a reserved rider: vehicle_ride_bind ties it to its actor slot */
    if (row && (row->flags & DCVH_SEAT_DRIVER)) { v->driver = VEHICLE_RESERVED_SLOT; v->driver_seat = (uint8_t)(seat + 1); }
    if (row && (row->flags & DCVH_SEAT_GUNNER)) { v->gunner = VEHICLE_RESERVED_SLOT; v->gunner_seat = (uint8_t)(seat + 1); }
    v->at_rest = 0; v->air_ticks = 0;
}

/* action_vehicle.c:463-609 with ignore_hint TRUE: the walk's point on the way to the entrance, round the vehicle's bounding sphere. Writes x, y of `point` only (the floor trace finds z).
 * Halo: DCE DEPARTURE: no hint branch (the hint is a walking path detail), radius = bounding radius (ai_vehicle_avoidance_radius not baked). */
static void board_avoid_hull(const vehicle_defs_t *defs, const vehicle_t *v, const float pos[3], const float entry[3], float point[3]) {
    const dcvh_type_t *ty = &defs->types[v->type];
    float centre[3];
    vehicle_model_to_world(defs, v, ty->bounding_offset, centre);
    point[0] = entry[0]; point[1] = entry[1];
    const shz_vec2_t to_target = shz_vec2_init(entry[0] - pos[0], entry[1] - pos[1]), to_vehicle = shz_vec2_init(centre[0] - pos[0], centre[1] - pos[1]);
    const float d2 = shz_vec2_magnitude_sqr(to_target);
    if (!(d2 > 0.0f)) return;
    const float t = shz_vec2_dot(to_target, to_vehicle) / d2;
    if (!(t > 0.0f && t < 1.2f)) return;
    const float k = shz_vec2_dot(to_vehicle, shz_vec2_init(-to_target.y, to_target.x)) > 0.0f ? -shz_inv_sqrtf(d2) : shz_inv_sqrtf(d2);
    const float reach = ty->bounding_radius * 1.1f;
    point[0] = centre[0] - to_target.y * k * reach; point[1] = centre[1] + to_target.x * k * reach;
    const float wx = point[0] - pos[0], wy = point[1] - pos[1], wz = entry[2] - pos[2], w2 = shz_mag_sqr3f(wx, wy, wz);
    if (!(w2 > 0.0001f && w2 < 4.0f)) return;
    const float tx = entry[1] - centre[1], ty2 = centre[0] - entry[0], t2 = shz_vec2_magnitude_sqr(shz_vec2_init(tx, ty2));
    if (!(t2 > 0.0f)) return;
    const float side = ((shz_vec2_dot(shz_vec2_init(tx, ty2), shz_vec2_init(wx, wy))) < 0.0f ? -1.0f : 1.0f) * shz_inv_sqrtf(t2) * (2.0f - shz_sqrtf(w2));
    point[0] += tx * side; point[1] += ty2 * side;
}

void vehicle_board_step(vehicles_t *vs, const vehicle_defs_t *defs, const vehicle_board_ops_t *ops, void *user) {
    for (int r = 0; r < VEHICLE_BOARD_MAX; r++) {
        vehicle_board_t *e = &vs->board[r];
        if (!e->spawn) continue;
        const unsigned spawn = e->spawn - 1u;
        vehicle_t *v = (e->vehicle >= 0 && e->vehicle < VEHICLE_MAX) ? &vs->v[e->vehicle] : NULL;
        const dcvh_seat_t *row = v && v->created ? seat_row(defs, v, e->seat) : NULL;
        int fail = !v || !v->created || vehicle_outside_bsp(v) || !row || v->up[2] < 0.5f ||
                   !seat_is_free(v, row, e->seat) || e->age >= VEHICLE_BOARD_MAX_TICKS;
        float pos[3] = { 0, 0, 0 };
        int resident = 0;
        if (!fail) {
            resident = ops && ops->actor ? ops->actor(user, spawn, pos) : 1;
            if (resident < 0) fail = 1;
        }
        if (!fail && resident > 0) {
            if (!e->age) { e->point[0] = pos[0]; e->point[1] = pos[1]; e->window = 0; }                          /* action_vehicle_begin: stuck_detection_point = the body position */
            if (e->age < 0xffffu) e->age++;
            if (++e->window >= VEHICLE_BOARD_STUCK_WINDOW) {                                                    /* action_vehicle_perform :813 */
                const float dx = e->point[0] - pos[0], dy = e->point[1] - pos[1];
                e->window = 0;
                if (shz_vec2_magnitude_sqr(shz_vec2_init(dx, dy)) < VEHICLE_BOARD_STUCK_DISTANCE2) e->stuck++;                              /* (OpenCE measures in 3D; the floor under the walkers is flat enough that 2D is the same) */
                else { e->stuck = 0; e->point[0] = pos[0]; e->point[1] = pos[1]; }
            }
            if (e->stuck >= VEHICLE_BOARD_STUCK_LIMIT) fail = 1;
            if (e->impromptu) {                                                                                  /* 9c P3: action_vehicle_desirable of an impromptu walk (:222, :234-237) */
                const float att = e->attempt_q == VEHICLE_ATTEMPT_UNLIMITED ? 3.4e38f : (float)e->attempt_q * 0.125f;
                if ((v->flags & VEH_F_DEAD) || (att < 3.4e38f && !(shz_vec3_distance_sqr(vget(pos), vget(v->com)) < att * att))) fail = 1;
            }
        } else if (!fail && e->age < 0xffffu) e->age++;                                                         /* not resident: the backstop still counts */
        if (!fail && resident > 0) {
            float seat_w[3];
            seat_world(defs, v, e->seat, seat_w);
            const float dx = pos[0] - seat_w[0], dy = pos[1] - seat_w[1];
            const float seat_d = shz_vec2_distance(shz_vec2_init(pos[0], pos[1]), shz_vec2_init(seat_w[0], seat_w[1])) * 8.0f;
            e->seat_q = seat_d < 1.0f ? 1u : seat_d > 65535.0f ? 65535u : (uint16_t)seat_d;
            float entry[3], unused[3], walk[3] = { seat_w[0], seat_w[1], seat_w[2] }, near2 = shz_vec2_magnitude_sqr(shz_vec2_init(dx, dy));
            const vehicle_marker_t *mk = defs->seat_markers ? &defs->seat_markers[v->type * VEHICLE_MAX_SEATS + e->seat] : NULL;
            if ((row->enter_offset[0] != 0.0f || row->enter_offset[1] != 0.0f || row->enter_offset[2] != 0.0f) && vehicle_seat_points(defs, v, e->seat, mk, entry, unused)) {
                const float ex2 = (pos[0] - entry[0]) * (pos[0] - entry[0]) + (pos[1] - entry[1]) * (pos[1] - entry[1]);
                if (ex2 < near2) near2 = ex2;                                                                   /* :314-320 the nearer of entrance and seat */
                board_avoid_hull(defs, v, pos, entry, walk);
            }
            if (near2 < VEHICLE_BOARD_RANGE * VEHICLE_BOARD_RANGE) {                                            /* within_range: unit_enter_seat (no facing test, DC departure) */
                board_seat_unit(defs, v, e->seat, spawn);
                dce_memset(e, 0, sizeof(*e));
                if (ops && ops->done) ops->done(user, spawn, 1);
                continue;
            }
            float dest[3];
            if (ops && ops->floor && ops->floor(user, walk, dest)) {                                         /* action_vehicle_find_destination */
                const float ex = dest[0] - e->dest[0], ey = dest[1] - e->dest[1], ez = dest[2] - e->dest[2];
                /* ai.c steer keys its path and its stuck strikes on the exact destination: a seat marker that drifts (a Pelican that is still landing) would replan every tick and never strike */
                if (!e->has_dest || shz_mag_sqr3f(ex, ey, ez) >= VEHICLE_BOARD_DEST_SLACK * VEHICLE_BOARD_DEST_SLACK) dce_memcpy(e->dest, dest, 12);
                e->has_dest = 1; e->failures = 0;
            } else if (++e->failures > (e->impromptu ? VEHICLE_IMPROMPTU_FAILURES : VEHICLE_BOARD_FAILURE_LIMIT)) fail = 1;   /* pathfinding_failures (:908-915) */
        }
        if (fail) {
            dce_memset(e, 0, sizeof(*e));
            if (ops && ops->done) ops->done(user, spawn, 0);
        }
    }
}

int vehicle_ride_reserve(vehicles_t *vs, const vehicle_defs_t *defs, int vi, unsigned label_hash, unsigned spawn) {
    if (vi < 0 || vi >= VEHICLE_MAX || !vs->v[vi].created) return -1;
    vehicle_t *v = &vs->v[vi];
    const int seat = vehicle_script_seat(defs, v, label_hash, 0);
    if (seat < 0 || board_seat_taken(vs, vi, seat, vehicle_board_find(vs, spawn))) return -1;   /* a seat somebody ELSE walks to is not given away; the unit's own walk ends below */
    for (int i = 0; i < VEHICLE_MAX; i++)                           /* unit_exit_seat_end first: one seat per unit */
        for (int k = 0; k < VEHICLE_MAX_SEATS; k++)
            if (vs->v[i].created && vs->v[i].rider[k] == 2 && vs->v[i].rider_spawn[k] == spawn + 1u) vehicle_exit_actor(vs, i, k);
    vehicle_board_cancel(vs, spawn);                                /* the unit stops walking to anywhere */
    board_seat_unit(defs, v, seat, spawn);
    return seat;
}

int vehicle_delete(vehicles_t *vs, int vi) {
    int n = 0;
    if (vi < 0 || vi >= VEHICLE_MAX) return 0;
    vehicle_t *v = &vs->v[vi];
    if (v->created) {
        for (int s = 0; s < VEHICLE_MAX_SEATS; s++) {
            if (v->rider[s] != 2 || (!v->rider_spawn[s] && !v->rider_actor[s])) continue;
            for (int q = 0; q < VEHICLE_LOST_MAX; q++)
                if (!vs->lost[q].spawn && !vs->lost[q].slot) { vs->lost[q].spawn = (int16_t)v->rider_spawn[s]; vs->lost[q].slot = (int16_t)v->rider_actor[s]; n++; break; }
        }
    }
    vehicle_destroy(vs, vi);                                        /* also ends the rows that walk to it */
    return n;
}

int vehicle_pop_lost(vehicles_t *vs, vehicle_lost_t *out) {
    for (int q = 0; q < VEHICLE_LOST_MAX; q++) {
        if (!vs->lost[q].spawn && !vs->lost[q].slot) continue;
        if (out) *out = vs->lost[q];
        vs->lost[q].spawn = vs->lost[q].slot = 0;
        return 1;
    }
    return 0;
}

void vehicle_set_enterable(vehicles_t *vs, int vi, int enterable) {
    if (vi >= 0 && vi < VEHICLE_MAX && vs->v[vi].created) vs->v[vi].enterable = enterable != 0;
}

/* ---- 9c P3: enterable slots, fake encounters, impromptu entry ---- */
static int placement_ok(int placement) { return placement >= 0 && placement < 0xffff; }

/* ai_scripting_find_vehicle_enterable (ai_script.c :1733): the slot of the vehicle, or a new one (zeroed, radius 8); NULL when the table is full */
static vehicle_enterable_t *enterable_slot(vehicles_t *vs, int placement) {
    if (!placement_ok(placement)) return NULL;
    vehicle_ai_t *ai = &vs->ai;
    unsigned k = 0;
    for (; k < ai->enterable_count; k++) if (ai->enterable[k].placement1 == (uint16_t)(placement + 1)) return &ai->enterable[k];
    if (k >= VEHICLE_ENTERABLE_MAX) return NULL;                    /* :1755 "too many enterable vehicles": nothing is set */
    vehicle_enterable_t *e = &ai->enterable[k];
    dce_memset(e, 0, sizeof(*e));
    e->placement1 = (uint16_t)(placement + 1);
    e->radius = VEHICLE_ENTERABLE_RADIUS;
    ai->enterable_count++;
    return e;
}

const vehicle_enterable_t *vehicle_enterable_find(const vehicles_t *vs, int placement) {
    if (!placement_ok(placement)) return NULL;
    for (unsigned k = 0; k < vs->ai.enterable_count; k++) if (vs->ai.enterable[k].placement1 == (uint16_t)(placement + 1)) return &vs->ai.enterable[k];
    return NULL;
}

void vehicle_enterable_distance(vehicles_t *vs, int placement, float radius) {
    vehicle_enterable_t *e = enterable_slot(vs, placement);
    if (e) e->radius = radius;                                      /* :1791 */
}

void vehicle_enterable_faction(vehicles_t *vs, int placement, int faction) {
    vehicle_enterable_t *e = enterable_slot(vs, placement);
    if (e) e->factions |= (uint8_t)(faction >= 0 && faction < 7 ? 1u << faction : VEHICLE_ENTERABLE_NONE_FACTION);   /* :1815 team_bitmask |= 1 << team_index */
}

void vehicle_enterable_kind(vehicles_t *vs, int placement, int kind) {
    vehicle_enterable_t *e = enterable_slot(vs, placement);
    if (e) e->kinds |= (uint16_t)(kind >= 0 && kind < 15 ? 1u << kind : VEHICLE_ENTERABLE_NONE_KIND);   /* :1839 actor_type_bitmask |= 1 << actor_type */
}

void vehicle_enterable_actors(vehicles_t *vs, int placement, uint32_t ref) {
    if (ref == 0xffffffffu) return;                                 /* :1871 ai_reference != NONE */
    vehicle_enterable_t *e = enterable_slot(vs, placement);
    if (e && e->count < VEHICLE_ENTERABLE_ACTORS) e->ai[e->count++] = ref;   /* :1874; a seventh is refused (:1880 error) */
}

void vehicle_enterable_disable(vehicles_t *vs, int placement) {
    if (!placement_ok(placement)) return;
    vehicle_ai_t *ai = &vs->ai;
    for (unsigned k = 0; k < ai->enterable_count; k++) {
        if (ai->enterable[k].placement1 != (uint16_t)(placement + 1)) continue;
        ai->enterable_count--;                                      /* :1910-1915: the last slot takes this one's place */
        if (k < ai->enterable_count) ai->enterable[k] = ai->enterable[ai->enterable_count];
        dce_memset(&ai->enterable[ai->enterable_count], 0, sizeof(ai->enterable[0]));
        return;
    }
}

int vehicle_fake_set(vehicles_t *vs, int placement, int encounter, int squad) {
    if (!placement_ok(placement)) return -1;
    vehicle_ai_t *ai = &vs->ai;
    int row = -1, free_row = -1, previous = -1;
    for (int k = 0; k < VEHICLE_FAKE_MAX; k++) {
        if (ai->fake[k].placement1 == (uint16_t)(placement + 1)) { row = k; break; }
        if (!ai->fake[k].placement1 && free_row < 0) free_row = k;
    }
    if (row >= 0) previous = ai->fake[row].encounter;
    if (encounter < 0 || squad < 0) {                               /* :3168 fake_encounter_index = NONE */
        if (row >= 0) dce_memset(&ai->fake[row], 0, sizeof(ai->fake[row]));
        return previous;
    }
    if (row < 0) row = free_row;
    if (row < 0) { if (ai->fake_refused < 0xffffu) ai->fake_refused++; return previous; }
    ai->fake[row].placement1 = (uint16_t)(placement + 1);
    ai->fake[row].encounter = (uint16_t)encounter;
    ai->fake[row].squad = (uint8_t)squad;
    return previous;
}

int vehicle_fake_get(const vehicles_t *vs, int placement, unsigned *encounter, unsigned *squad) {
    if (!placement_ok(placement)) return 0;
    for (int k = 0; k < VEHICLE_FAKE_MAX; k++) {
        const vehicle_fake_t *f = &vs->ai.fake[k];
        if (f->placement1 != (uint16_t)(placement + 1)) continue;
        if (encounter) *encounter = f->encounter;
        if (squad) *squad = f->squad;
        return 1;
    }
    return 0;
}

int vehicle_migrated_get(const vehicles_t *vs, unsigned spawn, unsigned *encounter, unsigned *squad) {
    for (int k = 0; k < VEHICLE_MIGRATED_MAX; k++) {
        const vehicle_migrated_t *m = &vs->ai.migrated[k];
        if (m->spawn1 != spawn + 1u) continue;
        if (encounter) *encounter = m->encounter;
        if (squad) *squad = m->squad;
        return 1;
    }
    return 0;
}

int vehicle_migrated_store(vehicles_t *vs, unsigned spawn, unsigned encounter, unsigned squad) {
    if (spawn >= 0xffffu) return 0;
    if (vehicle_migrated_get(vs, spawn, NULL, NULL)) return 1;      /* actors.c :1678: only when nothing is stored yet */
    for (int k = 0; k < VEHICLE_MIGRATED_MAX; k++) {
        vehicle_migrated_t *m = &vs->ai.migrated[k];
        if (m->spawn1) continue;
        m->spawn1 = (uint16_t)(spawn + 1u); m->encounter = (uint16_t)encounter; m->squad = (uint8_t)squad;
        return 1;
    }
    if (vs->ai.fake_refused < 0xffffu) vs->ai.fake_refused++;
    return 0;
}

void vehicle_migrated_clear(vehicles_t *vs, unsigned spawn) {
    for (int k = 0; k < VEHICLE_MIGRATED_MAX; k++) if (vs->ai.migrated[k].spawn1 == spawn + 1u) dce_memset(&vs->ai.migrated[k], 0, sizeof(vs->ai.migrated[k]));
}

int vehicle_unit_rides(const vehicles_t *vs, unsigned spawn) { return unit_rides(vs, spawn); }

void vehicle_ai_certain_tick(vehicles_t *vs, int slot, int engaged) {
    if (slot < 0 || slot >= VEHICLE_AI_SLOTS) return;
    uint8_t *c = &vs->ai.certain[slot];
    if (!engaged) *c = 0; else if (*c < 255u) (*c)++;
}

int vehicle_ai_certain(const vehicles_t *vs, int slot) { return slot >= 0 && slot < VEHICLE_AI_SLOTS ? vs->ai.certain[slot] : 0; }

/* actions.c :3928-3966: the actor matches one of the slot's ai indices (the encounter, then the platoon or squad of a platoon / squad reference) */
static int enterable_actor_matches(const vehicle_enterable_t *e, const vehicle_ai_actor_t *a) {
    for (unsigned k = 0; k < e->count && k < VEHICLE_ENTERABLE_ACTORS; k++) {
        const uint32_t ref = e->ai[k];
        if (ref == 0xffffffffu || ((a->encounter ^ ref) & 0xffffu)) continue;
        const uint32_t scope = ref >> 30, child = (ref >> 16) & 255u;
        if (scope == 1u && a->platoon != child) continue;            /* _ai_index_platoon */
        if (scope == 2u && a->squad != child) continue;              /* _ai_index_squad */
        if (scope == 3u) continue;                                   /* a named biped (port encoding, CAMP_AI_NAMED): no encounter index to match */
        return 1;
    }
    return 0;
}

int vehicle_impromptu_pick(const vehicles_t *vs, const vehicle_ai_actor_t *a, vehicle_ignored_fn ignored, float *attempt, float *cont) {
    float best = 3.4e38f;                                           /* REAL_MAX */
    int best_vi = -1;
    if (!vs || !a) return -1;
    const shz_vec3_t body = vget(a->pos);
    for (unsigned k = 0; k < vs->ai.enterable_count && k < VEHICLE_ENTERABLE_MAX; k++) {
        const vehicle_enterable_t *e = &vs->ai.enterable[k];
        const int vi = vehicle_find_placement(vs, (int)e->placement1 - 1);
        if (vi < 0 || (ignored && ignored(vs, a->spawn, vi))) continue;   /* vehicle_try_and_get, actor_action_allowed_to_enter_vehicle */
        const float d2 = shz_vec3_distance_sqr(vget(vs->v[vi].com), body);   /* object_get_origin: object.position is the centre of mass in the port */
        if (!(d2 < best) || (e->radius < 3.4e38f && d2 > e->radius * e->radius)) continue;
        if (e->factions && (a->faction >= 7 || !(e->factions >> a->faction & 1u))) continue;   /* :3913-3919 */
        if (e->kinds && (a->kind >= 15 || !(e->kinds >> a->kind & 1u))) continue;            /* :3921-3926 */
        if (e->count && !enterable_actor_matches(e, a)) continue;
        best_vi = vi; best = d2;
        if (attempt) *attempt = e->radius < 3.4e38f ? e->radius + 3.0f : 3.4e38f;           /* :3971-3972 */
        if (cont) *cont = e->radius < 3.4e38f ? e->radius + 6.0f : 3.4e38f;
    }
    return best_vi;
}

int vehicle_impromptu_seat(const vehicles_t *vs, const vehicle_defs_t *defs, int vi, const vehicle_ai_actor_t *a, float cont) {
    if (!vs || vi < 0 || vi >= VEHICLE_MAX || !vs->v[vi].created || !defs || !a) return -1;
    const vehicle_t *v = &vs->v[vi];
    if (v->type >= defs->type_count || (v->flags & VEH_F_DEAD) || v->up[2] < 0.5f) return -1;   /* action_vehicle_desirable :224, :253 */
    if (unit_rides(vs, a->spawn) || vehicle_board_find(vs, a->spawn) >= 0) return -1;            /* :960-962 input.vehicle_index NONE, action != vehicle */
    if (cont < 3.4e38f && !(shz_vec3_distance_sqr(vget(a->pos), vget(v->com)) < cont * cont)) return -1;   /* :234-237 (already_attempting FALSE: the continue distance) */
    if (shz_vec3_magnitude_sqr(vget(v->vel)) > VEHICLE_IMPROMPTU_STILL2) return -1;                    /* :244-246 */
    const dcvh_type_t *t = &defs->types[v->type];
    int best_seat = -1;
    float best_weight = 0.0f;
    for (unsigned s = 0; s < t->seat_count && s < VEHICLE_MAX_SEATS; s++) {   /* action_vehicle_find_impromptu_seat :658 */
        const dcvh_seat_t *row = &defs->seats[t->first_seat + s];
        if (row->label[0] == 0 || !seat_is_free(v, row, (int)s)) continue;   /* unit_seat_filled */
        float seat_w[3];
        seat_world(defs, v, (int)s, seat_w);
        const float d = shz_vec2_distance(shz_vec2_init(a->pos[0], a->pos[1]), shz_vec2_init(seat_w[0], seat_w[1]));   /* :314 distance2d to the seat (the port's walk ends at the marker) */
        if (board_seat_held(vs, vi, (int)s, d)) continue;          /* :326-360 */
        float weight = 10.0f / (d + 1.0f);                         /* :391 */
        const int gunner = (row->flags & DCVH_SEAT_GUNNER) != 0;
        if (a->prefers_passenger ? !gunner : gunner) weight += 3.5f;   /* :393-404 */
        if (weight > best_weight) { best_weight = weight; best_seat = (int)s; }
    }
    if (best_seat < 0) return -1;
    if (a->kind >= 16 || !(defs->seats[t->first_seat + (unsigned)best_seat].ai_kinds >> a->kind & 1u)) return -1;   /* :986 unit_has_animation_to_enter_seat of that seat */
    return best_seat;
}

void vehicle_board_yield(vehicles_t *vs, const vehicle_defs_t *defs, int vi, int seat, const float pos[3]) {
    float seat_w[3];
    if (!vs || vi < 0 || vi >= VEHICLE_MAX || !vs->v[vi].created || seat < 0) return;
    seat_world(defs, &vs->v[vi], seat, seat_w);
    const float d = shz_vec2_distance(shz_vec2_init(pos[0], pos[1]), shz_vec2_init(seat_w[0], seat_w[1]));
    if (board_seat_held(vs, vi, seat, d)) return;
    for (int r = 0; r < VEHICLE_BOARD_MAX; r++)
        if (vs->board[r].spawn && vs->board[r].vehicle == vi && vs->board[r].seat == seat) vs->board[r].age = VEHICLE_BOARD_MAX_TICKS;
}

int vehicle_board_impromptu(vehicles_t *vs, const vehicle_defs_t *defs, int vi, int seat, unsigned spawn, float attempt) {
    if (!vs || vi < 0 || vi >= VEHICLE_MAX || !vs->v[vi].created || !defs || seat < 0 || seat >= VEHICLE_MAX_SEATS) return -1;
    const vehicle_t *v = &vs->v[vi];
    const dcvh_seat_t *row = seat_row(defs, v, seat);
    if (!row || !seat_is_free(v, row, seat) || board_seat_taken(vs, vi, seat, -1) || vehicle_board_find(vs, spawn) >= 0 || unit_rides(vs, spawn)) return -1;
    for (int r = 0; r < VEHICLE_BOARD_MAX; r++) {
        if (vs->board[r].spawn) continue;
        vehicle_board_t *e = &vs->board[r];
        dce_memset(e, 0, sizeof(*e));
        e->spawn = (uint16_t)(spawn + 1u); e->vehicle = (int8_t)vi; e->seat = (int8_t)seat;
        e->impromptu = 1;                                            /* :985 state_data->impromptu = TRUE */
        e->attempt_q = attempt >= 8191.0f ? (uint16_t)VEHICLE_ATTEMPT_UNLIMITED : (uint16_t)(attempt * 8.0f + 0.5f);
        return r;
    }
    return -1;
}

void vehicle_teleport(vehicles_t *vs, int vi, const float pos[3], float yaw, float pitch) {
    if (vi < 0 || vi >= VEHICLE_MAX || !vs->v[vi].created) return;
    vehicle_t *v = &vs->v[vi];
    const float rot[3] = { yaw, -pitch, 0.0f };          /* a flag's pitch is up, the scenario rotation's is down (euler_axes) */
    euler_axes(rot, v->forward, v->up);
    dce_memcpy(v->com, pos, 12);
    dce_memset(v->vel, 0, 12); dce_memset(v->ang, 0, 12);        /* object_reset */
    v->speed = v->slide = v->turn = 0.0f;
    v->at_rest = 0; v->stop_time = 0; v->air_ticks = 0;
    if (v->parent) vehicle_cargo_unload(vs, vi);         /* object_detach: a carried vehicle is let go (its carrier's seat is free again) */
    v->path_state = VEH_PATH_NONE; v->path_index = 0;    /* hs_object_orient: a scripted ship starts from the flag, its hold is gone (P-C1 appendix item 4) */
    v->flags &= ~VEH_F_HOVER;
}

void vehicle_bounding_centre(const vehicle_defs_t *defs, const vehicle_t *v, float out[3]) {
    vehicle_model_to_world(defs, v, defs->types[v->type].bounding_offset, out);
}

int vehicle_moving_near(const vehicles_t *vs, const vehicle_defs_t *defs, const float centre[3]) {
    for (int i = 0; i < VEHICLE_MAX; i++) {
        const vehicle_t *v = &vs->v[i];
        if (!v->created || vehicle_outside_bsp(v)) continue;
        float c[3];
        vehicle_bounding_centre(defs, v, c);
        if (shz_vec3_distance_sqr(vget(c), vget(centre)) < VEHICLE_NEAR_SAVE_DISTANCE2 &&
            shz_vec3_magnitude_sqr(vget(v->vel)) >= VEHICLE_MOVING_SPEED2) return 1;
    }
    return 0;
}

/* ---------------------------------------------------------------------------------------------------------------------------------------------
 * scripted ships and cargo (P-C2).  OpenCE runs the Pelican's own physics on a recording's controls; the port plays the pose that physics gives, baked on the
 * PC (tools/assets/recorded_paths.py, vehicles spec P-C1 appendix).  Math: shz_vec3_lerp / shz_vec3_add / shz_vec3_scale and shz_quat_nlerp for the
 * interpolation (the DCVP contract), shz_mat3x3_transform_vec3 for the cargo seat.  Hand written: the rows of a unit quaternion's rotation matrix
 * (forward = row 0, up = row 2: SH4ZAM's shz_quat_transform_vec3 is the fixed-register asm that sh-elf gcc cannot place in this file's loops, and a
 * quaternion to two axes needs nine products), and the integer bookkeeping of the key cursor. */

int vehicle_paths_load(vehicle_defs_t *d, const void *blob, size_t size) {
    d->path_rows = NULL; d->path_blob = NULL; d->path_size = 0; d->path_count = 0; d->kinematic_mask = 0;
    if (!blob) return VEHICLE_LOAD_NULL;
    if (((uintptr_t)blob & 3u) != 0) return VEHICLE_LOAD_ALIGN;
    if (size < sizeof(dcvq_header_t)) return VEHICLE_LOAD_TRUNCATED;
    const dcvq_header_t *h = (const dcvq_header_t *)blob;
    if (memcmp(h->magic, "DCVQ", 4) != 0) return VEHICLE_LOAD_MAGIC;
    if (h->version != 1) return VEHICLE_LOAD_VERSION;
    const size_t rows_end = sizeof(dcvq_header_t) + (size_t)h->count * sizeof(dcvq_row_t);
    if (rows_end > size) return VEHICLE_LOAD_TRUNCATED;
    const uint8_t *b = (const uint8_t *)blob;
    const dcvq_row_t *rows = (const dcvq_row_t *)(b + sizeof(dcvq_header_t));
    uint32_t mask = 0;
    for (unsigned i = 0; i < h->count; i++) {
        const dcvq_row_t *r = &rows[i];
        if ((r->offset & 3u) != 0 || r->offset < rows_end || (uint64_t)r->offset + r->size > size || r->size < sizeof(dcvp_header_t)) return VEHICLE_LOAD_OFFSETS;
        const dcvp_header_t *p = (const dcvp_header_t *)(b + r->offset);
        if (memcmp(p->magic, "DCVP", 4) != 0 || p->version != 1 || p->stride < 1 || p->ticks < 2 || p->ticks > 65535u) return VEHICLE_LOAD_TABLES;
        if (p->keys != (p->ticks - 1u + p->stride - 1u) / p->stride + 1u || r->size != sizeof(dcvp_header_t) + p->keys * sizeof(dcvp_key_t)) return VEHICLE_LOAD_TABLES;
        for (int c = 0; c < 3; c++) if (!(p->start[c] > -1.0e6f && p->start[c] < 1.0e6f)) return VEHICLE_LOAD_RANGE;
        int owner = -1;                                  /* the palette type of the vehicle this path belongs to: some placement carries that object name */
        for (unsigned k = 0; k < d->placement_count && owner < 0; k++)
            if (d->placements[k].name_index == (int16_t)r->name_index && d->placements[k].type < 32) owner = d->placements[k].type;
        if (owner < 0) return VEHICLE_LOAD_RANGE;
        mask |= 1u << owner;
    }
    d->path_rows = rows; d->path_blob = b; d->path_size = size; d->path_count = h->count; d->kinematic_mask = mask;
    return VEHICLE_LOAD_OK;
}

int vehicle_path_find(const vehicle_defs_t *d, int name_index, int recording) {
    for (unsigned i = 0; i < d->path_count; i++)
        if ((int)d->path_rows[i].name_index == name_index && (int)d->path_rows[i].recording == recording) return (int)i;
    return -1;
}

int vehicle_type_kinematic(const vehicle_defs_t *d, unsigned type) {
    return type < 32 && ((d->kinematic_mask >> type) & 1u) != 0;
}

static const dcvp_header_t *path_header(const vehicle_defs_t *d, int row) {
    return (const dcvp_header_t *)(d->path_blob + d->path_rows[row].offset);
}
static const dcvp_key_t *path_keys(const vehicle_defs_t *d, int row) {
    return (const dcvp_key_t *)(d->path_blob + d->path_rows[row].offset + sizeof(dcvp_header_t));
}

int vehicle_path_ticks(const vehicle_defs_t *d, int row) {
    return row >= 0 && row < (int)d->path_count ? (int)path_header(d, row)->ticks : 0;
}

int vehicle_path_start(const vehicle_defs_t *d, int row, float out[3]) {
    if (row < 0 || row >= (int)d->path_count) return 0;
    dce_memcpy(out, path_header(d, row)->start, 12);
    return 1;
}

/* The pose of path `row` at tick t (0 .. ticks-1): the DCVP contract.  The key cursor (v->path_key / path_kpos) only walks forward within a play; a request
 * behind it restarts from key 0. */
static __attribute__((noinline)) void path_eval(const vehicle_defs_t *d, vehicle_t *v, int row, int t, float pos[3], float fwd[3], float up[3]) {
    const dcvp_header_t *h = path_header(d, row);
    const dcvp_key_t *k = path_keys(d, row);
    const int last = (int)h->keys - 1, stride = (int)h->stride;
    int n = t / stride;
    if (n > last - 1) n = last - 1;
    if (v->path_key > n) { v->path_key = 0; dce_memcpy(v->path_kpos, h->start, 12); }
    while (v->path_key < n) {
        const dcvp_key_t *kk = &k[++v->path_key];
        v->path_kpos[0] += (float)kk->d[0] * (1.0f / 128.0f);
        v->path_kpos[1] += (float)kk->d[1] * (1.0f / 128.0f);
        v->path_kpos[2] += (float)kk->d[2] * (1.0f / 128.0f);
    }
    const dcvp_key_t *a = &k[n], *c = &k[n + 1];
    const int t0 = n * stride, t1 = (n + 1 == last) ? (int)h->ticks - 1 : (n + 1) * stride;
    const float u = t1 > t0 ? (float)(t - t0) * shz_invf((float)(t1 - t0)) : 0.0f;
    shz_vec3_t p0 = vget(v->path_kpos);
    shz_vec3_t step = shz_vec3_scale(shz_vec3_init((float)c->d[0], (float)c->d[1], (float)c->d[2]), 1.0f / 128.0f);
    shz_vec3_t p = shz_vec3_add(shz_vec3_lerp(p0, shz_vec3_add(p0, step), u), vget(v->path_off));
    const float s = 1.0f / 32767.0f;
    shz_quat_t q = shz_quat_nlerp(shz_quat_init((float)a->q[0] * s, (float)a->q[1] * s, (float)a->q[2] * s, (float)a->q[3] * s),
                                  shz_quat_init((float)c->q[0] * s, (float)c->q[1] * s, (float)c->q[2] * s, (float)c->q[3] * s), u);
    const float w = q.w, x = q.x, y = q.y, z = q.z;
    vput(pos, p);
    fwd[0] = 1.0f - 2.0f * (shz_vec2_magnitude_sqr(shz_vec2_init(y, z))); fwd[1] = 2.0f * (x * y - w * z);        fwd[2] = 2.0f * (shz_vec2_dot(shz_vec2_init(x, w), shz_vec2_init(z, y)));   /* row 0 of the rotation matrix of the quaternion */
    up[0] = 2.0f * (x * z - w * y);         up[1] = 2.0f * (shz_vec2_dot(shz_vec2_init(y, w), shz_vec2_init(z, x)));         up[2] = 1.0f - 2.0f * (shz_vec2_magnitude_sqr(shz_vec2_init(x, y)));   /* row 2 */
}

int vehicle_record_play(vehicles_t *vs, const vehicle_defs_t *d, int vi, int recording, int mode) {
    if (vi < 0 || vi >= VEHICLE_MAX || !vs->v[vi].created) return 0;
    if (vs->v[vi].flags & VEH_F_DEAD) return 0;          /* #297: a wreck has no seat power (damage.c:1362 object_deplete_body); a later command list fell through to its baked path and the shot-down a30 Banshee flew on */
    vehicle_t *v = &vs->v[vi];
    const dcvh_placement_t *pl = &d->placements[v->placement];
    if (recording >= VEHICLE_FIGHTER_LIST_BASE && vehicle_fighter_command(vs, d, vi, recording - VEHICLE_FIGHTER_LIST_BASE)) {
        /* CE fidelity F: the pilot flies his command list live (vehicle_fighter_command); the baked path is not played. The length is the bake's, for the callers that ask */
        const int baked = pl->name_index >= 0 ? vehicle_path_find(d, pl->name_index, recording) : -1;
        return baked >= 0 ? (int)path_header(d, baked)->ticks : 1;
    }
    if (pl->name_index < 0) return 0;
    int row = vehicle_path_find(d, pl->name_index, recording);
    if (row < 0) return 0;
    const dcvp_header_t *h = path_header(d, row);
    v->path_index = (uint16_t)(row + 1); v->path_state = VEH_PATH_PLAY; v->path_mode = (uint8_t)(mode == VEH_REC_PILOT_DIES ? VEH_REC_PILOT_DIES : mode ? VEH_REC_DELETE : VEH_REC_HOVER);
    v->path_tick = 0; v->path_key = 0;
    dce_memcpy(v->path_kpos, h->start, 12);
    shz_vec3_t off = shz_vec3_sub(vget(v->com), vget(h->start));
    if (shz_vec3_magnitude_sqr(off) > VEHICLE_PATH_SNAP * VEHICLE_PATH_SNAP) vput(v->path_off, off);   /* P-C1 appendix: a path from another start is translated, never rotated */
    else dce_memset(v->path_off, 0, 12);
    v->flags &= ~VEH_F_HOVER;                            /* the scripts release the hold (vehicle_hover false) before the next play; a play ends it either way (departure: OpenCE would stay frozen) */
    return (int)h->ticks;
}

/* A path that starts `ticks` in (b40's insertion Pelican: OpenCE's pelican_up flew during the cinematic that woke it; the port's VM runs it after the movie). The pose of that
 * tick at once; the playback goes on from there. Past the end: the last tick, so the end action still fires on the next update. */
void vehicle_record_head_start(vehicles_t *vs, const vehicle_defs_t *d, int vi, int ticks) {
    if (vi < 0 || vi >= VEHICLE_MAX || !vs->v[vi].created || ticks <= 0) return;
    vehicle_t *v = &vs->v[vi];
    if (v->path_state != VEH_PATH_PLAY || !v->path_index) return;
    const int row = v->path_index - 1, total = (int)path_header(d, row)->ticks;
    if (total <= 0) return;
    const int t = ticks < total ? ticks : total - 1;
    float pos[3], fwd[3], up[3];
    path_eval(d, v, row, t, pos, fwd, up);
    dce_memcpy(v->com, pos, 12); dce_memcpy(v->forward, fwd, 12); dce_memcpy(v->up, up, 12);
    dce_memset(v->vel, 0, 12);
    v->path_tick = (uint16_t)t;
}

void vehicle_set_hover(vehicles_t *vs, int vi, int on) {
    if (vi < 0 || vi >= VEHICLE_MAX || !vs->v[vi].created) return;
    if (on && !(vs->v[vi].flags & VEH_F_DEAD)) vs->v[vi].flags |= VEH_F_HOVER; else vs->v[vi].flags &= ~VEH_F_HOVER;   /* #297: no hold on a wreck (it would freeze in the air) */
}

int vehicle_recording_time(const vehicles_t *vs, const vehicle_defs_t *d, int vi) {
    if (vi < 0 || vi >= VEHICLE_MAX || !vs->v[vi].created || vs->v[vi].path_state != VEH_PATH_PLAY || !vs->v[vi].path_index) return 0;
    int left = (int)path_header(d, vs->v[vi].path_index - 1)->ticks - (int)vs->v[vi].path_tick;
    return left > 0 ? left : 0;
}

int vehicle_pop_gone(vehicles_t *vs) {
    for (int i = 0; i < 4; i++) {
        if (vs->gone[i] < 0) continue;
        int p = vs->gone[i];
        vs->gone[i] = -1;
        return p;
    }
    return -1;
}

int vehicle_pop_rider_kill(vehicles_t *vs) {
    for (int i = 0; i < 4; i++) {
        if (vs->rider_kill[i] < 0) continue;
        int p = vs->rider_kill[i];
        vs->rider_kill[i] = -1;
        return p;
    }
    return -1;
}

int vehicle_seated(const vehicle_t *v, int actors[VEHICLE_MAX_SEATS + 2], int *player) {
    int n = 0;
    *player = 0;
    if (!v->created) return 0;
    int slot[VEHICLE_MAX_SEATS + 2], count = 0;
    if (v->driver == 0 || v->gunner == 0) *player = 1;
    if (v->driver > 0 && v->driver != VEHICLE_RESERVED_SLOT) slot[count++] = v->driver - 1;
    if (v->gunner > 0 && v->gunner != VEHICLE_RESERVED_SLOT) slot[count++] = v->gunner - 1;
    for (int s = 0; s < VEHICLE_MAX_SEATS; s++) {
        if (v->rider[s] == 1) *player = 1;
        else if (v->rider[s] == 2 && v->rider_actor[s]) slot[count++] = v->rider_actor[s] - 1;
    }
    for (int i = 0; i < count; i++) {
        int dup = 0;
        for (int k = 0; k < n; k++) dup |= actors[k] == slot[i];
        if (!dup) actors[n++] = slot[i];
    }
    return n;
}

int vehicle_pop_pilot_kill(vehicles_t *vs) {
    for (int i = 0; i < 4; i++) {
        if (vs->pilot_kill[i] < 0) continue;
        int p = vs->pilot_kill[i];
        vs->pilot_kill[i] = -1;
        return p;
    }
    return -1;
}

/* Our fall limit (no OpenCE value): a fall that gets this low stops there. */
#define VEHICLE_WORLD_BOTTOM (-500.0f)

/* A fighter with no pilot (P-C4): ballistic fall under VEHICLE_GRAVITY with the velocity it had (units/vehicles.c update_alien_fighter_physics_new gives a ship with seat_power 0 no antigrav).
 * One sphere sweep of the tick's step; a hit puts the centre where the sphere touched and the wreck rests for good.  No tumble, no bounce, no damage: DEPARTURE (docs/archive/feature/VEHICLES.md "Banshees"). */
static void fall_tick(vehicle_t *v, const vehicle_world_t *w) {
    if (v->at_rest) return;
    v->vel[2] -= VEHICLE_G;
    shz_vec3_t a = vget(v->com), b = shz_vec3_add(a, vget(v->vel));
    float to[3];
    vput(to, b);
    vehicle_hit_t hit;
    if (w && w->trace && w->trace(w->ctx, v->com, to, VEHICLE_WRECK_RADIUS, &hit)) {
        const float f = shz_saturatef(hit.fraction);
        vput(v->com, shz_vec3_lerp(a, b, f));
        dce_memset(v->ang, 0, 12);
        /* a floor (or the world's bottom): it stays */
        if (hit.normal[2] >= VEHICLE_WRECK_FLOOR_NZ || v->com[2] < VEHICLE_WORLD_BOTTOM) {
            const float *use_n = hit.normal;
            vehicle_hit_t phit;
            float pto[3] = { v->com[0], v->com[1], v->com[2] - VEHICLE_WRECK_RADIUS };
            if (hit.normal[2] >= VEHICLE_WRECK_FLOOR_NZ && w->trace(w->ctx, v->com, pto, 0.0f, &phit) &&
                phit.fraction < 1.0f && phit.normal[2] >= VEHICLE_WRECK_FLOOR_NZ) {
                const float fz = shz_lerpf(v->com[2], pto[2], shz_saturatef(phit.fraction));
                const float min_z = fz + VEHICLE_WRECK_RADIUS / shz_fmaxf(phit.normal[2], VEHICLE_WRECK_FLOOR_NZ);
                if (v->com[2] < min_z) v->com[2] = min_z;
                use_n = phit.normal;
            }
            if (!(v->flags & VEH_F_DEAD) && use_n[2] >= VEHICLE_WRECK_FLOOR_NZ)
                align_frame_to_normal(v->forward, v->up, use_n);
            dce_memset(v->vel, 0, 12);
            v->at_rest = 1;
            return;
        }
        /* a wall or a steep slope: the velocity into it goes, the wreck slides down along it */
        shz_vec3_t n = vget(hit.normal);
        const float into = shz_vec3_dot(vget(v->vel), n);
        if (into < 0.0f) vput(v->vel, shz_vec3_sub(vget(v->vel), shz_vec3_scale(n, into)));
        vput(v->com, shz_vec3_add(vget(v->com), shz_vec3_scale(n, 0.02f)));
        return;
    }
    /* Point-ray floor clamp: coll_trace's sphere bottom pole starts inside solid when a parked Banshee spawns at
     * com.z = floor + 0.598 < floor + VEHICLE_WRECK_RADIUS (0.60) and returns MISS, letting it sink until the equator hits. */
    if (w && w->trace) {
        float pto[3] = { v->com[0], v->com[1], to[2] - VEHICLE_WRECK_RADIUS };
        vehicle_hit_t phit;
        if (w->trace(w->ctx, v->com, pto, 0.0f, &phit) && phit.fraction < 1.0f && phit.normal[2] >= VEHICLE_WRECK_FLOOR_NZ) {
            const float fz = shz_lerpf(v->com[2], pto[2], shz_saturatef(phit.fraction));
            const float target_z = fz + VEHICLE_WRECK_RADIUS / shz_fmaxf(phit.normal[2], VEHICLE_WRECK_FLOOR_NZ);
            if (to[2] <= target_z) {
                v->com[0] = to[0];
                v->com[1] = to[1];
                v->com[2] = target_z;
                dce_memset(v->vel, 0, 12);
                dce_memset(v->ang, 0, 12);
                if (!(v->flags & VEH_F_DEAD)) align_frame_to_normal(v->forward, v->up, phit.normal);
                v->at_rest = 1;
                return;
            }
        }
    }
    dce_memcpy(v->com, to, 12);
    /* no floor under it at all: it stops at the world's bottom, as a hit there does */
    if (v->com[2] < VEHICLE_WORLD_BOTTOM) {
        v->vel[0] = 0.0f;
        v->vel[1] = 0.0f;
        v->vel[2] = 0.0f;
        v->at_rest = 1;
    }
}

/* True for a Banshee (new alien fighter law) that nobody flies and no path drives: it has no
 * lift, so it falls. A driver, a seated pilot or a player keeps it up. */
static int fighter_unflown(const vehicle_defs_t *d, const vehicle_t *v) {
    if (!v->created || v->parent || v->type >= d->type_count) return 0;
    const dcvh_type_t *t = &d->types[v->type];
    if (t->vehicle_type != DCVH_VEHICLE_ALIEN_FIGHTER) return 0;
    if (t->type_flags & DCVH_TYPE_PHYS_OLD) return 0;
    if (v->pilot == VEH_PILOT_SEATED || v->driver >= 0) return 0;
    if (v->flags & VEH_F_PLAYER_FLOWN) return 0;
    return v->path_state != VEH_PATH_PLAY;
}

/* recorded_animations_update for one ship: pose(path_tick) this tick, the thread ends the tick after the last pose (hs_object_destroy for a delete, vehicle_hover(TRUE) else). */
static void ship_tick(vehicles_t *vs, const vehicle_defs_t *d, int vi) {
    vehicle_t *v = &vs->v[vi];
    if (v->path_state != VEH_PATH_PLAY || !v->path_index) return;
    const int row = v->path_index - 1;
    if ((uint32_t)v->path_tick >= path_header(d, row)->ticks) {
        const int mode = v->path_mode, placement = v->placement;
        v->path_state = VEH_PATH_NONE; v->path_index = 0;
        /* a landed Banshee that nobody flies may fall now (fighter_unflown); other ships keep it */
        if (fighter_unflown(d, v)) v->at_rest = 0;
        if (mode == VEH_REC_PILOT_DIES) {                /* P-C4: command list `die`: the pilot dies now (the level kills him), the ship keeps the velocity of the last pose and falls */
            if (v->pilot == VEH_PILOT_SEATED) { v->pilot = VEH_PILOT_LOST; v->at_rest = 0; }
            for (int i = 0; i < 4; i++) if (vs->pilot_kill[i] < 0) { vs->pilot_kill[i] = (int16_t)vi; break; }
            return;
        }
        if (mode == VEH_REC_HOVER && fighter_ai_flown(d, v)) {   /* CE fidelity F: a pilot whose list ended has no action (action_obey.c:539-541): he searches / fights, the ship keeps flying */
            v->fly_mode = VEH_FLY_FIGHT; v->fly_charge = 0xFFFFu; v->fly_timer = 0; v->fly_pos = -1;
            return;
        }
        dce_memset(v->vel, 0, 12);
        if (mode == VEH_REC_DELETE) {
            for (int i = 0; i < 4; i++) if (vs->gone[i] < 0) { vs->gone[i] = (int16_t)placement; break; }
            vehicle_delete(vs, vi);                      /* hs_object_destroy -> object_delete: the children (the boarded marines) go with it */
        } else v->flags |= VEH_F_HOVER;
        return;
    }
    if (!(v->flags & VEH_F_HOVER)) {                     /* physics is skipped under flag 1: the pose stands (the tick still counts) */
        float pos[3], fwd[3], up[3];
        path_eval(d, v, row, v->path_tick, pos, fwd, up);
        for (int c = 0; c < 3; c++) v->vel[c] = pos[c] - v->com[c];
        dce_memcpy(v->com, pos, 12); dce_memcpy(v->forward, fwd, 12); dce_memcpy(v->up, up, 12);
    }
    v->path_tick++;
}

/* object_attach_to_marker: the cargo's model origin sits on the carrier's seat marker, its axes are the marker's (forward x, up z); the centre of mass follows from the
 * cargo's own centre-of-mass offset (vehicle_node_pose: origin = com - F * com_local). */
static void cargo_pose(const vehicle_defs_t *d, const vehicles_t *vs, vehicle_t *c) {
    const vehicle_t *p = &vs->v[c->parent - 1];
    vframe_t pf = vframe_of(d, p);
    shz_vec3_t origin = pf.origin, fwd = pf.F.col[0], up = pf.F.col[2];
    const vehicle_marker_t *m = d->seat_markers && c->parent_seat >= 0 ? &d->seat_markers[p->type * VEHICLE_MAX_SEATS + c->parent_seat] : NULL;
    if (m && m->ok) {
        shz_mat3x3_t M;
        dce_memcpy(&M, m->r, sizeof(M));
        origin = vframe_world(&pf, vget(m->pos));
        fwd = shz_mat3x3_transform_vec3(&pf.F, M.col[0]);
        up = shz_mat3x3_transform_vec3(&pf.F, M.col[2]);
    }
    shz_mat3x3_t F = frame_of(fwd, up);
    vput(c->forward, fwd); vput(c->up, up);
    vput(c->com, shz_vec3_add(origin, shz_mat3x3_transform_vec3(&F, vget(d->physics[c->type].com))));
}

static void kinematic_pass(vehicles_t *vs, const vehicle_defs_t *d, const vehicle_world_t *world) {
    for (int i = 0; i < VEHICLE_MAX; i++) {   /* work item F: one frame of a door clip per tick (the counter only matters up to the clip's length and the 6 tick blend) */
        vehicle_t *v = &vs->v[i];
        if (v->created && v->door_state && v->door_tick < 65535u) v->door_tick++;
    }
    /* A wreck, or a Banshee nobody flies, falls */
    for (int i = 0; i < VEHICLE_MAX; i++) {
        vehicle_t *v = &vs->v[i];
        if (!v->created || v->parent || vehicle_outside_bsp(v)) continue;
        const int lost = v->pilot == VEH_PILOT_LOST;
        const int unflown = world && world->trace && fighter_unflown(d, v);
        if (lost || unflown) fall_tick(v, world);
    }
    if (!d->path_count) {
        /* no paths: nothing plays, but a cargo link may still exist (tests, a map with seats and no paths) */
    } else {
        for (int i = 0; i < VEHICLE_MAX; i++) if (vs->v[i].created) ship_tick(vs, d, i);
    }
    fighter_pass(vs, d, world);                          /* CE fidelity F: the AI pilots of the fighters */
    for (int i = 0; i < VEHICLE_MAX; i++) {
        vehicle_t *c = &vs->v[i];
        if (!c->created || !c->parent) continue;
        if (!vs->v[c->parent - 1].created) { c->parent = 0; c->parent_seat = -1; continue; }
        cargo_pose(d, vs, c);
    }
}

int vehicle_cargo_load(vehicles_t *vs, const vehicle_defs_t *d, int carrier, int cargo, unsigned label_hash) {
    if (carrier < 0 || carrier >= VEHICLE_MAX || cargo < 0 || cargo >= VEHICLE_MAX || carrier == cargo) return -1;
    vehicle_t *p = &vs->v[carrier], *c = &vs->v[cargo];
    if (!p->created || !c->created || p->parent) return -1;                             /* no chains */
    for (int s = 0; s < VEHICLE_MAX_SEATS; s++) if (c->rider[s] == 1) return -1;        /* the player's vehicle is not cargo; a unit of the AI that sits in it rides along (work item E: a30 mission_first lifts the jeep with its gunner in it, objects.c object_attach_to_marker moves the children with the parent) */
    for (int i = 0; i < VEHICLE_MAX; i++) if (vs->v[i].created && vs->v[i].parent == cargo + 1) return -1;   /* a carrier is not itself cargo */
    if (c->parent) vehicle_cargo_unload(vs, cargo);
    int seat = vehicle_script_seat(d, p, label_hash, 0);
    if (seat < 0) return -1;
    p->rider[seat] = 3; p->rider_actor[seat] = (uint8_t)(cargo + 1);
    c->parent = (uint8_t)(carrier + 1); c->parent_seat = (int8_t)seat;
    dce_memset(c->vel, 0, 12); dce_memset(c->ang, 0, 12);
    c->at_rest = 0; c->stop_time = 0;
    cargo_pose(d, vs, c);                                // the seat marker pose at once (the next tick would do it too)
    return seat;
}

void vehicle_cargo_unload(vehicles_t *vs, int cargo) {
    if (cargo < 0 || cargo >= VEHICLE_MAX) return;
    vehicle_t *c = &vs->v[cargo];
    if (!c->parent) return;
    vehicle_t *p = &vs->v[c->parent - 1];
    if (c->parent_seat >= 0 && c->parent_seat < VEHICLE_MAX_SEATS && p->rider[c->parent_seat] == 3 && p->rider_actor[c->parent_seat] == cargo + 1) {
        p->rider[c->parent_seat] = 0; p->rider_actor[c->parent_seat] = 0;
    }
    c->parent = 0; c->parent_seat = -1;
    c->at_rest = 0; c->stop_time = 0; c->air_ticks = 0;  // unit_exit_seat_end: physics takes the vehicle where the seat left it
}

/* =============================================================================================================================================
 * CE fidelity F (item 12, docs/archive/feature/VEHICLES.md "Banshee combat and damage"): the hull hit volume, the body, and the AI pilot of a fighter.
 * Math: SH4ZAM (vectors, sqrt, acos, the quaternion turn). Hand written: the ray / sphere root and the firing position scores (the scalar rules of
 * ai/actor_firing_position.c, no SH4ZAM equivalent). */

int vehicle_hittable(const vehicle_defs_t *defs, const vehicle_t *v) {
    if (!v->created || vehicle_outside_bsp(v) || (v->flags & VEH_F_DEAD) || v->type >= defs->type_count || !defs->spheres) return 0;
    const dcvh_type_t *t = &defs->types[v->type];
    return (t->body_vitality > 0.0f || t->child_damage_fraction > 0.0f) && t->sphere_count > 0;   /* OpenCE: every vehicle with a collision model has a hull that stops shots; one with no body vitality (Warthog, Scorpion, turret) still passes its rider damage fraction to the driver and the player (damage.c :1588-1630) */
}

/* |a - b| through the squared form: shz_sqrtf keeps 0 at 0 (the fsrra of shz_vec3_distance is NaN for 0, tests/test_vehicle_draw.py) */
static inline float fly_dist(shz_vec3_t a, shz_vec3_t b) { return shz_sqrtf(shz_vec3_distance_sqr(a, b)); }

/* the smallest s >= 0 with |from + dir s - c| = r (dir unit); 0 when `from` is inside; -1 no hit */
static float ray_sphere(shz_vec3_t from, shz_vec3_t dir, shz_vec3_t c, float r) {
    shz_vec3_t m = shz_vec3_sub(from, c);
    const float b = shz_vec3_dot(m, dir), cc = shz_vec3_dot(m, m) - r * r;
    if (cc <= 0.0f) return 0.0f;
    if (b > 0.0f) return -1.0f;
    const float disc = b * b - cc;
    if (disc < 0.0f) return -1.0f;
    return -b - shz_sqrtf(disc);
}

/* the farthest hull sphere surface from the model origin: a coarse sphere that holds the whole hull */
static float hull_reach(const vehicle_defs_t *defs, const dcvh_type_t *t) {
    float reach = 0.0f;
    for (unsigned k = 0; k < t->sphere_count; k++) {
        const dcvh_sphere_t *s = &defs->spheres[t->first_sphere + k];
        const float r = shz_vec3_magnitude(vget(s->pos)) + s->radius;
        if (r > reach) reach = r;
    }
    return reach;
}

int vehicle_hull_ray(const vehicles_t *vs, const vehicle_defs_t *defs, const float from[3], const float dir[3], float max_dist, float radius, int skip,
                     float *dist, float normal[3]) {
    const shz_vec3_t o = vget(from), dv = vget(dir);
    int best = -1;
    float best_s = max_dist;
    shz_vec3_t best_c = shz_vec3_init(0.0f, 0.0f, 0.0f);
    for (int i = 0; i < VEHICLE_MAX; i++) {
        const vehicle_t *v = &vs->v[i];
        if (i == skip || !vehicle_hittable(defs, v)) continue;
        const dcvh_type_t *t = &defs->types[v->type];
        const vframe_t f = vframe_of(defs, v);
        const float coarse = ray_sphere(o, dv, f.origin, hull_reach(defs, t) + radius);
        if (coarse < 0.0f || coarse >= best_s) continue;
        for (unsigned k = 0; k < t->sphere_count; k++) {
            const dcvh_sphere_t *s = &defs->spheres[t->first_sphere + k];
            const shz_vec3_t c = vframe_world(&f, vget(s->pos));
            const float hit = ray_sphere(o, dv, c, s->radius + radius);
            if (hit >= 0.0f && hit < best_s) { best_s = hit; best = i; best_c = c; }
        }
    }
    if (best < 0) return -1;
    if (dist) *dist = best_s;
    if (normal) {
        shz_vec3_t n = shz_vec3_sub(shz_vec3_add(o, shz_vec3_scale(dv, best_s)), best_c);
        const float n2 = shz_vec3_magnitude_sqr(n);
        n = n2 > 1.0e-12f ? shz_vec3_scale(n, shz_inv_sqrtf(n2)) : shz_vec3_scale(dv, -1.0f);
        vput(normal, n);
    }
    return best;
}

float vehicle_hull_distance(const vehicles_t *vs, const vehicle_defs_t *defs, int vi, const float point[3]) {
    if (vi < 0 || vi >= VEHICLE_MAX || !vehicle_hittable(defs, &vs->v[vi])) return -1.0f;
    const vehicle_t *v = &vs->v[vi];
    const dcvh_type_t *t = &defs->types[v->type];
    const vframe_t f = vframe_of(defs, v);
    float best = 1.0e30f;
    for (unsigned k = 0; k < t->sphere_count; k++) {
        const dcvh_sphere_t *s = &defs->spheres[t->first_sphere + k];
        const float d = fly_dist(vget(point), vframe_world(&f, vget(s->pos))) - s->radius;
        if (d < best) best = d;
    }
    return best > 0.0f ? best : 0.0f;
}

int vehicle_driven(const vehicle_t *v) {
    return v->created && (v->driver >= 0 || v->pilot == VEH_PILOT_SEATED);
}

int vehicle_driver_actor(const vehicle_t *v) {
    if (!v->created) return -1;
    if (v->pilot == VEH_PILOT_SEATED && v->pilot_seat < VEHICLE_MAX_SEATS && v->rider[v->pilot_seat] == 2 && v->rider_actor[v->pilot_seat]) return v->rider_actor[v->pilot_seat] - 1;
    if (v->driver > 0 && v->driver != VEHICLE_RESERVED_SLOT) return v->driver - 1;
    return -1;
}

int vehicle_damage(vehicles_t *vs, const vehicle_defs_t *defs, int vi, float fraction) {
    if (vi < 0 || vi >= VEHICLE_MAX || !vehicle_hittable(defs, &vs->v[vi]) || !(fraction > 0.0f)) return 0;
    vehicle_t *v = &vs->v[vi];
    const dcvh_type_t *t = &defs->types[v->type];
    if (!(t->body_vitality > 0.0f)) return 0;            /* damage.c:1202-1206: a maximum of 0 is an inverse of 0, no body damage (a hull that only passes its rider fraction) */
    if (!(v->flags & VEH_F_DAMAGED)) v->body = 1.0f;     /* a row that was not made by vehicle_create (a host table) starts whole */
    v->body -= fraction;                                 /* damage.c:1269 body_vitality -= actual_damage */
    v->flags |= VEH_F_DAMAGED;
    if (t->body_destroyed_threshold < 0.0f && v->body < t->body_destroyed_threshold) {   /* damage.c:1354 object_destroy: the object and its children go */
        for (int i = 0; i < 4; i++) if (vs->gone[i] < 0) { vs->gone[i] = (int16_t)v->placement; break; }
        vehicle_delete(vs, vi);
        return 1;
    }
    if (v->body >= 0.0f) return 0;
    v->flags |= VEH_F_DEAD;                              /* damage.c:1362 body_vitality < 0 -> object_deplete_body: _object_dead_bit */
    for (int i = 0; i < 4; i++) if (vs->rider_kill[i] < 0) { vs->rider_kill[i] = (int16_t)vi; break; }   /* :577-595 every seated biped is killed (the level, next frame) */
    v->flags &= ~VEH_F_FLY_LIST;
    v->fly_mode = VEH_FLY_NONE;
    if (v->pilot != VEH_PILOT_SEATED && v->parent == 0 && (v->path_state == VEH_PATH_PLAY || (v->flags & VEH_F_HOVER))) {   /* #297 (b6 boots: a Banshee shot down at the start of a map just flies off): a scripted ship with no seated
        * pilot (the map-start flyers, recording_play_and_hover) kept its baked path or its hover hold, both skipping the physics, so a dead ship flew on. A dead ship has no power: the path and the hold end and it falls
        * (fall_tick, pilot LOST), keeping its velocity. OpenCE: object_deplete_body (damage.c:1362) kills the unit and the vehicle's seat power goes with it; HYPOTHESIS for a recording that has no unit (cite pending, Parity) */
        v->path_state = VEH_PATH_NONE; v->path_index = 0; v->flags &= ~VEH_F_HOVER;
        v->pilot = VEH_PILOT_LOST;
        v->at_rest = 0;
    }
    if (v->pilot == VEH_PILOT_SEATED) {                  /* :577-595 unit_kill of every seated biped: the pilot (the level kills him); the ship has no power and falls (fall_tick) */
        v->pilot = VEH_PILOT_LOST;
        v->path_state = VEH_PATH_NONE; v->path_index = 0; v->flags &= ~VEH_F_HOVER;
        v->at_rest = 0;
        for (int i = 0; i < 4; i++) if (vs->pilot_kill[i] < 0) { vs->pilot_kill[i] = (int16_t)vi; break; }
    }
    return 1;
}

int vehicle_accelerate(vehicles_t *vs, const vehicle_defs_t *defs, int vi, const float accel[3]) {
    if (vi < 0 || vi >= VEHICLE_MAX || !vs->v[vi].created || !accel) return 0;
    vehicle_t *v = &vs->v[vi];
    if (v->type >= defs->type_count || vehicle_type_kinematic(defs, v->type) || vehicle_type_fixed(&defs->types[v->type]) || (v->flags & VEH_F_DEAD)) return 0;
    for (int i = 0; i < 3; i++) v->vel[i] += accel[i];                               /* :460 translational_velocity += acceleration */
    v->ang[0] += 3.14159265f * (-accel[1]);                                          /* :463-472 torque = up x acceleration, scaled to pi x its length */
    v->ang[1] += 3.14159265f * accel[0];
    v->at_rest = 0;
    return 1;
}

/* ---- the AI pilot ---- */
static const vehicle_fighter_ops_t *fighter_ops;
void vehicle_set_fighter_ops(const vehicle_fighter_ops_t *ops) { fighter_ops = ops; }

static int fighter_ai_flown(const vehicle_defs_t *d, const vehicle_t *v) {
    if (!fighter_ops || !v->created || vehicle_outside_bsp(v) || v->pilot != VEH_PILOT_SEATED || v->parent || (v->flags & VEH_F_DEAD) || v->type >= d->type_count) return 0;
    const dcvh_type_t *t = &d->types[v->type];
    return t->vehicle_type == 5 && !(t->type_flags & DCVH_TYPE_PHYS_OLD);   /* an alien fighter on the new law (vehicles.c:2402); the lifepods are old-law fighters nobody pilots */
}

int vehicle_fighter_command(vehicles_t *vs, const vehicle_defs_t *defs, int vi, int list) {
    if (vi < 0 || vi >= VEHICLE_MAX || list < 0 || list > 32767 || !fighter_ops || !fighter_ops->atom) return 0;
    vehicle_t *v = &vs->v[vi];
    vehicle_fly_atom_t a;
    if (!fighter_ai_flown(defs, v) || !fighter_ops->atom(fighter_ops->user, list, 0, &a)) return 0;
    v->fly_list = (int16_t)list; v->fly_atom = 0; v->fly_radius = 0.0f;   /* action_obey begin: the list from its first atom, no radius */
    v->flags = (v->flags | VEH_F_FLY_LIST) & ~VEH_F_HOVER;
    v->fly_mode = VEH_FLY_LIST;
    v->path_state = VEH_PATH_NONE; v->path_index = 0;
    v->at_rest = 0;
    return 1;
}

/* update_alien_fighter_physics_new :987 desired up: global up pushed off the forward (point_from_line3d(up, forward, -forward.k)), x when vertical */
static shz_vec3_t flight_up(shz_vec3_t fwd) {
    shz_vec3_t up = shz_vec3_sub(shz_vec3_init(0.0f, 0.0f, 1.0f), shz_vec3_scale(fwd, fwd.z));
    const float n2 = shz_vec3_magnitude_sqr(up);
    return n2 >= 1.0e-8f ? shz_vec3_scale(up, shz_inv_sqrtf(n2)) : shz_vec3_init(1.0f, 0.0f, 0.0f);
}

/* One tick of the fighter flight: the P-C4 law (recorded_paths.py _flight_tick, vehicle_update's speed seek and the turn of update_alien_fighter_physics_new: the
 * forward turns toward the goal by angle * turn rate / pi, first order), then the move. DREAMCAST ADAPTATION (CPU): the move is one POINT ray along the velocity,
 * lengthened by VEHICLE_WRECK_RADIUS (a sphere sweep is 14 BSP descents, coll_trace); a hit stops the centre that far short of the surface and the velocity into
 * the surface goes (it slides along it). OpenCE runs physics_update with the 22 mass points. Returns the traces made. */
static int fly_step(vehicle_t *v, const dcvh_type_t *t, const float *goal, float throttle, const vehicle_world_t *w) {
    const float p[4] = { t->max_fwd, t->max_rev, t->accel, t->decel };
    speed_seek(&v->speed, p, throttle, 1.0f);
    shz_vec3_t fwd = vget(v->forward);
    if (goal) {
        shz_vec3_t want = shz_vec3_sub(vget(goal), vget(v->com));
        const float n2 = shz_vec3_magnitude_sqr(want);
        if (n2 > 1.0e-8f) {
            want = shz_vec3_scale(want, shz_inv_sqrtf(n2));
            const float cosine = shz_vec3_dot(fwd, want);
            if (cosine < 0.9999995f) {                   /* already facing it: no turn (acos near 1 is not trusted under -ffast-math) */
                const float angle = shz_acosf(shz_clampf(cosine, -1.0f, 1.0f));
                shz_vec3_t axis = shz_vec3_cross(fwd, want);
                float an = shz_vec3_magnitude_sqr(axis);
                if (an < 1.0e-12f) { axis = shz_vec3_cross(fwd, shz_vec3_init(0.0f, 0.0f, 1.0f)); an = shz_vec3_magnitude_sqr(axis); }
                if (an < 1.0e-12f) { axis = shz_vec3_init(0.0f, 1.0f, 0.0f); an = 1.0f; }
                axis = shz_vec3_scale(axis, shz_inv_sqrtf(an));
                const float rate = t->turn_rate * (180.0f / SHZ_F_PI) / SHZ_F_PI;   /* the tag's turn rate (export_vehicles stores it x pi / 180) / pi, per tick */
                fwd = shz_vec3_normalize_safe(shz_quat_transform_vec3(shz_quat_from_axis_angle(axis, angle * rate), fwd));
            }
        }
    }
    const shz_vec3_t up = flight_up(fwd);
    shz_vec3_t vel = vget(v->vel);
    const shz_vec3_t desired = shz_vec3_scale(fwd, v->speed), dv = shz_vec3_sub(desired, vel);
    const float limit = shz_vec3_magnitude_sqr(desired) < shz_vec3_magnitude_sqr(vel) ? t->decel : t->accel;
    const float mag = shz_vec3_magnitude(dv);
    vel = mag <= limit ? desired : shz_vec3_add(vel, shz_vec3_scale(dv, limit / mag));
    if (v->speed == 0.0f && shz_vec3_magnitude_sqr(vel) < 1.0e-14f) vel = shz_vec3_init(0.0f, 0.0f, 0.0f);
    vput(v->forward, fwd); vput(v->up, up);
    dce_memset(v->ang, 0, 12);
    v->at_rest = 0;
    const float step2 = shz_vec3_magnitude_sqr(vel);
    if (step2 < 1.0e-12f) { vput(v->vel, vel); return 0; }
    const float step = shz_sqrtf(step2);
    const shz_vec3_t a = vget(v->com), dir = shz_vec3_scale(vel, 1.0f / step);
    const shz_vec3_t b = shz_vec3_add(a, shz_vec3_scale(dir, step + VEHICLE_WRECK_RADIUS));
    float bf[3];
    vput(bf, b);
    vehicle_hit_t hit;
    if (w && w->trace && w->trace(w->ctx, v->com, bf, 0.0f, &hit)) {
        const float reach = (step + VEHICLE_WRECK_RADIUS) * shz_clampf(hit.fraction, 0.0f, 1.0f) - VEHICLE_WRECK_RADIUS;
        const shz_vec3_t n = vget(hit.normal);
        vput(v->com, shz_vec3_add(a, shz_vec3_scale(dir, reach > 0.0f ? reach : 0.0f)));
        const float into = shz_vec3_dot(vel, n);
        if (into < 0.0f) vel = shz_vec3_sub(vel, shz_vec3_scale(n, into));
        if (v->fly_stuck < 255) v->fly_stuck++;
    } else {
        vput(v->com, shz_vec3_add(a, vel));
        v->fly_stuck = 0;
    }
    vput(v->vel, vel);
    return 1;
}

static int sight_clear(const float from[3], const float to[3]) {
    return !fighter_ops->sight || fighter_ops->sight(fighter_ops->user, from, to) >= 0.999f;
}

/* actor_select_firing_position for a directional flying driver (see vehicle.h for the evaluators). Candidates beyond VEHICLE_FIGHTER_DRIVER_RANGE are out (:2298); one another fighter
 * holds is out (encounter_build_firing_position_owner_actor_indices); a discarded one only in the second pass. Pre-evaluation without rays: heading (pre_evaluator_global :1290-1340),
 * engaged: attack range + combat range (pre_evaluator_attack) + combat move (pre_evaluator_combatmove :484); searching: guard range (pre_evaluator_guard :449). Then best first with
 * the rays (post: flying 3D line +15 or rejected, :589; engaged: line of sight to the target +15 or rejected, :827), leaving once nothing can beat the best (the post bound).
 * HYPOTHESIS: a driver's `flying` evaluation context (straight 3D distances) and a searching driver on the guard evaluator. FIGHTER_PICK_TRACES caps the rays (DREAMCAST, CPU). */
#define FIGHTER_PICK_TRACES 6
static int fighter_pick(vehicles_t *vs, const vehicle_defs_t *d, int vi, int slot, int engaged, const float tpos[3], const vehicle_world_t *w, float out[3], int *traces) {
    static vehicle_fly_cand_t cand[VEHICLE_FIGHTER_MAX_CANDIDATES];
    static float pre[VEHICLE_FIGHTER_MAX_CANDIDATES];
    vehicle_t *v = &vs->v[vi];
    const dcvh_type_t *t = &d->types[v->type];
    if (!fighter_ops->positions) return -1;
    int n = fighter_ops->positions(fighter_ops->user, slot, engaged, cand, VEHICLE_FIGHTER_MAX_CANDIDATES);
    if (n > VEHICLE_FIGHTER_MAX_CANDIDATES) n = VEHICLE_FIGHTER_MAX_CANDIDATES;
    const shz_vec3_t com = vget(v->com), fwd = vget(v->forward);
    const float range = VEHICLE_FIGHTER_DRIVER_RANGE;
    const float target_dist = engaged ? fly_dist(com, vget(tpos)) : 0.0f;
    for (int pass = 0; pass < 2; pass++) {
        int valid = 0;
        for (int i = 0; i < n; i++) {
            pre[i] = -1.0e30f;
            const int id = cand[i].id;
            int held = 0;
            for (int j = 0; j < VEHICLE_MAX && !held; j++) held = j != vi && vs->v[j].created && vs->v[j].fly_mode == VEH_FLY_FIGHT && vs->v[j].fly_pos == id;
            if (held) continue;
            if (!pass && ((v->fly_discard[0] && v->fly_discard[0] == id + 1) || (v->fly_discard[1] && v->fly_discard[1] == id + 1))) continue;
            const shz_vec3_t to = shz_vec3_sub(vget(cand[i].pos), com);
            const float dist = shz_vec3_magnitude(to);
            if (dist >= range) continue;
            float score = 0.0f;
            if (dist > 1.0e-3f && dist < 30.0f) {                                   /* the vehicle heading (directional driving, cannot stop) */
                const float align = shz_vec3_dot(to, fwd) / dist;
                if (dist < 8.0f && align < 0.70710677f) continue;
                score += align < 0.0f ? 15.0f + align * 15.0f : align > 0.86602539f ? (align - 0.86602539f) * 111.96151f + 15.0f : 15.0f;
            }
            if (engaged) {
                const float td = fly_dist(vget(cand[i].pos), vget(tpos));
                if (t->ai_fire_range > 0.0f) {                                       /* attack range */
                    const float pref = t->ai_fire_range * 0.8f;
                    score += td < pref ? 10.0f : pref / td * 10.0f;
                }
                if (t->ai_combat_hi > 0.0f && td < t->ai_combat_hi) {                /* combat range */
                    float edge = t->ai_combat_hi - td;
                    if (t->ai_combat_lo > 0.0f && td - t->ai_combat_lo < edge) edge = td - t->ai_combat_lo;
                    score += edge > 2.0f ? 20.0f : edge > 0.0f ? 10.0f * edge : 0.0f;
                }
                if (t->ai_fire_range > 0.0f && target_dist <= t->ai_fire_range) {   /* combat move: the nearer, the better, while the target is in range */
                    const float weight = (1.0f - target_dist / t->ai_fire_range) * 8.0f;
                    if (weight > 0.0f) score += (1.0f - dist / range) * weight;
                }
            } else {
                const float half = range * 0.5f;                                     /* guard range */
                score += dist < half ? 8.0f : (range - dist) / half * 8.0f;
            }
            pre[i] = score;
            valid++;
        }
        if (!valid) continue;
        const float bound = engaged ? 30.0f : 15.0f;
        float best_total = -1.0e30f;
        int best = -1;
        for (int k = 0; k < FIGHTER_PICK_TRACES; k++) {
            int m = -1;
            for (int i = 0; i < n; i++) if (pre[i] > -1.0e29f && (m < 0 || pre[i] > pre[m])) m = i;
            if (m < 0 || pre[m] + bound <= best_total) break;
            const float score = pre[m];
            pre[m] = -1.0e30f;
            vehicle_hit_t hit;
            (*traces)++;
            if (w && w->trace && w->trace(w->ctx, v->com, cand[m].pos, 0.0f, &hit)) continue;   /* path_3d_available: no clear 3D line, rejected */
            float total = score + 15.0f;
            if (engaged) {
                (*traces)++;
                if (!sight_clear(cand[m].pos, tpos)) continue;                     /* no line of sight to the target from there: rejected */
                total += 15.0f;
            }
            if (total > best_total) { best_total = total; best = m; }
        }
        if (best >= 0) { dce_memcpy(out, cand[best].pos, 12); return cand[best].id; }
    }
    return -1;
}

static void fighter_discard(vehicle_t *v) {   /* actor_discard_firing_position: the position it leaves goes to the front of its discards */
    if (v->fly_pos < 0) return;
    v->fly_discard[1] = v->fly_discard[0];
    v->fly_discard[0] = (int16_t)(v->fly_pos + 1);
}

#define FIGHTER_RESELECT_ENGAGED 90                     /* ticks: the port's squad rule (ai.c squad_tick) */
#define FIGHTER_RESELECT_SEARCH 240
#define FIGHTER_LOOKAHEAD_TICKS 4                       /* DREAMCAST (CPU): the avoidance ray every 4 ticks */
#define FIGHTER_STUCK_TICKS 8                           /* blocked this many ticks in a row: unable to advance */

/* action_charge.c:773 + :195-203: a strafing charge moves to the target with accept radius MAX(1.5, the weapon's maximum range) (the pilot actv, ai_fire_range) */
static inline float fighter_accept(const dcvh_type_t *t) { return t->ai_fire_range > 1.5f ? t->ai_fire_range : 1.5f; }

static void fighter_tick(vehicles_t *vs, const vehicle_defs_t *d, int vi, const vehicle_world_t *w) {
    vehicle_t *v = &vs->v[vi];
    const dcvh_type_t *t = &d->types[v->type];
    int traces = 0;
    if (v->flags & VEH_F_HOVER) return;                 /* vehicle_hover: flag 1 skips the physics */
    if (v->fly_mode == VEH_FLY_NONE) { v->fly_mode = (v->flags & VEH_F_FLY_LIST) ? VEH_FLY_LIST : VEH_FLY_FIGHT; v->fly_charge = 0xFFFFu; v->fly_timer = 0; v->fly_pos = -1; }
    const int slot = vehicle_driver_actor(v);
    float tpos[3] = { 0.0f, 0.0f, 0.0f };
    const int think = slot < 0 ? -1 : fighter_ops->target ? fighter_ops->target(fighter_ops->user, slot, tpos) : 0;
    if (think < 0) { fly_step(v, t, NULL, 0.0f, w); return; }   /* the pilot does not think now: no input, the ship slows to a hover */
    const int engaged = think == 1;
    if (v->fly_charge < 0xFFFFu) v->fly_charge++;
    const float *goal = NULL;
    float ahead[3];
    if (v->fly_mode == VEH_FLY_LIST) {
        for (int guard = 0; guard < 16 && v->fly_mode == VEH_FLY_LIST; guard++) {   /* action_obey: atoms that do not move complete at once */
            vehicle_fly_atom_t a;
            if (!fighter_ops->atom || !fighter_ops->atom(fighter_ops->user, v->fly_list, v->fly_atom, &a) || a.kind == VEH_ATOM_END) {
                v->flags &= ~VEH_F_FLY_LIST;             /* the list is over: action none (action_obey.c:539-541), the actor fights / searches */
                v->fly_mode = VEH_FLY_FIGHT; v->fly_charge = 0xFFFFu; v->fly_timer = 0; v->fly_pos = -1;
                break;
            }
            if (a.kind == VEH_ATOM_SET_RADIUS) { v->fly_radius = a.radius; v->fly_atom++; continue; }
            if (a.kind == VEH_ATOM_DIE) {                /* `die`: the pilot dies (the level kills him), the ship keeps its velocity and falls */
                v->flags &= ~VEH_F_FLY_LIST; v->fly_mode = VEH_FLY_NONE;
                v->pilot = VEH_PILOT_LOST; v->at_rest = 0;
                for (int i = 0; i < 4; i++) if (vs->pilot_kill[i] < 0) { vs->pilot_kill[i] = (int16_t)vi; break; }
                return;
            }
            if (a.kind != VEH_ATOM_GO_TO) { v->fly_atom++; continue; }   /* the compiler refuses anything else for a pilot (P-C4); a stray atom is skipped */
            float tol = v->fly_radius;
            if (tol < VEHICLE_FIGHTER_ARRIVE) tol = VEHICLE_FIGHTER_ARRIVE;
            if (tol < t->max_fwd) tol = t->max_fwd;      /* a ship cannot stop on a dime: one tick of full speed (the P-C4 bake's rule) */
            if (fly_dist(vget(v->com), vget(a.point)) <= tol) { v->fly_atom++; continue; }
            dce_memcpy(v->fly_goal, a.point, 12);
            goal = v->fly_goal;
            break;
        }
    }
    if (v->fly_mode == VEH_FLY_FIGHT && engaged && t->ai_charge_repeat_time > 0.0f && (float)v->fly_charge > t->ai_charge_repeat_time * 30.0f &&
        fly_dist(vget(v->com), vget(tpos)) > t->ai_melee_range && fly_dist(vget(v->com), vget(tpos)) > fighter_accept(t)) {   /* actions.c:2468: at its destination already: no charge */
        traces++;
        if (sight_clear(v->com, tpos)) { v->fly_mode = VEH_FLY_STRAFE; fighter_discard(v); v->fly_pos = -1; }   /* actions.c:2362-2402: the vehicle strafing charge */
    }
    if (v->fly_mode == VEH_FLY_STRAFE) {
        const shz_vec3_t to = shz_vec3_sub(vget(tpos), vget(v->com));
        const float dist = shz_vec3_magnitude(to);
        const float facing = dist > 1.0e-4f ? shz_vec3_dot(vget(v->forward), shz_vec3_scale(to, 1.0f / dist)) : 1.0f;
        const float stop = t->ai_strafing_stop_range;
        /* actions.c:2468-2474: the charge ends at_destination first: action_charge.c:773 moves to the target prop with accept radius MAX(1.5, target_range), :195-203
         * target_range = the weapon's maximum range (the pilot actv, ai_fire_range). The stop range is only the fallback (hardware report: Banshees flew into the player) */
        const float accept = fighter_accept(t);
        if (!engaged || dist < accept || dist < stop || (dist < stop * 2.0f && facing < 0.5f) || v->fly_stuck > FIGHTER_STUCK_TICKS) {   /* actions.c:2449-2492 */
            v->fly_mode = VEH_FLY_FIGHT; v->fly_timer = 0;
        } else {
            v->fly_charge = 0;                           /* action_charge.c:746 last_vehicle_charge_time = now, every tick of the charge */
            dce_memcpy(v->fly_goal, tpos, 12);
            goal = v->fly_goal;
        }
    }
    if (v->fly_mode == VEH_FLY_FIGHT) {
        const float arrive = t->ai_destination_radius > 0.0f ? t->ai_destination_radius : 0.5f;   /* actors.c:1485 actor_destination_tolerance */
        if (v->fly_pos >= 0 && fly_dist(vget(v->com), vget(v->fly_goal)) <= arrive && v->fly_timer > 15) v->fly_timer = 15;   /* there: choose again soon */
        if (v->fly_timer) v->fly_timer--;
        if (v->fly_pos < 0 || !v->fly_timer || v->fly_stuck > FIGHTER_STUCK_TICKS) {
            if (v->fly_stuck > FIGHTER_STUCK_TICKS) fighter_discard(v);
            float pos[3];
            const int id = fighter_pick(vs, d, vi, slot, engaged, tpos, w, pos, &traces);
            if (id >= 0 && id != v->fly_pos) fighter_discard(v);
            v->fly_pos = (int16_t)id;
            if (id >= 0) dce_memcpy(v->fly_goal, pos, 12);
            v->fly_timer = (uint16_t)((engaged ? FIGHTER_RESELECT_ENGAGED : FIGHTER_RESELECT_SEARCH) + (vi & 7));
        }
        if (v->fly_pos >= 0) goal = v->fly_goal;
    }
    if (!goal) {                                         /* actor_moving.c:2214: a flying driver with nowhere to go moves 3 wu ahead along its facing */
        vput(ahead, shz_vec3_add(vget(v->com), shz_vec3_scale(vget(v->forward), VEHICLE_FIGHTER_AHEAD)));
        goal = ahead;
    }
    if (((vs->tick + (uint32_t)vi) % FIGHTER_LOOKAHEAD_TICKS) == 0 && t->ai_avoidance_distance > 0.0f && w && w->trace && v->fly_mode == VEH_FLY_FIGHT) {
        /* DREAMCAST ADAPTATION of actor_move_vector_avoidance (not ported): a ray ai_avoidance_distance ahead; blocked, the firing position is given up (the next pick needs a clear
         * 3D line). Not during a strafing charge: OpenCE's avoidance only steers, a charge ends on its distance rules or unable_to_advance (actions.c:2449-2492; action_charge.c
         * :764-782 sets that only when actor_move_to_prop fails), whose port stand-in is the stuck count above (VEHICLES B follow-up B: the ray used to end 16 of 20 runs on the floor) */
        float far[3];
        vput(far, shz_vec3_add(vget(v->com), shz_vec3_scale(vget(v->forward), t->ai_avoidance_distance)));
        vehicle_hit_t hit;
        traces++;
        if (w->trace(w->ctx, v->com, far, 0.0f, &hit) && v->fly_pos >= 0) { fighter_discard(v); v->fly_pos = -1; v->fly_timer = 0; }
    }
    fly_step(v, t, goal, 1.0f, w);
    (void)traces;
}

/* THE PLAYER FLIES THE BANSHEE (FEATURE_GAPS "Vehicles" 5; c40's platform Banshees, d20's ending ones). OpenCE: the driver's unit copies its throttle and desired facing into the vehicle (units.c
 * :5546-5596 unit_update; the port's level.c vehicle_seated_input fills vehicle_control_t for every type), vehicle_update seeks vehicle.speed to the throttle, and
 * update_alien_fighter_physics_new (units/vehicles.c :936) turns the ship toward desired_facing_vector and pushes it to forward * speed. That is the law the AI pilots already fly
 * (fly_step: speed seek, the turn at the tag's rate, the velocity lag by the tag's acceleration), with the goal along the player's look instead of a point. DEPARTURES: the first order turn
 * of fly_step (no angular inertia), the pitch a non-AI pilot adds to the facing (definition +0x364, :1004) is not applied, the hull is the point ray of fly_step (no 22 mass points);
 * strafe (throttle_j) moves nothing, as in OpenCE (a fighter reads only speed and facing). A fighter whose player left (seat_power 0 in OpenCE: no antigravity) falls like a pilotless one
 * (fall_tick through pilot = VEH_PILOT_LOST), keeping the velocity it had. An AI pilot, a baked path or a cargo link wins over the player. */
static void player_fighter_pass(vehicles_t *vs, const vehicle_defs_t *d, const vehicle_control_t ctl[VEHICLE_MAX], const vehicle_world_t *world) {
    for (int i = 0; i < VEHICLE_MAX; i++) {
        vehicle_t *v = &vs->v[i];
        if (!v->created || v->parent || vehicle_outside_bsp(v) || v->type >= d->type_count) continue;
        const dcvh_type_t *t = &d->types[v->type];
        if (t->vehicle_type != 5 || (t->type_flags & DCVH_TYPE_PHYS_OLD)) continue;                      /* the alien fighter on the new law (the Banshee), not the lifepods */
        if (v->flags & VEH_F_DEAD) {                                                                       /* depleted while he flew it (he is killed with it, then leaves): it falls */
            if ((v->flags & VEH_F_PLAYER_FLOWN) && v->pilot != VEH_PILOT_SEATED) { v->pilot = VEH_PILOT_LOST; v->at_rest = 0; }
            v->flags &= ~VEH_F_PLAYER_FLOWN;
            continue;
        }
        /* A bot in the driver seat flies the fighter (VEHICLE_CTL_FLY). */
        const int bot_flown = ctl && (ctl[i].flags & VEHICLE_CTL_FLY)
            && vehicle_driver_actor(v) >= 0;
        if ((v->driver == 0 || bot_flown) && v->pilot != VEH_PILOT_SEATED
            && v->path_state != VEH_PATH_PLAY) {
            if (v->pilot == VEH_PILOT_LOST) v->pilot = VEH_PILOT_NONE;                                     /* a Banshee that fell (its pilot died, or he left it) is flyable again: OpenCE gives an unoccupied one seat power as soon as a driver sits in it */
            v->flags |= VEH_F_PLAYER_FLOWN;
            float goal[3], throttle = 0.0f;
            const float *facing = ctl ? ctl[i].facing : NULL;
            const float f2 = facing ? shz_mag_sqr3f(facing[0], facing[1], facing[2]) : 0.0f;
            if (ctl) throttle = ctl[i].throttle_i;
            const int goal_ok = f2 > 1.0e-6f;
            if (goal_ok) { const float k = 64.0f * shz_inv_sqrtf(f2); for (int a = 0; a < 3; a++) goal[a] = v->com[a] + facing[a] * k; }
            fly_step(v, t, goal_ok ? goal : NULL, throttle, world);
        } else if (v->flags & VEH_F_PLAYER_FLOWN) {                                                        /* he got out (or died): no seat power, no antigravity */
            v->flags &= ~VEH_F_PLAYER_FLOWN;
            if (v->driver != 0 && v->pilot != VEH_PILOT_SEATED) { v->pilot = VEH_PILOT_LOST; v->at_rest = 0; }
        }
    }
}

static void fighter_pass(vehicles_t *vs, const vehicle_defs_t *d, const vehicle_world_t *world) {
    if (!fighter_ops) return;
    for (int i = 0; i < VEHICLE_MAX; i++) {
        vehicle_t *v = &vs->v[i];
        if (fighter_ai_flown(d, v) && v->path_state != VEH_PATH_PLAY) fighter_tick(vs, d, i, world);
    }
}

int vehicle_fighter_wants_fire(const vehicles_t *vs, const vehicle_defs_t *defs, int vi, float target[3], float *aim_dot) {
    if (vi < 0 || vi >= VEHICLE_MAX || !fighter_ops || !fighter_ops->target) return 0;
    const vehicle_t *v = &vs->v[vi];
    if (!fighter_ai_flown(defs, v) || v->fly_mode == VEH_FLY_NONE || v->path_state == VEH_PATH_PLAY) return 0;
    const int slot = vehicle_driver_actor(v);
    float tpos[3];
    if (slot < 0 || fighter_ops->target(fighter_ops->user, slot, tpos) != 1) return 0;
    const dcvh_type_t *t = &defs->types[v->type];
    const shz_vec3_t to = shz_vec3_sub(vget(tpos), vget(v->com));
    const float dist = shz_vec3_magnitude(to);
    if (target) dce_memcpy(target, tpos, 12);   /* also out of range: a burst under way keeps shooting at it (actor_combat.c:1976-1979) */
    if (t->ai_fire_range > 0.0f && dist > t->ai_fire_range) return 0;
    if (aim_dot) *aim_dot = dist > 1.0e-4f ? shz_vec3_dot(vget(v->forward), shz_vec3_scale(to, 1.0f / dist)) : 1.0f;
    return 1;
}
