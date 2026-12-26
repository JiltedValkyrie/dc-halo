/* The AI ground driver of a vehicle (VEHICLES P4). See vehicle_ai.h for the OpenCE sources.
 *
 * Math: SH4ZAM (shz_vec3_*, shz_vec2_*, shz_sqrtf, shz_acosf, the quaternion pair for the steering clamp's rotate_vector_about_axis). Hand written:
 * the scalar rules of actor_move_calculate_movement and actor_get_stopping_distances (no SH4ZAM equivalent).
 *
 * Dreamcast adaptations (each also at its code):
 *   - no vehicle pathfinding (the port has no pathfinding surfaces for vehicles, actors.c :1449-1459): the desired movement vector is the straight
 *     line to the destination, as the fighter pilot's (vehicle.c fighter_tick), and a firing position is "reachable" when one ray from the centre of
 *     mass to 0.6 wu above it is clear (OpenCE: find_path_distance to it);
 *   - the begin moving wall test (actor_moving.c :2598-2636, a structure_test_line2d on the pathfinding surface) is not made: no surface to test;
 *   - the driver memory (firing position, discards, oversteer) is not checkpointed (vehicle_ai_reset).
 * HYPOTHESES (each also at its code): the actr begin moving angle (VAI_BEGIN_MOVE_COSINE, as gameplay.c); a driver that knows a combat target faces it
 * (actor_look_affect_movement :1960-1985 moving_forced_by_aiming needs the look's primary priority >= facing on the target; the port has no look orders). */
#include "vehicle_ai.h"

#include <string.h>
#include <sh4zam/shz_sh4zam.h>
#include "dce_mem.h"

static inline shz_vec3_t aget(const float *a) { return shz_vec3_init(a[0], a[1], a[2]); }
static inline void aput(float *o, shz_vec3_t v) { o[0] = v.x; o[1] = v.y; o[2] = v.z; }

/* real_math.h normalize3d of a flat vector: unchanged and 0 below _real_epsilon */
static float flat_normalize(shz_vec3_t *v) {
    v->z = 0.0f;
    const float m = shz_vec3_magnitude(*v);
    if (m < 0.0001f) return 0.0f;
    *v = shz_vec3_scale(*v, 1.0f / m);
    return m;
}

int vehicle_ai_driver_kind(const dcvh_type_t *t) {
    const uint32_t f = t->vehicle_flags;
    if (!(f & VAI_FLAG_DRIVER_ENABLE)) return VAI_DRIVER_UNKNOWN;                 /* actors.c :1601-1603 */
    if (f & VAI_FLAG_DRIVER_FLYING) return VAI_DRIVER_DIRECTIONAL_FLYING;        /* :1605-1610 */
    if (f & VAI_FLAG_DRIVER_NONDIRECTIONAL)                                      /* :1611-1619 */
        return (f & VAI_FLAG_DRIVER_HOVERING) ? VAI_DRIVER_HOVERING_GROUND : VAI_DRIVER_NONDIRECTIONAL_GROUND;
    return VAI_DRIVER_UNKNOWN;                                                    /* bit 11 alone (the Warthog, 3281): no AI driving */
}

static vehicle_ai_kind_hook_t kind_hook;
static void *kind_hook_user;
void vehicle_ai_set_kind_hook(vehicle_ai_kind_hook_t hook, void *user) { kind_hook = hook; kind_hook_user = user; }
static vehicle_ai_goal_clamp_t goal_clamp;
static void *goal_clamp_user;
void vehicle_ai_set_goal_clamp(vehicle_ai_goal_clamp_t hook, void *user) { goal_clamp = hook; goal_clamp_user = user; }
vehicle_ai_kind_hook_t vehicle_ai_kind_hook(void) { return kind_hook; }

/* Halo: DCE DEPARTURE (FIREFIGHT / OUTPOST only): H2 retail 0x001E3B60 gives mover kind 5 to the ground driver of a human tank, jeep or boat that cannot
 * sidestep (the vehi type 0 / 1 / 2 with the AI driver bit). The port takes the jeep and the simulated tank whose OpenCE kind is unknown (the CE Warthog has
 * bit 11 and no 12 / 13; the bit is not required, a Firefight bot drives any such vehicle). */
int vehicle_ai_dce_kind_hook(void *user, const vehicle_t *v, int opence_kind) {
    const vehicle_defs_t *defs = (const vehicle_defs_t *)user;
    if (opence_kind != VAI_DRIVER_UNKNOWN || !defs || !v || v->type >= defs->type_count) return opence_kind;
    const dcvh_type_t *t = &defs->types[v->type];
    if ((t->vehicle_type == DCVH_VEHICLE_HUMAN_JEEP || t->vehicle_type == DCVH_VEHICLE_HUMAN_TANK) && vehicle_type_simulated(t)) return VAI_DRIVER_DCE_DIRECTIONAL_GROUND;
    return opence_kind;
}

int vehicle_ai_kind_of(const vehicle_defs_t *defs, const vehicle_t *v) {
    if (!v->created || vehicle_outside_bsp(v) || v->type >= defs->type_count) return VAI_DRIVER_NONE;
    const int kind = vehicle_ai_driver_kind(&defs->types[v->type]);
    return kind_hook ? kind_hook(kind_hook_user, v, kind) : kind;
}

void vehicle_ai_tag_of(const vehicle_defs_t *defs, unsigned type, vehicle_ai_tag_t *out) {
    dce_memset(out, 0, sizeof(*out));
    if (type >= defs->type_count) return;
    const dcvh_type_t *t = &defs->types[type];
    out->destination_radius = t->ai_destination_radius;
    out->max_fwd = t->max_fwd; out->accel = t->accel;
    if (defs->drivers) {                                                          /* v3; a v2 file has none: every number 0 (OpenCE's "unset") */
        const dcvh_driver_t *d = &defs->drivers[type];
        out->sideslip = d->sideslip; out->steering_max = d->steering_max; out->throttle_max = d->throttle_max;
        out->oversteer_lo = d->oversteer_lo; out->oversteer_hi = d->oversteer_hi;
    }
}

