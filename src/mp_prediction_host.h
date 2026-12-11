/* Host acceptance of on-foot client positions. OpenCE network_distributed.c
 * :2209-2606: two speed-history spans, one-second anchor, bounded jitter,
 * host-originated impulses and a falling ceiling; :1740-1748 prediction echo.
 * All speeds are wu/tick, gravity wu/tick^2. The caller supplies actual host
 * motion/tag state, never a client speed or grounded claim. No heap/globals. */
#ifndef DCE_MP_PREDICTION_HOST_H
#define DCE_MP_PREDICTION_HOST_H
#include "mp_input.h"
#include <sh4zam/shz_sh4zam.h>
#include "mp_prediction.h"
#include "bipmove.h"
#include "dce_mem.h"

#define MP_HOST_PREDICTION_ACCEPT 3.5f
#define MP_HOST_PREDICTION_BLEND .25f
#define MP_HOST_PREDICTION_SPEED 2.0f
#define MP_HOST_PREDICTION_MARGIN .05f
#define MP_HOST_PREDICTION_SPAN 90u /* 30 + MAXIMUM_ROUND_TRIP_TICKS 60 */
#define MP_HOST_PREDICTION_ANCHOR 30u
#define MP_HOST_PREDICTION_JITTER 6u
enum { MP_HOST_PREDICTION_APPLIED = 1, MP_HOST_PREDICTION_SAME = 2 };
typedef struct {
    uint32_t life, time, ground_time;
    shz_vec3_t velocity;
    float speeds[2], rises[2], flight_speed, flight_rise, ground_height, top_height;
    uint8_t grounded;
} mp_prediction_speed_t;
typedef struct {
    shz_vec3_t position, taken_position;
    uint32_t time, host_time, taken_host_time;
    uint8_t valid;
} mp_prediction_anchor_t;
typedef struct {
    mp_input_prediction_t pending;
    mp_prediction_speed_t noted;
    mp_prediction_anchor_t anchor;
    uint32_t echo_time, echo_host_time;
    uint8_t echo_valid;
} mp_prediction_host_t;
_Static_assert(sizeof(mp_prediction_host_t) == 148, "host prediction state budget");
typedef struct {
    float speed, top_height, rise, rise_speed, rise_base;
    uint32_t airborne_ticks;
} mp_prediction_bound_t;

static inline void mp_prediction_host_reset(mp_prediction_host_t *h) { dce_memset(h, 0,
    sizeof *h); }

static inline void mp_prediction_bound(mp_prediction_host_t *h, uint32_t now, uint32_t life,
        const bipmove_player_info_t *pi, const bipmove_kind_t *kind, float run_scale,
        float gravity, int grounded, shz_vec3_t position, shz_vec3_t velocity, mp_prediction_bound_t *b) {
    mp_prediction_speed_t *n = &h->noted;
    float taken = shz_vec3_magnitude(n->velocity);
    if (n->life != life) {
        dce_memset(n, 0, sizeof *n); n->life = life; n->ground_time = now;
        n->ground_height = n->top_height = position.z; taken = 0.0f;
        h->anchor.valid = h->echo_valid = 0;
    }
    const uint32_t span = now - n->time;
    if (span >= 2u * MP_HOST_PREDICTION_SPAN) {
        n->time = now; dce_memset(n->speeds, 0, sizeof n->speeds); dce_memset(n->rises, 0,
            sizeof n->rises);
    } else if (span >= MP_HOST_PREDICTION_SPAN) {
        n->time = now; n->speeds[1] = n->speeds[0]; n->rises[1] = n->rises[0];
        n->speeds[0] = n->rises[0] = 0.0f;
    }
    const float forward = shz_fmaxf(net_f32_or_zero(&pi->run_forward_speed), net_f32_or_zero(&pi->run_backward_speed));
    const float sideways = net_f32_or_zero(&pi->run_sideways_speed);
    float run = shz_sqrtf(shz_vec2_magnitude_sqr(shz_vec2_init(forward, sideways))) * (1.0f/30.0f);
    run_scale = net_f32_or_zero(&run_scale);
    if (run_scale > 1.0f) run *= run_scale;
    run = net_f32_or_zero(&run);
    const float jump = shz_fmaxf(net_f32_or_zero(&kind->jump_velocity), 0.0f);
    const float crouch = shz_fmaxf(net_f32_or_zero(&kind->height_standing) - net_f32_or_zero(&kind->height_crouching), 0.0f);
    float base = 2.0f * shz_sqrtf(shz_vec2_magnitude_sqr(shz_vec2_init(run, jump)));
    base = net_f32_or_zero(&base);
    float speed = shz_vec3_magnitude(velocity);
    if (taken > base) speed -= taken - base; /* the client's accepted velocity cannot amplify its allowance */
    float rise = shz_fmaxf(velocity.z, 0.0f) - shz_fmaxf(n->velocity.z, 0.0f);
    if (n->grounded) rise -= jump;
    n->speeds[0] = shz_fmaxf(n->speeds[0], speed);
    n->rises[0] = shz_fmaxf(n->rises[0], rise);
    n->grounded = grounded != 0;
    if (grounded) { n->ground_height = position.z; n->ground_time = now; }
    if (grounded || position.z > n->top_height) n->top_height = position.z;
    const uint32_t airborne = grounded ? 0 : now - n->ground_time;
    if (grounded || airborne >= 127u) n->flight_speed = n->flight_rise = 0.0f;
    else {
        n->flight_speed = shz_fmaxf(n->flight_speed, shz_fmaxf(n->speeds[0], n->speeds[1]));
        n->flight_rise = shz_fmaxf(n->flight_rise, shz_fmaxf(n->rises[0], n->rises[1]));
    }
    b->speed = shz_clampf(shz_fmaxf(base,
        shz_fmaxf(shz_fmaxf(n->speeds[0], n->speeds[1]), n->flight_speed)),
        MP_HOST_PREDICTION_MARGIN, MP_HOST_PREDICTION_SPEED);
    b->top_height = n->top_height;
    float up = shz_fmaxf(shz_fmaxf(n->rises[0], n->rises[1]), n->flight_rise);
    if (up > 0.0f) up += jump;
    up += shz_fmaxf(jump, run);
    b->rise = gravity > 0.0f ? shz_divf(up*up, 2.0f*gravity) + crouch + 1.0f : NET_SNAP_WORLD_BOUND;
    b->rise_speed = up; b->rise_base = crouch + 1.0f; b->airborne_ticks = airborne;
}

