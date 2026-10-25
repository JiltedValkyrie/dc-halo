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

static inline shz_vec3_t aget(const float *a) { return shz_vec3_init(a[0], a[1], a[2]); }
static inline void aput(float *o, shz_vec3_t v) { o[0] = v.x; o[1] = v.y; o[2] = v.z; }

/* real_math.h normalize3d of a flat vector: unchanged and 0 below _real_epsilon */
static float flat_normalize(shz_vec3_t *v) {
    v->z = 0.0f;
    const float m = shz_sqrtf(shz_vec3_magnitude_sqr(*v));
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

int vehicle_ai_kind_of(const vehicle_defs_t *defs, const vehicle_t *v) {
    if (!v->created || v->type >= defs->type_count) return VAI_DRIVER_NONE;
    const int kind = vehicle_ai_driver_kind(&defs->types[v->type]);
    return kind_hook ? kind_hook(kind_hook_user, v, kind) : kind;
}

void vehicle_ai_tag_of(const vehicle_defs_t *defs, unsigned type, vehicle_ai_tag_t *out) {
    memset(out, 0, sizeof(*out));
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
    memset(out, 0, sizeof(*out));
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
            const float an = shz_sqrtf(shz_vec3_magnitude_sqr(axis));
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
 * the frame */

static vehicle_ai_driver_t drivers[VEHICLE_MAX];

void vehicle_ai_reset(void) {
    memset(drivers, 0, sizeof(drivers));
    for (int i = 0; i < VEHICLE_MAX; i++) drivers[i].pos = -1;
}

static vehicle_ai_driver_t *driver_of(const vehicle_t *v, int vi) {
    vehicle_ai_driver_t *d = &drivers[vi];
    if (d->serial != v->serial) {                        /* another vehicle in the slot: fresh memory */
        memset(d, 0, sizeof(*d));
        d->pos = -1;
        d->serial = v->serial;
    }
    return d;
}

void vehicle_ai_go_to(const vehicles_t *vs, int vi, const float point[3]) {
    if (vi < 0 || vi >= VEHICLE_MAX || !vs->v[vi].created) return;
    vehicle_ai_driver_t *d = driver_of(&vs->v[vi], vi);
    if (point) { memcpy(d->goal, point, 12); d->has_goal = 1; d->order = 1; d->arrived = 0; }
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
        if (best >= 0) { memcpy(out, cand[best].pos, 12); return cand[best].id; }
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
        if (!v->created || v->parent || (v->flags & VEH_F_DEAD)) continue;
        const int slot = vehicle_driver_actor(v);
        if (slot < 0) continue;                         /* no driver, the player (vehicle_seated_input), or a reserved unit not resident yet */
        const int kind = vehicle_ai_kind_of(defs, v);
        if (kind != VAI_DRIVER_NONDIRECTIONAL_GROUND && kind != VAI_DRIVER_HOVERING_GROUND) continue;   /* unknown: the control stays zero (no movement) */
        vehicle_ai_driver_t *d = driver_of(v, vi);
        float tpos[3] = { 0.0f, 0.0f, 0.0f };
        const int think = ops && ops->target ? ops->target(ops->user, slot, tpos) : 0;
        if (think < 0) continue;                        /* the driver does not think now (dormant, braindead, AI off): no input */
        const int engaged = think == 1;
        vehicle_ai_tag_t tag;
        vehicle_ai_tag_of(defs, v->type, &tag);
        if (!d->order) {                                 /* the firing positions (actions: combat / search) */
            const float arrive = tag.destination_radius > 0.2f ? tag.destination_radius : 0.2f;
            if (d->pos >= 0 && shz_vec3_distance_sqr(aget(v->com), aget(d->goal)) <= arrive * arrive && d->timer > 15) d->timer = 15;
            if (d->timer) d->timer--;
            if (d->pos < 0 || !d->timer) {
                float pos[3];
                const int id = ground_pick(vs, defs, vi, slot, engaged, tpos, ops, world, pos, &traces);
                if (id >= 0 && id != d->pos) { discard(d); d->arrived = 0; }
                d->pos = (int16_t)id;
                d->has_goal = id >= 0;
                if (id >= 0) memcpy(d->goal, pos, 12);
                d->timer = (uint16_t)((engaged ? VAI_RESELECT_ENGAGED : VAI_RESELECT_SEARCH) + (vi & 7));
            }
        }
        vehicle_ai_in_t in;
        memset(&in, 0, sizeof(in));
        memcpy(in.position, v->com, 12);
        memcpy(in.facing, v->forward, 12);
        memcpy(in.up, v->up, 12);
        in.forward_speed = shz_vec3_dot(aget(v->vel), aget(v->forward));
        in.up_k = v->up[2];
        in.hover = v->hover_level;
        in.airborne_ticks = v->airborne_ticks;
        in.has_destination = d->has_goal && !d->arrived;
        memcpy(in.destination, d->goal, 12);
        in.has_aim = engaged;
        if (engaged) aput(in.aim, shz_vec3_sub(aget(tpos), aget(v->com)));
        vehicle_ai_out_t out;
        vehicle_ai_move(kind, &tag, &in, &d->move, &out);
        if (out.complete) d->arrived = 1;               /* movement_complete: moving FALSE until a new destination */
        ctl[vi].throttle_i = out.throttle[0];
        ctl[vi].throttle_j = out.throttle[1];
        memcpy(ctl[vi].facing, out.facing, 12);
        ctl[vi].flags = 0;                              /* crouch FALSE for every driver (:3247); allow_jump drives no control bit here */
    }
    return traces;
}