/* actor_move_calculate_free :2931-3014, the 2D branch: the movement direction in the facing frame (forward, left), normalized */
static void calculate_free(shz_vec3_t movement, shz_vec3_t facing, float throttle[2]) {
    const shz_vec2_t m = shz_vec2_init(movement.x, movement.y), f = shz_vec2_init(facing.x, facing.y), perpendicular = shz_vec2_init(-facing.y, facing.x);
    shz_vec3_t t = shz_vec3_init(shz_vec2_dot(m, f), shz_vec2_dot(m, perpendicular), 0.0f);
    flat_normalize(&t);
    throttle[0] = t.x; throttle[1] = t.y;
}

/* actor_get_stopping_distances :1110-1190 for a hovering / nondirectional ground driver */
static void stopping_distances(const vehicle_ai_tag_t *tag, float current_speed, float *current_stop, float *maximum_stop) {
    float reference = tag->max_fwd;
    const float deceleration = tag->accel, stopping = tag->accel;
    if (!(deceleration > 0.0f)) { *current_stop = 0.0f; *maximum_stop = 0.0f; return; }   /* a tag without acceleration: no stopping rule (OpenCE divides by it) */
    *current_stop = current_speed * current_speed / (stopping * 2.0f);
    if (current_speed > reference) reference = current_speed;
    *maximum_stop = (reference * reference - current_speed * current_speed) / (deceleration * 2.0f) + reference * reference / (stopping * 2.0f);
}

void vehicle_ai_move(int kind, const vehicle_ai_tag_t *tag, const vehicle_ai_in_t *in, vehicle_ai_state_t *st, vehicle_ai_out_t *out) {
    dce_memset(out, 0, sizeof(*out));
    shz_vec3_t input_facing = aget(in->facing);
    if (flat_normalize(&input_facing) == 0.0f) input_facing = shz_vec3_init(1.0f, 0.0f, 0.0f);   /* actors.c :1838-1848: global forward */
    aput(out->facing, input_facing);                    /* actor_clear_output :1426 / actor_move_update :3037: the facing stays, no throttle */
    shz_vec3_t movement = in->has_destination ? shz_vec3_sub(aget(in->destination), aget(in->position)) : shz_vec3_fill(0.0f);
    int moving = in->has_destination, free_movement = 0;
    float free_distance2 = 0.0f;
    const float steering_max = tag->steering_max;
    float maximum_throttle = tag->throttle_max > 0.0f ? tag->throttle_max : 1.0f;   /* :3192-3196 */
    const float oversteer_lo = tag->oversteer_lo, oversteer_hi = tag->oversteer_hi;
    switch (kind) {                                     /* :3203-3248 */
    case VAI_DRIVER_HOVERING_GROUND:
        if (in->airborne_ticks > 0) { out->allow_jump = 1; moving = 0; break; }
        if (in->hover < 0.7f) {
            out->allow_jump = 1;
            if (in->up_k < 0.8f) {                      /* tipped over: drive along the up vector's ground direction, 3 wu */
                shz_vec3_t up = aget(in->up);
                if (flat_normalize(&up) > 0.0f) { moving = 1; movement = shz_vec3_scale(up, 3.0f); } else moving = 0;
                break;
            }
        }
        /* fall through */
    case VAI_DRIVER_NONDIRECTIONAL_GROUND:
        free_movement = 1;
        free_distance2 = tag->sideslip * tag->sideslip;
        break;
    default:                                            /* unknown (a passenger), the flying driver (vehicle.c), any departure kind nobody implemented: no movement */
        moving = 0;
        break;
    }
    if (!moving) {
        if (in->has_aim && (kind == VAI_DRIVER_NONDIRECTIONAL_GROUND || kind == VAI_DRIVER_HOVERING_GROUND)) {
            shz_vec3_t aim = aget(in->aim);             /* HYPOTHESIS: free facing turns to the target (actor_looking.c :1556-1572 turn and aim) */
            if (flat_normalize(&aim) > 0.0f) aput(out->facing, aim);
        }
        return;
    }
    out->moving = 1;

    /* actor_move_calculate_movement :2387 (no override facing) */
    float minimum_facing_dot = VAI_BEGIN_MOVE_COSINE;
    float distance2 = shz_vec3_magnitude_sqr(movement);
    if (distance2 > 0.8f * 0.8f) minimum_facing_dot = in->begin_move_cosine > 0.0f ? in->begin_move_cosine : VAI_BEGIN_MOVE_COSINE;   /* :2480-2482 */
    shz_vec3_t facing_vector;
    float free_throttle[2] = { 0.0f, 0.0f };
    int free_facing = 0;
    if (free_movement && distance2 < free_distance2) {  /* :2484-2533 sidestep within ai_sideslip_distance */
        shz_vec3_t movement_vector = movement;
        int face_actor_facing = 0;
        if (in->has_aim) { facing_vector = aget(in->aim); face_actor_facing = 1; }   /* :2494-2496 a driver forced by aiming keeps its own frame */
        else facing_vector = input_facing;
        if (flat_normalize(&facing_vector) == 0.0f) facing_vector = input_facing;
        if (flat_normalize(&movement_vector) == 0.0f) movement_vector = facing_vector;
        calculate_free(movement_vector, face_actor_facing ? input_facing : facing_vector, free_throttle);
        free_facing = 1;
        out->free_movement = 1;
    } else {                                            /* :2545-2552 forward */
        facing_vector = movement;
        if (flat_normalize(&facing_vector) == 0.0f) facing_vector = input_facing;
    }
    const float facing_dot = shz_vec3_dot(facing_vector, input_facing);
    const int facing_allows_movement = facing_dot > minimum_facing_dot;   /* :2641 (the wall test of :2598-2636 is not made: Dreamcast, no pathfinding surface) */

    float tolerance = tag->destination_radius > 0.2f ? tag->destination_radius : 0.2f;   /* actors.c :1473-1500 actor_destination_tolerance: max(ai_destination_radius, 0.2) */
    out->complete = distance2 < tolerance * tolerance;   /* :2644-2648 */

    float current_stop, maximum_stop;                    /* :2650-2675 */
    stopping_distances(tag, in->forward_speed, &current_stop, &maximum_stop);
    if (!in->keep_moving && distance2 < current_stop * current_stop) {
        const float distance = shz_sqrtf(distance2);
        if (distance > maximum_stop + 0.05f && current_stop > maximum_stop) {
            const float limit = (distance - maximum_stop) / (current_stop - maximum_stop);
            if (limit < maximum_throttle) maximum_throttle = limit;
        } else maximum_throttle = 0.0f;
    }

    if (facing_allows_movement) {                        /* :2677-2717 */
        if (free_facing) { out->throttle[0] = free_throttle[0] * maximum_throttle; out->throttle[1] = free_throttle[1] * maximum_throttle; }
        else { out->throttle[0] = maximum_throttle; out->throttle[1] = 0.0f; }
    } else {
        out->face_exactly = 1;
        out->thwarted = 1;
    }

    if (steering_max > 0.0f || oversteer_hi > 0.0f) {   /* :2725-2826 the steering clamp and the oversteer hold (rotation_emergency_amount 0 on the ground) */
        float angle = facing_dot >= 1.0f ? 0.0f : facing_dot <= -1.0f ? SHZ_F_PI : shz_acosf(facing_dot);
        float steering = angle;
        if (steering_max > 0.0f) {
            float minimum = 0.0f;                        /* steering_max x rotation_emergency_amount (0), then MIN(angle x 3, it) */
            if (angle * 3.0f < minimum) minimum = angle * 3.0f;
            steering = shz_clampf(steering, minimum, steering_max);
        }
        if (steering > st->oversteer) {
            if (out->face_exactly && steering > oversteer_lo) st->oversteer = steering < oversteer_hi ? steering : oversteer_hi;
        } else if (st->oversteer > 0.0f) {
            if (steering < oversteer_lo) st->oversteer = 0.0f;
            else steering = st->oversteer;
        }
        const float adjustment = steering - angle;
        if (shz_fabsf(adjustment) > 0.0001f) {
            shz_vec3_t axis = shz_vec3_cross(input_facing, facing_vector);
            const float an = shz_vec3_magnitude(axis);
            if (an >= 0.0001f) {
                axis = shz_vec3_scale(axis, 1.0f / an);
                facing_vector = shz_quat_transform_vec3(shz_quat_from_axis_angle(axis, adjustment), facing_vector);
            }
        }
    }
    aput(out->facing, facing_vector);
    if (out->complete) out->moving = 0;                 /* actor_move_update :3397-3398 */
}

