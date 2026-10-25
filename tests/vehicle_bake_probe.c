/* Offline bake harness for the scripted GROUND vehicles of the cutscenes (tools/assets/cinematic_vehicles.py).
 *
 * A recording on a Warthog or a Scorpion is a stream of unit controls, not a path (OpenCE cutscene/recorded_animations.c recorded_animations_update ->
 * unit_control, units.c :11799); the vehicle's own physics makes the pose.  The runtime already owns that physics for the Warthog (src/vehicle.c, vehicles spec
 * D7): this file links THE REAL vehicle.c and collision.c as a host DLL (ctypes) and runs it offline, one tick per recorded control, so the cutscene path is
 * what the in-game solver would do.  Built by cinematic_vehicles.GroundProbe, never part of the Dreamcast image.
 *
 *   vb_open(dcvh, size, dcc)          0 ok: a DCVH v1 blob (the caller's, copied 4-byte aligned) and the collision BSP (DCCB) of the shot's BSP
 *   vb_start(type, pos, fwd, up, thr) the state after object_create + vehicle_load_magic + object_teleport (hs_object_orient): the centre of mass at `pos`
 *                                     (object.position is the COM, objects.c object_set_position), velocities and speeds zero, awake (object_reset clears
 *                                     the at-rest bit).  `driven` = 1: a driver is seated or a recording thread is running (seat_power target 1, units.c :6065)
 *   vb_tick(ctl, out)                 one 30 Hz vehicle_update under the control ctl[8] = throttle i, j, facing xyz, flags (the recording's own bit layout:
 *                                     bit 0 crouch, bit 1 jump); out[24] = com xyz, forward xyz, up xyz, velocity xyz, angular xyz, speed, turn, ground points, traces
 *   vb_floor(x, y, z, reach, out)     the height of the first surface straight below (x, y, z) within reach, for the end-pose checks
 *
 * The Scorpion (human tank): since 9c P5b the runtime simulates it too (vehicle.c vehicle_tick has the same turn rule); this probe keeps its own copy of the tank's
 * vehicle_update rules (turn is a speed seek, :2611; treads left = speed - turn, right = speed + turn, :1877; make_drive in vehicle.c).
 * Host only. */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../src/vehicle.c"
#include "collision.h"

#ifdef _WIN32
#define EXPORT __declspec(dllexport)
#else
#define EXPORT
#endif

static vehicle_defs_t defs;
static vehicle_t car;
static void *blob;
static int loaded;

static int trace_cb(void *ctx, const float a[3], const float b[3], float radius, vehicle_hit_t *out) {
    (void)ctx;
    coll_trace_t t;
    t.fraction = 1.0f; t.normal[0] = t.normal[1] = 0.0f; t.normal[2] = 1.0f; t.material = COLL_MATERIAL_NONE;
    int hit = coll_trace(a, b, radius, &t);
    out->fraction = t.fraction;
    memcpy(out->normal, t.normal, 12);
    out->material = t.material;
    return hit;
}

EXPORT int vb_open(const void *dcvh, int size, const char *dcc) {
    free(blob);
    blob = malloc((size_t)size + 8);
    if (!blob) return -1;
    memcpy(blob, dcvh, (size_t)size);
    if (((uintptr_t)blob & 3u) != 0) return -2;
    int rc = vehicles_load(&defs, blob, (size_t)size);
    if (rc != VEHICLE_LOAD_OK) return 100 - rc;
    coll_free();
    if (coll_load(dcc) != 0) return -3;
    loaded = 1;
    return 0;
}

EXPORT int vb_start(int type, const float pos[3], const float fwd[3], const float up[3], int driven) {
    if (!loaded || type < 0 || type >= defs.type_count) return -1;
    memset(&car, 0, sizeof(car));
    memcpy(car.com, pos, 12); memcpy(car.forward, fwd, 12); memcpy(car.up, up, 12);
    car.type = (uint16_t)type;
    car.created = 1; car.enterable = 1; car.gunner = -1; car.parent_seat = -1;
    car.driver = driven ? 0 : -1;
    car.at_rest = 0; car.stop_time = 0;
    return 0;
}