static inline float mp_prediction_fall_bound(const mp_prediction_bound_t *b, float gravity, float height) {
    const float drop = b->top_height - height;
    return shz_fminf(b->speed + (drop > 0.0f && gravity > 0.0f ? shz_sqrtf(2.0f*gravity*drop) : 0.0f), MP_HOST_PREDICTION_SPEED);
}
static inline float mp_prediction_ceiling(const mp_prediction_bound_t *b, float gravity, float rtt) {
    const float ticks = (float)b->airborne_ticks - shz_clampf(rtt, 0.0f, 15.0f) - (float)MP_HOST_PREDICTION_JITTER;
    float rise = b->rise;
    if (b->airborne_ticks && ticks > 0.0f && gravity > 0.0f)
        rise = shz_fminf(rise, b->rise_base + b->rise_speed*ticks - .5f*gravity*ticks*ticks);
    return rise;
}
static inline int mp_prediction_reachable(const mp_prediction_bound_t *b, float gravity,
        shz_vec3_t from, shz_vec3_t to, uint32_t ticks) {
    if (ticks >= 0x80000000u) return 0;
    const shz_vec3_t delta = shz_vec3_sub(to, from);
    shz_vec3_t across_up = delta; across_up.z = shz_fmaxf(delta.z, 0.0f);
    const float reach = shz_fminf(b->speed + MP_HOST_PREDICTION_MARGIN, MP_HOST_PREDICTION_SPEED) * (float)ticks + MP_HOST_PREDICTION_BLEND;
    const float fall = shz_fminf(mp_prediction_fall_bound(b, gravity, to.z) + MP_HOST_PREDICTION_MARGIN,
        MP_HOST_PREDICTION_SPEED) * (float)ticks + MP_HOST_PREDICTION_BLEND;
    return shz_vec3_dot(across_up, across_up) <= reach*reach && -delta.z <= fall;
}

/* APPLIED reconciles position/velocity; SAME acknowledges an identical pose
 * without modifying the mover. 0 rejected/absent, -1 invalid host state.
 * now labels the completed host move. Client ticks label actual completed
 * guest frame endpoints, not an assertion that the host replayed those inputs.
 * riding keeps the host's own platform height; only host floor context sets it. */