/* ---------------------------------------------------------------------------------------------------------------------------------------------
 * Halo: DCE DEPARTURE (FIREFIGHT / OUTPOST only): the directional ground driver. OpenCE has none (the campaign Warthog's AI driver is `unknown`, actors.c
 * :1588-1636, and stays so: only vehicle_ai_dce_kind_hook makes this kind, and only FIREFIGHT installs it). The algorithm is Halo 2's, recovered from the
 * retail default.xbe with the halo2-decompiled tooling (unnamed; 0x00298C30 is byte-matched since the decomp's batch r478, the others are status todo drafts; the offsets and float constants of
 * 0x0029A190 and 0x001F9E70 were checked against the retail code):
 *   H2 retail 0x0029A190, the jeep / tank driver (mover kind 5 of 0x001E3B60): keep the current maneuver while dot(end heading, forward) <= 0, or <= 0.93
 *     and the arc did not overshoot; else replan. The remaining arc shrinks by the heading change each tick. steer = (left ? arc : -arc) x oversteer,
 *     full lock on a reverse arc that ends flipped, clamped to the maximum steering angle; the desired facing is the forward rotated by steer. The
 *     throttle is -1 on a reverse arc, else 0x001F9E70's scale; then the speed loop t += (t - v / V) x E (E 4.02 by default), which brakes when too fast,
 *     the rise limit, the throttle maximum, [-1, 1].
 *   H2 retail 0x00298D90, the candidates: two turning circles (centres pos +- left x R); a goal inside the inner radius gives the two quarter turns;
 *     else each of the two tangent points gives a forward arc th and a reverse arc th - 2 pi; `flipped`: the travel at the end points away from the goal.
 *   H2 retail 0x00298C30, the score: 10; reverse or flipped while rolling forward / (v / Vmax x 0.5 + 1); reverse or flipped / (R x (R / d) / 30 + 1);
 *     flipped x 0.8; / (0.2 |arc| + 1). The held candidate x 1.25 (0x0029A190). A blocked candidate is cut and scored down (0x00299460); the one picked
 *     a second time is accepted.
 *   H2 retail 0x001F9E70, the throttle scale: min(facing, approach) x (dot(forward, velocity direction) + 2) / 3, facing = dmin + (1 - dmin) x
 *     max(0, cos steer), approach = gmin + (1 - gmin) x remaining / D inside the deceleration distance D, off while keep_moving (vehicle_fight sets
 *     actor +0x4AE). Its corner terms (the next path segment) and the convoy term have nothing to read here (no path).
 *   H2 retail 0x001F9760 / 0x001E3920 (the arrival radius; the same source file as 0x001E3B60): arrival within the destination radius (port: max(ai destination radius, 0.2) as P4); 0x001F38C0: stuck when
 *     the vehicle stays within 0.03 wu for 2 s.
 * Dreamcast adaptations: no pathfinding sectors, so 0x00299460's arc trace through them is one world ray along the first 45 degrees of the chosen arc (or
 *   8 wu of a straight leg), at most one ray a tick, a held maneuver re-tested every VAI_DIR_TRACE_TICKS; a blocked one is scored x 0.25. H2's
 *   jeep driver has no recovery of its own (the behaviours read its stuck flag and path retries, which the port has not); the port adds a reverse-and-turn
 *   recovery: VAI_DIR_RECOVER_TICKS of full throttle the other way at full lock, the nose swinging toward the goal, then a replan. A reverse arc's score is
 *   also divided by (1 + d / 4R) (H2's only distance term shrinks with distance, so a far goal behind would be reached in reverse): the hog reverses when
 *   the goal is behind and close. The solver's throttle is a target speed (vehicle.c speed_seek), so the fraction is scaled by max_fwd / max_rev. The
 *   character tag numbers H2 reads (turning radius, steering, throttle scales) are VAI_DIR_* hypotheses (vehicle_ai.h). */