/* vehicle_update of a human tank (units/vehicles.c :2449): vehicle_tick (vehicle.c) with the tank's turn rule. */
static void tank_tick(const vehicle_defs_t *d, vehicle_t *v, const vehicle_control_t *ctl, sim_t *sim) {
    const dcvh_type_t *t = &d->types[v->type];
    v->throttle_i = ctl->throttle_i; v->throttle_j = ctl->throttle_j;
    memcpy(v->facing, ctl->facing, 12);
    if (ctl->flags & VEHICLE_CTL_CROUCH) v->flags |= VEH_F_CROUCH; else v->flags &= ~VEH_F_CROUCH;
    {
        float target = v->driver >= 0 ? 1.0f : 0.0f;
        float up_rate = t->powered_seat_up > 0.0f ? 1.0f / (t->powered_seat_up * 30.0f) : 1.0f;
        float down_rate = t->powered_seat_down > 0.0f ? 1.0f / (t->powered_seat_down * 30.0f) : 1.0f;
        float *sp = &v->seat_power[0];
        if (*sp < target) { *sp += up_rate; if (*sp > target) *sp = target; }
        else if (*sp > target) { *sp -= down_rate; if (*sp < target) *sp = target; }
    }
    int opposes = (v->throttle_i > 0.0f && v->speed < 0.0f) || (v->throttle_i < 0.0f && v->speed > 0.0f);
    int brake = (ctl->flags & VEHICLE_CTL_JUMP) || ((t->vehicle_flags & (1u << 4)) && opposes);
    if (brake) v->flags |= VEH_F_BRAKE; else v->flags &= ~VEH_F_BRAKE;
    {
        shz_vec3_t left = shz_vec3_cross(vget(v->up), vget(v->forward)), want = vget(v->facing);
        v->steering_angle = shz_atan2f(shz_vec3_dot(left, want), shz_vec3_dot(want, vget(v->forward)));
    }
    {
        const float speed_params[4] = { t->max_fwd, t->max_rev, t->accel, t->decel };
        const float slide_params[4] = { t->slide_max_left, t->slide_max_right, t->slide_accel, t->slide_decel };
        if (v->flags & VEH_F_BRAKE) speed_seek(&v->speed, speed_params, 0.0f, 1.0f);
        else {
            speed_seek(&v->speed, speed_params, v->throttle_i, 1.0f);
            speed_seek(&v->slide, slide_params, v->throttle_j, 1.0f);
        }
        /* vehicle_type == 0: the turn is a speed (physics_variable_speed_update_seek with the SPEED parameters): 0 when the tank stands, else
         * PIN(steering_angle * 2/pi, -1, 1) * maximum forward speed, with delta 2 (vehicles.c :2604-:2615) */
        if (v->speed == 0.0f) speed_seek(&v->turn, speed_params, 0.0f, 1.0f);
        else {
            float s = v->steering_angle * 0.63661975f;
            if (s < -1.0f) s = -1.0f; else if (s > 1.0f) s = 1.0f;
            speed_seek(&v->turn, speed_params, s * t->max_fwd, 2.0f);
        }
    }
    if (((t->vehicle_flags & 1u) && v->speed != 0.0f) || ((t->vehicle_flags & 2u) && v->turn != 0.0f) ||
        ((t->vehicle_flags & 4u) && v->seat_power[0] != 0.0f) || ((t->vehicle_flags & 8u) && v->seat_power[1] != 0.0f) ||
        ((t->vehicle_flags & 32u) && v->slide != 0.0f))
        v->at_rest = 0;
    if (!v->at_rest) {
        physics_step(d, v, t, sim);
        if (v->at_rest) v->stop_time = VEHICLE_STOP_TIME;
    } else if (v->stop_time > 0) {
        slowly_stop(v);
        suspension_update(d, v, t, NULL);
    }
}

EXPORT int vb_tick(const float ctl[8], float out[24]) {
    if (!loaded) return -1;
    vehicle_control_t c;
    c.throttle_i = ctl[0]; c.throttle_j = ctl[1];
    memcpy(c.facing, ctl + 2, 12);
    uint32_t bits = (uint32_t)ctl[5];
    c.flags = ((bits & 1u) ? VEHICLE_CTL_CROUCH : 0u) | ((bits & 2u) ? VEHICLE_CTL_JUMP : 0u);
    const dcvh_type_t *t = &defs.types[car.type];
    vehicle_world_t world = { trace_cb, NULL };
    sim_t sim = { &world, 0 };
    if (t->vehicle_type == 0) tank_tick(&defs, &car, &c, &sim);
    else vehicle_tick(&defs, &car, &c, &sim, 1);
    memcpy(out, car.com, 12); memcpy(out + 3, car.forward, 12); memcpy(out + 6, car.up, 12);
    memcpy(out + 9, car.vel, 12); memcpy(out + 12, car.ang, 12);
    out[15] = car.speed; out[16] = car.turn; out[17] = (float)car.ground_points; out[18] = (float)sim.traces;
    out[19] = car.at_rest; out[20] = car.seat_power[0]; out[21] = car.steering_angle; out[22] = out[23] = 0.0f;
    return 0;
}

EXPORT int vb_floor(float x, float y, float z, float reach, float out[4]) {
    float a[3] = { x, y, z }, b[3] = { x, y, z - reach };
    coll_trace_t t;
    t.fraction = 1.0f; t.normal[0] = t.normal[1] = 0.0f; t.normal[2] = 1.0f;
    out[0] = z - reach; out[1] = 0.0f; out[2] = 0.0f; out[3] = 1.0f;
    if (!coll_trace(a, b, 0.0f, &t) || t.fraction >= 1.0f) return 0;
    out[0] = a[2] + (b[2] - a[2]) * t.fraction;
    memcpy(out + 1, t.normal, 12);
    return 1;
}

/* 1 when the point is inside the playable space (a BSP leaf, not solid) */
EXPORT int vb_inside(float x, float y, float z) {
    const float p[3] = { x, y, z };
    return coll_point_leaf(p) >= 0;
}