static inline int mp_prediction_host_step(mp_prediction_host_t *h, uint32_t now, uint32_t life,
        const bipmove_player_info_t *pi, const bipmove_kind_t *kind, float run_scale,
        float gravity, float rtt, int grounded, int riding, float pos[3], float vel[3]) {
    if (!life) { mp_prediction_host_reset(h); return 0; }
    if (!pi || !kind || !mp_prediction_point(pos) || !mp_prediction_point(vel)) return -1;
    gravity = net_f32_or_zero(&gravity); rtt = net_f32_or_zero(&rtt);
    if (!h->pending.valid && !h->anchor.valid && !h->noted.life) return 0;
    shz_vec3_t position = mp_prediction_vector(pos), velocity = mp_prediction_vector(vel);
    mp_prediction_bound_t bound;
    mp_prediction_bound(h, now, life, pi, kind, run_scale, gravity, grounded, position, velocity, &bound);
    int accepted = 0;
    if (h->pending.valid) {
        const mp_input_prediction_t sample = h->pending;
        h->pending.valid = h->echo_valid = 0; /* a refused fresh prediction must not keep an old acknowledgement */
        if (sample.life == life && mp_prediction_point(sample.pos) && mp_prediction_point(sample.vel)) {
            shz_vec3_t target = mp_prediction_vector(sample.pos);
            if (riding) target.z = position.z;
            shz_vec3_t delta = shz_vec3_sub(target, position);
            if (shz_vec3_dot(delta, delta) <= MP_HOST_PREDICTION_ACCEPT*MP_HOST_PREDICTION_ACCEPT) {
                int reachable = 1;
                if (h->anchor.valid) {
                    if (!mp_prediction_reachable(&bound, gravity, h->anchor.taken_position, position, now - h->anchor.taken_host_time)) {
                        h->anchor.valid = 0; /* host teleport: new anchor and ground origin */
                        h->noted.ground_height = h->noted.top_height = position.z; h->noted.ground_time = now;
                    } else {
                        const uint32_t client_ticks = sample.tick - h->anchor.time;
                        const uint32_t host_ticks = now - h->anchor.host_time;
                        const uint32_t limit = host_ticks < 0x80000000u ? host_ticks + MP_HOST_PREDICTION_JITTER : 0;
                        const uint32_t ticks = client_ticks < limit ? client_ticks : limit;
                        reachable = client_ticks < 0x80000000u && host_ticks < 0x80000000u && ticks &&
                            mp_prediction_reachable(&bound, gravity, h->anchor.position, target, ticks);
                    }
                }
                if (reachable && target.z - h->noted.ground_height <= mp_prediction_ceiling(&bound, gravity, rtt)) {
                    accepted = MP_HOST_PREDICTION_SAME;
                    /* OpenCE's zero-tolerance early return acknowledges an
                     * identical position without replacing its velocity. */
                    if (shz_vec3_dot(delta, delta) > 0.0f) {
                        accepted = MP_HOST_PREDICTION_APPLIED;
                        velocity = mp_prediction_vector(sample.vel);
                        shz_vec3_t across_up = velocity; across_up.z = shz_fmaxf(velocity.z, 0.0f);
                        const float speed = shz_vec3_magnitude(across_up);
                        if (speed > bound.speed) {
                            const float scale = shz_divf(bound.speed, speed);
                            const float down = shz_fminf(velocity.z, 0.0f);
                            velocity = shz_vec3_scale(across_up, scale);
                            velocity.z += down;
                        }
                        velocity.z = shz_fmaxf(velocity.z, -mp_prediction_fall_bound(&bound, gravity, target.z));
                        if (shz_vec3_dot(delta, delta) <= MP_HOST_PREDICTION_BLEND*MP_HOST_PREDICTION_BLEND)
                            target = shz_vec3_add(position, shz_vec3_scale(delta, .5f));
                    }
                    position = target;
                    h->echo_time = sample.tick; h->echo_host_time = now; h->echo_valid = 1;
                    if (!h->anchor.valid || now - h->anchor.host_time >= MP_HOST_PREDICTION_ANCHOR) {
                        h->anchor.valid = 1; h->anchor.time = sample.tick; h->anchor.host_time = now; h->anchor.position = mp_prediction_vector(sample.pos);
                        if (riding) h->anchor.position.z = position.z;
                    }
                    h->anchor.taken_host_time = now; h->anchor.taken_position = position;
                    dce_memcpy(pos, position.e, sizeof position.e); dce_memcpy(vel, velocity.e, sizeof velocity.e);
                }
            }
        }
    }
    h->noted.velocity = velocity;
    if (position.z > h->noted.top_height) h->noted.top_height = position.z;
    return accepted;
}

static inline int mp_prediction_host_echo(const mp_prediction_host_t *h, uint32_t now,
        uint32_t life, uint16_t *time) {
    const uint32_t age = now - h->echo_host_time;
    if (!h->echo_valid || life != h->noted.life || age >= 3u) return 0;
    *time = (uint16_t)(h->echo_time + age); return 1;
}
#endif