static float wrap_pi(float a) {
    while (a > SHZ_F_PI) a -= 2.0f * SHZ_F_PI;
    while (a < -SHZ_F_PI) a += 2.0f * SHZ_F_PI;
    return a;
}
/* A goal on the heading line behind: the tangent point is the vehicle itself, so the arc is 0
 * or a whole turn and float rounding picks one. A zero forward arc would drive away from the
 * goal; it becomes the whole turn forward, and its reverse arc a straight reverse. */
#define VAI_DIR_BEHIND_ARC 0.002f
static float wrap_2pi(float a) {
    while (a >= 2.0f * SHZ_F_PI) a -= 2.0f * SHZ_F_PI;
    while (a < 0.0f) a += 2.0f * SHZ_F_PI;
    return a > 2.0f * SHZ_F_PI - 0.001f ? 0.0f : a;
}

typedef struct { float arc, score, end_heading[2], probe[2]; int8_t left, flipped, id, pad; } dir_cand_t;

/* H2 retail 0x00298C30, byte-matched in the decomp (batch r478) (+ the port's reverse distance term, see above) */
static float dir_score(float arc, int flipped, float forward_speed, float max_fwd, float R, float d) {
    float s = 10.0f;
    const int back = arc < 0.0f || flipped;
    if (back && forward_speed > 0.0f && max_fwd > 0.0f) s /= forward_speed / max_fwd * 0.5f + 1.0f;
    if (back) s /= R * (R / (d > 0.01f ? d : 0.01f)) / 30.0f + 1.0f;
    if (arc < 0.0f) s /= 1.0f + d / (4.0f * R);
    if (flipped) s *= 0.8f;
    return s / (0.2f * shz_fabsf(arc) + 1.0f);
}

/* H2 retail 0x00298D90 for one circle. side +1 left (centre pos + L R, the heading turns + going forward), -1 right. */
static int dir_circle(shz_vec2_t p, shz_vec2_t F, shz_vec2_t P, float R, int side, float forward_speed, float max_fwd, dir_cand_t *c) {
    const shz_vec2_t L = shz_vec2_init(-F.y, F.x);
    const shz_vec2_t C = shz_vec2_add(p, shz_vec2_scale(L, R * (float)side));
    const shz_vec2_t rel = shz_vec2_sub(P, C), from = shz_vec2_sub(p, C);
    const float d = shz_vec2_magnitude(rel), phi0 = shz_vec2_angle(from), dist_goal = shz_vec2_magnitude(shz_vec2_sub(P, p));   /* zero-safe: shz_sqrtf inside (tests/test_zero_vector.py) */
    const int base = side > 0 ? 0 : 4;
    int n = 0;
    if (d < R) {                                         /* inside the inner turning radius (HYPOTHESIS: H2 +0x24 = R): the quarter turns, score 1 */
        for (int k = 0; k < 2; k++) {
            dir_cand_t *o = &c[n++];
            o->arc = k ? -0.5f * SHZ_F_PI : 0.5f * SHZ_F_PI;
            const shz_vec2_t h = shz_vec2_rotate(F, (float)side * o->arc);
            o->end_heading[0] = h.x; o->end_heading[1] = h.y;
            o->left = side > 0; o->flipped = 0; o->id = (int8_t)(base + k); o->score = 1.0f;
            const shz_vec2_t q = shz_vec2_add(C, shz_vec2_scale(shz_vec2_from_angle(phi0 + (float)side * (k ? -1.0f : 1.0f) * 0.25f * SHZ_F_PI), R));
            o->probe[0] = q.x; o->probe[1] = q.y;
        }
        return n;
    }
    const float beta = shz_vec2_angle(rel), a = shz_acosf(shz_clampf(R / d, -1.0f, 1.0f));
    for (int t = 0; t < 2; t++) {
        const float phi = beta + (t ? -a : a);
        float th = wrap_2pi(side > 0 ? phi - phi0 : phi0 - phi);
        const shz_vec2_t q = shz_vec2_add(C, shz_vec2_scale(shz_vec2_from_angle(phi), R));
        if (th < VAI_DIR_BEHIND_ARC && shz_vec2_dot(F, shz_vec2_sub(P, q)) < 0.0f)
            th = 2.0f * SHZ_F_PI - VAI_DIR_BEHIND_ARC;   /* see VAI_DIR_BEHIND_ARC */
        const shz_vec2_t h = shz_vec2_rotate(F, (float)side * th);
        const float ahead = shz_vec2_dot(h, shz_vec2_sub(P, q));
        for (int r = 0; r < 2; r++) {
            dir_cand_t *o = &c[n++];
            o->arc = r ? th - 2.0f * SHZ_F_PI : th;
            o->flipped = (int8_t)(r ? ahead > 0.0f : ahead < 0.0f);   /* the travel is -heading on a reverse arc */
            o->end_heading[0] = h.x; o->end_heading[1] = h.y;
            o->left = side > 0; o->id = (int8_t)(base + t * 2 + r);
            o->score = dir_score(o->arc, o->flipped, forward_speed, max_fwd, R, dist_goal);
            /* the probe of the port's one ray: 45 degrees along the arc, or 8 wu of a straight leg */
            const float step = shz_fabsf(o->arc) < 0.05f ? 0.0f : (shz_fabsf(o->arc) < 0.25f * SHZ_F_PI ? shz_fabsf(o->arc) : 0.25f * SHZ_F_PI);
            shz_vec2_t pr;
            if (step == 0.0f) {
                const float len = dist_goal < 8.0f ? dist_goal : 8.0f;
                pr = shz_vec2_add(p, shz_vec2_scale(F, r ? -len : len));
            } else pr = shz_vec2_add(C, shz_vec2_scale(shz_vec2_from_angle(phi0 + (float)side * (o->arc > 0.0f ? step : -step)), R));
            o->probe[0] = pr.x; o->probe[1] = pr.y;
        }
    }
    return n;
}

static void dir_output(float steer, float t, const vehicle_ai_tag_t *tag, float max_rev, shz_vec2_t F, vehicle_ai_out_t *out) {
    const shz_vec2_t f = shz_vec2_rotate(F, steer);
    out->facing[0] = f.x; out->facing[1] = f.y; out->facing[2] = 0.0f;
    out->throttle[0] = t >= 0.0f ? t * tag->max_fwd : t * shz_fabsf(max_rev);
    out->throttle[1] = 0.0f;
}

void vehicle_ai_move_directional(const vehicle_ai_tag_t *tag, float max_rev, const vehicle_ai_in_t *in, vehicle_ai_dir_state_t *st,
                                 const vehicle_world_t *world, vehicle_ai_out_t *out, int *traces) {
    dce_memset(out, 0, sizeof(*out));
    shz_vec3_t f3 = aget(in->facing);
    if (flat_normalize(&f3) == 0.0f) f3 = shz_vec3_init(1.0f, 0.0f, 0.0f);
    const shz_vec2_t F = shz_vec2_init(f3.x, f3.y), p = shz_vec2_init(in->position[0], in->position[1]);
    const float heading = shz_vec2_angle(F), R = VAI_DIR_TURNING_RADIUS, maxs = VAI_DIR_MAX_STEER;
    out->facing[0] = F.x; out->facing[1] = F.y;
    if (!in->has_destination) {                          /* 0x0029A190: not moving: throttle 0, no maneuver */
        st->has = 0; st->cand = -1; st->last_throttle = 0.0f; st->stuck_ticks = 0; st->recover_ticks = 0; st->last_heading = heading;
        return;
    }
    const shz_vec2_t P = shz_vec2_init(in->destination[0], in->destination[1]), G = shz_vec2_sub(P, p);
    const float d = shz_vec2_magnitude(G);
    const float tolerance = tag->destination_radius > 0.2f ? tag->destination_radius : 0.2f;
    if (d < tolerance) {                                 /* 0x001F9760: the last point reached, the path is done */
        out->complete = 1;
        st->has = 0; st->cand = -1; st->last_throttle = 0.0f; st->stuck_ticks = 0; st->recover_ticks = 0; st->last_heading = heading;
        return;
    }
    out->moving = 1;
    const float side_goal = shz_vec2_cross(F, G) >= 0.0f ? 1.0f : -1.0f;

    /* the stuck window (0x001F38C0) and the port's recovery */
    if (st->recover_ticks) {
        st->recover_ticks--;
        const float t = (float)st->recover_dir;
        dir_output(t < 0.0f ? -side_goal * maxs : side_goal * maxs, t, tag, max_rev, F, out);
        st->last_throttle = t; st->last_heading = heading; st->stuck_at[0] = p.x; st->stuck_at[1] = p.y;
        out->thwarted = 1;
        return;
    }
    if (shz_fabsf(st->last_throttle) > 0.2f) {
        if (shz_vec2_distance_sqr(shz_vec2_init(p.x, p.y), shz_vec2_init(st->stuck_at[0], st->stuck_at[1])) > VAI_DIR_STUCK_WU * VAI_DIR_STUCK_WU) { st->stuck_at[0] = p.x; st->stuck_at[1] = p.y; st->stuck_ticks = 0; }
        else if (++st->stuck_ticks >= VAI_DIR_STUCK_TICKS) {
            st->stuck_ticks = 0;
            st->recover_ticks = VAI_DIR_RECOVER_TICKS;
            st->recover_dir = (int8_t)(st->last_throttle > 0.0f ? -1 : 1);
            st->has = 0; st->cand = -1;
        }
    } else { st->stuck_at[0] = p.x; st->stuck_at[1] = p.y; st->stuck_ticks = 0; }

    /* keep or replan (0x0029A190) */
    int replan = 1;
    if (st->has) {
        const float before = st->arc;
        st->arc -= (st->left ? 1.0f : -1.0f) * wrap_pi(heading - st->last_heading);
        const int overshot = (before > 0.0f && st->arc <= 0.0f) || (before < 0.0f && st->arc >= 0.0f);
        const float c = shz_vec2_dot(shz_vec2_init(st->end_heading[0], st->end_heading[1]), F);
        const float gx = P.x - st->plan_goal[0], gy = P.y - st->plan_goal[1];
        replan = !(c <= 0.0f || (c <= 0.93f && !overshot)) || shz_vec2_magnitude_sqr(shz_vec2_init(gx, gy)) > 4.0f;   /* DREAMCAST: a goal moved 2 wu (the orbit) replans too */
        if (!replan) st->arc = shz_clampf(st->arc, -SHZ_F_PI, SHZ_F_PI);
    }
    if (st->trace_timer) st->trace_timer--;
    if (replan) {
        dir_cand_t c[VAI_DIR_CANDIDATES];
        int n = dir_circle(p, F, P, R, 1, in->forward_speed, tag->max_fwd, c);
        n += dir_circle(p, F, P, R, -1, in->forward_speed, tag->max_fwd, c + n);
        for (int i = 0; i < n; i++) if (c[i].id == st->cand) c[i].score *= 1.25f;   /* hysteresis */
        int best = -1;
        for (int pass = 0; pass < 2; pass++) {
            best = -1;
            for (int i = 0; i < n; i++) if (c[i].score > 0.0f && (best < 0 || c[i].score > c[best].score)) best = i;
            if (best < 0 || pass) break;
            /* one ray: a new choice, or the held one every VAI_DIR_TRACE_TICKS (the port's arc trace) */
            if (world && world->trace && (c[best].id != st->traced || !st->trace_timer)) {
                const float a[3] = { p.x, p.y, in->position[2] }, b[3] = { c[best].probe[0], c[best].probe[1], in->position[2] };
                vehicle_hit_t hit;
                (*traces)++;
                st->traced = c[best].id;
                st->trace_timer = VAI_DIR_TRACE_TICKS;
                if (world->trace(world->ctx, a, b, 0.0f, &hit)) { c[best].score *= 0.25f; continue; }   /* blocked: scored down, the next best is accepted */
            }
            break;
        }
        if (best < 0) {                                  /* nothing scores: stop, blocked */
            out->moving = 0; out->thwarted = 1;
            st->has = 0; st->last_throttle = 0.0f; st->last_heading = heading;
            return;
        }
        st->arc = c[best].arc; st->left = c[best].left; st->flipped = c[best].flipped; st->cand = c[best].id;
        st->end_heading[0] = c[best].end_heading[0]; st->end_heading[1] = c[best].end_heading[1];
        st->plan_goal[0] = P.x; st->plan_goal[1] = P.y;
        st->has = 1;
    }
    st->last_heading = heading;

    /* the steering (0x0029A190) */
    float steer = (st->left ? st->arc : -st->arc) * VAI_DIR_OVERSTEER;
    if (st->arc < 0.0f && st->flipped) steer = st->left ? -maxs : maxs;
    steer = shz_clampf(steer, -maxs, maxs);

    /* the throttle: 0x001F9E70's scale, then 0x0029A190's speed loop */
    float t;
    if (st->arc < 0.0f) t = -1.0f;
    else {
        const float facing = VAI_DIR_FACING_MIN + (1.0f - VAI_DIR_FACING_MIN) * (shz_cosf(steer) > 0.0f ? shz_cosf(steer) : 0.0f);
        shz_vec2_t vel = shz_vec2_init(in->velocity[0], in->velocity[1]);
        const float vm = shz_vec2_magnitude(vel);
        const float vel_scale = vm > 0.001f ? (shz_vec2_dot(F, shz_vec2_scale(vel, 1.0f / vm)) + 2.0f) / 3.0f : 1.0f;
        float approach = 1.0f;
        const float D = tag->accel > 0.0f ? tag->max_fwd * tag->max_fwd / (2.0f * tag->accel) : 0.0f;   /* the deceleration distance: P4's stopping rule */
        if (!in->keep_moving && d < D) approach = VAI_DIR_GOAL_MIN + (1.0f - VAI_DIR_GOAL_MIN) * d / D;
        t = (facing < approach ? facing : approach) * vel_scale;
    }
    if (tag->max_fwd > 0.0f) t += (t - in->forward_speed / tag->max_fwd) * VAI_DIR_ERROR_GAIN;
    if (t > 0.0f && t > st->last_throttle + VAI_DIR_RISE) t = (st->last_throttle > 0.0f ? st->last_throttle : 0.0f) + VAI_DIR_RISE;
    const float tmax = tag->throttle_max > 0.0f ? tag->throttle_max : 1.0f;
    t = shz_clampf(t, -tmax, tmax);
    t = shz_clampf(t, -1.0f, 1.0f);
    st->last_throttle = t;
    dir_output(steer, t, tag, max_rev, F, out);
}

int vehicle_ai_dir_engage_goal(const float com[3], const float forward[3], const float target[3], int riders, float goal[3], int *keep_moving) {
    shz_vec2_t rel = shz_vec2_init(com[0] - target[0], com[1] - target[1]);
    float r = shz_vec2_magnitude(rel);
    const shz_vec2_t F = shz_vec2_init(forward[0], forward[1]);
    if (r < 0.001f) { rel = shz_vec2_scale(F, -1.0f); r = 1.0f; }
    const shz_vec2_t dir = shz_vec2_scale(rel, 1.0f / r);
    const float ring = shz_clampf(r, VAI_DIR_ORBIT_MIN, VAI_DIR_ORBIT_MAX);
    *keep_moving = 0;
    if (riders) {                                        /* circle the target in the sense the vehicle already turns about it */
        const float sense = shz_vec2_cross(dir, F) >= 0.0f ? 1.0f : -1.0f;
        const shz_vec2_t g = shz_vec2_add(shz_vec2_init(target[0], target[1]), shz_vec2_scale(shz_vec2_rotate(dir, sense * VAI_DIR_ORBIT_STEP), ring));
        goal[0] = g.x; goal[1] = g.y; goal[2] = com[2];
        *keep_moving = 1;
        return 1;
    }
    if (r >= VAI_DIR_ORBIT_MIN && r <= VAI_DIR_ORBIT_MAX) return 0;   /* alone at range: hold */
    goal[0] = target[0] + dir.x * ring; goal[1] = target[1] + dir.y * ring; goal[2] = com[2];
    return 1;
}

/* ---------------------------------------------------------------------------------------------------------------------------------------------
 * the frame */

static vehicle_ai_driver_t drivers[VEHICLE_MAX];

void vehicle_ai_reset(void) {
    dce_memset(drivers, 0, sizeof(drivers));
    for (int i = 0; i < VEHICLE_MAX; i++) drivers[i].pos = -1;
}

static vehicle_ai_driver_t *driver_of(const vehicle_t *v, int vi) {
    vehicle_ai_driver_t *d = &drivers[vi];
    if (d->serial != v->serial) {                        /* another vehicle in the slot: fresh memory */
        dce_memset(d, 0, sizeof(*d));
        d->pos = -1;
        d->serial = v->serial;
    }
    return d;
}

void vehicle_ai_go_to(const vehicles_t *vs, int vi, const float point[3]) {
    if (vi < 0 || vi >= VEHICLE_MAX || !vs->v[vi].created) return;
    vehicle_ai_driver_t *d = driver_of(&vs->v[vi], vi);
    if (point) { dce_memcpy(d->goal, point, 12); d->has_goal = 1; d->order = 1; d->arrived = 0; }
    else { d->order = 0; d->has_goal = 0; d->arrived = 0; d->timer = 0; d->pos = -1; }
}

const vehicle_ai_driver_t *vehicle_ai_driver(int vi) { return vi >= 0 && vi < VEHICLE_MAX ? &drivers[vi] : NULL; }

static int position_held(const vehicles_t *vs, int vi, int id) {
    for (int j = 0; j < VEHICLE_MAX; j++) {
        if (j == vi || !vs->v[j].created) continue;
        if (drivers[j].serial == vs->v[j].serial && !drivers[j].order && drivers[j].pos == id) return 1;   /* another ground driver */
        if (vs->v[j].fly_mode == VEH_FLY_FIGHT && vs->v[j].fly_pos == id) return 1;                       /* a fighter pilot (vehicle.c) */
    }
    return 0;
}

/* actor_select_firing_position for a ground driver: the fighter's choice (vehicle.c fighter_pick) without the vehicle heading evaluator, which is for
 * directional drivers only (actor_firing_position.c :1290, :1923). Range 80 wu (:1800); held positions out; discards in the second pass. Pre-evaluation:
 * engaged = attack range + combat range + combat move, searching = guard range (the same HYPOTHESIS as the fighter's); then the rays, best first: the
 * position reachable (Dreamcast: a clear ray from the centre of mass to 0.6 wu above it; OpenCE finds a path) +15, engaged: line of sight from it to the
 * target +15 or rejected. At most VAI_PICK_TRACES candidates are tested (CPU). */
static int ground_pick(const vehicles_t *vs, const vehicle_defs_t *defs, int vi, int slot, int engaged, const float tpos[3], const vehicle_fighter_ops_t *ops,
                       const vehicle_world_t *w, float out[3], int *traces) {
    static vehicle_fly_cand_t cand[VAI_MAX_CANDIDATES];
    static float pre[VAI_MAX_CANDIDATES];
    const vehicle_t *v = &vs->v[vi];
    const dcvh_type_t *t = &defs->types[v->type];
    const vehicle_ai_driver_t *d = &drivers[vi];
    if (!ops || !ops->positions) return -1;
    int n = ops->positions(ops->user, slot, engaged, cand, VAI_MAX_CANDIDATES);
    if (n > VAI_MAX_CANDIDATES) n = VAI_MAX_CANDIDATES;
    const shz_vec3_t com = aget(v->com);
    const float range = VAI_DRIVER_RANGE;
    const float target_dist = engaged ? shz_sqrtf(shz_vec3_distance_sqr(com, aget(tpos))) : 0.0f;
    for (int pass = 0; pass < 2; pass++) {
        int valid = 0;
        for (int i = 0; i < n; i++) {
            pre[i] = -1.0e30f;
            const int id = cand[i].id;
            if (position_held(vs, vi, id)) continue;
            if (!pass && ((d->discard[0] && d->discard[0] == id + 1) || (d->discard[1] && d->discard[1] == id + 1))) continue;
            const float dist = shz_sqrtf(shz_vec3_distance_sqr(aget(cand[i].pos), com));
            if (dist >= range) continue;
            float score = 0.0f;
            if (engaged) {
                const float td = shz_sqrtf(shz_vec3_distance_sqr(aget(cand[i].pos), aget(tpos)));
                if (t->ai_fire_range > 0.0f) {                                       /* attack range */
                    const float pref = t->ai_fire_range * 0.8f;
                    score += td < pref ? 10.0f : pref / td * 10.0f;
                }
                if (t->ai_combat_hi > 0.0f && td < t->ai_combat_hi) {                /* combat range */
                    float edge = t->ai_combat_hi - td;
                    if (t->ai_combat_lo > 0.0f && td - t->ai_combat_lo < edge) edge = td - t->ai_combat_lo;
                    score += edge > 2.0f ? 20.0f : edge > 0.0f ? 10.0f * edge : 0.0f;
                }
                if (t->ai_fire_range > 0.0f && target_dist <= t->ai_fire_range) {   /* combat move */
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
        for (int k = 0; k < VAI_PICK_TRACES; k++) {
            int m = -1;
            for (int i = 0; i < n; i++) if (pre[i] > -1.0e29f && (m < 0 || pre[i] > pre[m])) m = i;
            if (m < 0 || pre[m] + bound <= best_total) break;
            const float score = pre[m];
            pre[m] = -1.0e30f;
            float to[3] = { cand[m].pos[0], cand[m].pos[1], cand[m].pos[2] + 0.6f };
            vehicle_hit_t hit;
            (*traces)++;
            if (w && w->trace && w->trace(w->ctx, v->com, to, 0.0f, &hit)) continue;   /* not reachable on the straight line: rejected */
            float total = score + 15.0f;
            if (engaged) {
                (*traces)++;
                if (ops->sight && ops->sight(ops->user, cand[m].pos, tpos) < 0.999f) continue;
                total += 15.0f;
            }
            if (total > best_total) { best_total = total; best = m; }
        }
        if (best >= 0) { dce_memcpy(out, cand[best].pos, 12); return cand[best].id; }
    }
    return -1;
}

static void discard(vehicle_ai_driver_t *d) {   /* actor_discard_firing_position (actor_firing_position.c :1078) */
    if (d->pos < 0) return;
    d->discard[1] = d->discard[0];
    d->discard[0] = (int16_t)(d->pos + 1);
}

int vehicle_ai_frame(const vehicles_t *vs, const vehicle_defs_t *defs, const vehicle_fighter_ops_t *ops, const vehicle_world_t *world, vehicle_control_t ctl[VEHICLE_MAX]) {
    int traces = 0;
    for (int vi = 0; vi < VEHICLE_MAX; vi++) {
        const vehicle_t *v = &vs->v[vi];
        if (!v->created || v->parent || vehicle_outside_bsp(v) || (v->flags & VEH_F_DEAD)) continue;
        const int slot = vehicle_driver_actor(v);
        if (slot < 0) continue;                         /* no driver, the player (vehicle_seated_input), or a reserved unit not resident yet */
        const int kind = vehicle_ai_kind_of(defs, v);
        if (kind != VAI_DRIVER_NONDIRECTIONAL_GROUND && kind != VAI_DRIVER_HOVERING_GROUND && kind != VAI_DRIVER_DCE_DIRECTIONAL_GROUND) continue;   /* unknown: the control stays zero */
        vehicle_ai_driver_t *d = driver_of(v, vi);
        float tpos[3] = { 0.0f, 0.0f, 0.0f };
        const int think = ops && ops->target ? ops->target(ops->user, slot, tpos) : 0;
        if (think < 0) continue;                        /* the driver does not think now (dormant, braindead, AI off): no input */
        const int engaged = think == 1;
        vehicle_ai_tag_t tag;
        vehicle_ai_tag_of(defs, v->type, &tag);
        const int directional = kind == VAI_DRIVER_DCE_DIRECTIONAL_GROUND;
        /* the departure: a rider who can shoot (the gunner, or a passenger, P2) keeps the driver moving (H2 vehicle_fight, 0x001BCC50 / 0x001BCAB0) */
        const int riders = directional && ((v->gunner >= 0 && v->gunner != v->driver) || vehicle_rider_count(v) > 1);
        int keep_moving = 0;
        if (!d->order) {                                 /* the firing positions (actions: combat / search) */
            const float arrive = tag.destination_radius > 0.2f ? tag.destination_radius : 0.2f;
            if (riders && engaged && d->pos >= 0 && shz_vec3_distance_sqr(aget(v->com), aget(d->goal)) <= 4.0f * arrive * arrive) { discard(d); d->timer = 0; }   /* H2 0x001BCAB0: < 2 arrival radii left: the next position */
            if (d->pos >= 0 && shz_vec3_distance_sqr(aget(v->com), aget(d->goal)) <= arrive * arrive && d->timer > 15) d->timer = 15;
            if (d->timer) d->timer--;
            if (d->pos < 0 || !d->timer) {
                float pos[3];
                const int id = ground_pick(vs, defs, vi, slot, engaged, tpos, ops, world, pos, &traces);
                if (id >= 0 && id != d->pos) { discard(d); d->arrived = 0; }
                d->pos = (int16_t)id;
                d->has_goal = id >= 0;
                if (id >= 0) dce_memcpy(d->goal, pos, 12);
                d->timer = (uint16_t)((engaged ? VAI_RESELECT_ENGAGED : VAI_RESELECT_SEARCH) + (vi & 7));
            }
            if (directional && engaged && d->pos < 0) {  /* no firing position (the FIREFIGHT arena has none): circle with a gunner, hold at range alone */
                float g[3];
                if (vehicle_ai_dir_engage_goal(v->com, v->forward, tpos, riders, g, &keep_moving)) {
                    if (!d->has_goal || shz_vec3_distance_sqr(aget(g), aget(d->goal)) > 4.0f) d->arrived = 0;
                    dce_memcpy(d->goal, g, 12); d->has_goal = 1;
                } else d->has_goal = 0;
            }
            keep_moving = keep_moving || (riders && engaged);
        }
        if (d->has_goal && goal_clamp) goal_clamp(goal_clamp_user, d->goal);   /* a goal outside the arena's barrier is a wall the hog would drive at for good */
        vehicle_ai_in_t in;
        dce_memset(&in, 0, sizeof(in));
        dce_memcpy(in.position, v->com, 12);
        dce_memcpy(in.facing, v->forward, 12);
        dce_memcpy(in.up, v->up, 12);
        in.forward_speed = shz_vec3_dot(aget(v->vel), aget(v->forward));
        in.up_k = v->up[2];
        in.hover = v->hover_level;
        in.airborne_ticks = v->airborne_ticks;
        in.has_destination = d->has_goal && !d->arrived;
        dce_memcpy(in.destination, d->goal, 12);
        in.has_aim = engaged;
        if (engaged) aput(in.aim, shz_vec3_sub(aget(tpos), aget(v->com)));
        vehicle_ai_out_t out;
        if (directional) {
            dce_memcpy(in.velocity, v->vel, 12);
            in.keep_moving = keep_moving;
            vehicle_ai_move_directional(&tag, defs->types[v->type].max_rev, &in, &d->dir, world, &out, &traces);
        } else vehicle_ai_move(kind, &tag, &in, &d->move, &out);
        if (out.complete) d->arrived = 1;               /* movement_complete: moving FALSE until a new destination */
        ctl[vi].throttle_i = out.throttle[0];
        ctl[vi].throttle_j = out.throttle[1];
        dce_memcpy(ctl[vi].facing, out.facing, 12);
        ctl[vi].flags = 0;                              /* crouch FALSE for every driver (:3247); allow_jump drives no control bit here */
    }
    return traces;
}
